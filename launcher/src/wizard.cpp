// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps2recomp.
//
// The setup wizard: 1. ROM (a .zip, .7z or .rar, chosen or dropped), 2. CRC32 control of the files inside it
// (only the result, no list), 3. build the game with the project's changes. A valid ROM is copied into the
// internal rom/puzzle_fighter folder (and launcher.ini pointed at it). When the build succeeds the wizard ends
// and the launcher's own first page opens.

#include "wizard.h"

#include <SDL3/SDL.h>
#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "archive.h"
#include "folders.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "romset.h"
#include "settings.h"

std::string_view blob(const char* name);  // (fonts.cpp, recomp-common/launcher/embed_fonts.cmake)

namespace {

namespace fs = std::filesystem;

// --- The sets of Super Puzzle Fighter II Turbo (games/puzzle_fighter/game.cfg) ---

const cps2recomp::RomList& rom_list() {
    static const cps2recomp::RomList list = cps2recomp::ParseRomList(
        "pzfe.03:2af51954 pzf.04:b80649e2", "@800000 pzf.14m:2d4881cb pzf.16m:4b0fd1be pzf.18m:e43aac33 pzf.20m:7f536ff1",
        "pzf.01:600fb2a3 pzf.02:496076e0", "pzf.11m:78442743 pzf.12m:399d2c7b", "spf2t.key:4c4dc7e3", "spf2t", "", "", "",
        "spf2ta | Super Puzzle Fighter II Turbo (Asia 960529) | pzfa.03:3cecfa78 pzf.04:b80649e2 | spf2ta.key:61e93a18");
    return list;
}

const char* const kGameName = LAUNCHER_GAME_NAME;

struct RomCheck {
    bool ok = false;
    std::string error;   // the archive cannot be read
    std::string summary; // for the player
};

RomCheck check_rom(const std::string& path) {
    RomCheck out;
    std::error_code ec;
    if (!fs::is_regular_file(fs::u8path(path), ec)) {
        out.error = fs::is_directory(fs::u8path(path), ec) ? "Seleziona un archivio (.zip, .7z o .rar), non una cartella."
                                                           : "Il file selezionato non esiste o non può essere letto.";
        return out;
    }
    recomp::Archive archive;
    if (!archive.Open(path)) {
        out.error = "Il file non è un archivio ZIP, 7Z o RAR valido, oppure è danneggiato.";
        return out;
    }
    cps2recomp::RomSet set;
    std::string why;
    if (!cps2recomp::CheckRomSet(path, rom_list(), set, why)) {
        out.summary = "ROM non valida per questo gioco." + (why.empty() ? std::string() : " (" + why + ")");
        return out;
    }
    out.ok = true;
    out.summary = "CRC32 OK — ROM valida (set " + set.set + ").";
    return out;
}

// --- Folders, internal ROM and the game ---

struct Paths {
    fs::path install, romDir, player, launcherIni;
};

Paths paths() {
    Paths p;
    // (SDL 3.4's SDL_GetBasePath returns a cached string, owned by SDL: not freed here)
    const char* base = SDL_GetBasePath();
    const fs::path program = base ? fs::u8path(base) : fs::current_path();
    p.install = recomp::InstallFolder(program);
    // (RecompLauncher gives the game its data folder: everything the launcher and the game make stays in it,
    // and it wins over portable mode)
    const char* data = std::getenv("RECOMPLAUNCHER_DATA");
    const bool recompData = data && *data;
    if (recompData) {
        p.player = fs::u8path(data);
    } else if (const char* home = std::getenv(FORK_HOME_ENV); home && *home) {
        p.player = fs::u8path(home);
    } else if (const fs::path portable = recomp::PortableFolder(p.install); !portable.empty()) {
        p.player = portable / fs::u8path(recomp::FolderName(kGameName));
    } else {
        const std::string name = recomp::FolderName(kGameName);
        char* pref = SDL_GetPrefPath("", name.c_str());
        p.player = pref ? fs::u8path(pref) : p.install / "user" / fs::u8path(name);
        SDL_free(pref);
    }
    // (under RecompLauncher the installed ROM lives in the data folder too; otherwise beside the launcher, as before)
    p.romDir = recompData ? p.player / "rom" / "puzzle_fighter" : p.install / "rom" / "puzzle_fighter";
    p.launcherIni = p.player / "launcher.ini";
    return p;
}

bool install_rom(const std::string& source, std::string& message, fs::path& installed) {
    const Paths p = paths();
    std::error_code ec;
    fs::create_directories(p.romDir, ec);
    if (ec) {
        message = "Impossibile creare la cartella rom: " + ec.message();
        return false;
    }
    std::string ext = fs::u8path(source).extension().u8string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext != ".zip" && ext != ".7z" && ext != ".rar") {
        ext = ".zip";
    }
    installed = p.romDir / fs::u8path("spf2t" + ext);
    const fs::path from = fs::u8path(source);
    bool same = false;
    if (fs::exists(installed, ec)) {
        same = fs::equivalent(from, installed, ec);
    }
    if (!same) {
        fs::copy_file(from, installed, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            message = "Copia non riuscita: " + ec.message();
            return false;
        }
    }
    fs::create_directories(p.player, ec);
    recomp::Ini ini(p.launcherIni);
    ini.load();
    ini.set("game", "rom", installed.u8string());
    ini.save();
    return true;
}

