# Build the local game or one of the AI tools.
# Usage: .\build.ps1 [-Match | -Search | -Sample | -Rollout]
#
# The build runs with a minimal PATH: only the compiler's own bin directory plus
# the Windows system directories. Other toolchains on PATH (Conda's
# Library\mingw-w64\bin, another MinGW, MSYS2 usr\bin) ship their own copies of
# libstdc++-6.dll, libwinpthread-1.dll and msys-2.0.dll. When one of them comes
# before the MSYS2 directory, g++ loads the wrong version and dies with exit
# code 1 without printing anything.

param([switch]$Match, [switch]$Search, [switch]$Sample, [switch]$Rollout)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$flags = @('-std=c++17', '-Wall', '-Wextra', '-Wpedantic', '-static')
$toolCount = [int][bool]$Match + [int][bool]$Search + [int][bool]$Sample + [int][bool]$Rollout
if ($toolCount -gt 1) {
    throw 'Choose at most one of -Match, -Search, -Sample, and -Rollout.'
}
if ($Match) {
    $program = 'Einstein-match'
    $sources = @('match.cpp', 'game.cpp', 'ai.cpp', 'policy.cpp', 'training/sample.cpp')
} elseif ($Search) {
    $program = 'Einstein-search'
    $sources = @('tests/search.cpp', 'game.cpp', 'ai.cpp', 'save.cpp')
} elseif ($Sample) {
    $program = 'Einstein-sample'
    $sources = @('training/export_sample.cpp', 'training/sample.cpp', 'game.cpp', 'ai.cpp', 'save.cpp')
} elseif ($Rollout) {
    $program = 'Einstein-rollout'
    $sources = @('training/rollout.cpp', 'game.cpp', 'ai.cpp', 'policy.cpp', 'save.cpp')
} else {
    $program = 'Einstein-chess'
    $sources = @('main.cpp', 'console.cpp', 'game.cpp', 'ai.cpp', 'save.cpp')
}
if ($toolCount -gt 0) {
    # Optimize the AI tools for running search and measuring move time.
    $flags += @('-I.', '-O2')
}
$buildDir = Join-Path $root 'build'
$exe = Join-Path $buildDir "$program.exe"
$temp = Join-Path $buildDir "$program.new.exe"

# 1. Locate g++: PATH first, then the usual MSYS2 install directories, so the
#    script also works in terminals that do not inherit the MSYS2 PATH entry.
$gxx = (Get-Command g++ -ErrorAction SilentlyContinue).Source
if (-not $gxx) {
    $knownPaths = @(
        'C:\msys64\ucrt64\bin\g++.exe',
        'C:\msys64\mingw64\bin\g++.exe',
        'C:\MinGW\bin\g++.exe'
    )
    $gxx = $knownPaths | Where-Object { Test-Path $_ } | Select-Object -First 1
}
if (-not $gxx) {
    Write-Host 'g++ not found on PATH or in the usual MSYS2 directories.' -ForegroundColor Red
    Write-Host 'Install MSYS2 (UCRT64) or add C:\msys64\ucrt64\bin to PATH.'
    exit 1
}
$binDir = Split-Path $gxx -Parent
$minimalPath = "$binDir;$env:SystemRoot\System32;$env:SystemRoot"
Write-Host "Compiler: $gxx"

# 2. Warn about directories that ship competing copies of the compiler's DLLs.
$dllNames = @('libstdc++-6.dll', 'libwinpthread-1.dll', 'msys-2.0.dll')
foreach ($dir in ($env:PATH -split ';')) {
    if ([string]::IsNullOrWhiteSpace($dir) -or $dir -eq $binDir) { continue }
    foreach ($dll in $dllNames) {
        if (Test-Path (Join-Path $dir $dll)) {
            Write-Host "Warning: $dir provides $dll and is ignored during the build." -ForegroundColor Yellow
            break
        }
    }
}

# 3. The linker needs the output directory to exist.
New-Item -ItemType Directory -Path $buildDir -Force | Out-Null

# 4. A running program locks the exe on Windows, so stop it before linking.
$running = Get-Process -Name $program -ErrorAction SilentlyContinue
if ($running) {
    Write-Host "Stopping running $program.exe ..."
    $running | Stop-Process -Force
    Start-Sleep -Milliseconds 300
}

# 5. Compile with the minimal PATH, then replace the exe only on success.
$originalPath = $env:PATH
try {
    $env:PATH = $minimalPath
    & $gxx @flags @sources -o $temp
    $code = $LASTEXITCODE
} finally {
    $env:PATH = $originalPath
}

if ($code -ne 0) {
    Write-Host "Build failed (g++ exit code $code). Old exe kept." -ForegroundColor Red
    Write-Host ''
    Write-Host 'Reproduce the failure by hand with the same minimal PATH:' -ForegroundColor Yellow
    Write-Host "  `$env:PATH = '$minimalPath'"
    Write-Host "  & '$gxx' $flags $sources -o build\probe.exe"
    Write-Host 'If MSYS2 was just installed or half-updated, finish it with:' -ForegroundColor Yellow
    Write-Host '  C:\msys64\usr\bin\bash -lc "pacman -Syu"   (then reopen the terminal)'
    exit $code
}

Move-Item -Path $temp -Destination $exe -Force
Write-Host "Built $exe" -ForegroundColor Green
Write-Host "  time: $((Get-Item $exe).LastWriteTime)  size: $((Get-Item $exe).Length) bytes"
