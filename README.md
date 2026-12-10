# winnohup (windows-nohup) - lightweight GNU `nohup` alternative for Windows

`winnohup` runs a command so that it continues executing after the console is closed.  
Console output defaults to `nohup.out`. Foreground mode preserves shell redirection.
Use `--output <path>` for explicit logging, especially in detach mode.
Works in **cmd**, **Windows PowerShell**, **pwsh** and **Git Bash**, including
inside Windows Terminal. It follows GNU `nohup` behavior where possible on Windows.

Supports two modes:
- **Foreground (default)**: GNU-like behavior - wait for child to complete and return its exit code
- **Detach mode (`--detach`)**: spawn child and return immediately; optionally capture child PID

## How it works

### Foreground mode (default)

- If `stdin` is a terminal, redirect it to `NUL`.
- If `stdout` is a terminal, redirect it to `nohup.out`
  (fallback to `%HOME%\nohup.out`, then `%USERPROFILE%` when `HOME` is unset).
- If `stdout` is already redirected, preserve it; no `nohup.out` is created.
- If `stderr` is a terminal, redirect it to the same destination as `stdout`.
- `--force-nohup-out` overrides user redirections and writes all output to `nohup.out`.
- Waits for the child process to complete and returns its exit code (GNU-like semantics).

### Detach mode (`--detach`)

- Spawns the child process and returns immediately (non-blocking).
- Automatically limits handle inheritance to prevent PowerShell pipe blocking issues.
- In detach mode, if stdout/stderr are pipes (from pipeline), redirects them to `NUL` to ensure immediate return.
- `--output <path>` appends child stdout/stderr directly to a file, including after
  the launching shell exits. It works in both modes and cannot be combined with
  `--force-nohup-out`.
- **PID output options** (for scripting):
  - `--pid-stdout`: print child PID to stdout
  - `--pid-stderr`: print child PID to stderr
  - `--pidfile <path>`: create a new PID file; never overwrite an existing file
  - Default (no PID option): no PID output, just spawn and return

## Features

- Tested in cmd, Windows PowerShell, pwsh and Git Bash
- Small, dependency-free Windows executable (MinGW-built)
- Behavior closely matches GNU `nohup`
- Foreground mode: GNU-style launch errors, full Windows child exit codes and stdio redirection
- Detach mode: immediate return with optional PID capture for process tracking

## Build

