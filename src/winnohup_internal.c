// File: src/winnohup_internal.c
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "winnohup_internal.h"

int wh_is_console(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE) return 0;
    DWORD mode;
    return GetConsoleMode(h, &mode) != 0;
}

int wh_is_pipe(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE) return 0;
    return GetFileType(h) == FILE_TYPE_PIPE;
}

char *wh_build_cmdline(int argc, char **argv) {
    if (argc < 1 || !argv) return NULL;
    size_t len = 0;
    for (int i = 0; i < argc; ++i) {
        size_t n = strlen(argv[i]);
        if (len > SIZE_MAX - 4 || n > (SIZE_MAX - len - 4) / 2) return NULL;
        len += 2 * n + 3;
    }

    char *cmd = (char *)malloc(len + 1);
    if (!cmd) return NULL;

    char *out = cmd;
    for (int i = 0; i < argc; ++i) {
        const char *s = argv[i];
        int quote = !*s || strpbrk(s, " \t\n\v\"") != NULL;
        if (i) *out++ = ' ';
        if (!quote) {
            while (*s) *out++ = *s++;
            continue;
        }
        *out++ = '"';
        for (;;) {
            size_t slashes = 0;
            while (*s == '\\') { ++slashes; ++s; }
            size_t count = (*s == '"' || !*s) ? 2 * slashes : slashes;
            while (count--) *out++ = '\\';
            if (!*s) break;
            if (*s == '"') *out++ = '\\';
            *out++ = *s++;
        }
        *out++ = '"';
    }
    *out = '\0';
    return cmd;
}

char *wh_resolve_command(const char *command) {
    DWORD needed = SearchPathA(NULL, command, ".exe", 0, NULL, NULL);
    if (!needed) return NULL;
    char *path = (char *)malloc((size_t)needed + 1);
    if (!path) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return NULL; }
    DWORD copied = SearchPathA(NULL, command, ".exe", needed + 1, path, NULL);
    if (!copied || copied > needed) {
        DWORD err = copied ? ERROR_INSUFFICIENT_BUFFER : GetLastError();
        free(path);
        SetLastError(err);
        return NULL;
    }
    return path;
}

int wh_same_basename(const char *path, const char *cmd) {
    const char *base = strrchr(path, '\\');
    base = base ? base + 1 : path;
    return _stricmp(base, cmd) == 0;
}

int wh_map_start_error(DWORD err) {
    switch (err) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_INVALID_DRIVE:
            return 127;
        default:
            return 126;
    }
}

HANDLE wh_open_nohup_file(SECURITY_ATTRIBUTES *sa) {
    (void)sa; // Process creation duplicates only the selected standard handles.
    HANDLE h = wh_open_file("nohup.out", false);
    if (h != INVALID_HANDLE_VALUE) {
        return h;
    }
    if (GetLastError() == ERROR_CANT_ACCESS_FILE || GetLastError() == ERROR_INVALID_NAME ||
        GetLastError() == ERROR_REPARSE_POINT_ENCOUNTERED) return INVALID_HANDLE_VALUE;

    const char *home = getenv("HOME");
    if (!home || !*home) {
        home = getenv("USERPROFILE");
    }

    if (home && *home) {
        const size_t length = strlen(home);
        // Never open a truncated HOME path. Include the separator and NUL.
        const char suffix[] = "\\nohup.out";
        if (length > 32767 - sizeof(suffix)) {
            SetLastError(ERROR_FILENAME_EXCED_RANGE);
            return INVALID_HANDLE_VALUE;
        }
        char *path = (char *)malloc(length + sizeof(suffix));
        if (!path) {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return INVALID_HANDLE_VALUE;
        }
        memcpy(path, home, length);
        memcpy(path + length, suffix, sizeof(suffix));
        h = wh_open_file(path, false);
        DWORD error = GetLastError();
        free(path);
        if (h == INVALID_HANDLE_VALUE) SetLastError(error);
        return h;
    }

    return INVALID_HANDLE_VALUE;
}
