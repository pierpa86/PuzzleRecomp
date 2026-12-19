// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps2recomp.
//
// The setup wizard of the launcher fork: ROM, CRC32 control, build. It runs before the shared launcher opens when
// the internal ROM (rom/puzzle_fighter) or the game program is missing, or when --wizard is given.
#pragma once

#include <string>

namespace spf2t_wizard {

// True when the internal ROM and the game program are beside the launcher
bool ready();

// The wizard window. 0: finished (the launcher can open); 1: closed without finishing
int run();

// The setup step RecompLauncher runs without a window: checks the ROM set passed with --game (or the one already
// installed), installs it and the included game, and prints progress lines. 0: ready
int prepare(const std::string& game);

// Installs the ROM set passed on the command line (--game PATH) into the game's folder. False: error says why
bool install(const std::string& game, std::string& error);

}  // namespace spf2t_wizard
