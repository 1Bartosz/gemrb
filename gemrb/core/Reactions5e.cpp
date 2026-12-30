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
#include "Reactions5e.h"

#include "ie_stats.h"

#include "Combat5e.h"
#include "DisplayMessage.h"
#include "EffectQueue.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Map.h"
#include "Round5e.h"
#include "Rules5e.h"
#include "Spell.h"

#include "GUI/GameControl.h"
#include "GameScript/GameScript.h"
#include "Logging/Logging.h"
#include "Scriptable/Actor.h"

#include <algorithm>

namespace GemRB {

namespace Combat5e {

	// parameter1: bonus to armor class
	static EffectRef fx_shield_ref = { "5e:Shield", -1 };

	static const struct {
		const char16_t* opportunity = u"Opportunity attack";
		const char16_t* disengage = u"Disengage";
		const char16_t* later = u"Disengage in the next round";
		const char16_t* cancelled = u"Disengage cancelled";
		const char16_t* shield = u"Shield";
	} texts;

	static void Display(Actor& actor, const char16_t* text)
	{
		actor.overHead.SetText(text);
		if (!core->HasFeedback(FT_COMBAT) || core->GetGameControl()->InDialog()) return;
		displaymsg->DisplayStringName(text, GUIColors::WHITE, &actor);
	}

	static void UseReaction(Actor& actor, const Actor& target, const char* kind)
	{
		Use(actor, Reaction, kind);
		Log(COMBAT, "5e", "reaction actor={} target={} kind={} time={}",
		    actor.GetGlobalID(), target.GetGlobalID(), kind, core->GetGame()->GameTime);
	}

	static bool IsInReach(const Actor& attacker, const Actor& mover)
	{
		return WithinPersonalRange(&attacker, &mover, MeleeReach(attacker.weaponInfo[0]));
	}

	static bool IsThreat(const Actor& attacker, const Actor& mover)
	{
		const WeaponInfo& weapon = attacker.weaponInfo[0];
		if (!weapon.extHeader || weapon.wflags & WEAPON_RANGED) return false;
		if (!AreEnemies(attacker, mover) || !IsInReach(attacker, mover)) return false;
		if (!CanAct(attacker) || GetConditions(attacker) & Rules5e::Blinded) return false;
		if (mover.IsInvisibleTo(&attacker, 3) || IsCharmedBy(attacker, &mover)) return false;
		return attacker.GetCurrentArea()->IsVisibleLOS(attacker.Pos, mover.Pos, &attacker);
	}

	std::vector<Actor*> FindThreats(const Actor& mover)
	{
		// feet; more than any weapon and creature needs
		constexpr unsigned int radius = 30;
		constexpr int flags = GA_NO_SELF | GA_NO_DEAD | GA_NO_UNSCHEDULED | GA_NO_LOS;
		std::vector<Actor*> threats;
		const Map* map = mover.GetCurrentArea();
		if (!Enabled() || !map || core->InCutSceneMode()) return threats;

		threats = map->GetAllActorsInRadius(mover.Pos, flags, radius, &mover);
		auto harmless = [&mover](const Actor* other) { return !IsThreat(*other, mover); };
		threats.erase(std::remove_if(threats.begin(), threats.end(), harmless), threats.end());
		return threats;
	}

	// the action behind the movement may be over already, but not its way
	static bool IsOrdered(Actor& actor)
	{
		const GemRB::Action* action = actor.GetCurrentAction();
		if (action) actor.movement5e.ordered = action->flags & ACF_PLAYER5E;
		return actor.movement5e.ordered;
	}

	static void Disengage(Actor& actor)
	{
		actor.movement5e.disengageNext = false;
		Use(actor, Action, "disengage");
		actor.round5e.disengaged = true;
		Display(actor, texts.disengage);
	}

	void LeaveReach(Actor& mover, const std::vector<Actor*>& threats)
	{
		for (Actor* attacker : threats) {
			if (!attacker->weaponInfo[0].extHeader || IsInReach(*attacker, mover)) continue;
			// before the rounds are compared, this may start a new one
			if (!IsAvailable(*attacker, Reaction)) continue;
			EnsureRound(mover);
			if (mover.round5e.disengaged) return;
			if (!IsOrdered(mover) && IsAvailable(mover, Action)) {
				Disengage(mover);
				return;
			}
			UseReaction(*attacker, mover, "opportunity");
			Display(*attacker, texts.opportunity);
			attacker->OpportunityAttack5e(mover);
			// nobody goes on hitting the fallen
			if (IsDown(mover) || mover.GetInternalFlag() & IF_REALLYDIED) return;
		}
	}

	void OrderDisengage(Actor& actor)
	{
		if (!Enabled() || IsDown(actor)) return;
		EnsureRound(actor);
		if (actor.round5e.disengaged) return;
		if (actor.movement5e.disengageNext) {
			actor.movement5e.disengageNext = false;
			Display(actor, texts.cancelled);
		} else if (IsAvailable(actor, Action)) {
			Disengage(actor);
		} else {
			actor.movement5e.disengageNext = true;
			Display(actor, texts.later);
		}
	}

	void UpdateDisengage(Actor& actor)
	{
		if (!actor.movement5e.disengageNext) return;
		if (!actor.round5e.start || IsDown(actor)) {
			// the fight is over
			actor.movement5e.disengageNext = false;
		} else if (IsAvailable(actor, Action)) {
			Disengage(actor);
		}
	}

	void RaiseShield(Actor& actor, int bonus)
	{
		if (!Enabled()) return;
		EnsureRound(actor);
		actor.round5e.shield = bonus;
	}

	// 0 for other spells
	static int ShieldBonus(const ResRef& resref)
	{
		if (SpellCost(resref) != Reaction) return 0;
		const Spell* spell = gamedata->GetSpell(resref, true);
		if (!spell) return 0;
		int bonus = 0;
		const ieDword opcode = EffectQueue::ResolveEffect(fx_shield_ref);
		if (!spell->ext_headers.empty()) {
			for (const auto& fx : spell->ext_headers[0].features) {
				if (fx.Opcode == opcode) bonus = static_cast<int>(fx.Parameter1);
			}
		}
		gamedata->FreeSpell(spell, resref, false);
		return bonus;
	}

	static ResRef FindShield(const Actor& actor, int& bonus)
	{
		const Spellbook& book = actor.spellbook;
		for (int type = 0; type < book.GetTypes(); type++) {
			for (unsigned int level = 0; level < book.GetSpellLevelCount(type); level++) {
				unsigned int index = 0;
				while (const CREMemorizedSpell* spell = book.GetMemorizedSpell(type, level, index++)) {
					if (!spell->Flags) continue;
					bonus = ShieldBonus(spell->SpellResRef);
					if (bonus) return spell->SpellResRef;
				}
			}
		}
		return ResRef();
	}

	int ReactWithShield(Actor& target, int total, int armorClass)
	{
		if (target.round5e.shield || target.GetStat(IE_STATE_ID) & STATE_SILENCED) return 0;
		int bonus = 0;
		ResRef spell = FindShield(target, bonus);
		if (spell.IsEmpty() || !Rules5e::ShieldHelps(total, armorClass, bonus)) return 0;
		if (!IsAvailable(target, Reaction)) return 0;

		UseReaction(target, target, "shield");
		Display(target, texts.shield);
		target.spellbook.HaveSpell(spell, HS_DEPLETE);
		core->ApplySpell(spell, &target, &target, 1);
		RaiseShield(target, bonus);
		return bonus;
	}

}

}
