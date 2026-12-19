# SPDX-License-Identifier: GPL-3.0-only
# Builds this launcher fork into build\spf2t-launcher-fork.exe with all its dependencies linked inside. The sources
# are here and in deps\cps2recomp. The toolchain (.tools: w64devkit, zlib) is looked for in RECOMP_TOOLS, beside
# this folder, in the parent folder, or in a sibling folder's .tools. A static SDL3 is fetched and built into
# build\_sdl3. The intermediate CMake build goes in the temp folder, so this folder keeps only its sources and the
# build\ subfolder with what runs.
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
$here = $PSScriptRoot
$gb = Split-Path -Parent $here
$releaseTag = "v2.7.0-fork.4"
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
$env:LDFLAGS = "-static"

$out = Join-Path $here "build"
New-Item -ItemType Directory -Force -Path $out | Out-Null

# Static SDL3, installed in build\_sdl3: the launcher and the game link it inside their exe (no DLLs needed).
$staticSdl = Join-Path $out "_sdl3"
if (-not (Test-Path (Join-Path $staticSdl "lib\libSDL3.a"))) {
    $sdlVersion = "3.4.16"
    $sdlUrl = "https://github.com/libsdl-org/SDL/releases/download/release-$sdlVersion/SDL3-$sdlVersion.tar.gz"
    $sdlHash = "7322236CD12090C3EB40B9728BE4D49C76F66AD17D04369584D4ECAD5CF77C68"
    $archive = Join-Path $env:TEMP "SDL3-$sdlVersion.tar.gz"
    $sdlSrc = Join-Path $env:TEMP "spf2t-sdl3-src-$sdlVersion"
    if (-not (Test-Path (Join-Path $sdlSrc "CMakeLists.txt"))) {
        $valid = (Test-Path $archive) -and ((Get-FileHash $archive -Algorithm SHA256).Hash -eq $sdlHash)
        if (-not $valid) {
            Invoke-WebRequest -Uri $sdlUrl -OutFile $archive
        }
        if ((Get-FileHash $archive -Algorithm SHA256).Hash -ne $sdlHash) {
            Remove-Item $archive -Force -ErrorAction SilentlyContinue
            throw "SDL3 archive hash mismatch"
        }
        $unpack = Join-Path $env:TEMP "spf2t-sdl3-unpack-$sdlVersion"
        if (Test-Path $unpack) { Remove-Item -Recurse -Force $unpack }
        New-Item -ItemType Directory -Force -Path $unpack | Out-Null
        & "$env:SystemRoot\System32\tar.exe" -xzf $archive -C $unpack
        if ($LASTEXITCODE -ne 0) { throw "Cannot extract SDL3" }
        $inner = Join-Path $unpack "SDL3-$sdlVersion"
        if (-not (Test-Path (Join-Path $inner "CMakeLists.txt"))) { throw "Unexpected SDL3 archive layout" }
        if (Test-Path $sdlSrc) { Remove-Item -Recurse -Force $sdlSrc }
        Move-Item $inner $sdlSrc
        Remove-Item -Recurse -Force $unpack
    }
    $sdlBuild = Join-Path $env:TEMP "spf2t-sdl3-build-$sdlVersion"
    & "$tools\w64devkit\bin\cmake.exe" -S $sdlSrc -B $sdlBuild -G Ninja `
        "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_INSTALL_PREFIX=$staticSdl" `
        "-DSDL_SHARED=OFF" "-DSDL_STATIC=ON" "-DSDL_TESTS=OFF" "-DSDL_EXAMPLES=OFF" `
        "-DSDL_TEST_LIBRARY=OFF" "-DSDL_INSTALL_TESTS=OFF"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & "$tools\w64devkit\bin\cmake.exe" --build $sdlBuild --target install
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$env:CMAKE_PREFIX_PATH = "$staticSdl;$tools\zlib"
$build = Join-Path $env:TEMP ("spf2t-launcher-fork-build-" + (Split-Path -Leaf $here))
$deps = Join-Path $gb "cps2recomp\build\puzzle_fighter\launcher\_deps"
if (-not (Test-Path $deps)) {
    $deps = Join-Path $project "build\puzzle_fighter\launcher\_deps"
}
$sdlCmake = (Join-Path $staticSdl "lib\cmake\SDL3") -replace '\\', '/'
$configure = @("-S", "$here", "-B", "$build", "-G", "Ninja", "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$out",
    "-DSDL3_DIR=$sdlCmake", "-DZLIB_USE_STATIC_LIBS=ON", "-UZLIB_LIBRARY", "-UZLIB_LIBRARY_RELEASE", "-UZLIB_LIBRARY_DEBUG",
    "-UFORK_EMBEDDED_GAME")
$embeddedGame = Join-Path $project "build\puzzle_fighter\puzzle_fighter.exe"
if (-not (Test-Path $embeddedGame)) {
    $embeddedGame = Join-Path $out "puzzle_fighter.exe"
}
if (Test-Path $embeddedGame) {
    $configure += "-DFORK_EMBEDDED_GAME=$($embeddedGame -replace '\\', '/')"
}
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
foreach ($dll in @("SDL3.dll", "libzlib1.dll")) {
    Remove-Item (Join-Path $out $dll) -Force -ErrorAction SilentlyContinue
}
Write-Host "built $out\spf2t-launcher-fork.exe"

# Release archive for RecompLauncher: the launcher and recomplauncher.json at the top of the zip
$recomplauncher = Join-Path $here "recomplauncher.json"
if (Test-Path $recomplauncher) {
    Copy-Item $recomplauncher (Join-Path $out "recomplauncher.json") -Force
    $archive = Join-Path $out "PuzzleRecomp-$releaseTag-Windows-x64.zip"
    Remove-Item $archive -Force -ErrorAction SilentlyContinue
    Compress-Archive -Path (Join-Path $out "spf2t-launcher-fork.exe"), (Join-Path $out "recomplauncher.json") -DestinationPath $archive
    Write-Host "packaged $archive"
}
