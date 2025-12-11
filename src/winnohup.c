// winnohup.c - GNU nohup analog for Windows
// Default behavior (as GNU nohup):
//   * If stdin is a console, redirect it to NUL.
//   * If stdout is a console, redirect stdout to nohup.out (with fallback to %HOME%\nohup.out).
//   * If stderr is a console, redirect it to the same place as stdout.
//   * If stdout is already redirected (file/pipe), DON'T touch anything - the command writes where the shell specified.
// Additionally:
//   * The --force-nohup-out flag forcibly sends stdout and stderr to nohup.out.
// Output:
//   * On successful command launch, only the PID (as a number) + '\n' is printed to stdout.
//   * All diagnostic messages go only to stderr.

#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "winnohup_internal.h"

static void print_usage(const char *prog) {
    fprintf(stdout,
        "Usage: %s [OPTION]... COMMAND [ARG]...\n"
        "Run COMMAND, ignoring hangup signals (GNU nohup-like behavior).\n\n"
        "Options:\n"
        "      --force-nohup-out  Force stdout and stderr to be appended to nohup.out\n"
        "      --help             Display this help and exit\n"
        "      --version          Display version information and exit\n",
        prog
    );
}

static void print_version(void) {
    fprintf(stdout, "%s (Windows)\n", WINNOHUP_VERSION);
}

int main(int argc, char **argv) {
    bool force_nohup_out = false;
    int  cmd_start = 1;

    // -----------------------------
    // Option parsing
    // -----------------------------
    while (cmd_start < argc) {
        if (strcmp(argv[cmd_start], "--force-nohup-out") == 0) {
            force_nohup_out = true;
            cmd_start++;
            continue;
        }
        if (strcmp(argv[cmd_start], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        if (strcmp(argv[cmd_start], "--version") == 0) {
            print_version();
            return 0;
        }
        break; // remaining arguments are the command
    }

    if (cmd_start >= argc) {
        print_usage(argv[0]);
        return 125; // incorrect usage
    }

    // -----------------------------
    // Protection from recursive invocation
    // -----------------------------
    char self_path[MAX_PATH];
    if (GetModuleFileNameA(NULL, self_path, MAX_PATH) != 0) {
        if (wh_same_basename(self_path, argv[cmd_start])) {
            fprintf(stderr,
                "winnohup: refusing to recursively invoke itself\n");
            return 125;
        }
    }

    // -----------------------------
    // Forming the command line
    // -----------------------------
    char *cmdline = wh_build_cmdline(argc - cmd_start, &argv[cmd_start]);
    if (!cmdline) {
        fprintf(stderr, "winnohup: out of memory while building command line\n");
        return 125;
    }

    // -----------------------------
    // Current std-handles (after possible redirects by shell)
    // -----------------------------
    HANDLE hIn  = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE hErr = GetStdHandle(STD_ERROR_HANDLE);

    int in_is_tty  = wh_is_console(hIn);
    int out_is_tty = wh_is_console(hOut);
    int err_is_tty = wh_is_console(hErr);

    HANDLE hInChild  = hIn;
    HANDLE hOutChild = hOut;
    HANDLE hErrChild = hErr;

    HANDLE hNulIn   = INVALID_HANDLE_VALUE;
    HANDLE hNohup   = INVALID_HANDLE_VALUE;

    // Inheritable handles
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    // -----------------------------
    // stdin: if console → NUL
    // -----------------------------
    if (in_is_tty) {
        hNulIn = CreateFileA(
            "NUL",
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            &sa,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );
        if (hNulIn == INVALID_HANDLE_VALUE) {
            fprintf(stderr, "winnohup: failed to open NUL for stdin (error %lu)\n",
                    (unsigned long)GetLastError());
            free(cmdline);
            return 125;
        }
        hInChild = hNulIn;
    }

    // -----------------------------
    // stdout/stderr: GNU logic + force flag
    // -----------------------------
    if (force_nohup_out) {
        // Ignore whether terminal or not - always write to nohup.out
        hNohup = wh_open_nohup_file(&sa);
        if (hNohup == INVALID_HANDLE_VALUE) {
            fprintf(stderr, "winnohup: failed to open nohup.out (error %lu)\n",
                    (unsigned long)GetLastError());
            if (hNulIn != INVALID_HANDLE_VALUE) CloseHandle(hNulIn);
            free(cmdline);
            return 125;
        }
        hOutChild = hNohup;
        hErrChild = hNohup;
    } else {
        // Classic GNU behavior

        // stdout: if console, open nohup.out and redirect there
        if (out_is_tty) {
            hNohup = wh_open_nohup_file(&sa);
            if (hNohup == INVALID_HANDLE_VALUE) {
                fprintf(stderr, "winnohup: failed to open nohup.out (error %lu)\n",
                        (unsigned long)GetLastError());
                if (hNulIn != INVALID_HANDLE_VALUE) CloseHandle(hNulIn);
                free(cmdline);
                return 125;
            }
            hOutChild = hNohup;
        }

        // stderr:
        if (err_is_tty) {
            if (out_is_tty) {
                // stdout already points to nohup.out → stderr there as well
                hErrChild = hOutChild;
            } else {
                // stdout is not a console (file/pipe)
                // GNU: "If standard error is a terminal, redirect it to standard output."
                hErrChild = hOutChild; // the same descriptor as stdout now
            }
        }
    }

    // -----------------------------
    // Setup STARTUPINFO / PROCESS_INFORMATION
    // -----------------------------
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));

    si.cb         = sizeof(si);
    si.dwFlags    = STARTF_USESTDHANDLES;
    si.hStdInput  = hInChild;
    si.hStdOutput = hOutChild;
    si.hStdError  = hErrChild;

    // No window, in a new process group
    DWORD creation_flags = CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP;

    BOOL inherit_handles = TRUE;

    BOOL ok = CreateProcessA(
        NULL,          // ApplicationName - let Windows search by PATH
        cmdline,       // CommandLine (raw)
        NULL, NULL,    // security attrs
        inherit_handles,
        creation_flags,
        NULL,          // inherit environment
        NULL,          // inherit current directory
        &si,
        &pi
    );

    // Our additional descriptors can be closed in the parent
    if (hNulIn  != INVALID_HANDLE_VALUE) CloseHandle(hNulIn);
    if (force_nohup_out || out_is_tty) {
        if (hNohup != INVALID_HANDLE_VALUE) CloseHandle(hNohup);
    }

    free(cmdline);

    if (!ok) {
        DWORD err = GetLastError();
        fprintf(stderr, "winnohup: failed to start command (error %lu)\n",
                (unsigned long)err);
        return wh_map_start_error(err);
    }

    DWORD pid = pi.dwProcessId;

    // Только PID в stdout
    printf("%lu\n", (unsigned long)pid);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    return 0;
}
