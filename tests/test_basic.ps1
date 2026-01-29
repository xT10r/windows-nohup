param(
    [string]$BinPath = "../bin/winnohup.exe"
)

$ErrorActionPreference = "Stop"

function Assert-True($expr, $msg) {
    if (-not $expr) {
        Write-Error "ASSERT FAILED: $msg"
        exit 1
    }
}

function Cleanup-Processes {
    # Kill any remaining ping processes from tests
    Get-Process -Name ping -ErrorAction SilentlyContinue | ForEach-Object {
        Stop-Process -InputObject $_ -Force -ErrorAction SilentlyContinue
    }
}

Push-Location $PSScriptRoot
try {
    # Clean up all test artifacts
    Remove-Item -ErrorAction SilentlyContinue "nohup.out","ping.log","forced.log","pid.txt","out.txt","err.txt"
    Cleanup-Processes

    # ==================== CLI Tests ====================
    Write-Host "Test 1: --help and --version"
    $helpOut = & $BinPath --help 2>&1
    Assert-True ($LASTEXITCODE -eq 0) "--help should exit 0"
    Assert-True ($helpOut -match "Usage") "--help should print Usage"

    $verOut = & $BinPath --version 2>&1
    Assert-True ($verOut -match "Windows") "--version should mention Windows"

    # ==================== Error Handling Tests ====================
    Write-Host "Test 2: recursive invocation refused"
    & $BinPath winnohup.exe > out.txt 2> err.txt
    Assert-True ($LASTEXITCODE -eq 125) "Recursive invoke should exit 125"
    $err = (Get-Content err.txt -Raw)
    Assert-True ($err -match "refusing to recursively invoke itself") "stderr must mention refusing"
    Remove-Item -ErrorAction SilentlyContinue "out.txt","err.txt"

    Write-Host "Test 3: command not found -> exit 127"
    & $BinPath nonexistent-command > out.txt 2> err.txt
    Assert-True ($LASTEXITCODE -eq 127) "Nonexistent command should exit 127"
    Remove-Item -ErrorAction SilentlyContinue "out.txt","err.txt"

    # ==================== Foreground Mode Tests ====================
    Write-Host "Test 4: --force-nohup-out -> nohup.out (console)"
    & $BinPath --force-nohup-out cmd /c "echo hello-from-nohup" | Out-Null
    Start-Sleep -Milliseconds 200
    Assert-True (Test-Path "nohup.out") "nohup.out must exist"
    $content = Get-Content "nohup.out" -Raw
    Assert-True ($content -match "hello-from-nohup") "nohup.out must contain output"
    Remove-Item -ErrorAction SilentlyContinue "nohup.out"

    Write-Host "Test 5: stdout redirected -> custom file (no force)"
    & $BinPath cmd /c "echo hello-to-log" > "ping.log" 2>&1
    Start-Sleep -Milliseconds 200
    Assert-True (Test-Path "ping.log") "ping.log must exist"
    $content2 = Get-Content "ping.log" -Raw
    Assert-True ($content2 -match "hello-to-log") "ping.log must contain output"
    Remove-Item -ErrorAction SilentlyContinue "ping.log"

    Write-Host "Test 6: --force-nohup-out + stdout redirected"
    & $BinPath --force-nohup-out cmd /c "echo forced-output" > "forced.log" 2>&1
    Start-Sleep -Milliseconds 200
    Assert-True (Test-Path "nohup.out") "nohup.out must exist (force overrides)"
    $content3 = Get-Content "nohup.out" -Raw
    Assert-True ($content3 -match "forced-output") "nohup.out must contain output"
    Remove-Item -ErrorAction SilentlyContinue "nohup.out","forced.log"

    Write-Host "Test 7: --force-nohup-out stderr follows stdout"
    & $BinPath --force-nohup-out cmd /c "echo err 1>&2 & echo out" | Out-Null
    Start-Sleep -Milliseconds 200
    Assert-True (Test-Path "nohup.out") "nohup.out must exist"
    $cont = Get-Content "nohup.out" -Raw
    Assert-True ($cont -match "err") "nohup.out must contain stderr"
    Assert-True ($cont -match "out") "nohup.out must contain stdout"
    Remove-Item -ErrorAction SilentlyContinue "nohup.out"

    # ==================== Detach Mode Tests ====================
    Write-Host "Test 8: --detach + --pid-stdout"
    $rawPid = & $BinPath --detach --pid-stdout ping -n 10 127.0.0.1
    Start-Sleep -Milliseconds 200
    $childPid = ($rawPid -join "`n").Trim()
    Assert-True ($childPid -match '^[0-9]+$') "PID must be numeric"

    # Retry a few times to allow the detached process to appear in the process table.
    $found = $false
    for ($i = 0; $i -lt 10; $i++) {
        $proc = Get-Process -Id $childPid -ErrorAction SilentlyContinue
        if ($proc -ne $null) { $found = $true; break }
        Start-Sleep -Milliseconds 200
    }
    Assert-True ($found) "Process with PID $childPid must exist"
    Stop-Process -Id $childPid -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 100
    Remove-Item -ErrorAction SilentlyContinue "nohup.out"

    Write-Host "Test 9: --detach + --pidfile"
    & $BinPath --detach --pidfile pid.txt ping -n 10 127.0.0.1 | Out-Null
    Start-Sleep -Milliseconds 200
    Assert-True (Test-Path "pid.txt") "pid.txt must exist"
    $pidFromFile = (Get-Content "pid.txt" -Raw).Trim()
    Assert-True ($pidFromFile -match '^[0-9]+$') "pidfile must contain numeric PID"
    $proc2 = Get-Process -Id $pidFromFile -ErrorAction SilentlyContinue
    Assert-True ($proc2 -ne $null) "Process with PID from pidfile must exist"
    Stop-Process -Id $pidFromFile -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 100
    Remove-Item -ErrorAction SilentlyContinue "pid.txt","nohup.out"

    Write-Host "Test 10: --detach + --pid-stderr"
    $raw = & $BinPath --detach --pid-stderr ping -n 10 127.0.0.1 2>&1
    $childPid = ($raw -join "`n").Trim()
    Assert-True ($childPid -match '^[0-9]+$') "PID must be numeric for --pid-stderr"
    Start-Sleep -Milliseconds 200
    $proc = Get-Process -Id $childPid -ErrorAction SilentlyContinue
    Assert-True ($proc -ne $null) "Process with PID $childPid must exist"
    Stop-Process -Id $childPid -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 100
    Remove-Item -ErrorAction SilentlyContinue "nohup.out"

    # ==================== Detach Error Handling Tests ====================
    Write-Host "Test 11: PID flags without --detach should fail"
    & $BinPath --pid-stdout cmd /c "echo x" > out.txt 2> err.txt
    Start-Sleep -Milliseconds 200
    Assert-True ($LASTEXITCODE -eq 125) "PID options require --detach"
    $err = (Get-Content "err.txt" -Raw)
    Assert-True ($err -match "PID options require --detach") "stderr must mention requirement"
    Remove-Item -ErrorAction SilentlyContinue "out.txt","err.txt"

    Write-Host "Test 12: --pidfile failure path"
    & $BinPath --detach --pidfile "nonexistent_dir\pid.txt" ping -n 10 127.0.0.1 > out.txt 2> err.txt
    Assert-True ($LASTEXITCODE -eq 125) "pidfile write to nonexistent dir should fail"
    $err2 = (Get-Content err.txt -Raw)
    Assert-True ($err2 -match "failed to write pidfile") "stderr must mention write failure"
    # Kill any leftover ping process even though pidfile write failed
    Get-Process -Name ping -ErrorAction SilentlyContinue | ForEach-Object {
        Stop-Process -InputObject $_ -Force -ErrorAction SilentlyContinue
    }
    Remove-Item -ErrorAction SilentlyContinue "out.txt","err.txt","nohup.out"

    # ==================== Detach Timing Test ====================
    Write-Host "Test 13: detach returns immediately"
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $raw2 = & $BinPath --detach --pid-stdout ping -n 10 127.0.0.1
    $sw.Stop()
    $elapsed = $sw.ElapsedMilliseconds
    Assert-True ($elapsed -lt 1000) "--detach should return quickly (under 1s), got ${elapsed}ms"
    $pid2 = ($raw2 -join "`n").Trim()
    Assert-True ($pid2 -match '^[0-9]+$') "PID must be numeric"
    Start-Sleep -Milliseconds 200
    $proc2 = Get-Process -Id $pid2 -ErrorAction SilentlyContinue
    Assert-True ($proc2 -ne $null) "Detached process must be running"
    Stop-Process -Id $pid2 -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 100
    Remove-Item -ErrorAction SilentlyContinue "nohup.out"

    Write-Host "All tests passed (13 total)."
    exit 0
}
finally {
    Cleanup-Processes
    Pop-Location
}
