# Build the console game, GUI game, or an AI tool.
# Usage: .\build.ps1 [-Gui | -Match | -Search | -Sample | -Rollout | -Duel | -ValueLabel]
#
# The build runs with a minimal PATH: only the compiler's own bin directory plus
# the Windows system directories. Other toolchains on PATH (Conda's
# Library\mingw-w64\bin, another MinGW, MSYS2 usr\bin) ship their own copies of
# libstdc++-6.dll, libwinpthread-1.dll and msys-2.0.dll. When one of them comes
# before the MSYS2 directory, g++ loads the wrong version and dies with exit
# code 1 without printing anything.

param([switch]$Gui, [switch]$Match, [switch]$Search, [switch]$Sample, [switch]$Rollout,
      [switch]$Duel, [switch]$ValueLabel)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$buildDir = Join-Path $root 'build'
$toolCount = [int][bool]$Match + [int][bool]$Search + [int][bool]$Sample + [int][bool]$Rollout + [int][bool]$Duel + [int][bool]$ValueLabel
if (($toolCount + [int][bool]$Gui) -gt 1) {
    throw 'Choose at most one of -Gui, -Match, -Search, -Sample, -Rollout, -Duel, and -ValueLabel.'
}
$program = 'Einstein-chess'
if ($Gui) {
    $sources = @('gui_main.cpp', 'gui_board.cpp', 'gui_crystal.cpp', 'gui_saves.cpp', 'gui_replay.cpp',
                 'gui_analysis.cpp', 'gui_audio.cpp', 'gui_help.cpp', 'local_game.cpp', 'game.cpp', 'ai.cpp',
                 'save.cpp', 'network.cpp', 'value.cpp', 'value-search.cpp', 'endgame.cpp')
    $buildDir = Join-Path $buildDir 'gui'
} elseif ($Match) {
    $program = 'Einstein-match'
    $sources = @('match.cpp', 'game.cpp', 'ai.cpp', 'network.cpp', 'policy.cpp', 'value.cpp',
                 'value-search.cpp', 'training/sample.cpp')
} elseif ($Duel) {
    $program = 'Einstein-duel'
    $sources = @('duel.cpp', 'game.cpp', 'ai.cpp')
} elseif ($Search) {
    $program = 'Einstein-search'
    $sources = @('tests/search.cpp', 'game.cpp', 'ai.cpp', 'save.cpp', 'network.cpp', 'value.cpp',
                 'value-search.cpp')
} elseif ($ValueLabel) {
    $program = 'Einstein-value-label'
    $sources = @('training/label_value.cpp', 'game.cpp', 'ai.cpp', 'network.cpp', 'value.cpp',
                 'value-search.cpp')
} elseif ($Sample) {
    $program = 'Einstein-sample'
    $sources = @('training/export_sample.cpp', 'training/sample.cpp', 'game.cpp', 'ai.cpp', 'save.cpp')
} elseif ($Rollout) {
    $program = 'Einstein-rollout'
    $sources = @('training/rollout.cpp', 'game.cpp', 'ai.cpp', 'network.cpp', 'policy.cpp', 'save.cpp')
} else {
    $sources = @('main.cpp', 'console.cpp', 'local_game.cpp', 'game.cpp', 'ai.cpp', 'save.cpp')
}
$sources = $sources | ForEach-Object { Join-Path $root $_ }
$exe = Join-Path $buildDir "$program.exe"
$temp = Join-Path $buildDir "$program.new.exe"

# 1. Locate g++: PATH first, then the usual MSYS2 install directories, so the
#    script also works in terminals that do not inherit the MSYS2 PATH entry.
$gxx = (Get-Command g++ -ErrorAction SilentlyContinue).Source
if ($Gui -and (Test-Path 'C:\msys64\ucrt64\bin\g++.exe')) {
    $gxx = 'C:\msys64\ucrt64\bin\g++.exe'
}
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

