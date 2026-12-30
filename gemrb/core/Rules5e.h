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

	// the ones that change d20 rolls or what an actor can do
	enum Condition : unsigned int {
		Blinded = 1,
		Invisible = 2, // to the other side of the attack
		Paralyzed = 4,
		Petrified = 8,
		Poisoned = 16,
		Restrained = 32,
		Stunned = 64,
		Unconscious = 128, // includes prone
		Prone = 256,
		Grappled = 512, // for an attacker: not by the target
		Frightened = 1024, // for an attacker: the source is in sight
		Charmed = 2048,
		Incapacitated = 4096
	};

	// the condition itself or one that includes it
	GEM_EXPORT bool IsIncapacitated(unsigned int conditions);

	struct AttackModifiers {
		bool advantage;
		bool disadvantage;
		bool autoCritical;
	};

	GEM_EXPORT AttackModifiers ConditionModifiers(unsigned int attacker, unsigned int target, bool within5Feet);

	struct SaveModifiers {
		bool advantage;
		bool disadvantage;
		bool autoFailure;
	};

	// ability: 0-5 = str, dex, con, int, wis, cha
	GEM_EXPORT SaveModifiers ConditionSaveModifiers(unsigned int conditions, int ability);

	// hit dice of a short rest: worth it if the average roll is not wasted
	GEM_EXPORT bool WorthHitDie(int missing, int die, int constitution);
	GEM_EXPORT int HitDieHealing(int roll, int constitution);

	GEM_EXPORT bool IsBloodied(int hitPoints, int maximum);

	struct DeathSave {
		int successes;
		int failures;
		bool recovers; // with 1 hit point
	};

	// modifier: exhaustion, the only thing that changes this roll
	GEM_EXPORT DeathSave ResolveDeathSave(int d20, int modifier);
	// three of them stabilize or kill
	constexpr int DEATH_SAVES = 3;
	GEM_EXPORT int FailuresFromDamage(bool critical);
	// damage that is left after losing the last hit point
	GEM_EXPORT bool IsMassiveDamage(int hitPoints, int damage, int maximum);

	// worth a reaction: the bonus turns the hit into a miss
	GEM_EXPORT bool ShieldHelps(int total, int armorClass, int bonus);

	// exhaustion has the levels 0-6
	constexpr int DeadlyExhaustion = 6;
	// subtracted from every d20 roll
	GEM_EXPORT int ExhaustionPenalty(int level);
	// time per distance; the engine has no speed in feet, so everybody counts as 30 feet per round
	GEM_EXPORT unsigned int ExhaustedWalkScale(unsigned int scale, int level);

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
	// the 4 bits that creatures have for the damage types that IE does not know
	GEM_EXPORT int ResistanceFromCode(unsigned int code);
	GEM_EXPORT unsigned int ResistanceToCode(int value);
	// other values than the ones above change nothing
	GEM_EXPORT int ApplyResistance(int damage, int resistance);

	// finesse uses the better ability, otherwise the weapon decides: melee and thrown ones set strength
	GEM_EXPORT bool AttackUsesDexterity(int strength, int dexterity, bool strengthWeapon, bool finesse);

	GEM_EXPORT int DamageDiceCount(int count, bool critical);
	GEM_EXPORT int DamageTotal(int dice, int bonus);

	// constitution save after damage; the damage counts before temporary hit points
	GEM_EXPORT int ConcentrationDC(int damage);

	struct AbsorbedDamage {
		int temporary; // hit points that are left
		int damage; // for the real hit points
	};

	GEM_EXPORT AbsorbedDamage AbsorbDamage(int temporary, int damage);
	// true if new temporary hit points replace the old ones, they never add up
	GEM_EXPORT bool ReplacesTemporaryHP(int current, int added);

	// the animation follows the clock and can skip the frame of the blow, or even start again
	GEM_EXPORT bool HitFrameReached(unsigned int previous, unsigned int current, unsigned int hitFrame);

}

}

#endif
