// winnohup.c — аналог GNU nohup для Windows
// Поведение по умолчанию (как GNU nohup):
//   * Если stdin — консоль, перенаправляем его в NUL.
//   * Если stdout — консоль, перенаправляем stdout в nohup.out (с fallback в %HOME%\nohup.out).
//   * Если stderr — консоль, перенаправляем его туда же, куда stdout.
//   * Если stdout уже перенаправлен (файл/pipe), НИЧЕГО не трогаем — команда пишет туда, куда задал shell.
// Дополнительно:
//   * Флаг --force-nohup-out принудительно отправляет stdout и stderr в nohup.out.
// Вывод:
//   * При успешном запуске команды в stdout печатается только PID (числом) + '\n'.
//   * Все диагностические сообщения — только в stderr.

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
    // Разбор опций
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
        break; // остальные аргументы — команда
    }

    if (cmd_start >= argc) {
        print_usage(argv[0]);
        return 125; // неверное использование
    }

    // -----------------------------
    // Защита от рекурсивного запуска себя же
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
    // Формируем командную строку
    // -----------------------------
    char *cmdline = wh_build_cmdline(argc - cmd_start, &argv[cmd_start]);
    if (!cmdline) {
        fprintf(stderr, "winnohup: out of memory while building command line\n");
        return 125;
    }

    // -----------------------------
    // Текущие std-хендлы (после возможных редиректов shell'ом)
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

    // Наследуемые дескрипторы
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    // -----------------------------
    // stdin: если терминал → NUL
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
    // stdout/stderr: логика GNU + флаг форсирования
    // -----------------------------
    if (force_nohup_out) {
        // Игнорируем, терминал или нет — всегда пишем в nohup.out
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
        // Классическое поведение GNU

        // stdout: если терминал, открываем nohup.out и перенаправляем туда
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
                // stdout уже указывает на nohup.out → stderr туда же
                hErrChild = hOutChild;
            } else {
                // stdout НЕ терминал (файл/pipe)
                // GNU: "If standard error is a terminal, redirect it to standard output."
                hErrChild = hOutChild; // тот же дескриптор, что и stdout сейчас
            }
        }
    }

    // -----------------------------
    // Настройка STARTUPINFO / PROCESS_INFORMATION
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

    // Без окна, в новой группе процессов
    DWORD creation_flags = CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP;

    BOOL inherit_handles = TRUE;

    BOOL ok = CreateProcessA(
        NULL,          // ApplicationName — пусть Windows ищет по PATH
        cmdline,       // CommandLine (raw)
        NULL, NULL,    // security attrs
        inherit_handles,
        creation_flags,
        NULL,          // inherit environment
        NULL,          // inherit current directory
        &si,
        &pi
    );

    // Наши доп. дескрипторы можно закрыть в родителе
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
