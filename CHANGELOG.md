# Changelog

All notable changes to the project are recorded in this file.

## [Unreleased]

### Added

### Changed

### Fixed

## [1.1.0] - 2026-01-29

### Added

#### **Detach Mode (`--detach`)**
- New `--detach` flag: spawn process and return immediately (non-blocking)
- PID reporting options (detach mode only):
  - `--pid-stdout`: print child PID to stdout
  - `--pid-stderr`: print child PID to stderr
  - `--pidfile <path>`: write child PID to file
- Critical fix for PowerShell compatibility: in detach mode, if stdout/stderr are pipes (from PowerShell pipeline), redirect them to `NUL` instead of inheriting them
  - **Root cause**: PowerShell would block waiting for EOF as long as child process inherited the pipe handles
  - **Solution**: Use `STARTUPINFOEX` + `PROC_THREAD_ATTRIBUTE_HANDLE_LIST` to limit handle inheritance + detect pipes with new `wh_is_pipe()` function

#### **Code Infrastructure**
- New `wh_is_pipe()` function in `winnohup_internal.c` to detect pipe handles
- Refactored process spawning into separate functions:
  - `spawn_foreground()`: GNU-like blocking mode (wait for child)
  - `spawn_detached()`: detach mode with selective handle inheritance
  - `dup_inheritable()`: helper for duplicating inheritable handles
  - `write_pidfile()`: safe PID file writing with error handling
- Added `vlogf()` for conditional verbose logging (preparation for `--verbose` flag)

#### **Testing**
- Expanded integration tests from 3 to 13 comprehensive tests:
  - CLI tests: `--help`, `--version`
  - Error handling: recursive invocation refusal, command-not-found (exit 127)
  - Foreground mode: `--force-nohup-out`, stdout redirection, stderr→stdout
  - Detach mode: `--pid-stdout`, `--pidfile`, `--pid-stderr`, timing validation
  - Edge cases: PID options without `--detach` (should fail), pidfile write failures
- Added `Cleanup-Processes()` PowerShell helper to clean up leftover ping processes
- Added unit test for `wh_is_pipe()` function

#### **Documentation**
- Updated code comments with explanation of PowerShell/pipes issue and solution
- Expanded `--help` output with new flags and clarification notes
- Added file header comments in `winnohup_internal.c/h`

### Changed

* Translated all documentation and comments from Russian to English:
  * Workflow files (pipeline.yml, build.yml, tests.yml, release.yml)
  * PowerShell script (.github/scripts/changelog.ps1)
  * Source code comments (src/winnohup.c, src/winnohup_internal.h)
  * Test files (tests/test_unit.c)
  * Build files (Makefile)
  * Configuration files (.gitignore)
* Restructured .gitignore file to match .dockerignore format
* Improved CHANGELOG.md formatting and readability
* Makefile: added `-NoProfile` flag to PowerShell invocations for cleaner test environment
* Refactored main() in winnohup.c for better organization of foreground vs. detach logic

### Fixed

* **Critical**: Fixed PowerShell pipe blocking issue in detach mode
  - Detached processes now properly return immediately instead of waiting for pipeline EOF
  - Applies selective handle inheritance to avoid unintended handle leakage

## [1.0.0] - 2025-12-04

### Added

#### **First stable version of `windows-nohup`**

Functionality is as close as possible to GNU `nohup`:

* If **stdin** is a terminal → redirected to `NUL`.
* If **stdout** is a terminal → output is written to `nohup.out`
  (fallback: `%HOME%\nohup.out`, then `%USERPROFILE%\nohup.out`).
* If stdout is already redirected (file/pipe) → external redirection is used.
* If **stderr** is a terminal → redirected to the same place as stdout.
* The `--force-nohup-out` flag forcibly sends stdout and stderr to `nohup.out` regardless of external redirects.
* Only the PID of the launched process is output to stdout (integer + `\n`).
* Errors and diagnostic messages go only to stderr.
* Added protection against recursive launching of `winnohup` by itself.

---

#### **Build Infrastructure**

* `Makefile` for local builds (MSYS2/MinGW) and Docker builds.
* `Dockerfile` with `winnohup-builder` image for cross-compilation under Windows (mingw-w64).

---

#### **Testing**

* C unit tests (minunit) for functions:

  * `wh_build_cmdline`,
  * `wh_same_basename`,
  * `wh_map_start_error`,
  * `wh_open_nohup_file`.
* PowerShell integration tests (`tests/test_basic.ps1`), verifying:

  * `--force-nohup-out` behavior;
  * correct handling of external stdout redirection (`> file`).
