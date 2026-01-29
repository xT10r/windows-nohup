// src/winnohup.c - GNU nohup analog for Windows
// Default behavior (as GNU nohup):
//   * If stdin is a console, redirect it to NUL.
//   * If stdout is a console, redirect stdout to nohup.out (with fallback to %HOME%\nohup.out).
//   * If stderr is a console, redirect it to the same place as stdout.
//   * If stdout is already redirected (file/pipe), DON'T touch anything - the command writes where the shell specified.
// Additionally:
//   * The --force-nohup-out flag forcibly sends stdout and stderr to nohup.out.
// Detach behavior:
//   * By default (GNU-like), winnohup does NOT detach and does NOT print PID.
//   * Use --detach to return immediately after starting the child process.
// PID reporting (detach mode only):
//   * --pidfile <path>  Write PID to file (highest priority).
//   * --pid-stdout      Print PID to stdout.
//   * --pid-stderr      Print PID to stderr.
//
// IMPORTANT (PowerShell / pipes):
//   In detach mode, CreateProcess() with bInheritHandles=TRUE may cause the child to inherit
//   PowerShell's inheritable pipe handles, making PowerShell wait for EOF until the child exits.
//   To ensure detach semantics, we limit inheritance to our std handles using
//   STARTUPINFOEX + PROC_THREAD_ATTRIBUTE_HANDLE_LIST.

#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdarg.h>

#include "winnohup_internal.h"

bool verbose = false;

typedef enum {
    PID_NONE = 0,
    PID_STDOUT,
    PID_STDERR,
    PID_FILE
} PidMode;

static void print_usage(const char *prog) {
    fprintf(stdout,
        "Usage: %s [OPTION]... COMMAND [ARG]...\n"
        "Run COMMAND, ignoring hangup signals (GNU nohup-like behavior).\n\n"
        "Options:\n"
        "      --force-nohup-out     Force stdout and stderr to be appended to nohup.out\n"
        "      --detach              Detach: return immediately after starting COMMAND\n"
        "      --pid-stdout          In detach mode: print child PID to stdout\n"
        "      --pid-stderr          In detach mode: print child PID to stderr\n"
        "      --pidfile <path>      In detach mode: write child PID to file (highest priority)\n"
        "      --help                Display this help and exit\n"
        "      --version             Display version information and exit\n\n"
        "Notes:\n"
        "  * By default (without --detach), winnohup follows GNU nohup semantics and does not print PID.\n"
        "  * PID options require --detach.\n",
        prog
    );
}

static void print_version(void) {
    fprintf(stdout, "%s (Windows)\n", WINNOHUP_VERSION);
}

static HANDLE dup_inheritable(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE) return INVALID_HANDLE_VALUE;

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

static int write_pidfile(const char *path, DWORD pid) {
    if (!path || !*path) return 0;

    HANDLE h = CreateFileA(
        path,
        GENERIC_WRITE,
        FILE_SHARE_READ,
        NULL,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }

    char buf[64];
    int n = snprintf(buf, sizeof(buf), "%lu\n", (unsigned long)pid);
    if (n < 0) {
        CloseHandle(h);
        return 0;
    }

    DWORD to_write = (DWORD)strlen(buf);
    DWORD written = 0;
    BOOL ok = WriteFile(h, buf, to_write, &written, NULL);
    BOOL flushed = FlushFileBuffers(h);
    CloseHandle(h);

    return (ok && written == to_write && flushed) ? 1 : 0;
}

// Launch child in foreground (GNU-like): wait for completion, do not print PID.
static int spawn_foreground(const char *cmdline, HANDLE hInChild, HANDLE hOutChild, HANDLE hErrChild, DWORD *exit_code_out) {
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));

    si.cb      = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput  = hInChild;
    si.hStdOutput = hOutChild;
    si.hStdError  = hErrChild;

    DWORD creation_flags = CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP;

    BOOL ok = CreateProcessA(
        NULL,
        (LPSTR)cmdline,
        NULL, NULL,
        TRUE,                 // inherit handles (GNU-like, foreground)
        creation_flags,
        NULL,
        NULL,
        &si,
        &pi
    );

    if (!ok) {
        return -1;
    }

    // Wait until the child exits.
    WaitForSingleObject(pi.hProcess, INFINITE);

    DWORD code = 0;
    if (!GetExitCodeProcess(pi.hProcess, &code)) {
        code = 1;
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (exit_code_out) {
        *exit_code_out = code;
    }
    return 0;
}

