param([ValidateSet('Debug','Release')][string]$Configuration = 'Release', [switch]$Fresh)
$ErrorActionPreference = 'Stop'
$ProjectDirectory = $PSScriptRoot
$VsWherePath = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $VsWherePath)) { throw 'Visual Studio Build Tools with Desktop development with C++ is required.' }
$VsInstallDirectory = & $VsWherePath -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $VsInstallDirectory) { throw 'MSVC x64 compiler not found.' }
$CmakeDirectory = Join-Path $VsInstallDirectory 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
$NinjaDirectory = Join-Path $VsInstallDirectory 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja'
$DeveloperCommand = Join-Path $VsInstallDirectory 'Common7\Tools\VsDevCmd.bat'
$BuildDirectory = Join-Path $ProjectDirectory 'build'
New-Item -ItemType Directory -Path $BuildDirectory -Force | Out-Null
$DriverPath = Join-Path $BuildDirectory 'build_driver.cmd'
$FreshArgument = if ($Fresh) { '--fresh' } else { '' }
$CleanBuild = if ($Fresh) { "cmake --build `"$BuildDirectory`" --target clean" } else { 'rem Incremental build' }
$Driver = @"
@echo off
chcp 65001 >nul
set VSLANG=1033
call "$DeveloperCommand" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
set VSLANG=1033
set "PATH=$CmakeDirectory;$NinjaDirectory;%PATH%"
$CleanBuild
cmake $FreshArgument -S "$ProjectDirectory" -B "$BuildDirectory" -G Ninja -DCMAKE_BUILD_TYPE=$Configuration
if errorlevel 1 exit /b 1
cmake --build "$BuildDirectory" --parallel 4
if errorlevel 1 exit /b 1
ctest --test-dir "$BuildDirectory" --output-on-failure
if errorlevel 1 exit /b 1
cmake --install "$BuildDirectory" --prefix "$ProjectDirectory\dist" --component Runtime
exit /b %errorlevel%
"@
Set-Content -LiteralPath $DriverPath -Value $Driver -Encoding ASCII
& $env:ComSpec /d /c $DriverPath
if ($LASTEXITCODE -ne 0) { throw "Build or tests failed with exit code $LASTEXITCODE" }
Write-Host "Built $BuildDirectory\DOTKAXE.exe"