$compilerArgs = @('-std=c++17', '-Wall', '-Wextra', '-Wpedantic', '-static')
if ($toolCount -gt 0) {
    # Optimize the AI tools for running search and measuring move time.
    $compilerArgs += @('-I', $root, '-O2')
}
if ($Gui) {
    $compilerRoot = Split-Path $binDir -Parent
    if ((Split-Path $compilerRoot -Leaf) -ne 'ucrt64') {
        throw 'The GUI build requires MSYS2 UCRT64 g++. Add its bin directory to PATH.'
    }

    # Use the project-local packages when present, otherwise use MSYS2's packages.
    $raylibRoot = Join-Path $root 'build\gui-deps\ucrt64'
    if (-not (Test-Path (Join-Path $raylibRoot 'include\raylib.h'))) {
        $raylibRoot = $compilerRoot
    }
    $raylibLibrary = Join-Path $raylibRoot 'lib\libraylib.a'
    $glfwLibrary = Join-Path $raylibRoot 'lib\libglfw3.dll.a'
    $glfwDll = Join-Path $raylibRoot 'bin\glfw3.dll'
    foreach ($file in @((Join-Path $raylibRoot 'include\raylib.h'),
                        $raylibLibrary, $glfwLibrary, $glfwDll)) {
        if (-not (Test-Path $file)) {
            throw 'GUI dependencies are missing. See documents/development-notes.md for the raylib and GLFW setup.'
        }
    }

    $compilerArgs += @('-mwindows', '-O2', '-I', $buildDir, '-isystem', (Join-Path $raylibRoot 'include'))
    $compilerArgs += $sources
    # MSYS2's raylib archive calls GLFW through its DLL import library.
    $compilerArgs += @($raylibLibrary, $glfwLibrary, '-lopengl32', '-lgdi32', '-lwinmm')
} else {
    $compilerArgs += $sources
}
$compilerArgs += @('-o', $temp)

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

# 3. Create the output directory before linking.
New-Item -ItemType Directory -Path $buildDir -Force | Out-Null
if ($Gui) {
    # Bake only the UI characters into the font atlas, including punctuation.
    $points = [System.Collections.Generic.SortedSet[int]]::new()
    foreach ($file in $sources) {
        foreach ($ch in [IO.File]::ReadAllText($file).ToCharArray()) {
            if ([int]$ch -gt 126) { [void]$points.Add([int]$ch) }
        }
    }
    Set-Content -LiteralPath (Join-Path $buildDir 'gui_glyphs.inc') -Value ($points -join ',') -Encoding ASCII

    # Share the WebGL demo's shader bodies with desktop OpenGL. Embed them so
    # the packaged game does not depend on a working directory or JS runtime.
    $materials = [IO.File]::ReadAllText((Join-Path $root 'demo/materials.js'))
    $shaders = foreach ($stage in 'vertexSource', 'fragmentSource') {
        $pattern = 'const ' + $stage + '\s*=\s*`#version 300 es([^`]+)`'
        if ($materials -notmatch $pattern) { throw "Missing $stage in demo/materials.js" }
        $body = $Matches[1].Replace('precision highp float;', '')
        'constexpr char ' + $stage + '[] = R"glsl(#version 330 core' + $body + ')glsl";'
    }
    Set-Content -LiteralPath (Join-Path $buildDir 'gui_shaders.inc') -Value $shaders -Encoding ASCII
}

# 4. Windows locks a running executable. Stop only the build being replaced.
$running = Get-Process -Name $program -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -eq $exe }
if ($running) {
    Write-Host "Stopping running $program.exe ..."
    $running | Stop-Process -Force
    Start-Sleep -Milliseconds 300
}

# 5. Compile with the minimal PATH, then replace the exe only on success.
$originalPath = $env:PATH
try {
    $env:PATH = $minimalPath
    & $gxx @compilerArgs
    $code = $LASTEXITCODE
} finally {
    $env:PATH = $originalPath
}

if ($code -ne 0) {
    Write-Host "Build failed (g++ exit code $code). Old exe kept." -ForegroundColor Red
    Write-Host ''
    Write-Host 'Reproduce the failure by hand with the same minimal PATH:' -ForegroundColor Yellow
    Write-Host "  `$env:PATH = '$minimalPath'"
    $quotedArgs = $compilerArgs | ForEach-Object { "'$($_ -replace "'", "''")'" }
    Write-Host "  & '$gxx' $($quotedArgs -join ' ')"
    Write-Host 'If MSYS2 was just installed or half-updated, finish it with:' -ForegroundColor Yellow
    Write-Host '  C:\msys64\usr\bin\bash -lc "pacman -Syu"   (then reopen the terminal)'
    exit $code
}

if ($Gui) {
    Copy-Item -LiteralPath $glfwDll -Destination $buildDir -Force
    Copy-Item -LiteralPath (Join-Path $root 'models/value-student-a2-64.txt') -Destination $buildDir -Force
}
Move-Item -Path $temp -Destination $exe -Force
Write-Host "Built $exe" -ForegroundColor Green
Write-Host "  time: $((Get-Item $exe).LastWriteTime)  size: $((Get-Item $exe).Length) bytes"
