# winnohup (windows-nohup) - lightweight GNU `nohup` alternative for Windows

`winnohup` runs a command so that it continues executing after the console is closed.  
Output is redirected to `nohup.out` (or a user-specified file via `>`).  
Works in **cmd** and **PowerShell** and mimics **GNU nohup** where possible on Windows.

## How it works

- If `stdin` is a terminal → replaced with `NUL`.
- If `stdout` is a terminal → redirected to `nohup.out`
  (fallback to `%USERPROFILE%\nohup.out`).
- If `stdout` is already redirected → preserved; no `nohup.out` is created.
- If `stderr` is a terminal → redirected to the same destination as `stdout`.
- `--force-nohup-out` overrides user redirections and writes all output to `nohup.out`.
- The tool prints **only the PID** of the spawned process (no extra text).

## Features

- Works in **cmd** and **PowerShell**
- Small, dependency-free Windows executable (MinGW-built)
- Behavior closely matches GNU `nohup`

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

### Classic nohup-style execution

```powershell
winnohup ping google.com -t
```

PID is printed; output goes to `nohup.out`.

### User-controlled redirection

```powershell
winnohup ping google.com -t > ping.log 2>&1
```

Output goes to `ping.log`; `nohup.out` is not created.

### Executing shell commands

```powershell
winnohup cmd /c "echo hello & ping google.com -n 3"
```

### Forcing `nohup.out`

```powershell
winnohup --force-nohup-out ping google.com -n 5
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

## License

MIT License