bool find_installed(std::string& path) {
    const Paths p = paths();
    std::error_code ec;
    if (!fs::is_directory(p.romDir, ec)) {
        return false;
    }
    for (const fs::directory_entry& entry : fs::directory_iterator(p.romDir, ec)) {
        if (ec || !entry.is_regular_file(ec)) {
            continue;
        }
        if (!recomp::HasArchiveEnding(entry.path().filename().u8string())) {
            continue;
        }
        const std::string candidate = entry.path().u8string();
        if (check_rom(candidate).ok) {
            path = candidate;
            return true;
        }
    }
    return false;
}

const char* const kGameExe =
#ifdef _WIN32
    "puzzle_fighter.exe";
#else
    "puzzle_fighter";
#endif

bool game_ready() {
    std::error_code ec;
    return fs::is_regular_file(paths().install / kGameExe, ec);
}

// --- The windowless setup step RecompLauncher runs (--prepare): what identifies this launcher build and the
// marker it leaves beside the installed ROM when the game is in place ---

std::string build_signature() {
    std::error_code ec;
#ifdef _WIN32
    wchar_t buffer[MAX_PATH * 4];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(sizeof buffer / sizeof buffer[0]));
    const fs::path self(buffer, buffer + length);
#else
    const fs::path self = fs::read_symlink("/proc/self/exe", ec);
#endif
    const auto size = fs::file_size(self, ec);
    const auto when = fs::last_write_time(self, ec).time_since_epoch().count();
    return std::to_string(size) + ":" + std::to_string(static_cast<long long>(when));
}

fs::path install_marker() {
    return paths().romDir / "installed.txt";
}

std::string read_marker(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string line;
    std::getline(in, line);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
        line.pop_back();
    }
    return line;
}

bool write_marker(const fs::path& path, const std::string& text) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text << "\n";
    return static_cast<bool>(out);
}

// --- Building the game (the port in ../cps2recomp, with its changes) ---

fs::path project_root(const fs::path& install) {
    std::error_code ec;
    for (fs::path at = install; !at.empty(); at = at.parent_path()) {
        if (fs::is_regular_file(at / "build.mk", ec) && fs::is_regular_file(at / "Makefile", ec)) {
            return at;
        }
        if (fs::is_regular_file(at / "cps2recomp" / "build.mk", ec) && fs::is_regular_file(at / "cps2recomp" / "Makefile", ec)) {
            return at / "cps2recomp";
        }
        if (fs::is_regular_file(at / "deps" / "cps2recomp" / "build.mk", ec) &&
            fs::is_regular_file(at / "deps" / "cps2recomp" / "Makefile", ec)) {
            return at / "deps" / "cps2recomp";
        }
        if (at == at.parent_path()) {
            break;
        }
    }
    return {};
}

