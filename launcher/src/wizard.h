// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps2recomp.
//
// The setup wizard of the launcher fork: ROM, CRC32 control, build. It runs before the shared launcher opens when
// the internal ROM (rom/puzzle_fighter) or the game program is missing, or when --wizard is given.
#pragma once

namespace spf2t_wizard {

// True when the internal ROM and the game program are beside the launcher
bool ready();

// The wizard window. 0: finished (the launcher can open); 1: closed without finishing
int run();

}  // namespace spf2t_wizard
