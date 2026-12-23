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

#include "Combat5e.h"

#include "ie_stats.h"

#include "DisplayMessage.h"
#include "Effect.h"
#include "EffectQueue.h"
#include "Game.h"
#include "Interface.h"
#include "Item.h"

#include "GUI/GameControl.h"
#include "Logging/Logging.h"
#include "Scriptable/Actor.h"

#include <algorithm>
#include <cassert>
#include <cstdlib>

namespace GemRB {

namespace Combat5e {

	// CRE V9.0 bytes that the original games leave empty, 0 means an unconverted creature
	static constexpr unsigned int IE_PROFICIENCYBONUS5E = 104;
	static constexpr unsigned int IE_SAVEPROFICIENCIES5E = 105; // bits 0-5: str, dex, con, int, wis, cha
	static constexpr unsigned int IE_CASTINGABILITY5E = 106; // 0: none, 1-6 in the same order
	static constexpr unsigned int IE_SAVEBONUSCHA5E = IE_ANIMATION_ONLY_HASTE;

	static constexpr unsigned int abilityStats[] = { IE_STR, IE_DEX, IE_CON, IE_INT, IE_WIS, IE_CHR };
	static const char* const abilityNames[] = { "str", "dex", "con", "int", "wis", "cha" };

	static const struct {
		unsigned int ability; // index of the arrays above
		unsigned int bonusStat;
	} saves[SaveCount] = {
		{ 4, IE_SAVEVSSPELL },
		{ 1, IE_SAVEVSBREATH },
		{ 2, IE_SAVEVSDEATH },
		{ 3, IE_SAVEVSWANDS },
		{ 0, IE_SAVEVSPOLY },
		{ 5, IE_SAVEBONUSCHA5E }
	};

	// armor class effect: base value; the armor category is in the high word of the type
	static constexpr ieDword AC_TYPE_BASE = 16;
	// lowest fixed DC of an effect; 0 means the DC of the caster
	static constexpr int MIN_FIXED_DC = 8;

	// ITM extended header flags
	static constexpr ieDword ITEM_REACH5E = 1 << 23;
	static constexpr ieDword ITEM_CONVERTED5E = 0x80000000;

	// all texts of the message window
	static const struct {
		const char16_t* attack = u"Attack:";
		const char16_t* miss = u"miss";
		const char16_t* hit = u"hit";
		const char16_t* critical = u"critical hit";
		const char16_t* advantage = u"advantage";
		const char16_t* disadvantage = u"disadvantage";
		const char16_t* save = u"save:";
		const char16_t* success = u"success";
		const char16_t* failure = u"failure";
		const char16_t* abilities[6] = { u"Strength", u"Dexterity", u"Constitution", u"Intelligence", u"Wisdom", u"Charisma" };
	} texts;

	static int Stat(const Actor& actor, unsigned int stat)
	{
		return static_cast<int>(actor.GetStat(stat));
	}

	bool Enabled()
	{
		return core->HasFeature(GFFlags::RULES_5E);
	}

	int ProficiencyBonus(const Actor& actor)
	{
		if (actor.InParty) return Rules5e::ProficiencyBonus(static_cast<int>(actor.GetXPLevel(true)));

		int bonus = Stat(actor, IE_PROFICIENCYBONUS5E);
		if (!bonus) {
			Log(COMBAT, "5e", "warn actor={} reason=creature-not-converted", actor.GetGlobalID());
		}
		return bonus;
	}

	// a d20 roll with everything the log needs
	struct D20Roll {
		int result;
		int first;
		int second; // 0 if there was only one die
		int advantage; // 1, 0 or -1
	};

	static D20Roll RollD20(bool advantage, bool disadvantage)
	{
		D20Roll roll {};
		roll.advantage = int(advantage) - int(disadvantage);
		roll.first = core->Roll(1, 20, 0);
		if (roll.advantage) roll.second = core->Roll(1, 20, 0);
		roll.result = Rules5e::SelectD20(roll.first, roll.second, advantage, disadvantage);
		return roll;
	}

	static bool WantFeedback(int type)
	{
		return core->HasFeedback(type) && !core->GetGameControl()->InDialog();
	}

