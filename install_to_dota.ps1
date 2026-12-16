param(
    [string]$DotaPath = "",
    [ValidateSet("Copy", "Link")]
    [string]$Mode = "Copy"
)

$ErrorActionPreference = "Stop"

$ProjectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$AddonName = "custom_suite"

if (-not $DotaPath) {
    $Candidates = @(
        "D:\steam\steamapps\common\dota 2 beta",
        "C:\Program Files (x86)\Steam\steamapps\common\dota 2 beta",
        "D:\SteamLibrary\steamapps\common\dota 2 beta",
        "E:\SteamLibrary\steamapps\common\dota 2 beta"
    )
    foreach ($Candidate in $Candidates) {
        if (Test-Path $Candidate) {
            $DotaPath = $Candidate
            break
        }
    }
}

if (-not $DotaPath -or -not (Test-Path $DotaPath)) {
    throw "Папка 'dota 2 beta' не найдена. Передайте путь явно: .\install_to_dota.ps1 -DotaPath 'D:\steam\steamapps\common\dota 2 beta'"
}

$SrcGame = Join-Path $ProjectRoot "game\dota_addons\$AddonName"
$SrcContent = Join-Path $ProjectRoot "content\dota_addons\$AddonName"
$DstGame = Join-Path $DotaPath "game\dota_addons\$AddonName"
$DstContent = Join-Path $DotaPath "content\dota_addons\$AddonName"

foreach ($Dir in @((Split-Path -Parent $DstGame), (Split-Path -Parent $DstContent))) {
    if (-not (Test-Path $Dir)) {
        New-Item -ItemType Directory -Path $Dir -Force | Out-Null
    }
}

if ($Mode -eq "Link") {
    foreach ($Target in @($DstGame, $DstContent)) {
        if (Test-Path $Target) {
            Remove-Item -Path $Target -Recurse -Force
        }
    }
    New-Item -ItemType Junction -Path $DstGame -Target $SrcGame | Out-Null
    New-Item -ItemType Junction -Path $DstContent -Target $SrcContent | Out-Null
    Write-Host "[OK] Junction-ссылки созданы:" -ForegroundColor Green
} else {
    foreach ($Target in @($DstGame, $DstContent)) {
        if (Test-Path $Target) {
            Remove-Item -Path $Target -Recurse -Force
        }
    }
    Copy-Item -Path $SrcGame -Destination $DstGame -Recurse -Force
    Copy-Item -Path $SrcContent -Destination $DstContent -Recurse -Force
    Write-Host "[OK] Аддон скопирован:" -ForegroundColor Green
}

Write-Host "  Game   -> $DstGame"
Write-Host "  Content -> $DstContent"
Write-Host "Запуск в Dota 2 Workshop Tools VConsole: dota_launch_custom_game $AddonName dota"
