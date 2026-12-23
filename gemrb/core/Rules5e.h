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

	// autoCritical: any hit is a critical one (paralyzed or unconscious target within 5 feet)
	GEM_EXPORT AttackOutcome ResolveAttack(int d20, int bonus, int armorClass, bool autoCritical = false);

	// which martial weapons a class is proficient with
	enum class MartialAccess {
		None,
		All,
		Light,
		FinesseOrLight
	};

	GEM_EXPORT bool HasMartialProficiency(MartialAccess access, bool light, bool finesse);

	// only the conditions that change attack rolls
	enum Condition : unsigned int {
		Blinded = 1,
		Invisible = 2, // to the other side of the attack
		Paralyzed = 4,
		Petrified = 8,
		Poisoned = 16,
		Restrained = 32,
		Stunned = 64,
		Unconscious = 128
	};

	struct AttackModifiers {
		bool advantage;
		bool disadvantage;
		bool autoCritical;
	};

	GEM_EXPORT AttackModifiers ConditionModifiers(unsigned int attacker, unsigned int target, bool within5Feet);

	// tenths of a round until the first attack or spell, 0-10; the lower die is the better one
	GEM_EXPORT int InitiativeDelay(int first, int second, int bonus, bool advantage, bool disadvantage);
	// ticks from the start of the round, the attacks are spread evenly and never leave the round
	GEM_EXPORT int AttackOffset(int delay, int index, int attacks, int roundSize);

	struct SaveOutcome {
		int total;
		bool success;
	};

	// natural 1 and 20 are nothing special here
	GEM_EXPORT SaveOutcome ResolveSave(int d20, int bonus, int dc);
	GEM_EXPORT int SaveDC(int proficiency, int abilityModifier);

	enum class ArmorCategory {
		None,
		Light,
		Medium,
		Heavy
	};

	// armor and natural armor do not add up, the better one counts
	GEM_EXPORT int ArmorBase(int base, ArmorCategory category, int dexterityModifier);

	// one number per damage type; Mixed is resistance and vulnerability at once
	enum Resistance {
		Vulnerable = -100,
		Mixed = -50,
		Normal = 0,
		Resistant = 50,
		Immune = 100
	};

	GEM_EXPORT bool IsResistance(int value);
	// sources do not add up; the order does not matter
	GEM_EXPORT int CombineResistances(int first, int second);
	// other values than the ones above change nothing
	GEM_EXPORT int ApplyResistance(int damage, int resistance);

	// finesse uses the better ability, otherwise the weapon decides: melee and thrown ones set strength
	GEM_EXPORT bool AttackUsesDexterity(int strength, int dexterity, bool strengthWeapon, bool finesse);

	GEM_EXPORT int DamageDiceCount(int count, bool critical);
	GEM_EXPORT int DamageTotal(int dice, int bonus);

	// the animation follows the clock and can skip the frame of the blow, or even start again
	GEM_EXPORT bool HitFrameReached(unsigned int previous, unsigned int current, unsigned int hitFrame);

}

}

#endif