	// 14 + 5 = 19
	static String FormatSum(int d20, int total)
	{
		int bonus = total - d20;
		return fmt::format(u"{} {} {} = {}", d20, bonus < 0 ? u"-" : u"+", std::abs(bonus), total);
	}

	static void DisplayAttack(const Actor& attacker, const D20Roll& roll, int total, int armorClass, Rules5e::AttackResult result)
	{
		if (!WantFeedback(FT_TOHIT)) return;

		const char16_t* outcome = texts.miss;
		if (result == Rules5e::AttackResult::Hit) outcome = texts.hit;
		if (result == Rules5e::AttackResult::Critical) outcome = texts.critical;
		String dice;
		if (roll.advantage) {
			dice = fmt::format(u" ({} {}, {})", roll.advantage > 0 ? texts.advantage : texts.disadvantage, roll.first, roll.second);
		}
		String message = fmt::format(u"{}{} {} vs AC {}: {}", texts.attack, dice, FormatSum(roll.result, total), armorClass, outcome);
		displaymsg->DisplayStringName(std::move(message), GUIColors::WHITE, &attacker);
	}

	static unsigned int GetConditions(const Actor& actor, const Actor& other)
	{
		unsigned int conditions = 0;
		ieDword state = actor.GetStat(IE_STATE_ID);
		if (state & STATE_BLIND) conditions |= Rules5e::Blinded;
		if (state & STATE_POISONED) conditions |= Rules5e::Poisoned;
		if (state & (STATE_PETRIFIED | STATE_FROZEN)) conditions |= Rules5e::Petrified;
		if (actor.IsInvisibleTo(&other, 3)) conditions |= Rules5e::Invisible;

		// these overlap: stun, web and hold all set IE_HELD, sleep and web also STATE_HELPLESS
		if (state & STATE_SLEEP) {
			conditions |= Rules5e::Unconscious;
		} else if (state & STATE_STUNNED) {
			conditions |= Rules5e::Stunned;
		} else if (actor.GetStat(IE_WEB) || actor.GetStat(IE_ENTANGLE)) {
			conditions |= Rules5e::Restrained;
		} else if (actor.GetStat(IE_HELD) || state & STATE_HELPLESS) {
			conditions |= Rules5e::Paralyzed;
		}
		return conditions;
	}

	static bool Within5Feet(const Actor& attacker, const WeaponInfo& weapon, const Actor& target)
	{
		if (!(weapon.wflags & WEAPON_RANGED) && !(weapon.extHeader->RechargeFlags & ITEM_REACH5E)) return true;
		return WithinPersonalRange(&attacker, &target, 5);
	}

	// the best base armor class of worn armor and spells, 0 without any
	static int BestArmor(const Actor& actor, int dexterityModifier, bool& unconverted)
	{
		static EffectRef fx_armor_ref = { "ACVsDamageTypeModifier", -1 };
		static EffectRef fx_armor2_ref = { "ACVsDamageTypeModifier2", -1 };
		const ieDword opcode = EffectQueue::ResolveEffect(fx_armor_ref);
		const ieDword opcode2 = EffectQueue::ResolveEffect(fx_armor2_ref);

		int best = 0;
		auto iter = actor.fxqueue.GetFirstEffect();
		while (const Effect* fx = actor.fxqueue.GetNextEffect(iter)) {
			if (fx->Opcode != opcode && fx->Opcode != opcode2) continue;
			if ((fx->Parameter2 & 0xffff) != AC_TYPE_BASE) continue;
			// the pending and expired ones do not count
			if (fx->TimingMode >= FX_DURATION_DELAY_LIMITED && fx->TimingMode <= FX_DURATION_AFTER_EXPIRES) continue;
			if (fx->TimingMode == FX_DURATION_JUST_EXPIRED) continue;

			auto category = Rules5e::ArmorCategory(fx->Parameter2 >> 16);
			if (category == Rules5e::ArmorCategory::None) unconverted = true;
			best = std::max(best, Rules5e::ArmorBase(static_cast<int>(fx->Parameter1), category, dexterityModifier));
		}
		return best;
	}

