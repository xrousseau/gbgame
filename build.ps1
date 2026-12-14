# Builds build\<Name>.gb from every .c file in src\
param([string]$Name = "hopracer")
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$lcc  = Join-Path $root "tools\gbdk\bin\lcc.exe"
$out  = Join-Path $root "build"
New-Item -ItemType Directory -Force $out | Out-Null

# Regenerate the course and tile data if Python is installed.
$py = (Get-Command py -ErrorAction SilentlyContinue).Source
$pyArgs = @('-3', '-I')
if (-not $py) {
    $py = Get-ChildItem "$HOME\AppData\Local\Programs\Python\Python3*\python.exe" -ErrorAction SilentlyContinue |
        Select-Object -First 1 -ExpandProperty FullName
    $pyArgs = @('-I')
}
if ($py) {
    foreach ($script in 'pack_art.py', 'course.py') {
        & $py @pyArgs (Join-Path $root "scripts\$script")
        if ($LASTEXITCODE -ne 0) { throw "$script failed" }
    }
} else {
    Write-Warning "Python launcher unavailable. Using existing art_data.c and course.h"
}

$sources = Get-ChildItem (Join-Path $root "src") -Filter *.c | ForEach-Object { $_.FullName }
# -Wm-yn sets the ROM header title. No mapper: a plain 32 KB ROM.
# --opt-code-size and a deeper register-allocation search make the code smaller.
& $lcc -Wa-l -Wl-m -Wl-j -Wf--opt-code-size -Wf--max-allocs-per-node50000 "-Wm-yn$($Name.ToUpper())" -o (Join-Path $out "$Name.gb") $sources
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

$rom = [System.IO.File]::ReadAllBytes((Join-Path $out "$Name.gb"))
if ($rom.Length -ne 32768 -or $rom[0x147] -ne 0 -or $rom[0x148] -ne 0 -or $rom[0x149] -ne 0) {
    throw "Expected a 32 KiB ROM-only cartridge without external RAM."
}
& (Join-Path $root "tools\gbdk\bin\romusage.exe") (Join-Path $out "$Name.map") -g
if ($LASTEXITCODE -ne 0) { throw "ROM usage check failed" }
Write-Host "Built build\$Name.gb"
