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

// 5e combat between actors: collects the inputs from their stats and items, rolls and logs.
// The rules themselves are in Rules5e, the data fields in docs/FIELDS-5E.md of the IWD 5e project.

#ifndef COMBAT5E_H
#define COMBAT5E_H

#include "Conditions5e.h"
#include "Rules5e.h"

#include "Resource.h"
#include "Strings/String.h"

namespace GemRB {

class Actor;
struct Effect;
struct WeaponInfo;

namespace Combat5e {

	struct Attack {
		Rules5e::AttackResult result;
		int damage;
	};

	bool Enabled();
	int ProficiencyBonus(const Actor& actor);
	// of the class of a party member
	int HitDie(const Actor& actor);
	// feet; the ranges of the game's melee weapons only say how close to stand
	int MeleeReach(const WeaponInfo& weapon);
	// kind: for the log; the target may react
	Attack RollAttack(const Actor& attacker, const WeaponInfo& weapon, Actor& target, const char* kind = "weapon");

	// caster: null for traps; a fixed bonus replaces ability and proficiency
	GEM_EXPORT Rules5e::AttackResult RollSpellAttack(const Actor* caster, Actor& target, const ResRef& spell, bool melee, int fixedBonus);

	// how much the best worn armor or armor spell adds to natural armor class and dexterity
	int ArmorBonus(const Actor& actor);

	// ability: 0-5 = wis, dex, con, int, str, cha, the bits of the saving throw type
	constexpr unsigned int SaveCount = 6;
	struct SaveDice {
		int first;
		int second; // for advantage and disadvantage
	};
	GEM_EXPORT int EffectDC(const Actor& actor, const Effect* fx);
	bool RollSave(const Actor& actor, unsigned int ability, const SaveDice& dice, int dc, bool display, bool advantage = false);
	// advantage on saves against magic
	bool ResistsMagic(const Actor& actor, const Effect* fx);

	// thunder, necrotic, radiant and psychic: IE has neither names nor resistances for them
	GEM_EXPORT bool IsNewDamageType(int damageType);
	String DamageTypeName(int damageType);
	int GetResistance(const Actor& actor, int damageType);
	// a source of resistance, only until the next refresh of the stats
	GEM_EXPORT void AddResistance(Actor& actor, int damageType, int resistance);

	bool IsResistanceStat(unsigned int stat);
	int CombineResistances(int current, int added);
	int ApplyResistance(const Actor& target, int damageType, int damage, int resistance);

}

}

#endif