Requires CMake 3.20+, a Windows C11/C++17 compiler (MSVC, MinGW-w64 or
LLVM-MinGW), and CTest. C++ is used only by the process test runner; the application
remains C with no third-party runtime libraries.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure --parallel 4
```

For Visual Studio, run these commands in a developer terminal. For MinGW/Ninja,
select `-G Ninja` and ensure the compiler is on PATH. `make`, `make test` and
`make package` are compatibility entry points for CMake/CTest/CPack.
With Visual Studio, the executable is `build/Release/winnohup.exe`; with Ninja it
is `build/winnohup.exe`.

### Docker cross-compilation

```sh
make docker-build
```

The builder uses Ubuntu 26.04 LTS + MinGW-w64, with a pinned base image and
distribution security updates. Cross-compilation produces PE executables
and a ZIP in `dist/`; it does not run Windows tests on Linux. Use `build-cross`
for cross-compilation and a separate directory for native builds.
On MSYS2, pass a Windows-form bind path if Docker's path conversion requires it.
CI rebuilds the toolchain with `--pull --no-cache` before scanning. To refresh
local security updates, run `docker build --pull --no-cache -t winnohup-builder .`;
`--pull` alone does not invalidate a cached package-install layer.

### Native tests and CI

CTest runs C unit tests and isolated C++/WinAPI process tests. They cover argument
round trips (spaces, empty strings, quotes, trailing backslashes), executable
paths with spaces, exit codes, stdin, output files, forced append, detached PID
reporting, pipe EOF, handle inheritance, and errors. Each process test uses a
unique temporary directory and a Job Object to clean up only its own process tree.
The test runner uses bounded waits and needs no `.ps1` scripts or test framework
downloads. The legacy `tests/test_basic.ps1` is retained for reference; its broad
`ping` cleanup is unsuitable on a shared machine, so it is no longer run by CI.

CI builds and tests MSVC Debug/Release and runs the exact packaged MinGW binary
and cross-built test runners on Windows. C/C++ warnings are errors. Packaging
includes this README, LICENSE, CHANGELOG and SECURITY.md. A release requires a
`vX.Y.Z` tag,
a matching nonempty changelog section validated by `changelog-reader-action`,
passing prerequisite jobs, and ZIP SHA256
checksums. CI configuration does not itself publish a release from a branch.

### Security checks

See [SECURITY.md](SECURITY.md) for the trust model, file-opening restrictions and
security finding review policy. `--pidfile` now requires a new destination and
refuses existing files before starting the command. Native log/PID paths must
be local and must not traverse symbolic links or junctions; logs with multiple
hard links are rejected. Shell-provided redirection handles retain their behavior.

- Grype scans the exact Docker builder image and fails on HIGH/CRITICAL CVEs,
  including findings without an available fix. JSON evidence is retained.
- MSVC Debug/Release tests run independently of the Docker CVE gate. A failed
  image scan still blocks the release and packaged MinGW testing.
- A separate MSVC `/analyze` and `/sdl` build treats diagnostics as errors.
- CodeQL builds the application on Windows and runs the C/C++ `security-extended`
  queries plus local checks for file-opening policy bypasses and unsafe native
  creation dispositions. Both the analysis job and GitHub's separate CodeQL
  verdict are required by the main-branch protection rules.
  The original external-destination query runs as a separate review audit:
  its `native-destinations-audit.sarif` is retained in the `codeql-results`
  artifact. Those intentional CLI flows are not uploaded as confirmed HIGH
  vulnerabilities; see [the per-flow review](docs/security/native-destination-review.md).
- Weekly scans refresh vulnerability intelligence; Dependabot proposes action
  and base-image updates. Actions are pinned to commit SHAs, with read-only
  tokens except for code-scanning upload and the gated release job.

There are no declared third-party runtime packages for an application CVE scanner
to resolve. Scanning a standalone PE file cannot establish that custom C code or
Windows system DLLs are free of vulnerabilities. Keep Windows and the compiler
patched; assess any future embedded library against its exact resolved version.
CodeQL availability depends on the repository's GitHub plan/security settings.

## Usage examples

### Classic nohup-style execution (foreground)

```powershell
winnohup ping localhost -n 20
```

When invoked directly with console stdout, output goes to `nohup.out`; the
command returns when ping exits. If stdout is already redirected or piped, that
destination is preserved instead.

### User-controlled redirection (foreground)

```powershell
winnohup ping localhost -n 20 > ping.log 2>&1
```

Output goes to `ping.log`; `nohup.out` is not created.

### Detach and capture PID

```powershell
$childPid = winnohup --detach --output ping.log --pid-stdout ping -n 20 localhost
Write-Host "Child process started with PID: $childPid"
```

Returns immediately; child continues independently and appends stdout/stderr to
`ping.log`. Capturing the PID can make stdout a pipe in PowerShell; `--output`
keeps child logging independent of that pipe.

### Detach with PID file

```powershell
winnohup --detach --pidfile .\myprocess.pid cmd /c "ping localhost -n 20"
# Later, read the PID:
$childPid = Get-Content .\myprocess.pid
```

`myprocess.pid` must not exist. An existing destination returns 125 before the
child starts. For a repeated launch, choose a new filename or inspect ownership
and process state before explicitly removing a stale PID file. Add
`--output myprocess.log` if you also need reliable detached logging.

### Forcing `nohup.out` (foreground)

```powershell
winnohup --force-nohup-out ping localhost -n 5
```

Overrides any stdout redirection; writes to `nohup.out`.

## Command-line options

```
winnohup [OPTION]... COMMAND [ARG]...

Options:
  --force-nohup-out     Force stdout and stderr to be appended to nohup.out
  --output <path>       Append child stdout and stderr directly to a file
  --detach              Detach: return immediately after starting COMMAND
  --pid-stdout          In detach mode: print child PID to stdout
  --pid-stderr          In detach mode: print child PID to stderr
  --pidfile <path>      In detach mode: create a new PID file (never overwrite)
  --                    End option parsing
  --help                Display this help and exit
  --version             Display version information and exit

Notes:
  * By default (without --detach), winnohup follows GNU nohup semantics and does not print PID.
  * PID options require --detach.
