#define _CRT_SECURE_NO_WARNINGS
#include "winnohup_process.h"

static HANDLE dup_inheritable(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE) {
        SetLastError(ERROR_INVALID_HANDLE);
        return INVALID_HANDLE_VALUE;
    }

    HANDLE cur = GetCurrentProcess();
    HANDLE dup = INVALID_HANDLE_VALUE;

    if (!DuplicateHandle(
            cur, h,
            cur, &dup,
            0,
            TRUE,                   // inheritable for the child
            DUPLICATE_SAME_ACCESS)) {
        return INVALID_HANDLE_VALUE;
    }
    return dup;
}

// Both modes inherit only standard handles; foreground waits for completion.
int wh_spawn_process(const char *application, char *cmdline, bool detach, HANDLE hInChild, HANDLE hOutChild, HANDLE hErrChild, DWORD *pid_out) {
    int rc = -1;
    DWORD saved_error = ERROR_SUCCESS;
    bool attributes_initialized = false;

    HANDLE hInDup  = INVALID_HANDLE_VALUE;
    HANDLE hOutDup = INVALID_HANDLE_VALUE;
    HANDLE hErrDup = INVALID_HANDLE_VALUE;

    STARTUPINFOEXA sx;
    PROCESS_INFORMATION pi;
    ZeroMemory(&sx, sizeof(sx));
    ZeroMemory(&pi, sizeof(pi));

    // Duplicate handles so they are inheritable and can be placed into HANDLE_LIST.
    hInDup  = dup_inheritable(hInChild);
    if (hInDup == INVALID_HANDLE_VALUE) goto cleanup;
    hOutDup = dup_inheritable(hOutChild);
    if (hOutDup == INVALID_HANDLE_VALUE) goto cleanup;
    hErrDup = dup_inheritable(hErrChild);

    if (hInDup == INVALID_HANDLE_VALUE ||
        hOutDup == INVALID_HANDLE_VALUE ||
        hErrDup == INVALID_HANDLE_VALUE) {
        goto cleanup;
    }

    sx.StartupInfo.cb = sizeof(sx);
    sx.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    sx.StartupInfo.hStdInput  = hInDup;
    sx.StartupInfo.hStdOutput = hOutDup;
    sx.StartupInfo.hStdError  = hErrDup;

    // Query required size for the attribute list.
    SIZE_T attr_size = 0;
    SetLastError(ERROR_SUCCESS);
    BOOL probe_ok = InitializeProcThreadAttributeList(NULL, 1, 0, &attr_size);
    DWORD probe_err = GetLastError();
    if (probe_ok || probe_err != ERROR_INSUFFICIENT_BUFFER || attr_size == 0) {
        goto cleanup;
    }

    sx.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)HeapAlloc(GetProcessHeap(), 0, attr_size);
    if (!sx.lpAttributeList) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        goto cleanup;
    }

    if (!InitializeProcThreadAttributeList(sx.lpAttributeList, 1, 0, &attr_size)) {
        goto cleanup;
    }

    attributes_initialized = true;

    // Build a unique handle list (duplicates are harmless but keeping it clean costs nothing).
    HANDLE inherit_list[3];
    DWORD inherit_count = 0;

    inherit_list[inherit_count++] = hInDup;
    if (hOutDup != hInDup) inherit_list[inherit_count++] = hOutDup;
    if (hErrDup != hInDup && hErrDup != hOutDup) inherit_list[inherit_count++] = hErrDup;

    if (!UpdateProcThreadAttribute(
            sx.lpAttributeList,
            0,
            PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            inherit_list,
            (SIZE_T)(inherit_count * sizeof(HANDLE)),
            NULL,
            NULL)) {
        goto cleanup;
    }

    DWORD creation_flags = CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP | EXTENDED_STARTUPINFO_PRESENT;

    BOOL ok = CreateProcessA(
        application,
        cmdline,
        NULL, NULL,
        TRUE,                 // must be TRUE when using HANDLE_LIST
        creation_flags,
        NULL,
        NULL,
        &sx.StartupInfo,
        &pi
    );

    if (!ok) {
        goto cleanup;
    }

    if (detach) {
        if (pid_out) *pid_out = pi.dwProcessId;
    } else {
        DWORD code = 1;
        if (WaitForSingleObject(pi.hProcess, INFINITE) != WAIT_OBJECT_0 ||
            !GetExitCodeProcess(pi.hProcess, &code)) {
            saved_error = GetLastError();
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            goto cleanup;
        }
        if (pid_out) *pid_out = code;
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    rc = 0;

cleanup:
    if (rc != 0 && !saved_error) saved_error = GetLastError();
    if (sx.lpAttributeList) {
        if (attributes_initialized) DeleteProcThreadAttributeList(sx.lpAttributeList);
        HeapFree(GetProcessHeap(), 0, sx.lpAttributeList);
        sx.lpAttributeList = NULL;
    }

    if (hInDup && hInDup != INVALID_HANDLE_VALUE) CloseHandle(hInDup);
    if (hOutDup && hOutDup != INVALID_HANDLE_VALUE) CloseHandle(hOutDup);
    if (hErrDup && hErrDup != INVALID_HANDLE_VALUE) CloseHandle(hErrDup);

    if (rc != 0) SetLastError(saved_error);
    return rc;
}
