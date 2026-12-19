// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Chanh Allaux. Part of cps2recomp.
//
// The in-game menu's Controls tab (port/menu.h): each player's key and gamepad button for each of the game's actions,
// changed while playing, as the launcher's Controllers page changes them. A row chosen listens: the next key gives the
// action that key, the next gamepad button (or trigger) that button (the left stick, pushed for a direction, has it
// already: said so); Backspace or Delete leave it no key, Esc (or a
// click) leaves it as it was. As the launcher's: a gamepad input one of the player's other actions had is swapped with
// it; a key is one player's only (the same player's other action swaps it, another player's has none then). Each change
// is written to settings.ini at once ([keyboard1], [gamepad1]...: bindings.h) and played with at once (the bindings are
// the window's own, read every frame).
#pragma once

#include "bindings.h"
#include "../recomp-common/settings.h"

#include <string>

namespace port {

class Controls {
public:
    Controls(Bindings &bindings, const BoundTable &table, std::string settingsPath)
        : m_bindings(bindings), m_table(table), m_settingsPath(std::move(settingsPath)) {}

    int Players() const {
        return m_table.table.players;
    }
    int Actions() const {
        return m_table.table.count;
    }
    const char *ActionTitle(int action) const {
        return m_table.table.actions[action].title;
    }
    // An action's row: "Up: W · D-pad up"
    std::string Row(int player, int action) const {
        return std::string(ActionTitle(action)) + ": " + KeyLabel(m_bindings.key[player][action]) + "  ·  " +
               PadLabel(m_bindings.pad[player][action]);
    }

    // What an event did while a row listens (player, action)
    enum class Heard {
        Nothing,   // not an answer (a key let go, the mouse moving): taken all the same if `taken`
        Bound,     // the key or the button is the action's now
        Cleared,   // no key for it now
        Cancelled, // left as it was
        Refused,   // one that cannot be bound (said: why): still listening
        Already,   // the left stick pushed the way the direction waiting goes: it moves it already, left as it was (said)
    };
    Heard Listen(const SDL_Event &event, int player, int action, bool &taken, std::string &said) {
        taken = true;
        switch (event.type) {
        case SDL_EVENT_KEY_DOWN: {
            if (event.key.repeat) {
                return Heard::Nothing;
            }
            const SDL_Scancode key = event.key.scancode;
            if (key == SDL_SCANCODE_ESCAPE) {
                return Heard::Cancelled;
            }
            if (key == SDL_SCANCODE_F1 || key == SDL_SCANCODE_AC_BACK) {
                said = "That key opens the menu.";
                return Heard::Refused;
            }
            if (key == SDL_SCANCODE_BACKSPACE || key == SDL_SCANCODE_DELETE) {
                m_bindings.key[player][action] = SDL_SCANCODE_UNKNOWN;
                Save();
                return Heard::Cleared;
            }
            BindKey(player, action, key);
            return Heard::Bound;
        }
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (event.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE) {
                said = "That button opens the menu.";
                return Heard::Refused;
            }
            BindPad(player, action, {event.gbutton.button, -1});
            return Heard::Bound;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
            // (the left stick, an arcade stick's lever as SDL reads many: it always moves the player, and a binding is a
            // button or a trigger, so a direction waiting is told it has it already; any other push is no answer.
            // recomp-common's bindings.h. Before, a lever pushed here was not heard at all.)
            const int stick = recomp::LeftStickAnswer(event.gaxis, m_table.table, action);
            if (stick > 0) {
                said = "The left stick moves " + std::string(ActionTitle(action)) +
                       " already. To make a lever the d-pad: the launcher's Controllers, Set up buttons.";
                return Heard::Already;
            }
            if (stick < 0) {
                said = "The left stick always moves the player and can't be given to an action: press a button.";
                return Heard::Refused;
            }
            if ((event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) &&
                event.gaxis.value > recomp::kTriggerPressed) {
                BindPad(player, action, {-1, event.gaxis.axis});
                return Heard::Bound;
            }
            return Heard::Nothing;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: return Heard::Cancelled;
        case SDL_EVENT_KEY_UP:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_WHEEL: return Heard::Nothing;
        default: taken = false; return Heard::Nothing;
        }
    }

    // The player's keys and buttons back to the usual layout (a key another player has then is his no more)
    void Reset(int player) {
        const Bindings usual = recomp::DefaultBindings(m_table.table);
        for (int action = 0; action < Actions(); action++) {
            m_bindings.pad[player][action] = usual.pad[player][action];
            m_bindings.key[player][action] = SDL_SCANCODE_UNKNOWN;
        }
        for (int action = 0; action < Actions(); action++) {
            if (usual.key[player][action] != SDL_SCANCODE_UNKNOWN) {
                BindKey(player, action, usual.key[player][action], false);
            }
        }
        Save();
    }

    static std::string KeyLabel(SDL_Scancode key) {
        const char *name = key == SDL_SCANCODE_UNKNOWN ? "" : SDL_GetScancodeName(key);
        return name && *name ? name : "no key";
    }
    static std::string PadLabel(PadInput input) {
        if (input.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) {
            return "LT";
        }
        if (input.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
            return "RT";
        }
        switch (input.button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return "A (bottom)";
        case SDL_GAMEPAD_BUTTON_EAST: return "B (right)";
        case SDL_GAMEPAD_BUTTON_WEST: return "X (left)";
        case SDL_GAMEPAD_BUTTON_NORTH: return "Y (top)";
        case SDL_GAMEPAD_BUTTON_BACK: return "Back";
        case SDL_GAMEPAD_BUTTON_START: return "Start";
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "Left stick click";
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "Right stick click";
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "LB";
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "RB";
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return "D-pad up";
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "D-pad down";
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "D-pad left";
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "D-pad right";
        case -1: return "no button";
        default: return recomp::PadText(input);
        }
    }

private:
    // A key is one player's only: the same player's action that had it takes this one's old key, another player's none
    void BindKey(int player, int action, SDL_Scancode key, bool save = true) {
        const SDL_Scancode old = m_bindings.key[player][action];
        for (int other = 0; other < Players(); other++) {
            for (int a = 0; a < Actions(); a++) {
                if (m_bindings.key[other][a] == key && (other != player || a != action)) {
                    m_bindings.key[other][a] = other == player ? old : SDL_SCANCODE_UNKNOWN;
                }
            }
        }
        m_bindings.key[player][action] = key;
        if (save) {
            Save();
        }
    }
    // A gamepad input another of the player's actions had takes this one's old input (each player's pad is his own)
    void BindPad(int player, int action, PadInput input) {
        const PadInput old = m_bindings.pad[player][action];
        for (int a = 0; a < Actions(); a++) {
            if (a != action && m_bindings.pad[player][a] == input) {
                m_bindings.pad[player][a] = old;
            }
        }
        m_bindings.pad[player][action] = input;
        Save();
    }
    // Every player's keys and buttons into settings.ini, as the launcher writes them
    void Save() const {
        if (m_settingsPath.empty()) {
            return;
        }
        recomp::Ini settings(m_settingsPath);
        settings.load();
        for (int player = 0; player < Players(); player++) {
            for (int action = 0; action < Actions(); action++) {
                const char *name = m_table.table.actions[action].name;
                settings.set(recomp::BindingSection(false, player), name, recomp::KeyText(m_bindings.key[player][action]));
                settings.set(recomp::BindingSection(true, player), name, recomp::PadText(m_bindings.pad[player][action]));
            }
        }
        settings.save();
    }

    Bindings &m_bindings;
    const BoundTable &m_table;
    std::string m_settingsPath;
};

} // namespace port
