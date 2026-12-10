#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "minunit.h"
#include "../src/winnohup_internal.h"

// ---------- build_cmdline ----------

static const char *test_build_cmdline_simple(void) {
    char *argv[] = { "ping", "ya.ru", "-t" };
    char *cmd = wh_build_cmdline(3, argv);
    mu_assert("build_cmdline returned NULL", cmd != NULL);
    mu_assert("build_cmdline mismatch", strcmp(cmd, "ping ya.ru -t") == 0);
    free(cmd);
    return NULL;
}

static const char *test_build_cmdline_single(void) {
    char *argv[] = { "ping" };
    char *cmd = wh_build_cmdline(1, argv);
    mu_assert("build_cmdline (single) NULL", cmd != NULL);
    mu_assert("build_cmdline (single) mismatch", strcmp(cmd, "ping") == 0);
    free(cmd);
    return NULL;
}

// ---------- same_basename ----------

static const char *test_same_basename_match(void) {
    const char *path = "C:\\Program Files\\winnohup.exe";
    mu_assert("same_basename mismatch (exe)",
              wh_same_basename(path, "winnohup.exe") == 1);
    mu_assert("same_basename mismatch (name only)",
              wh_same_basename(path, "winnohup") == 0); // according to our code should be 0
    return NULL;
}

static const char *test_same_basename_nomatch(void) {
    const char *path = "C:\\Tools\\other.exe";
    mu_assert("same_basename must be 0",
              wh_same_basename(path, "winnohup.exe") == 0);
    return NULL;
}

// ---------- map_start_error ----------

static const char *test_map_start_error_not_found(void) {
    mu_assert("ERROR_FILE_NOT_FOUND -> 127",
              wh_map_start_error(ERROR_FILE_NOT_FOUND) == 127);
    mu_assert("ERROR_PATH_NOT_FOUND -> 127",
              wh_map_start_error(ERROR_PATH_NOT_FOUND) == 127);
    return NULL;
}

static const char *test_map_start_error_other(void) {
    mu_assert("other error -> 126",
              wh_map_start_error(ERROR_ACCESS_DENIED) == 126);
    return NULL;
}

// ---------- open_nohup_file ----------

static const char *test_open_nohup_file(void) {
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    HANDLE h = wh_open_nohup_file(&sa);
    mu_assert("wh_open_nohup_file returned INVALID_HANDLE_VALUE",
              h != INVALID_HANDLE_VALUE);
    if (h != INVALID_HANDLE_VALUE) {
        CloseHandle(h);
    }
    return NULL;
}

// ---------- is_pipe ----------

static const char *test_wh_is_pipe(void) {
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    HANDLE readH = INVALID_HANDLE_VALUE;
    HANDLE writeH = INVALID_HANDLE_VALUE;
    BOOL ok = CreatePipe(&readH, &writeH, &sa, 0);
    mu_assert("CreatePipe failed", ok != 0);

    mu_assert("wh_is_pipe(read) should be true",
              wh_is_pipe(readH) == 1);
    mu_assert("wh_is_pipe(write) should be true",
              wh_is_pipe(writeH) == 1);

    if (readH != INVALID_HANDLE_VALUE) CloseHandle(readH);
    if (writeH != INVALID_HANDLE_VALUE) CloseHandle(writeH);
    return NULL;
}

// ---------- test runner ----------

static const char *all_tests(void) {
    mu_run_test(test_build_cmdline_simple);
    mu_run_test(test_build_cmdline_single);
    mu_run_test(test_same_basename_match);
    mu_run_test(test_same_basename_nomatch);
    mu_run_test(test_map_start_error_not_found);
    mu_run_test(test_map_start_error_other);
    mu_run_test(test_open_nohup_file);
    mu_run_test(test_wh_is_pipe);
    return NULL;
}

int main(void) {
    const char *result = all_tests();
    mu_report();
    return (result == NULL && mu_tests_failed == 0) ? 0 : 1;
}