// The toolchain (.tools: w64devkit, SDL3, zlib): RECOMP_TOOLS, beside the launcher or the project, in the parent
// folder, or in a sibling folder's .tools
fs::path find_tools(const fs::path& install) {
    std::error_code ec;
    std::vector<fs::path> candidates;
    if (const char* env = std::getenv("RECOMP_TOOLS"); env && *env) {
        candidates.push_back(fs::u8path(env));
    }
    const fs::path here = install.parent_path();
    const fs::path up = here.parent_path();
    candidates.push_back(install / ".tools");
    candidates.push_back(here / ".tools");
    candidates.push_back(up / ".tools");
    if (!up.empty()) {
        for (fs::directory_iterator it(up, ec), end; !ec && it != end; it.increment(ec)) {
            if (it->is_directory(ec)) {
                candidates.push_back(it->path() / ".tools");
            }
        }
    }
    for (const fs::path& one : candidates) {
        if (fs::is_regular_file(one / "w64devkit" / "bin" / "cmake.exe", ec)) {
            return one;
        }
    }
    return up / ".tools";
}

#if defined(_WIN32)
std::string to_msys(const fs::path& path) {
    const std::string text = path.generic_u8string();
    if (text.size() >= 2 && text[1] == ':' && std::isalpha(static_cast<unsigned char>(text[0]))) {
        return "/" + std::string(1, static_cast<char>(std::tolower(static_cast<unsigned char>(text[0])))) + text.substr(2);
    }
    return text;
}

std::wstring git_bash() {
    for (const wchar_t* candidate : {L"C:\\Program Files\\Git\\bin\\bash.exe", L"C:\\Program Files\\Git\\usr\\bin\\bash.exe",
                                     L"C:\\Program Files (x86)\\Git\\bin\\bash.exe"}) {
        if (GetFileAttributesW(candidate) != INVALID_FILE_ATTRIBUTES) {
            return candidate;
        }
    }
    return {};
}
#endif

struct BuildResult {
    bool ok = false;
    int code = -1;
    std::string log;
    std::string message;
};

#ifdef _WIN32
// The game exe included as a Windows resource inside this launcher
bool install_embedded_game(const fs::path& install, BuildResult& result, const std::function<void(const std::string&)>& onLog) {
    HMODULE self = GetModuleHandleW(nullptr);
    HRSRC res = self ? FindResourceW(self, MAKEINTRESOURCEW(101), MAKEINTRESOURCEW(10)) : nullptr;
    if (!res) {
        return false;
    }
    HGLOBAL loaded = LoadResource(self, res);
    const void* data = loaded ? LockResource(loaded) : nullptr;
    const DWORD size = SizeofResource(self, res);
    if (!data || size == 0) {
        return false;
    }
    result.log = "Gioco incluso nel launcher: scrittura di puzzle_fighter.exe...\n";
    if (onLog) {
        onLog(result.log);
    }
    std::error_code ec;
    fs::create_directories(install, ec);
    const fs::path dest = install / kGameExe;
    std::ofstream out(dest, std::ios::binary | std::ios::trunc);
    if (!out) {
        result.ok = false;
        result.message = "Impossibile scrivere puzzle_fighter.exe.";
        return true;
    }
    out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    out.close();
    if (!out) {
        result.ok = false;
        result.message = "Impossibile scrivere puzzle_fighter.exe.";
        return true;
    }
    result.ok = true;
    result.code = 0;
    result.message = "Gioco installato: puzzle_fighter.exe aggiornato accanto al launcher.";
    return true;
}
#endif

