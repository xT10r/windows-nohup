// File: src/winnohup_internal.c
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
    size_t len = 0;
    for (int i = 0; i < argc; ++i) {
        len += strlen(argv[i]) + 1;
    }

    char *cmd = (char *)malloc(len + 1);
    if (!cmd) return NULL;

    cmd[0] = '\0';
    for (int i = 0; i < argc; ++i) {
        strcat(cmd, argv[i]);
        if (i != argc - 1) strcat(cmd, " ");
    }
    return cmd;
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
    HANDLE h = CreateFileA(
        "nohup.out",
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        sa,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (h != INVALID_HANDLE_VALUE) {
        return h;
    }

    char path[MAX_PATH] = {0};
    const char *home = getenv("HOME");
    if (!home || !*home) {
        home = getenv("USERPROFILE");
    }

    if (home && *home) {
        snprintf(path, sizeof(path), "%s\\nohup.out", home);
        h = CreateFileA(
            path,
            FILE_APPEND_DATA,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            sa,
            OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );
        if (h != INVALID_HANDLE_VALUE) {
            return h;
        }
    }

    return INVALID_HANDLE_VALUE;
}