// Launch child detached: return immediately. Limit handle inheritance to std handles only.
static int spawn_detached(const char *cmdline, HANDLE hInChild, HANDLE hOutChild, HANDLE hErrChild, DWORD *pid_out) {
    int rc = -1;

    HANDLE hInDup  = INVALID_HANDLE_VALUE;
    HANDLE hOutDup = INVALID_HANDLE_VALUE;
    HANDLE hErrDup = INVALID_HANDLE_VALUE;

    STARTUPINFOEXA sx;
    PROCESS_INFORMATION pi;
    ZeroMemory(&sx, sizeof(sx));
    ZeroMemory(&pi, sizeof(pi));

    // Duplicate handles so they are inheritable and can be placed into HANDLE_LIST.
    hInDup  = dup_inheritable(hInChild);
    hOutDup = dup_inheritable(hOutChild);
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
        goto cleanup;
    }

    if (!InitializeProcThreadAttributeList(sx.lpAttributeList, 1, 0, &attr_size)) {
        goto cleanup;
    }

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

    DWORD creation_flags = CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP | EXTENDED_STARTUPINFO_PRESENT | DETACHED_PROCESS;

    BOOL ok = CreateProcessA(
        NULL,
        (LPSTR)cmdline,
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

    if (pid_out) {
        *pid_out = pi.dwProcessId;
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    rc = 0;

cleanup:
    if (sx.lpAttributeList) {
        DeleteProcThreadAttributeList(sx.lpAttributeList);
        HeapFree(GetProcessHeap(), 0, sx.lpAttributeList);
        sx.lpAttributeList = NULL;
    }

    if (hInDup  != INVALID_HANDLE_VALUE) CloseHandle(hInDup);
    if (hOutDup != INVALID_HANDLE_VALUE) CloseHandle(hOutDup);
    if (hErrDup != INVALID_HANDLE_VALUE) CloseHandle(hErrDup);

    return rc;
}

int main(int argc, char **argv) {
    bool force_nohup_out = false;
    bool detach = false;

    PidMode pid_mode = PID_NONE;
    const char *pidfile_path = NULL;

    int cmd_start = 1;

    // -----------------------------
    // Option parsing
    // -----------------------------
    while (cmd_start < argc) {
        const char *arg = argv[cmd_start];

        if (strcmp(arg, "--force-nohup-out") == 0) {
            force_nohup_out = true;
            cmd_start++;
            continue;
        }

        if (strcmp(arg, "--detach") == 0) {
            detach = true;
            cmd_start++;
            continue;
        }

        if (strcmp(arg, "--pidfile") == 0) {
            if (cmd_start + 1 >= argc) {
                fprintf(stderr, "winnohup: --pidfile requires a path argument\n");
                return 125;
            }
            pidfile_path = argv[cmd_start + 1];
            pid_mode = PID_FILE; // highest priority
            cmd_start += 2;
            continue;
        }

        if (strcmp(arg, "--pid-stdout") == 0) {
            if (pid_mode != PID_FILE) {
                pid_mode = PID_STDOUT;
            }
            cmd_start++;
            continue;
        }

        if (strcmp(arg, "--pid-stderr") == 0) {
            if (pid_mode == PID_NONE) {
                pid_mode = PID_STDERR;
            }
            cmd_start++;
            continue;
        }

        if (strcmp(arg, "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        }

        if (strcmp(arg, "--version") == 0) {
            print_version();
            return 0;
        }

        break; // remaining arguments are the command
    }

    if (cmd_start >= argc) {
        print_usage(argv[0]);
        return 125; // incorrect usage
    }

    if (pid_mode != PID_NONE && !detach) {
        fprintf(stderr, "winnohup: PID options require --detach\n");
        return 125;
    }

    // -----------------------------
    // Protection from recursive invocation
    // -----------------------------
    {
        char self_path[MAX_PATH];
        if (GetModuleFileNameA(NULL, self_path, MAX_PATH) != 0) {
            if (wh_same_basename(self_path, argv[cmd_start])) {
                fprintf(stderr, "winnohup: refusing to recursively invoke itself\n");
                return 125;
            }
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

    int in_is_console  = wh_is_console(hIn);
    int out_is_console = wh_is_console(hOut);
    int err_is_console = wh_is_console(hErr);

    int out_is_pipe = wh_is_pipe(hOut);
    int err_is_pipe = wh_is_pipe(hErr);

    HANDLE hInChild  = hIn;
    HANDLE hOutChild = hOut;
    HANDLE hErrChild = hErr;

    HANDLE hNulIn = INVALID_HANDLE_VALUE;
    HANDLE hNohup = INVALID_HANDLE_VALUE;

    // Inheritable handles (for files we open ourselves)
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    // -----------------------------
    // stdin: if console -> NUL
    // -----------------------------
    if (in_is_console) {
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
    // In detach mode, avoid inheriting pipes from PowerShell (would cause wait-for-EOF).
    // If detaching and stdout/stderr are pipes, redirect to NUL instead.
    // -----------------------------
    if (force_nohup_out) {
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
        // In detach mode, if stdout is a pipe, redirect to NUL to avoid PowerShell waiting for EOF
        if (detach && out_is_pipe) {
            HANDLE hNulOut = CreateFileA(
                "NUL",
                GENERIC_READ | GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                &sa,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                NULL
            );
            if (hNulOut != INVALID_HANDLE_VALUE) {
                hOutChild = hNulOut;
                if (hNohup == INVALID_HANDLE_VALUE) {
                    hNohup = hNulOut; // track for cleanup
                }
            }
        } else if (out_is_console) {
            // stdout: if console, open nohup.out and redirect there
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

        // stderr: if detaching and pipe, redirect to NUL; else if console, redirect to stdout
        if (detach && err_is_pipe) {
            HANDLE hNulErr = CreateFileA(
                "NUL",
                GENERIC_READ | GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                &sa,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                NULL
            );
            if (hNulErr != INVALID_HANDLE_VALUE) {
                hErrChild = hNulErr;
                if (hNohup == INVALID_HANDLE_VALUE) {
                    hNohup = hNulErr; // track for cleanup
                }
            }
        } else if (err_is_console) {
            hErrChild = hOutChild;
        }
    }

    // -----------------------------
    // Launch
    // -----------------------------
    int exit_code = 0;

    if (!detach) {
        // Foreground (GNU-like): wait for completion, do not print PID.
        DWORD child_exit = 0;
        int r = spawn_foreground(cmdline, hInChild, hOutChild, hErrChild, &child_exit);
        if (r != 0) {
            DWORD err = GetLastError();
            fprintf(stderr, "winnohup: failed to start command (error %lu)\n",
                    (unsigned long)err);
            exit_code = wh_map_start_error(err);
        } else {
            // GNU nohup returns the child's exit code.
            exit_code = (int)(child_exit & 0xFF);
        }
    } else {
        // Detached: return immediately after spawning.
        DWORD pid = 0;
        int r = spawn_detached(cmdline, hInChild, hOutChild, hErrChild, &pid);
        if (r != 0) {
            DWORD err = GetLastError();
            fprintf(stderr, "winnohup: failed to start command (error %lu)\n",
                    (unsigned long)err);
            exit_code = wh_map_start_error(err);
        } else {
            // PID reporting (detach mode only)
            if (pid_mode == PID_FILE) {
                if (!write_pidfile(pidfile_path, pid)) {
                    fprintf(stderr, "winnohup: failed to write pidfile '%s' (error %lu)\n",
                            pidfile_path ? pidfile_path : "",
                            (unsigned long)GetLastError());
                    exit_code = 125;
                }
            } else if (pid_mode == PID_STDOUT) {
                printf("%lu\n", (unsigned long)pid);
            } else if (pid_mode == PID_STDERR) {
                fprintf(stderr, "%lu\n", (unsigned long)pid);
            }
        }
    }

    // Parent cleanup
    if (hNulIn != INVALID_HANDLE_VALUE) CloseHandle(hNulIn);
    if (hNohup != INVALID_HANDLE_VALUE) CloseHandle(hNohup);
    free(cmdline);

    return exit_code;
}
