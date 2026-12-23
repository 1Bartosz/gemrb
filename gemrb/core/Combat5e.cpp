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
#include "Interface.h"
#include "Item.h"

#include "GUI/GameControl.h"
#include "Logging/Logging.h"
#include "Scriptable/Actor.h"

#include <cstdlib>

namespace GemRB {

namespace Combat5e {

	// CRE V9.0 bytes that the original games leave empty, 0 means an unconverted creature
	static constexpr unsigned int IE_PROFICIENCYBONUS5E = 104;

	// ITM extended header flags
	static constexpr ieDword ITEM_CONVERTED5E = 0x80000000;

	// all texts of the message window
	static const struct {
		const char16_t* attack = u"Attack:";
		const char16_t* miss = u"miss";
		const char16_t* hit = u"hit";
		const char16_t* critical = u"critical hit";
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

	static void DisplayAttack(const Actor& attacker, int d20, int bonus, int total, int armorClass, Rules5e::AttackResult result)
	{
		if (!core->HasFeedback(FT_TOHIT) || core->GetGameControl()->InDialog()) return;

		const char16_t* outcome = texts.miss;
		if (result == Rules5e::AttackResult::Hit) outcome = texts.hit;
		if (result == Rules5e::AttackResult::Critical) outcome = texts.critical;
		String message = fmt::format(u"{} {} {} {} = {} vs AC {}: {}", texts.attack, d20, bonus < 0 ? u"-" : u"+", std::abs(bonus), total, armorClass, outcome);
		displaymsg->DisplayStringName(std::move(message), GUIColors::WHITE, &attacker);
	}

	Attack RollAttack(const Actor& attacker, const WeaponInfo& weapon, const Actor& target)
	{
		const ITMExtHeader& header = *weapon.extHeader;
		if (!(header.RechargeFlags & ITEM_CONVERTED5E)) {
			Log(COMBAT, "5e", "warn actor={} reason=weapon-not-converted item={}", attacker.GetGlobalID(), weapon.item->Name);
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

		int d20 = core->Roll(1, 20, 0);
		Rules5e::AttackOutcome outcome = Rules5e::ResolveAttack(d20, bonus, armorClass);
		int total = outcome.total;
		Rules5e::AttackResult result = outcome.result;
		const char* resultName = "miss";
		if (result == Rules5e::AttackResult::Hit) resultName = "hit";
		if (result == Rules5e::AttackResult::Critical) resultName = "crit";
		Log(COMBAT, "5e", "attack actor={} target={} d20={} adv=0 ability={} prof={} item={} other={} total={} ac={} result={}",
		    attacker.GetGlobalID(), target.GetGlobalID(), d20, ability, proficiency, item, other, total, armorClass, resultName);
		DisplayAttack(attacker, d20, bonus, total, armorClass, result);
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

}

}
