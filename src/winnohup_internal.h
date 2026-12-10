// src/winnohup_internal.h
#ifndef WINNOHUP_INTERNAL_H
#define WINNOHUP_INTERNAL_H

#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdbool.h>

#ifndef WINNOHUP_VERSION
#define WINNOHUP_VERSION "dev"
#endif

// Check: whether the handle is a console
int wh_is_console(HANDLE h);

int wh_is_pipe(HANDLE h);

// Encode argv using the Windows CRT quoting rules. Caller frees the result.
char *wh_build_cmdline(int argc, char **argv);

// Resolve the executable separately from its arguments. Caller frees the result.
char *wh_resolve_command(const char *command);

// Comparing the base name of exe and the command string
int wh_same_basename(const char *path, const char *cmd);

// Mapping CreateProcess errors to nohup exit codes
int wh_map_start_error(DWORD err);

// Opening nohup.out with fallback to %HOME%/%USERPROFILE%
HANDLE wh_open_nohup_file(SECURITY_ATTRIBUTES *sa);

// Local regular files only; reject reparsing throughout the path. Exclusive
// creation never replaces an existing file. Returned handle is not inheritable.
HANDLE wh_open_file(const char *path, bool exclusive);

#endif // WINNOHUP_INTERNAL_H