	int ArmorBonus(const Actor& actor)
	{
		bool unconverted = false;
		int dexterity = Rules5e::AbilityModifier(Stat(actor, IE_DEX));
		int best = BestArmor(actor, dexterity, unconverted);
		return std::max(best - actor.AC.GetNatural() - dexterity, 0);
	}

	Attack RollAttack(const Actor& attacker, const WeaponInfo& weapon, const Actor& target)
	{
		const ITMExtHeader& header = *weapon.extHeader;
		if (!(header.RechargeFlags & ITEM_CONVERTED5E)) {
			Log(COMBAT, "5e", "warn actor={} reason=weapon-not-converted item={}", attacker.GetGlobalID(), weapon.item->Name);
		}
		bool unconvertedArmor = false;
		BestArmor(target, 0, unconvertedArmor);
		if (unconvertedArmor) {
			Log(COMBAT, "5e", "warn actor={} reason=armor-not-converted", target.GetGlobalID());
		}

		int strength = Stat(attacker, IE_STR);
		int dexterity = Stat(attacker, IE_DEX);
		bool useDexterity = Rules5e::AttackUsesDexterity(strength, dexterity, weapon.wflags & WEAPON_USESTRENGTH, weapon.wflags & WEAPON_FINESSE);
		int ability = Rules5e::AbilityModifier(useDexterity ? dexterity : strength);

		int proficiency = ProficiencyBonus(attacker);
		int item = static_cast<ieWordSigned>(header.THAC0Bonus) + weapon.launcherTHAC0Bonus;
		// the base of party members comes from the adnd class tables
		int other = (attacker.InParty ? 0 : attacker.ToHit.GetBase()) + attacker.ToHit.GetFxBonus() + Stat(attacker, IE_HITBONUS);
		int bonus = ability + proficiency + item + other;
		int armorClass = target.AC.GetTotal();

		unsigned int attackerConditions = GetConditions(attacker, target);
		unsigned int targetConditions = GetConditions(target, attacker);
		Rules5e::AttackModifiers modifiers = Rules5e::ConditionModifiers(attackerConditions, targetConditions, Within5Feet(attacker, weapon, target));
		D20Roll roll = RollD20(modifiers.advantage, modifiers.disadvantage);
		Rules5e::AttackOutcome outcome = Rules5e::ResolveAttack(roll.result, bonus, armorClass, modifiers.autoCritical);
		int total = outcome.total;
		Rules5e::AttackResult result = outcome.result;
		// a critical hit becomes a normal one
		bool averted = target.inventory.ProvidesCriticalAversion();
		if (averted && result == Rules5e::AttackResult::Critical) result = Rules5e::AttackResult::Hit;

		const char* resultName = "miss";
		if (result == Rules5e::AttackResult::Hit) resultName = "hit";
		if (result == Rules5e::AttackResult::Critical) resultName = "crit";
		Log(COMBAT, "5e", "attack actor={} target={} d20={} adv={} first={} second={} ability={} prof={} item={} other={} total={} ac={} autocrit={} averted={} result={}",
		    attacker.GetGlobalID(), target.GetGlobalID(), roll.result, roll.advantage, roll.first, roll.second,
		    ability, proficiency, item, other, total, armorClass, int(modifiers.autoCritical), int(averted), resultName);
		DisplayAttack(attacker, roll, total, armorClass, result);
		if (result == Rules5e::AttackResult::Miss) return { result, 0 };

		int count = Rules5e::DamageDiceCount(header.DiceThrown, result == Rules5e::AttackResult::Critical);
		int dice = core->Roll(count, header.DiceSides, 0);
		int itemDamage = header.DamageBonus + weapon.launcherDmgBonus;
		int otherDamage = Stat(attacker, IE_DAMAGEBONUS);
		int damage = Rules5e::DamageTotal(dice, ability + itemDamage + otherDamage);
		Log(COMBAT, "5e", "damage actor={} target={} count={} sides={} dice={} ability={} item={} other={} total={}",
		    attacker.GetGlobalID(), target.GetGlobalID(), count, header.DiceSides, dice, ability, itemDamage, otherDamage, damage);
		return { result, damage };
	}

