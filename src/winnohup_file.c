#include "winnohup_internal.h"
#include <winternl.h>
#include <stdlib.h>
#include <string.h>

#ifndef OBJ_DONT_REPARSE
#define OBJ_DONT_REPARSE 0x00001000L
#endif

enum {
    WH_FILE_CREATE = 2,
    WH_FILE_OPEN_IF = 3,
    WH_FILE_SYNCHRONOUS_IO_NONALERT = 0x20,
    WH_FILE_NON_DIRECTORY_FILE = 0x40
};

// Use a drive-root handle and a single native relative open. OBJ_DONT_REPARSE
// rejects filesystem reparsing in every component during that same operation;
// checking a path string before a later CreateFile call would leave a race.
HANDLE wh_open_file(const char *path, bool exclusive) {
    HANDLE root = INVALID_HANDLE_VALUE, file = INVALID_HANDLE_VALUE;
    char *absolute = NULL;
    WCHAR *relative = NULL;
    DWORD error = ERROR_INVALID_NAME;
    if (!path || !*path) goto cleanup;
    if ((path[0] == '\\' || path[0] == '/') && (path[1] == '\\' || path[1] == '/')) goto cleanup;
    DWORD needed = GetFullPathNameA(path, 0, NULL, NULL);
    // A local absolute file path needs a drive, separator, name and NUL.
    if (needed < 5 || needed > 32768) goto cleanup;
    absolute = (char *)malloc(needed);
    if (!absolute) { error = ERROR_NOT_ENOUGH_MEMORY; goto cleanup; }
    DWORD copied = GetFullPathNameA(path, needed, absolute, NULL);
    if (!copied || copied >= needed) { error = ERROR_INVALID_NAME; goto cleanup; }
    for (char *p = absolute; *p; ++p) if (*p == '/') *p = '\\';
    if (copied < 4 || absolute[1] != ':' || absolute[2] != '\\') goto cleanup;
    for (const char *part = absolute + 3; *part;) {
        const char *end = strchr(part, '\\');
        if (!end) end = part + strlen(part);
        size_t length = (size_t)(end - part);
        if (!length || part[length - 1] == '.' || part[length - 1] == ' ') goto cleanup;
        const char *dot = (const char *)memchr(part, '.', length);
        size_t base = dot ? (size_t)(dot - part) : length;
        if ((base == 3 && (!_strnicmp(part, "NUL", 3) || !_strnicmp(part, "CON", 3) ||
                          !_strnicmp(part, "PRN", 3) || !_strnicmp(part, "AUX", 3))) ||
            (base == 4 && (!_strnicmp(part, "COM", 3) || !_strnicmp(part, "LPT", 3)) &&
             part[3] >= '0' && part[3] <= '9')) goto cleanup;
        for (const char *p = part; p < end; ++p)
            if ((unsigned char)*p < 32 || strchr(":*?\"<>|", *p)) goto cleanup;
        if (*end && !end[1]) goto cleanup;
        part = *end ? end + 1 : end;
    }
    char drive[4] = {absolute[0], ':', '\\', 0};
    UINT type = GetDriveTypeA(drive);
    if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE && type != DRIVE_RAMDISK) goto cleanup;
    root = CreateFileA(drive, FILE_TRAVERSE | SYNCHRONIZE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (root == INVALID_HANDLE_VALUE) { error = GetLastError(); goto cleanup; }
    int count = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, absolute + 3, -1, NULL, 0);
    if (!count || count > 32767) { error = ERROR_INVALID_NAME; goto cleanup; }
    relative = (WCHAR *)malloc((size_t)count * sizeof(WCHAR));
    if (!relative) { error = ERROR_NOT_ENOUGH_MEMORY; goto cleanup; }
    if (!MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, absolute + 3, -1, relative, count)) {
        error = GetLastError(); goto cleanup;
    }
    UNICODE_STRING name;
    name.Buffer = relative;
    name.Length = (USHORT)((count - 1) * sizeof(WCHAR));
    name.MaximumLength = (USHORT)(count * sizeof(WCHAR));
    OBJECT_ATTRIBUTES attributes;
    InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE | OBJ_DONT_REPARSE, root, NULL);
    IO_STATUS_BLOCK io;
    // FILE_CREATE (2) refuses existing files atomically; FILE_OPEN_IF (3)
    // preserves append semantics. Never truncate before validating the handle.
    NTSTATUS status = NtCreateFile(&file,
        (exclusive ? GENERIC_WRITE | DELETE : FILE_APPEND_DATA) | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
        &attributes, &io, NULL, FILE_ATTRIBUTE_NORMAL,
        exclusive ? FILE_SHARE_READ : FILE_SHARE_READ | FILE_SHARE_WRITE,
        exclusive ? WH_FILE_CREATE : WH_FILE_OPEN_IF,
        WH_FILE_SYNCHRONOUS_IO_NONALERT | WH_FILE_NON_DIRECTORY_FILE,
        NULL, 0);
    if (status < 0) {
        file = INVALID_HANDLE_VALUE;
        error = RtlNtStatusToDosError(status);
        goto cleanup;
    }
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(file, &info)) { error = GetLastError(); goto reject; }
    if (GetFileType(file) != FILE_TYPE_DISK || info.nNumberOfLinks != 1 ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
        error = ERROR_CANT_ACCESS_FILE;
        goto reject;
    }
    goto cleanup;
reject:
    CloseHandle(file);
    file = INVALID_HANDLE_VALUE;
cleanup:
    if (root != INVALID_HANDLE_VALUE) CloseHandle(root);
    free(relative);
    free(absolute);
    if (file == INVALID_HANDLE_VALUE) SetLastError(error);
    return file;
}
