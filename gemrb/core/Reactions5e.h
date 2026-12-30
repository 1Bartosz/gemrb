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

// 5e reactions and what provokes them: opportunity attacks, Disengage and the Shield spell.
// Reactions are automatic, there is no time to ask the player.
// The design is in docs/FIELDS-5E.md of the IWD 5e project.

#ifndef REACTIONS5E_H
#define REACTIONS5E_H

#include "exports.h"

#include <vector>

namespace GemRB {

class Actor;

namespace Combat5e {

	// not saved
	struct MovementState {
		bool ordered = false; // the last order came from the player, not from a script
		bool disengageNext = false; // waits for a free action
	};

	// enemies that can hit the actor with a melee weapon, before it takes a step
	std::vector<Actor*> FindThreats(const Actor& mover);
	// after the step; who lost the mover out of reach attacks, unless it disengages
	void LeaveReach(Actor& mover, const std::vector<Actor*>& threats);

	// for the player: takes the action or waits for the next one; again to cancel the waiting
	GEM_EXPORT void OrderDisengage(Actor& actor);
	// called on every tick
	void UpdateDisengage(Actor& actor);

	// for an attack roll that just hits: the new bonus to armor class, 0 without the spell
	int ReactWithShield(Actor& target, int total, int armorClass);
	// the effect of the spell
	GEM_EXPORT void RaiseShield(Actor& actor, int bonus);

}

}

#endif