	static int EffectDC(const Actor& actor, const Effect* fx)
	{
		int fixed = fx ? static_cast<int>(fx->SavingThrowBonus) : 0;
		if (fixed >= MIN_FIXED_DC) return fixed;
		if (fixed) {
			Log(COMBAT, "5e", "warn actor={} reason=save-not-converted source={}", actor.GetGlobalID(), fx->SourceRef);
		}

		const Actor* caster = fx ? core->GetGame()->GetActorByGlobalID(fx->CasterID) : nullptr;
		int ability = caster ? Stat(*caster, IE_CASTINGABILITY5E) : 0;
		if (ability < 1 || ability > 6) {
			Log(COMBAT, "5e", "warn actor={} reason=no-casting-ability", caster ? caster->GetGlobalID() : 0);
			return Rules5e::SaveDC(caster ? ProficiencyBonus(*caster) : 0, 0);
		}
		return Rules5e::SaveDC(ProficiencyBonus(*caster), Rules5e::AbilityModifier(Stat(*caster, abilityStats[ability - 1])));
	}

	bool RollSave(const Actor& actor, unsigned int type, int d20, const Effect* fx, bool display)
	{
		assert(type < SaveCount);
		unsigned int index = saves[type].ability;
		unsigned int bonusStat = saves[type].bonusStat;

		int ability = Rules5e::AbilityModifier(Stat(actor, abilityStats[index]));
		bool proficient = Stat(actor, IE_SAVEPROFICIENCIES5E) & (1 << index);
		int proficiency = proficient ? ProficiencyBonus(actor) : 0;
		int other = Stat(actor, bonusStat);
		// the base of party members comes from the adnd class tables
		if (actor.InParty) other -= static_cast<int>(actor.GetBase(bonusStat));
		int dc = EffectDC(actor, fx);

		Rules5e::SaveOutcome outcome = Rules5e::ResolveSave(d20, ability + proficiency + other, dc);
		Log(COMBAT, "5e", "save actor={} type={} d20={} adv=0 ability={} prof={} other={} total={} dc={} result={}",
		    actor.GetGlobalID(), abilityNames[index], d20, ability, proficiency, other, outcome.total, dc, outcome.success ? "success" : "fail");
		if (display && WantFeedback(FT_COMBAT)) {
			String message = fmt::format(u"{} {} {} vs DC {}: {}", texts.abilities[index], texts.save, FormatSum(d20, outcome.total),
						     dc, outcome.success ? texts.success : texts.failure);
			displaymsg->DisplayStringName(std::move(message), GUIColors::WHITE, &actor);
		}
		return outcome.success;
	}

	bool IsResistanceStat(unsigned int stat)
	{
		switch (stat) {
			case IE_RESISTFIRE:
			case IE_RESISTCOLD:
			case IE_RESISTELECTRICITY:
			case IE_RESISTACID:
			case IE_RESISTMAGICFIRE:
			case IE_RESISTMAGICCOLD:
			case IE_RESISTSLASHING:
			case IE_RESISTCRUSHING:
			case IE_RESISTPIERCING:
			case IE_RESISTMISSILE:
			case IE_MAGICDAMAGERESISTANCE:
			case IE_RESISTPOISON:
				return true;
			default:
				return false;
		}
	}

	int CombineResistances(int current, int added)
	{
		// keep a value without conversion if it is the only one, so the damage roll can warn about it
		if (!Rules5e::IsResistance(added)) return current ? current : added;
		if (!Rules5e::IsResistance(current)) return added ? added : current;
		return Rules5e::CombineResistances(current, added);
	}

	int ApplyResistance(const Actor& target, int damageType, int damage, int resistance)
	{
		if (!Rules5e::IsResistance(resistance)) {
			Log(COMBAT, "5e", "warn actor={} reason=resistance-not-converted value={}", target.GetGlobalID(), resistance);
		}
		int result = Rules5e::ApplyResistance(damage, resistance);
		Log(COMBAT, "5e", "taken target={} type={} before={} resist={} after={}", target.GetGlobalID(), damageType, damage, resistance, result);
		return result;
	}

}

}
