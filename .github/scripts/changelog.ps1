# .github/scripts/changelog.ps1
# Скрипт для работы с CHANGELOG.md:
# -Action extract           -> вывести секцию по версии (для GitHub Release)
#    -Version X.Y.Z
# -Action ensure-unreleased -> добавить блок [Unreleased], если его нет

param(
    [Parameter(Mandatory = $true)]
    [ValidateSet("extract", "ensure-unreleased")]
    [string] $Action,

    [string] $Version
)

$changelogPath = "CHANGELOG.md"

if (-not (Test-Path $changelogPath)) {
    Write-Error "CHANGELOG.md not found"
    exit 1
}

$lines = Get-Content $changelogPath

switch ($Action) {
    "extract" {
        if (-not $Version) {
            Write-Error "For -Action extract you must specify -Version X.Y.Z"
            exit 1
        }

        # Ищем строку заголовка версии:
        # Поддерживаются варианты:
        #   ## [1.0.0]
        #   ## [1.0.0] - 2025-12-04
        #   ## **[1.0.0] – 2025-12-04**
        $startIndex = $null
        $versionPattern = "^\#\#\s+(\*\*)?\[$([Regex]::Escape($Version))\].*"

        for ($i = 0; $i -lt $lines.Count; $i++) {
            if ($lines[$i] -match $versionPattern) {
                $startIndex = $i
                break
            }
        }

        if ($null -eq $startIndex) {
            Write-Error "Section for version [$Version] not found in CHANGELOG.md"
            exit 1
        }

        # Собираем строки до следующего заголовка "## [..]" или "## **[..]"
        $result = @()
        $nextHeaderPattern = "^\#\#\s+(\*\*)?\["

        for ($j = $startIndex; $j -lt $lines.Count; $j++) {
            if ($j -ne $startIndex -and $lines[$j] -match $nextHeaderPattern) {
                break
            }
            $result += $lines[$j]
        }

        $resultText = $result -join "`n"
        $resultText
    }

    "ensure-unreleased" {
        # Проверяем, есть ли уже блок [Unreleased]
        $unreleasedPattern = "^\#\#\s+(\*\*)?\[Unreleased\].*"
        $hasUnreleased = $false

        foreach ($line in $lines) {
            if ($line -match $unreleasedPattern) {
                $hasUnreleased = $true
                break
            }
        }

        if ($hasUnreleased) {
            Write-Host "[Unreleased] section already exists. Nothing to do."
            exit 0
        }

        # Готовим шаблон блока [Unreleased]
        $unreleasedBlock = @(
            "## [Unreleased]",
            "",
            "### Added",
            "",
            "### Changed",
            "",
            "### Fixed",
            ""
        )

        # Вставляем [Unreleased] выше первой версии (первого заголовка '## ')
        $insertIndex = $lines.Count
        $headerPattern = "^\#\#\s+"

        for ($i = 0; $i -lt $lines.Count; $i++) {
            if ($lines[$i] -match $headerPattern) {
                $insertIndex = $i
                break
            }
        }

        $newLines = @()

        if ($insertIndex -gt 0) {
            $newLines += $lines[0..($insertIndex - 1)]
        }

        $newLines += $unreleasedBlock

        if ($insertIndex -lt $lines.Count) {
            $newLines += $lines[$insertIndex..($lines.Count - 1)]
        }

        # Перезаписываем CHANGELOG.md
        $newLines | Set-Content $changelogPath -Encoding UTF8

        Write-Host "Added [Unreleased] section to CHANGELOG.md"
    }
}
