# winnohup (windows-nohup) - lightweight GNU `nohup` alternative for Windows

`winnohup` runs a command so that it continues executing after the console is closed.  
Output is redirected to `nohup.out` (or a user-specified file via `>`).  
Works in **cmd** and **PowerShell** and mimics **GNU nohup** where possible on Windows.

Supports two modes:
- **Foreground (default)**: GNU-like behavior - wait for child to complete and return its exit code
- **Detach mode (`--detach`)**: spawn child and return immediately; optionally capture child PID

## How it works

### Foreground mode (default)

- If `stdin` is a terminal → replaced with `NUL`.
- If `stdout` is a terminal → redirected to `nohup.out`
  (fallback to `%USERPROFILE%\nohup.out`).
- If `stdout` is already redirected → preserved; no `nohup.out` is created.
- If `stderr` is a terminal → redirected to the same destination as `stdout`.
- `--force-nohup-out` overrides user redirections and writes all output to `nohup.out`.
- Waits for the child process to complete and returns its exit code (GNU-like semantics).

### Detach mode (`--detach`)

- Spawns the child process and returns immediately (non-blocking).
- Automatically limits handle inheritance to prevent PowerShell pipe blocking issues.
- In detach mode, if stdout/stderr are pipes (from pipeline), redirects them to `NUL` to ensure immediate return.
- **PID output options** (for scripting):
  - `--pid-stdout`: print child PID to stdout
  - `--pid-stderr`: print child PID to stderr
  - `--pidfile <path>`: write child PID to file
  - Default (no PID option): no PID output, just spawn and return

## Features

- Works in **cmd** and **PowerShell**
- Small, dependency-free Windows executable (MinGW-built)
- Behavior closely matches GNU `nohup`
- Foreground mode: GNU-compatible exit codes and stdio redirection
- Detach mode: immediate return with optional PID capture for process tracking

## Build

### MSYS2 / MinGW

```sh
make
```

### Docker (cross-compile)

```sh
make docker-build
```

## Usage examples

### Classic nohup-style execution (foreground)

```powershell
winnohup ping google.com -t
```

Output goes to `nohup.out`; returns when ping exits.

### User-controlled redirection (foreground)

```powershell
winnohup ping google.com -t > ping.log 2>&1
```

Output goes to `ping.log`; `nohup.out` is not created.

### Detach and capture PID

```powershell
$pid = winnohup --detach --pid-stdout ping -n 20 127.0.0.1
Write-Host "Child process started with PID: $pid"
```

Returns immediately; child continues independently.

### Detach with PID file

```powershell
winnohup --detach --pidfile C:\tmp\myprocess.pid cmd /c "ping google.com -t"
# Later, read the PID:
$pid = Get-Content C:\tmp\myprocess.pid
```

### Forcing `nohup.out` (foreground)

```powershell
winnohup --force-nohup-out ping google.com -n 5
```

Overrides any stdout redirection; writes to `nohup.out`.

## Command-line options

```
winnohup [OPTION]... COMMAND [ARG]...

Options:
  --force-nohup-out     Force stdout and stderr to be appended to nohup.out
  --detach              Detach: return immediately after starting COMMAND
  --pid-stdout          In detach mode: print child PID to stdout
  --pid-stderr          In detach mode: print child PID to stderr
  --pidfile <path>      In detach mode: write child PID to file
  --help                Display this help and exit
  --version             Display version information and exit

Notes:
  * By default (without --detach), winnohup follows GNU nohup semantics and does not print PID.
  * PID options require --detach.
```

## Common pitfalls

### Quoting the entire command

```powershell
winnohup "ping google.com -t"
```

This passes the whole string as a single literal.

**Correct**:

```powershell
winnohup ping google.com -t
winnohup cmd /c "ping google.com -t"
```

### Redirecting inside quotes

```powershell
winnohup "ping google.com -t > out.log"
```

**Correct**:

```powershell
winnohup ping google.com -t > out.log
```

### Built-in shell commands

Use `cmd /c` to run `echo`, `dir`, etc.:

```powershell
winnohup cmd /c "echo hello"
```

### PowerShell pipeline blocking (detach mode)

**Problem**: Without `--detach`, this might block:
```powershell
Write-Output "test" | winnohup echo input
```

**Solution**: Use `--detach`:
```powershell
Write-Output "test" | winnohup --detach --pid-stdout echo input
```

The `--detach` flag ensures the process returns immediately instead of waiting for the pipeline to close.
winnohup cmd /c "echo hello"
```

## License

MIT License
