// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps2recomp.
//
// The in-game menu: save states (save, load, slot), a coin, the speed the game runs at, the game's optional
// features and commands (a page for each of their categories), each player's keys and gamepad buttons (the Controls
// tab: controls.h), and leaving the game, while playing.
// The frontend opens it, stops the game while it is open and gives it the player's presses; it draws itself
// over a copy of the game's picture.
//
// The menu itself is the one the recomp ports share (recomp-common/menu.h, a copy of recomp-common's: see
// tools/sync-common.sh). This is what is CPS-2's and this toolkit's about it: the rows of the first page,
// the buttons, the speeds, and the games' features and commands handed over.
#pragma once

#include "../recomp-common/menu.h"
#include "../recomp-common/menu_sdl.h"
#include "../recomp-common/hotkey.h"
#include "../recomp-common/shader_params.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace cps2recomp {
struct Feature;
}

namespace port {

class Controls;

class Menu {
public:
    enum class Action { None, Save, Load, Coin, Start2, Test, Reset, ResetOptions, Command, Quit, OnlineCommand, Leave, Replay, Scene };

    Menu();
    // withStates: show the save state rows
    void Open(bool withStates);
    // Hotkeys (recomp-common/hotkey.h; settings.ini's [menu] hotkeys): H or Y on an option's row asks for a key or
    // button. HotkeyListen: an event while it asks, which answers it (true: the event was that), `taken` saying why
    // one plays the game. HotkeyPress: in the game, a hotkey's event steps its option; what it is now ("" none).
    // (off for now: the user found it too rough to offer, 2026-11-29; true brings back the menu's H/Y, the rows' keys and
    // the keys in the game, all of it still here)
    static constexpr bool kHotkeys = false;
    bool HotkeyListen(const SDL_Event &event, const std::function<std::string(recomp::Hotkey)> &taken);
    std::string HotkeyPress(const SDL_Event &event);
    bool Hotkeys() const {
        return m_hotkeys.Any();
    }
    // During an online match (Port::OpenOnlineMenu): the match's own menu, drawn small over the game, which goes on for
    // both players. It opens on its Online match page (the host's Back to Versus and seats, as commands; a page for each
    // mode, with its Start and its options, as on the Alternative modes pages; Network stats; this player's own
    // readouts), and its first page has that page, Mute, Resume and leaving the match. A command chosen is
    // Action::OnlineCommand (Command(): its place in `commands`), leaving Action::Leave.
    struct Online {
        std::vector<recomp::MenuFeature> features;
        std::vector<recomp::MenuCommand> commands;
        std::vector<recomp::MenuPage> pages; // (the Online match page's own pages: parent kOnlinePage)
        std::function<int(size_t feature)> value;
        std::function<void(size_t feature, int value)> setValue;
        std::string leave, leaveDescription;
    };
    static constexpr const char *kOnlinePage = "Online match";
    void OpenOnline(Online online);
    bool OnlineOpen() const {
        return m_online && m_onlineMenu.IsOpen();
    }
    void Close() {
        m_listening = false;
        m_menu.Close();
        m_onlineMenu.Close();
    }
    // The Controls tab (port/controls.h): each player's keys and gamepad buttons, a row each action; set by the window
    // (none: no tab). A row chosen listens for the key or button: BindListen, given each event first while it does,
    // answers it (true: the event was taken, none of the window's or the game's then)
    Controls *controls = nullptr;
    bool BindListen(const SDL_Event &event);
    bool BindListening() const {
        return m_listening;
    }
    bool IsOpen() const {
        return m_menu.IsOpen() || m_onlineMenu.IsOpen();
    }
    // Buttons newly pressed (cps2recomp::Button bits): Up/Down choose, any punch, kick or Start changes or
    // goes into a page, Left/Right change a row with several values.
    // Returns what the frontend is to do (with Slot()); it closes the menu if that went well.
    // (The tests' way in. A player's presses come through Press.)
    Action Buttons(uint16_t pressed);
    // The menu's own buttons newly pressed (recomp::kMenu... bits), which the frontend makes from keys and
    // gamepad buttons that are the same whatever the game's are set to: the arrows, the d-pad and the left
    // stick; Space, Enter and A choose; Backspace and B go back.
    Action Press(unsigned buttons);
    // The mouse, while the menu is open (recomp-common/menu_sdl.h): over a row chooses it, a click does what Confirm
    // does, the right button goes back, the wheel goes up and down. `place`: where the menu's picture is in the
    // window's pixels, and the size Draw was given. True when the event was the mouse's (the picture is to be drawn
    // again), with what the frontend is to do in `action`, as from Press. A touch is left to the touch controls.
    bool Mouse(const SDL_Event &event, SDL_Window *window, const recomp::sdl::MenuPlace &place, Action &action);
    // The "Sound" row: the frontend plays nothing while this is set (--mute starts with it set)
    bool muted = false;
    bool hosting = false; // (a match hosted from the Online page, waited for: its row is Stop hosting)
    bool recordingVideo = false; // (a video being recorded: the Video page's Record video row is Stop recording)
    bool timerRunning = false;   // (the speedrun timer counting: the Display page's Start timer row is Stop timer)
    bool recordingClip = false; // (a scene clip being recorded: the Scene export page's Record clip row is Stop recording)
    // The Replays tab (the port's match replays, match_replay.h), for a game that keeps them: its rows after the game's
    // commands, a title and what each says, set before the menu is opened (onOpen); Action::Replay with Replay(): which
    // Each kept match is a page of its own under Saved matches (replayPages: its name and what its row says), its rows
    // the commands whose page is its name (Play, Restart, Back)
    struct ReplayRow {
        std::string title, detail;
        std::string page; // (the page it is on: a match's own, or Saved matches)
        int code = 0;     // (the port's: which match, and what to do)
    };
    struct ReplayPage {
        std::string name, description;
    };
    std::vector<ReplayRow> replays;
    std::vector<ReplayPage> replayPages;
    bool replaysTab = false;
    // The saved scenes (a page under Scene export; scenesPage: there is a browser to open one in), each a row that opens it
    // in the scene viewer: set before the menu is opened, as the replays; Action::Scene with Scene(): which (none: the row
    // that says there are none)
    struct SceneRow {
        std::string title, detail;
    };
    std::vector<SceneRow> scenes;
    bool scenesPage = false;
    size_t Scene() const {
        return m_scene;
    }
    std::function<void()> onOpen;
    size_t Replay() const {
        return m_replay;
    }
    // During an online match: whether the match decides this feature (TheGame().features' place) for both players. The
    // menu then shows it as the match has it and doesn't change it (a change on one side alone would leave the games apart).
    std::function<bool(size_t feature)> matchDecides;
    // The preset drawing now's settings, the Display page's Shader settings page (recomp-common/shader_params.h): its
    // parameters and the player's value for each (the Port's frontend sets them with each preset it loads), the key they
    // are kept under in settings.ini, and what sets one in the shader. With none, the page has no rows
    std::vector<recomp::shaders::Parameter> shaderParameters;
    std::vector<float> shaderValues;
    std::string shaderKey;
    std::function<void(const std::string &name, float value)> shaderSet;
    // The shader's settings are another preset's: the menu's rows for them made again (never from a menu callback:
    // recomp::Menu::Configure replaces the one it is running)
    void ShaderChanged() {
        if (m_configured) {
            Configure(m_withStates);
        }
    }
    // A row of the board's settings (the Board page) changed: they are taken when the board starts, so the player is told
    std::function<void()> boardChanged;
    int Slot() const {
        return m_menu.Slot();
    }
    // What a save-state slot holds, for its rows and SlotLine (set by the Port: recomp::slots::Read of its state file)
    std::function<recomp::MenuSlotInfo(int slot)> slotInfo;
    // After a save: the slots' words asked for again
    void ForgetSlots() {
        m_menu.ForgetSlots();
    }
    // "Slot 3: Stage 2, Dec 15 20:41" or "Slot 3: empty", of the menu's own (configured here if it is not yet)
    std::string SlotLine(int slot) {
        if (!m_configured) {
            Configure(m_withStates);
        }
        return m_menu.SlotLine(slot);
    }
    void SetSlot(int slot) {
        m_menu.SetSlot(slot);
    }
    // After Action::Command: which of the game's commands (TheGame().commands)
    size_t Command() const {
        return m_command;
    }
    // The speed the game runs at (the player's choice): `frames` frames in `ticks` of the screen's
    struct Rate {
        int frames, ticks;
    };
    Rate GameRate() const;
    bool FullSpeed() const {
        const Rate rate = GameRate();
        return rate.frames == rate.ticks;
    }
    // The next speed up (by 1) or down (by -1)
    void Faster(int by);
    void SetFullSpeed();
    // A line to tell the player (why not, say), until the next press
    void Note(const std::string &text) {
        Shown().Note(text);
    }
    // Over a picture of 32-bit pixels (red in the low byte)
    void Draw(uint32_t *pixels, int width, int height) const {
        Shown().Draw(pixels, width, height);
    }
    // The rows in small letters, close together, for a screen of few lines (the Arcade monitor page's Compact menu)
    void SetCompact(bool compact) {
        m_menu.SetCompact(compact);
        m_onlineMenu.SetCompact(compact); // (online the same look: the CRT's only on a CRT, or where chosen)
    }
    bool Compact() const {
        return m_menu.Compact();
    }

private:
    static void Speeds(recomp::MenuConfig &config);
    void Configure(bool withStates); // (the menu as Open shows it, without opening it)
    void LoadHotkeys();
    Action Act(const recomp::Menu::Chosen &chosen);
    // (the menu open, or last open: the online match's while it is)
    recomp::Menu &Shown() {
        return m_online ? m_onlineMenu : m_menu;
    }
    const recomp::Menu &Shown() const {
        return m_online ? m_onlineMenu : m_menu;
    }

    recomp::Menu m_menu;
    recomp::Menu m_onlineMenu; // (made afresh at each OpenOnline: on its page, its first row)
    bool m_online = false;
    size_t m_command = 0, m_replay = 0, m_scene = 0;
    recomp::Hotkeys m_hotkeys;
    std::vector<std::string> m_ids; // (each menu feature's id, for the hotkeys)
    std::vector<recomp::shaders::Row> m_shaderRows; // (the Shader settings page's, as Configure made them)
    bool m_configured = false;      // (Configure has given m_menu the game's features)
    bool m_hotkeysLoaded = false;
    bool m_withStates = true;
    // (the Controls tab's rows: commands from m_bindBase, each player's actions and then his Usual layout; the row
    // listening, while m_listening)
    size_t m_bindBase = SIZE_MAX;
    bool m_listening = false;
    int m_bindPlayer = 0, m_bindAction = 0;
    void StartListening(int player, int action);
};

// Whether the in-game menu has a row for the feature (the online match's menu takes each player's own of them as well)
bool InGameMenuRow(const cps2recomp::Feature &feature);

} // namespace port