```

## Common pitfalls

### Quoting the entire command

```powershell
winnohup "ping localhost -n 20"
```

This passes the whole string as a single literal.

**Correct**:

```powershell
winnohup ping localhost -n 20
winnohup cmd /c "ping localhost -n 20"
```

### Redirecting inside quotes

```powershell
winnohup "ping localhost -n 20 > out.log"
```

**Correct**:

```powershell
winnohup ping localhost -n 20 > out.log
```

### Built-in shell commands

Use `cmd /c` to run `echo`, `dir`, etc.:

```powershell
winnohup cmd /c "echo hello"
```

### PowerShell pipeline blocking (detach mode)

**Foreground mode** waits for the command to finish:
```powershell
Write-Output "test" | winnohup cmd /c "echo input"
```

**Solution**: Use `--detach`:
```powershell
Write-Output "test" | winnohup --detach --pid-stdout cmd /c "echo input"
```

The `--detach` flag ensures the process returns immediately instead of waiting for the pipeline to close.

## Process semantics and limits

Arguments are encoded using Windows CRT quoting rules, and the executable is
resolved separately before `CreateProcess`. `.cmd`/`.bat` files and shell syntax
require an explicit `cmd /c`; PowerShell syntax requires `pwsh -Command`.
Arguments passed to a shell are interpreted by that shell and must be escaped
accordingly. Use `--` to end winnohup option parsing.

Foreground mode returns the full Windows child exit status. Exit 125 indicates
wrapper/usage failure, 126 means the command cannot be started, and 127 means it
was not found. Detached success confirms process creation, not child completion.
If PID-file writing fails after creation, the child may already be running.
Detached output pipes go to NUL. Native file handles remain usable; PowerShell
redirection can instead use pipes, so use `--output` for reliable detached logging. Detached
stdin pipes remain connected and should not be used for an unbounded producer.

The implementation currently uses ANSI WinAPI paths, not full Unicode paths.
Console closure and interactive shell behavior can depend on the host and Windows
Job policy. The optional Windows Terminal suite tests actual window closure;
headless pipe/file tests alone do not establish that behavior.

## Shell compatibility and terminal closure

The C++ shell suite invokes real `cmd.exe`, Windows PowerShell, pwsh, and Git Bash.
It also exercises pwsh's `Legacy` and `Standard` argument-passing preferences.
Tests cover quoting, errors and exit codes, pipes, redirection, PID reporting,
explicit output files, and a detached child completing after its shell has exited.
The matrix executes the exact supplied program; fixture paths contain spaces.
The Windows Terminal suite additionally checks program paths containing spaces.

```sh
ctest --test-dir build -C Release -R '^shell[.]' --output-on-failure --parallel 4
```

Windows Terminal (`wt.exe`) is a terminal host. Its optional C++ suite opens
uniquely titled test windows for each shell, closes only those windows, and verifies
that foreground and detached children survive closure and continue writing. It
also checks automatic `nohup.out` routing and EOF on console stdin. These tests
require an interactive desktop and are disabled by default in headless CI:

```sh
cmake -S . -B build -DWINNOHUP_TEST_WINDOWS_TERMINAL=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release -R '^terminal[.]' --output-on-failure
```

Unavailable optional shells/Windows Terminal are reported as skipped tests, not
as verified support. Tests use the executable paths without loading shell profiles;
user profiles, third-party terminal hosts, elevation and restrictive Job policies
need their own validation.

For detached logging in PowerShell, use the native output option:

```powershell
winnohup --detach --output worker.log --pidfile worker.pid worker.exe
```

PowerShell can implement `>` through a pipe whose reader disappears when the
shell exits. The detach implementation deliberately drops output pipes to avoid
waiting for EOF. `--output` opens the log within winnohup and avoids that ambiguity.
Windows PowerShell may wrap native stderr in error records; prefer `--pidfile` or
`--pid-stdout` for machine-readable PIDs.

Quoting belongs to the launching shell as well as the child. Windows PowerShell
5.1 and pwsh `Legacy` do not preserve arbitrary native empty strings/embedded
quotes using ordinary invocation; the tests use `--%` for the corresponding raw
argument cases. Combined quote/metacharacter expressions still need shell-specific
escaping. Batch files require `%%` for a literal `%`. Bash exposes exit codes
modulo 256 (for example a Windows status of 513 becomes 1). Git Bash also performs
MSYS path conversion; pass Windows-form paths or explicitly select
`MSYS_NO_PATHCONV=1` when literal Unix-looking arguments are required. For example:

```bash
MSYS_NO_PATHCONV=1 winnohup cmd.exe /d /c 'echo hello'
```

See [Microsoft's native argument parsing documentation](https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.core/about/about_parsing)
for the differences between Windows PowerShell and modern pwsh. This utility
launches Windows processes; it does not replace POSIX `nohup` signal semantics.

## License

MIT License
