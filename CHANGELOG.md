# Changelog

All notable changes to this project are recorded here, grouped by release.

## [Unreleased]

## [2.0.1] - 2026-12-10

### Security

- Update pinned GitHub Actions: checkout 7.0.1, upload-artifact 7.0.2,
  download-artifact 8.0.2 and action-gh-release 3.0.5.
- Use the Node 24 release publisher and fail artifact downloads on a digest
  mismatch by default. Artifact archiving remains enabled.

## [2.0.0] - 2026-12-10

### Added

- Project-specific CodeQL flow checks for native file destinations, retaining
  visibility when the Windows file API changes.
- Native file-security regressions for existing files, hard links, symbolic
  links, junctions, read-only output and unsupported file namespaces.
- Independent MSVC static analysis and a documented security review policy.

- Native `--output <path>` logging for foreground and detached children across shells.
- C++ shell matrix for cmd, Windows PowerShell, pwsh (default/Legacy/Standard),
  Git Bash, and nested command interpreters.
- Optional Windows Terminal window-closure tests for foreground and detached children,
  console stdin EOF, automatic `nohup.out` and output surviving terminal closure.
- CMake/CTest/CPack build, C unit tests and isolated C++/WinAPI process tests.
- Windows MSVC Debug/Release validation and execution of cross-built tests against
  the exact packaged MinGW executable.
- Builder-image CVE checks with Grype, weekly security scans, Windows CodeQL
  analysis, Dependabot updates and release ZIP SHA256 checksums.

### Changed

- **Breaking:** PID files must be new; existing destinations are rejected before
  command startup. Native log/PID paths must be local regular files and cannot
  traverse symbolic links or junctions, use network/device namespaces or alternate
  data streams. Logs with multiple hard links are rejected.

- Gate direct native file-boundary bypasses and destructive create dispositions;
  retain intentional external destination flows as a separate CodeQL review audit.

- Use a pinned Ubuntu 26.04 LTS toolchain with vendor security updates and
  force fresh package-install layers for CI CVE scans.
- Run native Windows tests independently of the builder CVE gate. Require
  symbolic-link coverage in CI, retain builder identity/package evidence and
  install available distribution security updates during image creation.
- Native log and PID destinations accept local regular files only; reject
  filesystem reparsing, network/device paths and alternate data streams.

- Make targets delegate to CMake; builds track dependencies instead of deleting
  object files before compilation. Warnings are treated as errors.
- CI uses pinned action revisions, scoped permissions, timeouts and native tests
  without PowerShell test scripts. Release notes are validated before publication.
- Documented test coverage, shell quoting and security-scanning limitations.
- Read and validate prepared release notes with `changelog-reader-action` instead
  of a custom extraction script.

### Fixed

- Preserve complete HOME/USERPROFILE fallback paths instead of opening truncated
  destinations; reject failure before starting the command.

- Create PID files exclusively before process startup instead of truncating an
  existing file after startup. Reject linked log destinations before writing.

- Preserve empty arguments, spaces, embedded quotes and trailing backslashes;
  resolve the executable separately from its command line.
- Reject recursive invocation by resolved executable path.
- Restrict inherited handles in both launch modes, close detached output handles,
  and preserve Windows launch errors while cleaning up process attributes.
- Report invalid executable images without opening Windows error dialogs.
- Preserve full Windows child exit codes and reject unknown CLI options.
- Correct PowerShell examples that assigned to the read-only `$PID` variable and
  repair the stray Markdown code fence in README.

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

[Unreleased]: https://github.com/xT10r/windows-nohup/compare/v2.0.1...develop
[2.0.1]: https://github.com/xT10r/windows-nohup/compare/v2.0.0...v2.0.1
[2.0.0]: https://github.com/xT10r/windows-nohup/compare/v1.1.0...v2.0.0
[1.1.0]: https://github.com/xT10r/windows-nohup/compare/v1.0.0...v1.1.0
[1.0.0]: https://github.com/xT10r/windows-nohup/releases/tag/v1.0.0
