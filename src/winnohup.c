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

#include "winnohup_internal.h"
#include "winnohup_process.h"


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
        "      --output <path>       Append child stdout and stderr directly to a file\n"
        "      --detach              Detach: return immediately after starting COMMAND\n"
        "      --pid-stdout          In detach mode: print child PID to stdout\n"
        "      --pid-stderr          In detach mode: print child PID to stderr\n"
        "      --pidfile <path>      In detach mode: create a new PID file (never overwrite)\n"
        "      --                    End option parsing\n"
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

static int write_pidfile(HANDLE h, DWORD pid) {
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "%lu\n", (unsigned long)pid);
    if (n < 0) {
        SetLastError(ERROR_INVALID_DATA);
        return 0;
    }

    DWORD to_write = (DWORD)strlen(buf);
    DWORD written = 0;
    BOOL ok = WriteFile(h, buf, to_write, &written, NULL);
    DWORD error = ok ? (written == to_write ? ERROR_SUCCESS : ERROR_WRITE_FAULT) : GetLastError();
    if (!error && !FlushFileBuffers(h)) error = GetLastError();
    if (error) SetLastError(error);
    return error == ERROR_SUCCESS;
}

int main(int argc, char **argv) {
    // Invalid images and unavailable media must report an error, never open a GUI dialog.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    bool force_nohup_out = false;
    bool detach = false;

    PidMode pid_mode = PID_NONE;
    const char *pidfile_path = NULL;
    const char *output_path = NULL;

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

        if (strcmp(arg, "--output") == 0) {
            if (cmd_start + 1 >= argc || !*argv[cmd_start + 1]) {
                fprintf(stderr, "winnohup: --output requires a nonempty path argument\n");
                return 125;
            }
            output_path = argv[cmd_start + 1];
            cmd_start += 2;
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

        if (strcmp(arg, "--") == 0) { ++cmd_start; break; }
        if (arg[0] == '-') {
            fprintf(stderr, "winnohup: unknown option '%s'\n", arg);
            return 125;
        }
        break; // remaining arguments are the command
    }

    if (cmd_start >= argc) {
        print_usage(argv[0]);
        return 125; // incorrect usage
    }

    if (output_path && force_nohup_out) {
        fprintf(stderr, "winnohup: --output and --force-nohup-out cannot be combined\n");
        return 125;
    }
    if (pid_mode != PID_NONE && !detach) {
        fprintf(stderr, "winnohup: PID options require --detach\n");
        return 125;
    }

    char *application = wh_resolve_command(argv[cmd_start]);
    if (!application) {
        DWORD err = GetLastError();
        fprintf(stderr, "winnohup: cannot resolve command (error %lu)\n", (unsigned long)err);
        return wh_map_start_error(err);
    }
    const DWORD self_capacity = 32768;
    char *self_path = (char *)malloc(self_capacity);
    if (!self_path) {
        fprintf(stderr, "winnohup: out of memory while checking executable identity\n");
        free(application);
        return 125;
    }
    DWORD self_length = GetModuleFileNameA(NULL, self_path, self_capacity);
    if (!self_length || self_length >= self_capacity) {
        fprintf(stderr, "winnohup: cannot determine own executable path\n");
        free(self_path);
        free(application);
        return 125;
    }
    bool recursive = _stricmp(self_path, application) == 0;
    free(self_path);
    if (recursive) {
        fprintf(stderr, "winnohup: refusing to recursively invoke itself\n");
        free(application);
        return 125;
    }

    // -----------------------------
    // Forming the command line
    // -----------------------------
    char *cmdline = wh_build_cmdline(argc - cmd_start, &argv[cmd_start]);
    if (!cmdline) {
        fprintf(stderr, "winnohup: out of memory while building command line\n");
        free(application);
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
    HANDLE hNulErrOwned = INVALID_HANDLE_VALUE;

    // Inheritable handles (for files we open ourselves)
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    // -----------------------------
    // stdin: if console -> NUL
    // -----------------------------
    if (in_is_console || !hIn || hIn == INVALID_HANDLE_VALUE) {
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
            free(application);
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
    if (force_nohup_out || output_path) {
        hNohup = output_path ? wh_open_file(output_path, false) :
            wh_open_nohup_file(&sa);
        if (hNohup == INVALID_HANDLE_VALUE) {
            fprintf(stderr, "winnohup: failed to open output file '%s' (error %lu)\n",
                    output_path ? output_path : "nohup.out", (unsigned long)GetLastError());
            if (hNulIn != INVALID_HANDLE_VALUE) CloseHandle(hNulIn);
            free(application);
            free(cmdline);
            return 125;
        }
        hOutChild = hNohup;
        hErrChild = hNohup;
    } else {
        // In detach mode, if stdout is a pipe, redirect to NUL to avoid PowerShell waiting for EOF
        if ((detach && out_is_pipe) || !hOut || hOut == INVALID_HANDLE_VALUE) {
            HANDLE hNulOut = CreateFileA(
                "NUL",
                GENERIC_READ | GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                &sa,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                NULL
            );
            if (hNulOut == INVALID_HANDLE_VALUE) {
                fprintf(stderr, "winnohup: failed to open NUL for stdout\n");
                if (hNulIn != INVALID_HANDLE_VALUE) CloseHandle(hNulIn);
                free(application); free(cmdline);
                return 125;
            }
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
                free(application);
                free(cmdline);
                return 125;
            }
            hOutChild = hNohup;
        }

        // stderr: if detaching and pipe, redirect to NUL; else if console, redirect to stdout
        if ((detach && err_is_pipe) || !hErr || hErr == INVALID_HANDLE_VALUE) {
            HANDLE hNulErr = CreateFileA(
                "NUL",
                GENERIC_READ | GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                &sa,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                NULL
            );
            if (hNulErr == INVALID_HANDLE_VALUE) {
                fprintf(stderr, "winnohup: failed to open NUL for stderr\n");
                if (hNulIn != INVALID_HANDLE_VALUE) CloseHandle(hNulIn);
                if (hNohup != INVALID_HANDLE_VALUE) CloseHandle(hNohup);
                free(application); free(cmdline);
                return 125;
            }
            if (hNulErr != INVALID_HANDLE_VALUE) {
                hErrChild = hNulErr;
                if (hNohup == INVALID_HANDLE_VALUE) {
                    hNohup = hNulErr; // track for cleanup
                } else {
                    hNulErrOwned = hNulErr;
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
        int r = wh_spawn_process(application, cmdline, false, hInChild, hOutChild, hErrChild, &child_exit);
        if (r != 0) {
            DWORD err = GetLastError();
            fprintf(stderr, "winnohup: failed to start command (error %lu)\n",
                    (unsigned long)err);
            exit_code = wh_map_start_error(err);
        } else {
            // GNU nohup returns the child's exit code.
            exit_code = (int)child_exit;
        }
    } else {
        // Detached: return immediately after spawning.
        DWORD pid = 0;
        HANDLE pidfile = pid_mode == PID_FILE ? wh_open_file(pidfile_path, true) : INVALID_HANDLE_VALUE;
        int r;
        if (pid_mode == PID_FILE && pidfile == INVALID_HANDLE_VALUE) {
            fprintf(stderr, "winnohup: cannot create new pidfile '%s' (error %lu); command not started\n",
                    pidfile_path, (unsigned long)GetLastError());
            exit_code = 125;
            goto parent_cleanup;
        }
        r = wh_spawn_process(application, cmdline, true, hInChild, hOutChild, hErrChild, &pid);
        if (r != 0) {
            DWORD err = GetLastError();
            fprintf(stderr, "winnohup: failed to start command (error %lu)\n",
                    (unsigned long)err);
            exit_code = wh_map_start_error(err);
        } else {
            // PID reporting (detach mode only)
            if (pid_mode == PID_FILE) {
                if (!write_pidfile(pidfile, pid)) {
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
        if (pidfile != INVALID_HANDLE_VALUE) {
            if (exit_code != 0) {
                FILE_DISPOSITION_INFO disposition = {TRUE};
                if (!SetFileInformationByHandle(pidfile, FileDispositionInfo, &disposition, sizeof(disposition)))
                    fprintf(stderr, "winnohup: cannot remove incomplete pidfile (error %lu)\n", (unsigned long)GetLastError());
            }
            CloseHandle(pidfile);
        }
    }

    // Parent cleanup
parent_cleanup:
    if (hNulIn != INVALID_HANDLE_VALUE) CloseHandle(hNulIn);
    if (hNohup != INVALID_HANDLE_VALUE) CloseHandle(hNohup);
    if (hNulErrOwned != INVALID_HANDLE_VALUE) CloseHandle(hNulErrOwned);
    free(application);
    free(cmdline);

    return exit_code;
}
