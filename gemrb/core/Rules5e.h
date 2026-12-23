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

// D&D 5e rules as pure functions: dice results come in as arguments, nothing is rolled here

#ifndef RULES5E_H
#define RULES5E_H

#include "exports.h"

namespace GemRB {

namespace Rules5e {

	enum class AttackResult {
		Miss,
		Hit,
		Critical
	};

	struct AttackOutcome {
		int total;
		AttackResult result;
	};

	GEM_EXPORT int AbilityModifier(int score);
	GEM_EXPORT int ProficiencyBonus(int level);

	// the die that counts; advantage and disadvantage cancel each other out
	GEM_EXPORT int SelectD20(int first, int second, bool advantage, bool disadvantage);

	GEM_EXPORT AttackOutcome ResolveAttack(int d20, int bonus, int armorClass);

	// finesse uses the better ability, otherwise the weapon decides: melee and thrown ones set strength
	GEM_EXPORT bool AttackUsesDexterity(int strength, int dexterity, bool strengthWeapon, bool finesse);

	GEM_EXPORT int DamageDiceCount(int count, bool critical);
	GEM_EXPORT int DamageTotal(int dice, int bonus);

}

}

#endif
