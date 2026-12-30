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

#include "damages.h"
#include "ie_stats.h"

#include "DisplayMessage.h"
#include "Effect.h"
#include "EffectQueue.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Item.h"

#include "GUI/GameControl.h"
#include "Logging/Logging.h"
#include "Scriptable/Actor.h"

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <iterator>
#include <map>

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
	static constexpr ieDword ITEM_MARTIAL5E = 1 << 18;
	static constexpr ieDword ITEM_LIGHT5E = 1 << 19;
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
		const char16_t* autoFailure = u"automatic failure";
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

	// a row of 5eclass.2da, written by the data pipeline
	struct ClassProficiencies {
		bool known = false;
		unsigned int saves = 0; // the bits of IE_SAVEPROFICIENCIES5E
		int castingAbility = 0; // the values of IE_CASTINGABILITY5E
		bool simpleWeapons = false;
		Rules5e::MartialAccess martialWeapons = Rules5e::MartialAccess::None;
		int hitDie = 8;
	};

	static ClassProficiencies LoadClassProficiencies(const std::string& className)
	{
		ClassProficiencies result;
		AutoTable table = gamedata->LoadTable("5eclass", true);
		if (!table) return result;
		auto row = table->GetRowIndex(className);
		if (row == TableMgr::npos) return result;

		result.known = true;
		result.saves = table->QueryFieldUnsigned<unsigned int>(row, table->GetColumnIndex("SAVES"));
		result.castingAbility = table->QueryFieldSigned<int>(row, table->GetColumnIndex("CASTING"));
		result.hitDie = table->QueryFieldSigned<int>(row, table->GetColumnIndex("HITDIE"));
		result.simpleWeapons = table->QueryFieldSigned<int>(row, table->GetColumnIndex("SIMPLE")) != 0;
		result.martialWeapons = Rules5e::MartialAccess(table->QueryFieldSigned<int>(row, table->GetColumnIndex("MARTIAL")));
		return result;
	}

	// only for party members, the others have everything in their files
	static const ClassProficiencies& GetClassProficiencies(const Actor& actor)
	{
		static std::map<ieDword, ClassProficiencies> cache;

		ieDword classID = actor.GetActiveClass();
		auto entry = cache.find(classID);
		if (entry == cache.end()) {
			entry = cache.emplace(classID, LoadClassProficiencies(actor.GetClassName(classID))).first;
		}
		if (!entry->second.known) {
			Log(COMBAT, "5e", "warn actor={} reason=class-not-converted class={}", actor.GetGlobalID(), classID);
		}
		return entry->second;
	}

	int HitDie(const Actor& actor)
	{
		return GetClassProficiencies(actor).hitDie;
	}

	// weaponFlags: of the weapon itself, for ammunition of its launcher
	static int WeaponProficiency(const Actor& actor, ieDword weaponFlags, bool finesse)
	{
		if (actor.InParty) {
			const ClassProficiencies& known = GetClassProficiencies(actor);
			bool proficient = weaponFlags & ITEM_MARTIAL5E ? Rules5e::HasMartialProficiency(known.martialWeapons, weaponFlags & ITEM_LIGHT5E, finesse) : known.simpleWeapons;
			if (!proficient) return 0;
		}
		return ProficiencyBonus(actor);
	}

	static bool HasSaveProficiency(const Actor& actor, unsigned int ability)
	{
		unsigned int saves = Stat(actor, IE_SAVEPROFICIENCIES5E);
		if (actor.InParty) saves |= GetClassProficiencies(actor).saves;
		return saves & (1 << ability);
	}

	static int GetCastingAbility(const Actor& actor)
	{
		int ability = Stat(actor, IE_CASTINGABILITY5E);
		if (!ability && actor.InParty) ability = GetClassProficiencies(actor).castingAbility;
		return ability;
	}

	// a d20 roll with everything the log needs
	struct D20Roll {
		int result;
		int first;
		int second; // 0 if there was only one die
		int advantage; // 1, 0 or -1
	};

	static D20Roll ChooseD20(int first, int second, bool advantage, bool disadvantage)
	{
		D20Roll roll {};
		roll.advantage = int(advantage) - int(disadvantage);
		roll.first = first;
		if (roll.advantage) roll.second = second;
		roll.result = Rules5e::SelectD20(roll.first, roll.second, advantage, disadvantage);
		return roll;
	}

	static D20Roll RollD20(bool advantage, bool disadvantage)
	{
		int first = core->Roll(1, 20, 0);
		int second = advantage != disadvantage ? core->Roll(1, 20, 0) : 0;
		return ChooseD20(first, second, advantage, disadvantage);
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

	//  (advantage 14, 3)
	static String FormatDice(const D20Roll& roll)
	{
		if (!roll.advantage) return String();
		return fmt::format(u" ({} {}, {})", roll.advantage > 0 ? texts.advantage : texts.disadvantage, roll.first, roll.second);
	}

	static void DisplayAttack(const Actor& attacker, const D20Roll& roll, int total, int armorClass, Rules5e::AttackResult result)
	{
		if (!WantFeedback(FT_TOHIT)) return;

		const char16_t* outcome = texts.miss;
		if (result == Rules5e::AttackResult::Hit) outcome = texts.hit;
		if (result == Rules5e::AttackResult::Critical) outcome = texts.critical;
		String message = fmt::format(u"{}{} {} vs AC {}: {}", texts.attack, FormatDice(roll), FormatSum(roll.result, total), armorClass, outcome);
		displaymsg->DisplayStringName(std::move(message), GUIColors::WHITE, &attacker);
	}

	int MeleeReach(const WeaponInfo& weapon)
	{
		return weapon.extHeader->RechargeFlags & ITEM_REACH5E ? 10 : 5;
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
			if (!IsActive(*fx)) continue;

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

	// what weapons and spells do differently
	struct AttackSource {
		const char* kind;
		ResRef name;
		int ability;
		int proficiency;
		int item;
		int other;
		bool ranged;
		bool within5Feet;
	};

	// attacker: null for traps
	static Rules5e::AttackResult RollToHit(const Actor* attacker, Actor& target, const AttackSource& source)
	{
		int exhaustion = attacker ? -Rules5e::ExhaustionPenalty(ExhaustionLevel(*attacker)) : 0;
		int bonus = source.ability + source.proficiency + source.item + source.other + exhaustion;
		int armorClass = target.AC.GetTotal() + target.round5e.shield;

		unsigned int attackerConditions = attacker ? GetAttackerConditions(*attacker, target) : 0;
		if (attacker && attacker->IsInvisibleTo(&target, 3)) attackerConditions |= Rules5e::Invisible;
		unsigned int targetConditions = GetConditions(target);
		if (attacker && target.IsInvisibleTo(attacker, 3)) targetConditions |= Rules5e::Invisible;
		Rules5e::AttackModifiers modifiers = Rules5e::ConditionModifiers(attackerConditions, targetConditions, source.within5Feet);
		if (attacker && source.ranged && IsThreatened(*attacker)) modifiers.disadvantage = true;
		D20Roll roll = RollD20(modifiers.advantage, modifiers.disadvantage);
		Rules5e::AttackOutcome outcome = Rules5e::ResolveAttack(roll.result, bonus, armorClass, modifiers.autoCritical);
		Rules5e::AttackResult result = outcome.result;
		// a critical hit becomes a normal one
		bool averted = target.inventory.ProvidesCriticalAversion();
		if (averted && result == Rules5e::AttackResult::Critical) result = Rules5e::AttackResult::Hit;

		if (result == Rules5e::AttackResult::Hit && roll.result < 20) {
			int shield = ReactWithShield(target, outcome.total, armorClass);
			armorClass += shield;
			if (shield) result = Rules5e::AttackResult::Miss;
		}

		const char* resultName = "miss";
		if (result == Rules5e::AttackResult::Hit) resultName = "hit";
		if (result == Rules5e::AttackResult::Critical) resultName = "crit";
		Log(COMBAT, "5e", "attack actor={} target={} time={} kind={} weapon={} d20={} adv={} first={} second={} ability={} prof={} item={} other={} exh={} total={} ac={} autocrit={} averted={} result={}",
		    attacker ? attacker->GetGlobalID() : 0, target.GetGlobalID(), core->GetGame()->GameTime, source.kind, source.name, roll.result, roll.advantage, roll.first, roll.second,
		    source.ability, source.proficiency, source.item, source.other, exhaustion, outcome.total, armorClass, int(modifiers.autoCritical), int(averted), resultName);
		if (attacker) DisplayAttack(*attacker, roll, outcome.total, armorClass, result);
		return result;
	}

	// bonuses of effects to all attack rolls
	static int OtherAttackBonus(const Actor& attacker)
	{
		// the base of party members comes from the adnd class tables
		return (attacker.InParty ? 0 : attacker.ToHit.GetBase()) + attacker.ToHit.GetFxBonus() + Stat(attacker, IE_HITBONUS);
	}

	Attack RollAttack(const Actor& attacker, const WeaponInfo& weapon, Actor& target, const char* kind)
	{
		const ITMExtHeader& header = *weapon.extHeader;
		const ieDword weaponFlags = weapon.hasLauncher ? weapon.launcherFlags : header.RechargeFlags;
		if (!(header.RechargeFlags & weaponFlags & ITEM_CONVERTED5E)) {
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

		int proficiency = WeaponProficiency(attacker, weaponFlags, weapon.wflags & WEAPON_FINESSE);
		int item = static_cast<ieWordSigned>(header.THAC0Bonus) + weapon.launcherTHAC0Bonus;
		AttackSource source { kind, weapon.item->Name, ability, proficiency, item, OtherAttackBonus(attacker),
				      bool(weapon.wflags & WEAPON_RANGED), Within5Feet(attacker, weapon, target) };
		Rules5e::AttackResult result = RollToHit(&attacker, target, source);
		if (result == Rules5e::AttackResult::Miss) return { result, 0 };

		int sides = weapon.hasLauncher ? weapon.launcherDiceSides : header.DiceSides;
		int count = weapon.hasLauncher ? weapon.launcherDiceThrown : header.DiceThrown;
		count = Rules5e::DamageDiceCount(count, result == Rules5e::AttackResult::Critical);
		int dice = core->Roll(count, sides, 0);
		int itemDamage = header.DamageBonus + weapon.launcherDmgBonus;
		int otherDamage = Stat(attacker, IE_DAMAGEBONUS);
		int damage = Rules5e::DamageTotal(dice, ability + itemDamage + otherDamage);
		Log(COMBAT, "5e", "damage actor={} target={} count={} sides={} dice={} ability={} item={} other={} total={}",
		    attacker.GetGlobalID(), target.GetGlobalID(), count, sides, dice, ability, itemDamage, otherDamage, damage);
		return { result, damage };
	}

	// 0 without one
	static int CastingModifier(const Actor* caster)
	{
		int ability = caster ? GetCastingAbility(*caster) : 0;
		if (ability < 1 || ability > 6) {
			Log(COMBAT, "5e", "warn actor={} reason=no-casting-ability", caster ? caster->GetGlobalID() : 0);
			return 0;
		}
		return Rules5e::AbilityModifier(Stat(*caster, abilityStats[ability - 1]));
	}

	Rules5e::AttackResult RollSpellAttack(const Actor* caster, Actor& target, const ResRef& spell, bool melee, int fixedBonus)
	{
		AttackSource source { "spell", spell, 0, 0, 0, 0, !melee, melee };
		if (caster && !melee) source.within5Feet = WithinPersonalRange(caster, &target, 5);
		if (fixedBonus) {
			source.item = fixedBonus;
		} else {
			source.ability = CastingModifier(caster);
			source.proficiency = caster ? ProficiencyBonus(*caster) : 0;
		}
		if (caster) source.other = OtherAttackBonus(*caster);
		return RollToHit(caster, target, source);
	}

	int EffectDC(const Actor& actor, const Effect* fx)
	{
		int fixed = fx ? static_cast<int>(fx->SavingThrowBonus) : 0;
		if (fixed >= MIN_FIXED_DC) return fixed;
		if (fixed) {
			Log(COMBAT, "5e", "warn actor={} reason=save-not-converted source={}", actor.GetGlobalID(), fx->SourceRef);
		}

		const Actor* caster = fx ? core->GetGame()->GetActorByGlobalID(fx->CasterID) : nullptr;
		return Rules5e::SaveDC(caster ? ProficiencyBonus(*caster) : 0, CastingModifier(caster));
	}

	bool ResistsMagic(const Actor& actor, const Effect* fx)
	{
		if (!fx || Stat(actor, IE_RESISTMAGIC) <= 0) return false;
		constexpr ieDword spell = 2;
		return fx->SourceType == spell || fx->Resistance == FX_CAN_RESIST_CAN_DISPEL;
	}

	bool RollSave(const Actor& actor, unsigned int type, const SaveDice& dice, int dc, bool display, bool advantage)
	{
		assert(type < SaveCount);
		unsigned int index = saves[type].ability;
		unsigned int bonusStat = saves[type].bonusStat;

		int ability = Rules5e::AbilityModifier(Stat(actor, abilityStats[index]));
		int proficiency = HasSaveProficiency(actor, index) ? ProficiencyBonus(actor) : 0;
		int other = Stat(actor, bonusStat);
		// the base of party members comes from the adnd class tables
		if (actor.InParty) other -= static_cast<int>(actor.GetBase(bonusStat));
		int exhaustion = -Rules5e::ExhaustionPenalty(ExhaustionLevel(actor));

		Rules5e::SaveModifiers modifiers = Rules5e::ConditionSaveModifiers(GetConditions(actor), static_cast<int>(index));
		modifiers.advantage |= advantage;
		D20Roll roll = ChooseD20(dice.first, dice.second, modifiers.advantage, modifiers.disadvantage);
		Rules5e::SaveOutcome outcome = Rules5e::ResolveSave(roll.result, ability + proficiency + other + exhaustion, dc);
		if (modifiers.autoFailure) outcome.success = false;
		Log(COMBAT, "5e", "save actor={} type={} d20={} adv={} first={} second={} ability={} prof={} other={} exh={} total={} dc={} autofail={} result={}",
		    actor.GetGlobalID(), abilityNames[index], roll.result, roll.advantage, roll.first, roll.second,
		    ability, proficiency, other, exhaustion, outcome.total, dc, int(modifiers.autoFailure), outcome.success ? "success" : "fail");
		if (display && WantFeedback(FT_COMBAT)) {
			const char16_t* result = outcome.success ? texts.success : texts.failure;
			if (modifiers.autoFailure) result = texts.autoFailure;
			String message = fmt::format(u"{} {}{} {} vs DC {}: {}", texts.abilities[index], texts.save, FormatDice(roll), FormatSum(roll.result, outcome.total),
						     dc, result);
			displaymsg->DisplayStringName(std::move(message), GUIColors::WHITE, &actor);
		}
		return outcome.success;
	}

	// 4 bits per type in CRE V9.0 bytes that the original games leave empty
	static const struct {
		int type;
		unsigned int stat;
		unsigned int shift;
		const char16_t* name;
	} newDamageTypes[] = {
		{ 0x400, 108, 4, u"thunder" }, // magic cold in IE, but nothing in IWD uses it
		{ 0x1000, 107, 0, u"necrotic" },
		{ 0x2000, 107, 4, u"radiant" },
		{ 0x4000, 108, 0, u"psychic" }
	};

	bool IsNewDamageType(int damageType)
	{
		return std::any_of(std::begin(newDamageTypes), std::end(newDamageTypes), [damageType](const auto& entry) { return entry.type == damageType; });
	}

	String DamageTypeName(int damageType)
	{
		for (const auto& entry : newDamageTypes) {
			if (entry.type == damageType) return entry.name;
		}
		return String();
	}

	int GetResistance(const Actor& actor, int damageType)
	{
		for (const auto& entry : newDamageTypes) {
			if (entry.type == damageType) return Rules5e::ResistanceFromCode((Stat(actor, entry.stat) >> entry.shift) & 0xf);
		}
		return Rules5e::Normal;
	}

	void AddResistance(Actor& actor, int damageType, int resistance)
	{
		if (!Rules5e::IsResistance(resistance) || !IsNewDamageType(damageType)) {
			Log(COMBAT, "5e", "warn actor={} reason=bad-resistance type={} value={}", actor.GetGlobalID(), damageType, resistance);
			return;
		}
		for (const auto& entry : newDamageTypes) {
			if (entry.type != damageType) continue;
			unsigned int code = Rules5e::ResistanceToCode(Rules5e::CombineResistances(GetResistance(actor, damageType), resistance));
			ieDword others = actor.GetStat(entry.stat) & ~(0xfu << entry.shift);
			actor.SetStat(entry.stat, others | code << entry.shift, 0);
		}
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
		Log(COMBAT, "5e", "taken target={} time={} type={} before={} resist={} after={}", target.GetGlobalID(), core->GetGame()->GameTime, damageType, damage, resistance, result);
		return result;
	}

}

}
