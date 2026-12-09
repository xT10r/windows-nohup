# Changelog

All notable changes to this project are recorded here, grouped by release.

## [Unreleased]

## [1.1.0] - 2026-01-29

### Added

- `--detach` launches a child process and returns immediately.
- `--pid-stdout`, `--pid-stderr` and `--pidfile <path>` report the child PID
  when used with `--detach`.
- Pipe-handle unit coverage and 13 PowerShell integration tests covering CLI
  errors, redirection, detach timing and PID reporting.

### Changed

- Separate foreground and detached process creation for clearer launch behavior.
- Translate documentation, comments and workflow descriptions into English.
- Run PowerShell integration tests with `-NoProfile`.

### Fixed

- Prevent PowerShell pipelines from waiting for detached children to close output
  pipes. Detached children inherit only selected handles; piped stdout and stderr
  are redirected to `NUL`.

## [1.0.0] - 2025-12-04

### Added

- Initial Windows implementation of `nohup`, with terminal stdin redirected to
  `NUL` and terminal stdout appended to `nohup.out` in the current directory,
  falling back to `%HOME%` and `%USERPROFILE%`.
- Preserve externally redirected stdout; send terminal stderr to the same
  destination as stdout.
- `--force-nohup-out` redirects stdout and stderr to `nohup.out` regardless of
  external redirection.
- Print the launched process PID to stdout and diagnostics to stderr.
- Protect against recursive invocation of `winnohup`.
- Make and Docker builds using MinGW, C unit tests and PowerShell integration
  tests for output redirection.

[Unreleased]: https://github.com/xT10r/windows-nohup/compare/v1.1.0...develop
[1.1.0]: https://github.com/xT10r/windows-nohup/compare/v1.0.0...v1.1.0
[1.0.0]: https://github.com/xT10r/windows-nohup/releases/tag/v1.0.0