BuildResult build_game(const fs::path& install, const std::function<void(const std::string&)>& onLog) {
    BuildResult result;
#ifdef _WIN32
    if (install_embedded_game(install, result, onLog)) {
        return result;
    }
#endif
    const fs::path project = project_root(install);
    if (project.empty()) {
        result.message = "Progetto cps2recomp non trovato accanto al launcher.";
        return result;
    }
    std::string rom;
    if (!find_installed(rom)) {
        result.message = "ROM valida non trovata in rom/puzzle_fighter.";
        return result;
    }
    const fs::path tools = find_tools(install);
    std::error_code ec;
    const fs::path staticSdl = install / "_sdl3";
    const fs::path sdlPrefix = fs::is_regular_file(staticSdl / "lib" / "libSDL3.a", ec) ? staticSdl : tools / "SDL3" / "x86_64-w64-mingw32";
    const std::string rom_arg = fs::u8path(rom).generic_u8string();
    const std::string script = "export PATH='" +
#if defined(_WIN32)
                               to_msys(tools / "w64devkit" / "bin") + ":" + to_msys(tools / "bin") + ":" + to_msys(tools / "shims") + ":" +
                               to_msys(tools / "SDL3" / "x86_64-w64-mingw32" / "bin") + ":" + to_msys(tools / "zlib" / "bin") +
#else
                               (tools / "w64devkit" / "bin").generic_u8string() + ":" + (tools / "bin").generic_u8string() + ":" +
                               (tools / "shims").generic_u8string() + ":" +
                               (tools / "SDL3" / "x86_64-w64-mingw32" / "bin").generic_u8string() + ":" +
                               (tools / "zlib" / "bin").generic_u8string() +
#endif
                               ":/usr/bin:/bin':\"$PATH\"\n"
                               "export CMAKE_PREFIX_PATH='" +
                               sdlPrefix.generic_u8string() + ";" + (tools / "zlib").generic_u8string() +
                               "'\n"
                               "export RECOMP_SDL3_DIR='" + (sdlPrefix / "lib" / "cmake" / "SDL3").generic_u8string() + "'\n"
                               "export LDFLAGS='-static'\n"
                               "cd '" +
#if defined(_WIN32)
                               to_msys(project) +
#else
                               project.generic_u8string() +
#endif
                               "' && make GAME=puzzle_fighter NO_APP=1 port ROM='" + rom_arg + "'\n";
    result.log = "$ " + script;
    if (onLog) {
        onLog(result.log);
    }

#if defined(_WIN32)
    const std::wstring bash = git_bash();
    if (bash.empty()) {
        result.message = "Git Bash non trovato (serve per eseguire make).";
        return result;
    }
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE inRead = nullptr, inWrite = nullptr, outRead = nullptr, outWrite = nullptr;
    if (!CreatePipe(&inRead, &inWrite, &sa, 0) || !CreatePipe(&outRead, &outWrite, &sa, 0)) {
        result.message = "Impossibile creare le pipe per la compilazione.";
        return result;
    }
    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = inRead;
    startup.hStdOutput = outWrite;
    startup.hStdError = outWrite;
    PROCESS_INFORMATION process{};
    std::wstring line = L"\"" + bash + L"\" --noprofile --norc -s";
    if (!CreateProcessW(bash.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, project.wstring().c_str(),
                        &startup, &process)) {
        CloseHandle(inRead);
        CloseHandle(inWrite);
        CloseHandle(outRead);
        CloseHandle(outWrite);
        result.message = "Avvio della compilazione non riuscito.";
        return result;
    }
    CloseHandle(inRead);
    CloseHandle(outWrite);
    DWORD written = 0;
    WriteFile(inWrite, script.data(), static_cast<DWORD>(script.size()), &written, nullptr);
    CloseHandle(inWrite);
    char buffer[4096];
    DWORD got = 0;
    while (ReadFile(outRead, buffer, sizeof buffer, &got, nullptr) && got > 0) {
        const std::string chunk(buffer, got);
        result.log += chunk;
        if (result.log.size() > 60000) {
            result.log.erase(0, result.log.size() - 60000);
        }
        if (onLog) {
            onLog(chunk);
        }
    }
    CloseHandle(outRead);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    result.code = static_cast<int>(code);
#else
    int inPipe[2], outPipe[2];
    if (pipe(inPipe) != 0 || pipe(outPipe) != 0) {
        result.message = "Impossibile creare le pipe per la compilazione.";
        return result;
    }
    const pid_t pid = fork();
    if (pid == 0) {
        dup2(inPipe[0], 0);
        dup2(outPipe[1], 1);
        dup2(outPipe[1], 2);
        close(inPipe[0]);
        close(inPipe[1]);
        close(outPipe[0]);
        close(outPipe[1]);
        setenv("CMAKE_PREFIX_PATH", (tools / "SDL3").generic_u8string().c_str(), 1);
        setenv("LDFLAGS", "-static", 1);
        if (chdir(project.c_str()) != 0) {
            _exit(127);
        }
        execl("/bin/bash", "bash", "--noprofile", "--norc", "-s", static_cast<char*>(nullptr));
        _exit(127);
    }
    close(inPipe[0]);
    close(outPipe[1]);
    if (pid < 0) {
        result.message = "Avvio della compilazione non riuscito.";
        return result;
    }
    const ssize_t wrote = write(inPipe[1], script.data(), script.size());
    (void)wrote;
    close(inPipe[1]);
    char buffer[4096];
    ssize_t got = 0;
    while ((got = read(outPipe[0], buffer, sizeof buffer)) > 0) {
        const std::string chunk(buffer, static_cast<size_t>(got));
        result.log += chunk;
        if (result.log.size() > 60000) {
            result.log.erase(0, result.log.size() - 60000);
        }
        if (onLog) {
            onLog(chunk);
        }
    }
    close(outPipe[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    result.code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif

    result.ok = result.code == 0;
    if (!result.ok) {
        result.message = "Compilazione non riuscita (codice " + std::to_string(result.code) + ").";
        return result;
    }
    // The built game goes beside this launcher
    const fs::path built = project / "build" / "puzzle_fighter";
    const fs::path builtExe = built / kGameExe;
    const fs::path destExe = install / kGameExe;
    if (!fs::is_regular_file(builtExe, ec)) {
        result.ok = false;
        result.message = std::string("Compilazione terminata, ma ") + kGameExe + " non è stato prodotto.";
        return result;
    }
    const bool same = fs::is_regular_file(destExe, ec) && fs::equivalent(builtExe, destExe, ec);
    if (!same) {
        fs::copy_file(builtExe, destExe, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            result.ok = false;
            result.message = std::string("Copia di ") + kGameExe + " non riuscita: " + ec.message();
            return result;
        }
    }
#ifdef _WIN32
    for (const char* dll : {"SDL3.dll", "libzlib1.dll"}) {
        const fs::path from = built / dll;
        const fs::path to = install / dll;
        if (fs::is_regular_file(from, ec) && !fs::is_regular_file(to, ec)) {
            fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
        }
    }
#endif
    result.message = "Gioco compilato: puzzle_fighter.exe aggiornato accanto al launcher.";
    return result;
}

struct BuildState {
    std::mutex lock;
    bool building = false;
    bool finished = false;
    bool ok = false;
    std::string log;
    std::string message;
};

ImVec4 rgb(float r, float g, float b, float a = 1.0f) {
    return ImVec4(r, g, b, a);
}

}  // namespace

namespace spf2t_wizard {

int prepare(const std::string& game) {
    const Paths p = paths();
    auto say = [](const std::string& line) {
        std::fputs(line.c_str(), stdout);
        std::fputc('\n', stdout);
        std::fflush(stdout);
    };
    std::string installedRom;
    const bool hasCopy = !game.empty();
    if (hasCopy) {
        say("progress 0.1 Checking your ROM set");
        const RomCheck check = check_rom(game);
        if (!check.ok) {
            say(check.error.empty()
                    ? "wrong-input game The archive does not contain the Super Puzzle Fighter II Turbo ROM set (spf2t or spf2ta). Check that every file inside is intact."
                    : "wrong-input game This file cannot be read as a ROM archive. Pick your spf2t.zip or spf2ta.zip (.zip, .7z or .rar).");
            return 2;
        }
        say("progress 0.3 Installing your ROM set");
        std::string message;
        fs::path dest;
        if (!install_rom(game, message, dest)) {
            say("Could not copy the ROM set into the game's data folder. Check the free space and try again.");
            return 1;
        }
        installedRom = dest.u8string();
    } else if (!find_installed(installedRom)) {
        say("No ROM set is installed. Run setup again and pick your spf2t.zip.");
        return 1;
    }

    const fs::path marker = install_marker();
    const std::string signature = build_signature();
    if (!hasCopy && game_ready() && read_marker(marker) == signature) {
        // (keep launcher.ini pointed at the installed set, in case it changed)
        std::error_code ec;
        fs::create_directories(p.player, ec);
        recomp::Ini ini(p.launcherIni);
        ini.load();
        if (ini.get("game", "rom") != installedRom) {
            ini.set("game", "rom", installedRom);
            ini.save();
        }
        say("progress 1 Already built");
        return 0;
    }

    say("progress 0.5 Installing the game");
    std::error_code ec;
    fs::remove(marker, ec);  // (a run cut short must never look finished)
    BuildResult result;
    bool embedded = false;
#ifdef _WIN32
    embedded = install_embedded_game(p.install, result, nullptr);
#endif
    if (!embedded) {
        result = build_game(p.install, nullptr);
    }
    if (!result.ok) {
        say("Could not install the game program.");
        return 1;
    }
    std::error_code extra;
    fs::create_directories(p.player, extra);
    recomp::Ini ini(p.launcherIni);
    ini.load();
    ini.set("game", "rom", installedRom);
    if (!ini.save()) {
        say("Could not write launcher.ini in the game's data folder.");
        return 1;
    }
    if (!write_marker(marker, signature)) {
        say("Could not write the setup marker in the game's data folder.");
        return 1;
    }
    say("progress 1 Ready");
    return 0;
}

bool install(const std::string& game, std::string& error) {
    const RomCheck check = check_rom(game);
    if (!check.ok) {
        error = check.error.empty()
                    ? "The archive does not contain the Super Puzzle Fighter II Turbo ROM set (spf2t or spf2ta). Check that every file inside is intact."
                    : "Cannot read that file as a ROM archive. Pick your spf2t.zip or spf2ta.zip (.zip, .7z or .rar).";
        return false;
    }
    std::string message;
    fs::path installed;
    if (!install_rom(game, message, installed)) {
        error = "Could not copy the ROM set into the game's folder.";
        return false;
    }
    return true;
}

bool ready() {
    std::string path;
    return game_ready() && find_installed(path);
}

int run() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kGameName, SDL_GetError(), nullptr);
        return 1;
    }
    SDL_Window* window = SDL_CreateWindow("Super Puzzle Fighter II Turbo — Setup", 700, 440,
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (!renderer) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kGameName, SDL_GetError(), nullptr);
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(window, 560, 360);
    SDL_SetRenderVSync(renderer, 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    auto add_font = [](const char* name, float size) {
        const std::string_view data = blob(name);
        ImFontConfig config;
        config.FontDataOwnedByAtlas = false;
        config.OversampleH = 2;
        config.OversampleV = 2;
        return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<char*>(data.data()), static_cast<int>(data.size()), size, &config);
    };
    ImFont* fontBody = add_font("font_regular", 18.0f);
    ImFont* fontTitle = add_font("font_semibold", 22.0f);
    (void)fontBody;
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    {
        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(18, 14);
        style.FramePadding = ImVec2(10, 6);
        style.FrameRounding = 6.0f;
        style.ItemSpacing = ImVec2(8, 8);
        style.Colors[ImGuiCol_WindowBg] = rgb(0.075f, 0.082f, 0.10f);
        style.Colors[ImGuiCol_Button] = rgb(0.20f, 0.42f, 0.82f);
        style.Colors[ImGuiCol_ButtonHovered] = rgb(0.27f, 0.50f, 0.92f);
        style.Colors[ImGuiCol_ButtonActive] = rgb(0.16f, 0.36f, 0.72f);
        style.Colors[ImGuiCol_Separator] = rgb(0.24f, 0.27f, 0.34f);
    }

    std::string selected;
    RomCheck check;
    bool installed = false;
    int step = 0;
    std::string message;
    bool messageOk = true;
    std::string installedPath;
    if (find_installed(installedPath)) {
        selected = installedPath;
        installed = true;
        check = check_rom(selected);
        check.ok = true;
        check.summary = "CRC32 OK — ROM valida.";
    }
    struct Pending {
        std::mutex lock;
        std::string path;
        std::atomic<bool> has{false};
    } pending;
    const std::shared_ptr<BuildState> build = std::make_shared<BuildState>();

    auto select_rom = [&](const std::string& path) {
        selected = path;
        check = check_rom(path);
        installed = false;
        installedPath.clear();
        messageOk = check.ok || check.error.empty();
        message = check.error.empty() ? check.summary : check.error;
        if (check.ok) {
            std::string text;
            fs::path dest;
            if (install_rom(path, text, dest)) {
                selected = dest.u8string();
                installedPath = selected;
                installed = true;
                message = "ROM valida e installata in rom/puzzle_fighter.";
                messageOk = true;
                step = 1;
            } else {
                message = text;
                messageOk = false;
            }
        }
    };

    SDL_ShowWindow(window);
    bool running = true;
    bool finished = false;
    while (running && !finished) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) {
                std::lock_guard<std::mutex> lock(pending.lock);
                pending.path = event.drop.data;
                pending.has = true;
            }
            ImGui_ImplSDL3_ProcessEvent(&event);
        }
        if (pending.has.exchange(false)) {
            std::string path;
            {
                std::lock_guard<std::mutex> lock(pending.lock);
                path = std::move(pending.path);
                pending.path.clear();
            }
            if (!path.empty()) {
                select_rom(path);
            }
        }

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::Begin("##wizard", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::PushFont(fontTitle, 0.0f);
        ImGui::TextUnformatted("Super Puzzle Fighter II Turbo — Setup");
        ImGui::PopFont();

        static const char* const kSteps[3] = {"ROM", "Controllo CRC", "Compila"};
        const ImVec4 good = rgb(0.35f, 0.85f, 0.5f);
        const ImVec4 bad = rgb(1.0f, 0.45f, 0.45f);
        ImGui::TextColored(rgb(0.55f, 0.75f, 1.0f), "Passo %d di 3: %s", step + 1, kSteps[step]);
        ImGui::Separator();
        ImGui::Spacing();

        bool building = false, buildFinished = false, buildOk = false;
        std::string buildMessage;
        {
            std::lock_guard<std::mutex> lock(build->lock);
            building = build->building;
            buildFinished = build->finished;
            buildOk = build->ok;
            buildMessage = build->message;
        }
        bool nextEnabled = false;

        if (step == 0) {
            ImGui::TextWrapped("Scegli il file ROM del gioco (.zip, .7z o .rar). Puoi anche trascinarlo nella finestra.");
            ImGui::Spacing();
            if (ImGui::Button("Scegli ROM...", ImVec2(170, 38))) {
                const SDL_DialogFileFilter filters[] = {{"ROM set (zip, 7z, rar)", "zip;7z;rar"}, {"Tutti i file", "*"}};
                SDL_ShowOpenFileDialog(
                    [](void* userdata, const char* const* files, int) {
                        Pending* pending = static_cast<Pending*>(userdata);
                        if (files && files[0]) {
                            std::lock_guard<std::mutex> lock(pending->lock);
                            pending->path = files[0];
                            pending->has = true;
                        }
                    },
                    &pending, window, filters, 2, nullptr, false);
            }
            ImGui::Spacing();
            if (selected.empty()) {
                ImGui::TextDisabled("Nessuna ROM selezionata.");
            } else {
                ImGui::TextWrapped("%s", selected.c_str());
            }
            if (!message.empty()) {
                ImGui::TextColored(messageOk ? good : bad, "%s", message.c_str());
            }
            nextEnabled = installed;
        } else if (step == 1) {
            ImGui::TextWrapped("Controllo CRC32 dei file interni.");
            ImGui::Spacing();
            if (!check.error.empty()) {
                ImGui::TextWrapped("%s", check.error.c_str());
            } else if (check.ok) {
                ImGui::TextColored(good, "%s", check.summary.c_str());
                if (installed) {
                    ImGui::TextDisabled("Installata in rom/puzzle_fighter.");
                }
            } else {
                ImGui::TextWrapped("%s", check.summary.c_str());
            }
            nextEnabled = check.ok && installed;
        } else {
            ImGui::TextWrapped("Compila il gioco con le modifiche del progetto (make GAME=puzzle_fighter NO_APP=1 port) e aggiorna puzzle_fighter.exe accanto al launcher.");
            ImGui::Spacing();
            ImGui::BeginDisabled(building);
            if (ImGui::Button(building ? "Compilazione..." : (game_ready() ? "Ricompila" : "Compila"), ImVec2(170, 38))) {
                {
                    std::lock_guard<std::mutex> lock(build->lock);
                    if (!build->building) {
                        build->building = true;
                        build->finished = false;
                        build->ok = false;
                        build->log.clear();
                        build->message = "Compilazione in corso...";
                    }
                }
                const fs::path install = paths().install;
                std::thread([build, install] {
                    const BuildResult result = build_game(install, [&](const std::string& chunk) {
                        std::lock_guard<std::mutex> lock(build->lock);
                        build->log += chunk;
                        if (build->log.size() > 60000) {
                            build->log.erase(0, build->log.size() - 60000);
                        }
                    });
                    std::lock_guard<std::mutex> lock(build->lock);
                    build->building = false;
                    build->finished = true;
                    build->ok = result.ok;
                    build->message = result.message;
                    build->log += "\n" + result.message + "\n";
                }).detach();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (building) {
                ImGui::TextColored(rgb(0.75f, 0.8f, 0.9f), "Compilazione in corso...");
            } else if (buildFinished) {
                ImGui::TextColored(buildOk ? good : bad, "%s", buildMessage.c_str());
            } else if (game_ready()) {
                ImGui::TextColored(good, "Già compilato.");
            } else {
                ImGui::TextDisabled("Non ancora compilato.");
            }
            nextEnabled = !building && (buildFinished ? buildOk : game_ready());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::BeginDisabled(step == 0);
        if (ImGui::Button("Indietro", ImVec2(110, 36))) {
            step--;
        }
        ImGui::EndDisabled();
        if (step < 2) {
            ImGui::SameLine();
            ImGui::BeginDisabled(!nextEnabled);
            if (ImGui::Button("Avanti", ImVec2(110, 36))) {
                step++;
            }
            ImGui::EndDisabled();
        } else {
            ImGui::SameLine();
            ImGui::BeginDisabled(!nextEnabled);
            if (ImGui::Button("Apri il launcher", ImVec2(160, 36))) {
                finished = true;
            }
            ImGui::EndDisabled();
        }
        ImGui::End();

        // After a successful build the wizard ends and the launcher's own first page opens
        if (buildFinished && buildOk && game_ready()) {
            finished = true;
        }

        ImGui::Render();
        SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        SDL_SetRenderDrawColorFloat(renderer, 0.06f, 0.065f, 0.08f, 1.0f);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return finished ? 0 : 1;
}

}  // namespace spf2t_wizard
