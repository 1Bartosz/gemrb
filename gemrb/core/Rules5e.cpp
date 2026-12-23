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

#include "Rules5e.h"

#include <algorithm>

namespace GemRB {

namespace Rules5e {

	int AbilityModifier(int score)
	{
		// round down also below 10
		return score >= 10 ? (score - 10) / 2 : (score - 11) / 2;
	}

	int ProficiencyBonus(int level)
	{
		return 2 + (std::max(level, 1) - 1) / 4;
	}

	int SelectD20(int first, int second, bool advantage, bool disadvantage)
	{
		if (advantage == disadvantage) return first;
		return advantage ? std::max(first, second) : std::min(first, second);
	}

	AttackOutcome ResolveAttack(int d20, int bonus, int armorClass)
	{
		int total = d20 + bonus;
		if (d20 == 20) return { total, AttackResult::Critical };
		if (d20 == 1) return { total, AttackResult::Miss };
		return { total, total >= armorClass ? AttackResult::Hit : AttackResult::Miss };
	}

	bool AttackUsesDexterity(int strength, int dexterity, bool strengthWeapon, bool finesse)
	{
		if (finesse) return AbilityModifier(dexterity) > AbilityModifier(strength);
		return !strengthWeapon;
	}

	int DamageDiceCount(int count, bool critical)
	{
		return critical ? count * 2 : count;
	}

	int DamageTotal(int dice, int bonus)
	{
		return std::max(dice + bonus, 0);
	}

}

}
