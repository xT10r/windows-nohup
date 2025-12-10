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

Push-Location $PSScriptRoot
try {
    Remove-Item -ErrorAction SilentlyContinue "nohup.out","ping.log","forced.log"

    Write-Host "Test 1: --force-nohup-out -> nohup.out"
    & $BinPath --force-nohup-out cmd /c "echo hello-from-nohup" | Out-Null
    Start-Sleep -Milliseconds 200
    Assert-True (Test-Path "nohup.out") "nohup.out must exist after Test 1"
    $content = Get-Content "nohup.out" -Raw
    Assert-True ($content -match "hello-from-nohup") "nohup.out must contain echo output in Test 1"

    Write-Host "Test 2: stdout redirected -> custom file (без force)"
    Remove-Item -ErrorAction SilentlyContinue "nohup.out","ping.log"
    & $BinPath cmd /c "echo hello-to-log" > "ping.log" 2>&1
    Start-Sleep -Milliseconds 200
    Assert-True (Test-Path "ping.log") "ping.log must exist after Test 2"
    $content2 = Get-Content "ping.log" -Raw
    Assert-True ($content2 -match "hello-to-log") "ping.log must contain echo output in Test 2"

    Write-Host "Test 3: --force-nohup-out + stdout redirected"
    Remove-Item -ErrorAction SilentlyContinue "nohup.out","forced.log"
    & $BinPath --force-nohup-out cmd /c "echo forced-output" > "forced.log" 2>&1
    Start-Sleep -Milliseconds 200
    Assert-True (Test-Path "nohup.out") "nohup.out must exist after Test 3"
    $content3 = Get-Content "nohup.out" -Raw
    Assert-True ($content3 -match "forced-output") "nohup.out must contain forced output in Test 3"

    Write-Host "All integration tests passed."
    exit 0
}
finally {
    Pop-Location
}
