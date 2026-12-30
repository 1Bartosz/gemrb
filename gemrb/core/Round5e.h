/* GemRB - Infinity Engine Emulator
 * Copyright (C) 2026 The GemRB Project
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 *
 *
 */

// The 5e round of one actor: its clock, initiative and what was already used in it.
// Nothing here is saved, after loading everybody starts a new round.

#ifndef ROUND5E_H
#define ROUND5E_H

#include "exports.h"
#include "ie_types.h"

namespace GemRB {

class Actor;

namespace Combat5e {

	// what an actor has once per round, bits of RoundState::used
	enum OncePerRound : unsigned int {
		Action = 1,
		BonusAction = 2,
		Reaction = 4
	};

	struct RoundState {
		ieDword start = 0; // game time, 0: no round is running
		int delay = 0; // from initiative, in tenths of a round
		unsigned int used = 0; // OncePerRound
		bool attacking = false; // the action is an attack, the rest of its attacks may follow
		bool attacksReady = false; // the number of attacks was calculated
		bool disengaged = false; // leaves the reach of enemies without opportunity attacks
		int shield = 0; // bonus to armor class from the reaction spell
	};

	// starts the first round or the next one if it is time
	GEM_EXPORT void EnsureRound(Actor& actor);
	// called on every tick: in combat the rounds follow each other, otherwise the clock stops
	void UpdateRound(Actor& actor);

	OncePerRound SpellCost(const ResRef& spell);
	OncePerRound ItemCost(const ResRef& item);
	bool IsAvailable(Actor& actor, OncePerRound what);
	void Use(Actor& actor, OncePerRound what, const char* kind);
	void WarnUnconvertedSpell(const Actor& actor, const ResRef& spell);

	// true once per round, when the attacks have to be counted again
	bool NeedsAttackCount(Actor& actor);
	bool CanAttack(Actor& actor);
	void UseAttack(Actor& actor);
	// the game time of an attack, the first one has index 0
	ieDword FirstAttackTime(const Actor& actor, int attacks);
	ieDword NextAttackTime(const Actor& actor, int index, int attacks);

	// ticks until a spell that is being started now takes effect
	int CastingDelay(Actor& actor, const ResRef& spell);

}

}

#endif
