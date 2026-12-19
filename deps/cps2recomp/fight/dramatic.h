// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps2recomp.
//
// The dramatic battle on the Alternative modes page, for the games whose board has one of its own (Alpha, Zero 2 Alpha,
// Alpha 3): two fighters against one at once, entered on the board with a code (buttons held at Start, a pair of
// characters, a level of the board's time release). Here a switch does what the code does: with it on, a game begun
// is the dramatic battle, as the code would have made it. The fight is the game's own; a game's sources set its own
// mark where the code would set it (each game's dramatic.cpp says where).
//
// Not while a mode of the toolkit's is on (training, the battle modes, the ball game, the tag team): those make
// their own matches.
#pragma once

#include "alternative.h"
#include "battle.h"
#include "court.h"
#include "game.h"
#include "session.h"

namespace cps2recomp::dramatic {

constexpr const char *kFeature = "dramatic_battle";

// The switch, on the Alternative modes page; `help` says what this game's dramatic battle is
inline void Register(const char *help) {
    TheGame().features.push_back({kFeature, modes::kModes, "Dramatic battle", help, kFeatureMatch | kFeatureOwn});
}

// A game begun now is to be the dramatic battle
inline bool Wanted() {
    return FeatureOn(kFeature) && !session::InSession() && !BattleMode() && !court::On() && !modes::AttractMode();
}

} // namespace cps2recomp::dramatic
