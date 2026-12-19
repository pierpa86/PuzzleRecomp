# PuzzleRecomp — SPF2T Launcher Fork

Launcher per **Super Puzzle Fighter II Turbo** (port nativo CPS-2) in un solo eseguibile Windows:
un wizard di configurazione iniziale più le pagine del launcher standard.

Il wizard ha 3 passi:
1. **ROM**: scegli il tuo file `spf2t.zip` (o `spf2ta.zip`); viene copiato in `build\rom\puzzle_fighter\`.
2. **Controllo CRC**: verifica i file della ROM senza mostrare la lista.
3. **Compila**: compila il gioco con le modifiche del progetto e copia `puzzle_fighter.exe` e le DLL accanto al launcher.

Quando la ROM e il gioco sono pronti, il wizard si chiude e si apre la prima pagina del launcher:
**Game** (Play e Play Online), **Game Settings** (ROM, display, audio, opzioni della lavagna),
**Settings** (lingua, avvio, file, log, funzioni del gioco) e **Controllers**.
Con `--wizard` il wizard si riapre. La ROM non è inclusa: serve una tua copia legale.

## Contenuto

- `launcher/` — sorgenti del launcher fork (wizard, pagine, risorse)
- `deps/cps2recomp/` — sorgenti necessari per compilare il launcher (launcher condiviso, `recomp-common`, `machine`, descrizione/controllo ROM)
- `CMakeLists.txt`, `build.ps1` — build
- `LICENSE`, `THIRD_PARTY_NOTICES.md`

## Requisiti

- Windows con PowerShell
- Toolchain `.tools` con:
  - `w64devkit` (compilatore, CMake, Ninja)
  - `SDL3` per `x86_64-w64-mingw32`
  - `zlib`
- Git Bash in `C:\Program Files\Git\bin\bash.exe` (serve al wizard per compilare il gioco)
- Il progetto completo `cps2recomp` (per il passo **Compila** del wizard) nella cartella superiore o in una cartella vicina

`build.ps1` cerca `.tools` in `RECOMP_TOOLS`, nella cartella del clone, in quella superiore o in `.tools` di una cartella vicina.

## Compilare

```powershell
.\build.ps1
```

Lo script configura CMake nella cartella temporanea (scarica da solo ImGui, Inter, stb e libarchive se non trova una cache) e scrive in `build\`:

- `spf2t-launcher-fork.exe`
- `SDL3.dll`
- `libzlib1.dll`

Per usare una toolchain in una posizione diversa:

```powershell
$env:RECOMP_TOOLS = "C:\percorso\.tools"
.\build.ps1
```

## Avvio

```powershell
.\build\spf2t-launcher-fork.exe
```

Se ROM o gioco mancano, parte il wizard. Dopo la compilazione si apre il launcher. Per rivedere il wizard:

```powershell
.\build\spf2t-launcher-fork.exe --wizard
```

## Licenza

GPL-3.0-only. Vedi `LICENSE` e `THIRD_PARTY_NOTICES.md`. Non affiliato con Capcom.
