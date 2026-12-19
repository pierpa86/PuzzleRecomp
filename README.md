# PuzzleRecomp — SPF2T Launcher Fork

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

Launcher for **Super Puzzle Fighter II Turbo** (native CPS-2 port) in one Windows executable:
a first-run setup wizard plus the pages of the standard launcher.

The wizard has 3 steps:
1. **ROM**: choose your `spf2t.zip` (or `spf2ta.zip`) file; it is copied to `build\rom\puzzle_fighter\`.
2. **CRC check**: verifies the ROM files without showing the file list.
3. **Build**: writes `puzzle_fighter.exe` beside the launcher. The release launcher includes the game inside itself, so it needs no project, toolchain or DLL. A source build is used only when the launcher is built without an included game.

When the ROM and game are ready, the wizard closes and the first launcher page opens:
**Game** (Play and Play Online), **Game Settings** (ROM, display, sound, board options),
**Settings** (language, startup, files, log, game features) and **Controllers**.
Use `--wizard` to open the wizard again. The ROM is not included: you need your own legal copy.

## Contents

- `launcher/` — fork launcher sources (wizard, pages, assets)
- `deps/cps2recomp/` — bundled sources needed to build the launcher and to build the game from the wizard (shared launcher, `recomp-common`, `machine`, `port`, game build rules and tools)
- `CMakeLists.txt`, `build.ps1` — build files
- `LICENSE`, `THIRD_PARTY_NOTICES.md`

## Requirements

- Windows with PowerShell
- `.tools` toolchain with:
  - `w64devkit` (compiler, CMake, Ninja)
  - `zlib` (headers and static library)
- SDL3 3.4.16 source is downloaded once and built statically by `build.ps1`.
- Git Bash in `C:\Program Files\Git\bin\bash.exe` (used by the wizard to build the game)

The launcher and the game are built from this repository alone. `build.ps1` and the wizard look for `.tools` in `RECOMP_TOOLS`, in the clone folder, in its parent folder, or in a nearby folder's `.tools`.

## Build

```powershell
.\build.ps1
```

The script configures CMake in a temp folder (it downloads ImGui, Inter, stb and libarchive by itself if no cache is found) and writes a single self-contained executable to `build\spf2t-launcher-fork.exe`: SDL3, zlib and libarchive are linked inside, so no DLL is needed.

To use a toolchain in a different location:

```powershell
$env:RECOMP_TOOLS = "C:\path\.tools"
.\build.ps1
```

## Run

```powershell
.\build\spf2t-launcher-fork.exe
```

If the ROM or game is missing, the wizard starts. The launcher opens after the build. To see the wizard again:

```powershell
.\build\spf2t-launcher-fork.exe --wizard
```

## RecompLauncher

The release archive includes `recomplauncher.json`. In RecompLauncher, Easy Setup asks for your ROM set, checks it and installs the game; Play starts the game directly. The launcher keeps its settings, saves and logs in the game's data folder when RecompLauncher runs it (`{data}`), and in its usual folder otherwise.

## License

GPL-3.0-only. See `LICENSE` and `THIRD_PARTY_NOTICES.md`. Not affiliated with Capcom.
