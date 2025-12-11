# Changelog

All notable changes to the project are recorded in this file.

## [Unreleased]

### Added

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

### Fixed

## **[1.0.0] - 2025-12-04**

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
