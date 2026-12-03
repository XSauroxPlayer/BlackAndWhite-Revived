# Builds the playable release: the game folder from the installed game plus our ddraw.dll, settings and readme.
# Usage: powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 [-Src "path\to\black-and-white.zip"]
# Writes dist\Black and White\ and dist\BlackAndWhite-Revived.zip. Needs Python 3 (pefile), 7-Zip and Visual Studio
# 2022 (C++).
param([string]$Src = "")
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root "dist"
$game = Join-Path $dist "Black and White"
$zip = Join-Path $dist "BlackAndWhite-Revived.zip"
$sevenZip = "$env:ProgramFiles\7-Zip\7z.exe"
if (-not (Test-Path $sevenZip)) { throw "7-Zip not found: $sevenZip" }

& (Join-Path $root "build.bat")
if ($LASTEXITCODE) { throw "build failed" }

Remove-Item $dist -Recurse -Force -ErrorAction SilentlyContinue
$srcArgs = @()
if ($Src) { $srcArgs += "--src", $Src }
python (Join-Path $root "tools\build.py") @srcArgs --out $game
if ($LASTEXITCODE) { throw "tools\build.py failed" }

Copy-Item (Join-Path $root "wrapper\build\ddraw\Release\ddraw.dll") $game
Copy-Item (Join-Path $root "wrapper\BlackAndWhiteRevived.ini") $game
Copy-Item (Join-Path $root "docs\README-Revived.txt") $game

& $sevenZip a -tzip -mx=7 $zip $game | Out-Null
if ($LASTEXITCODE) { throw "zip failed" }
Write-Output "$zip ($([math]::Round((Get-Item $zip).Length / 1MB)) MB)"
