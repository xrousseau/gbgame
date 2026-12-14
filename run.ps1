# Builds, then opens the ROM in SameBoy (original Game Boy / DMG mode)
param([string]$Name = "hopracer", [switch]$NoBuild)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
if (-not $NoBuild) { & (Join-Path $root "build.ps1") -Name $Name }
Start-Process (Join-Path $root "tools\sameboy\sameboy.exe") -ArgumentList "--model", "dmg", "`"$(Join-Path $root "build\$Name.gb")`""
