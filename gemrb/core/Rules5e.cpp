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
#include <iterator>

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

	AttackOutcome ResolveAttack(int d20, int bonus, int armorClass, bool autoCritical)
	{
		int total = d20 + bonus;
		if (d20 == 20) return { total, AttackResult::Critical };
		if (d20 == 1) return { total, AttackResult::Miss };
		if (total < armorClass) return { total, AttackResult::Miss };
		return { total, autoCritical ? AttackResult::Critical : AttackResult::Hit };
	}

	bool HasMartialProficiency(MartialAccess access, bool light, bool finesse)
	{
		switch (access) {
			case MartialAccess::All:
				return true;
			case MartialAccess::Light:
				return light;
			case MartialAccess::FinesseOrLight:
				return light || finesse;
			default:
				return false;
		}
	}

	AttackModifiers ConditionModifiers(unsigned int attacker, unsigned int target, bool within5Feet)
	{
		constexpr unsigned int easyTarget = Blinded | Paralyzed | Petrified | Restrained | Stunned | Unconscious;
		constexpr unsigned int badAttacker = Blinded | Poisoned | Restrained | Prone | Grappled | Frightened;
		bool lying = target & (Prone | Unconscious);
		AttackModifiers modifiers;
		modifiers.advantage = (attacker & Invisible) || (target & easyTarget) || (lying && within5Feet);
		modifiers.disadvantage = (target & Invisible) || (attacker & badAttacker) || (lying && !within5Feet);
		modifiers.autoCritical = within5Feet && (target & (Paralyzed | Unconscious));
		return modifiers;
	}

	bool IsIncapacitated(unsigned int conditions)
	{
		return conditions & (Incapacitated | Paralyzed | Petrified | Stunned | Unconscious);
	}

	SaveModifiers ConditionSaveModifiers(unsigned int conditions, int ability)
	{
		constexpr int strength = 0;
		constexpr int dexterity = 1;
		bool helpless = conditions & (Paralyzed | Petrified | Stunned | Unconscious);
		SaveModifiers modifiers;
		modifiers.advantage = false;
		modifiers.disadvantage = ability == dexterity && (conditions & Restrained);
		modifiers.autoFailure = helpless && (ability == strength || ability == dexterity);
		return modifiers;
	}

	int ExhaustionPenalty(int level)
	{
		return 2 * level;
	}

	unsigned int ExhaustedWalkScale(unsigned int scale, int level)
	{
		constexpr int speed = 30;
		int left = speed - 5 * level;
		return left > 0 ? scale * speed / left : 0;
	}

	int InitiativeDelay(int first, int second, int bonus, bool advantage, bool disadvantage)
	{
		int die = SelectD20(first, second, disadvantage, advantage);
		return std::min(std::max(die - 1 - bonus, 0), 10);
	}

	int AttackOffset(int delay, int index, int attacks, int roundSize)
	{
		return std::min(roundSize * (10 * index + delay) / (10 * attacks), roundSize - 1);
	}

	SaveOutcome ResolveSave(int d20, int bonus, int dc)
	{
		int total = d20 + bonus;
		return { total, total >= dc };
	}

	int SaveDC(int proficiency, int abilityModifier)
	{
		return 8 + proficiency + abilityModifier;
	}

	int ArmorBase(int base, ArmorCategory category, int dexterityModifier)
	{
		switch (category) {
			case ArmorCategory::Light:
				return base + dexterityModifier;
			case ArmorCategory::Medium:
				return base + std::min(dexterityModifier, 2);
			case ArmorCategory::Heavy:
				return base;
			default:
				return 0;
		}
	}

	bool IsResistance(int value)
	{
		return value == Vulnerable || value == Mixed || value == Normal || value == Resistant || value == Immune;
	}

	int CombineResistances(int first, int second)
	{
		if (first == Immune || second == Immune) return Immune;
		bool resistant = first == Resistant || second == Resistant || first == Mixed || second == Mixed;
		bool vulnerable = first == Vulnerable || second == Vulnerable || first == Mixed || second == Mixed;
		if (resistant && vulnerable) return Mixed;
		if (resistant) return Resistant;
		return vulnerable ? Vulnerable : Normal;
	}

	static constexpr int resistanceCodes[] = { Normal, Resistant, Immune, Vulnerable, Mixed };

	int ResistanceFromCode(unsigned int code)
	{
		return code < std::size(resistanceCodes) ? resistanceCodes[code] : Normal;
	}

	unsigned int ResistanceToCode(int value)
	{
		const auto* found = std::find(std::begin(resistanceCodes), std::end(resistanceCodes), value);
		return found == std::end(resistanceCodes) ? 0 : static_cast<unsigned int>(found - std::begin(resistanceCodes));
	}

	int ApplyResistance(int damage, int resistance)
	{
		switch (resistance) {
			case Immune:
				return 0;
			case Resistant:
				return damage / 2;
			case Vulnerable:
				return damage * 2;
			case Mixed:
				return damage / 2 * 2;
			default:
				return damage;
		}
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

	bool IsBloodied(int hitPoints, int maximum)
	{
		return hitPoints * 2 <= maximum;
	}

	DeathSave ResolveDeathSave(int d20, int modifier)
	{
		if (d20 == 20) return { 0, 0, true };
		if (d20 == 1) return { 0, 2, false };
		if (d20 + modifier >= 10) return { 1, 0, false };
		return { 0, 1, false };
	}

	int FailuresFromDamage(bool critical)
	{
		return critical ? 2 : 1;
	}

	bool IsMassiveDamage(int hitPoints, int damage, int maximum)
	{
		return damage - std::max(hitPoints, 0) >= maximum;
	}

	bool ShieldHelps(int total, int armorClass, int bonus)
	{
		return total >= armorClass && total < armorClass + bonus;
	}

	bool WorthHitDie(int missing, int die, int constitution)
	{
		// both sides twice, the average is (die + 1) / 2
		return missing > 0 && 2 * missing >= die + 1 + 2 * constitution;
	}

	int HitDieHealing(int roll, int constitution)
	{
		return std::max(roll + constitution, 1);
	}

	int ConcentrationDC(int damage)
	{
		return std::min(std::max(damage / 2, 10), 30);
	}

	AbsorbedDamage AbsorbDamage(int temporary, int damage)
	{
		int absorbed = std::max(std::min(temporary, damage), 0);
		return { temporary - absorbed, damage - absorbed };
	}

	bool ReplacesTemporaryHP(int current, int added)
	{
		return added > current;
	}

	bool HitFrameReached(unsigned int previous, unsigned int current, unsigned int hitFrame)
	{
		if (current == hitFrame) return true;
		return previous < hitFrame && (current > hitFrame || current < previous);
	}

}

}
