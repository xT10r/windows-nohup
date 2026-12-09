#ifndef WINNOHUP_PROCESS_H
#define WINNOHUP_PROCESS_H
#include <windows.h>
#include <stdbool.h>
// The mutable command line belongs to the caller. Result is PID or child exit code.
int wh_spawn_process(const char *application, char *cmdline, bool detach,
                     HANDLE input, HANDLE output, HANDLE error, DWORD *result);
#endif
