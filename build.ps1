# SPDX-License-Identifier: GPL-3.0-only
# Builds this launcher fork into build\spf2t-launcher-fork.exe, together with the DLLs it needs to run. The sources
# are here and in deps\cps2recomp. The toolchain (.tools: w64devkit, SDL3, zlib) is looked for in RECOMP_TOOLS,
# beside this folder, in the parent folder, or in a sibling folder's .tools. The intermediate CMake build goes in
# the temp folder, so this folder keeps only its sources and the build\ subfolder with what runs.
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$gb = Split-Path -Parent $here
function Find-Tools {
    $candidates = @()
    if ($env:RECOMP_TOOLS) { $candidates += $env:RECOMP_TOOLS }
    $candidates += (Join-Path $here ".tools")
    $candidates += (Join-Path $gb ".tools")
    if (Test-Path $gb) {
        Get-ChildItem -Path $gb -Directory -ErrorAction SilentlyContinue | ForEach-Object {
            $candidates += (Join-Path $_.FullName ".tools")
        }
    }
    foreach ($one in $candidates) {
        if (Test-Path (Join-Path $one "w64devkit\bin\cmake.exe")) { return $one }
    }
    return $null
}
$tools = Find-Tools
if (-not $tools) {
    throw "Toolchain not found: set RECOMP_TOOLS to a folder with w64devkit, SDL3 and zlib (like the project's .tools)."
}
$project = Join-Path $here "deps\cps2recomp"
if (-not (Test-Path $project)) {
    $project = Join-Path $gb "cps2recomp"
}
$env:PATH = "$tools\w64devkit\bin;$tools\bin;$tools\shims;$env:PATH"
$env:CMAKE_PREFIX_PATH = "$tools\SDL3\x86_64-w64-mingw32;$tools\zlib"
$env:LDFLAGS = "-static"

$out = Join-Path $here "build"
New-Item -ItemType Directory -Force -Path $out | Out-Null
$build = Join-Path $env:TEMP ("spf2t-launcher-fork-build-" + (Split-Path -Leaf $here))
$deps = Join-Path $gb "cps2recomp\build\puzzle_fighter\launcher\_deps"
if (-not (Test-Path $deps)) {
    $deps = Join-Path $project "build\puzzle_fighter\launcher\_deps"
}
$configure = @("-S", "$here", "-B", "$build", "-G", "Ninja", "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$out")
foreach ($pair in @(@("IMGUI", "imgui-src"), @("INTER", "inter-src"), @("STB", "stb-src"), @("LIBARCHIVE", "libarchive-src"))) {
    $dir = Join-Path $deps $pair[1]
    if (Test-Path $dir) {
        $configure += "-DFETCHCONTENT_SOURCE_DIR_$($pair[0])=$dir"
    }
}
& "$tools\w64devkit\bin\cmake.exe" @configure
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& "$tools\w64devkit\bin\cmake.exe" --build "$build"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$dllRoots = @((Join-Path $gb "cps2recomp\build\puzzle_fighter"), (Join-Path $tools "SDL3\x86_64-w64-mingw32\bin"), (Join-Path $tools "zlib\bin"))
foreach ($dll in @("SDL3.dll", "libzlib1.dll")) {
    foreach ($root in $dllRoots) {
        $from = Join-Path $root $dll
        if (Test-Path $from) {
            Copy-Item $from (Join-Path $out $dll) -Force
            break
        }
    }
}
Write-Host "built $out\spf2t-launcher-fork.exe"
