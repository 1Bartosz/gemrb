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

#include "Round5e.h"

#include "ie_stats.h"

#include "Combat5e.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Item.h"
#include "Rules5e.h"
#include "Spell.h"

#include "Logging/Logging.h"
#include "Scriptable/Actor.h"

#include <algorithm>

namespace GemRB {

namespace Combat5e {

	// SPL header flags: 0 action, 1 bonus action, 2 reaction
	static constexpr unsigned int SPELL_COST_SHIFT = 26;
	static constexpr ieDword SPELL_CONVERTED5E = 1 << 29;
	static constexpr ieWord ITEM_TYPE_POTION = 9;

	static ieDword Now()
	{
		return core->GetGame()->GameTime;
	}

	static ieDword RoundSize()
	{
		return core->Time.round_size;
	}

	static void RollInitiative(Actor& actor)
	{
		bool advantage = actor.GetStat(IE_STATE_ID) & STATE_INVISIBLE;
		bool disadvantage = !CanAct(actor);
		int bonus = Rules5e::AbilityModifier(static_cast<int>(actor.GetStat(IE_DEX)));
		int first = core->Roll(1, 6, 0);
		int second = advantage != disadvantage ? core->Roll(1, 6, 0) : 0;
		actor.round5e.delay = Rules5e::InitiativeDelay(first, second, bonus, advantage, disadvantage);
		Log(COMBAT, "5e", "init actor={} adv={} first={} second={} bonus={} delay={}",
		    actor.GetGlobalID(), int(advantage) - int(disadvantage), first, second, bonus, actor.round5e.delay);
	}

	static void StartRound(Actor& actor, ieDword start)
	{
		actor.round5e = RoundState();
		actor.round5e.start = start;
		Log(COMBAT, "5e", "round actor={} start={}", actor.GetGlobalID(), start);
		RollInitiative(actor);
	}

	void EnsureRound(Actor& actor)
	{
		ieDword now = Now();
		ieDword start = actor.round5e.start;
		bool ended = start && now >= start + RoundSize();
		if (ended) {
			RollRepeatedSaves(actor);
			EndHealthRound(actor);
		}
		if (!start || now < start || now - start >= 2 * RoundSize()) {
			StartRound(actor, now);
		} else if (now - start >= RoundSize()) {
			StartRound(actor, start + RoundSize());
		}
		if (ended) StartHealthRound(actor);
	}

	void UpdateRound(Actor& actor)
	{
		ieDword start = actor.round5e.start;
		if (!start || (Now() >= start && Now() - start < RoundSize())) return;

		bool needed = core->GetGame()->AnyPCInCombat() || HasRepeatedSaves(actor) || HasHealthRounds(actor);
		bool dead = actor.GetStat(IE_STATE_ID) & STATE_DEAD || actor.GetInternalFlag() & IF_REALLYDIED;
		if (needed && !dead) {
			EnsureRound(actor);
		} else {
			actor.round5e = RoundState();
		}
	}

	OncePerRound SpellCost(const ResRef& spell)
	{
		const Spell* spl = gamedata->GetSpell(spell, true);
		if (!spl) return Action;
		unsigned int cost = (spl->Flags >> SPELL_COST_SHIFT) & 3;
		gamedata->FreeSpell(spl, spell, false);
		if (cost == 2) return Reaction;
		return cost == 1 ? BonusAction : Action;
	}

	OncePerRound ItemCost(const ResRef& item)
	{
		const Item* itm = gamedata->GetItem(item, true);
		if (!itm) return Action;
		bool potion = itm->ItemType == ITEM_TYPE_POTION;
		gamedata->FreeItem(itm, item, false);
		return potion ? BonusAction : Action;
	}

	bool IsAvailable(Actor& actor, OncePerRound what)
	{
		EnsureRound(actor);
		return !(actor.round5e.used & what) && CanAct(actor);
	}

	void Use(Actor& actor, OncePerRound what, const char* kind)
	{
		EnsureRound(actor);
		actor.round5e.used |= what;
		const char* cost = "action";
		if (what == BonusAction) cost = "bonus";
		if (what == Reaction) cost = "reaction";
		Log(COMBAT, "5e", "action actor={} kind={} cost={} start={} time={}",
		    actor.GetGlobalID(), kind, cost, actor.round5e.start, Now());
	}

	void WarnUnconvertedSpell(const Actor& actor, const ResRef& spell)
	{
		const Spell* spl = gamedata->GetSpell(spell, true);
		if (!spl) return;
		if (!(spl->Flags & SPELL_CONVERTED5E)) {
			Log(COMBAT, "5e", "warn actor={} reason=spell-not-converted spell={}", actor.GetGlobalID(), spell);
		}
		gamedata->FreeSpell(spl, spell, false);
	}

	bool NeedsAttackCount(Actor& actor)
	{
		EnsureRound(actor);
		bool needed = !actor.round5e.attacksReady;
		actor.round5e.attacksReady = true;
		return needed;
	}

	bool CanAttack(Actor& actor)
	{
		return (actor.round5e.attacking && CanAct(actor)) || IsAvailable(actor, Action);
	}

	void UseAttack(Actor& actor)
	{
		if (actor.round5e.attacking) return;
		Use(actor, Action, "attack");
		actor.round5e.attacking = true;
	}

	ieDword FirstAttackTime(const Actor& actor, int attacks)
	{
		return actor.round5e.start + Rules5e::AttackOffset(actor.round5e.delay, 0, attacks, static_cast<int>(RoundSize()));
	}

	ieDword NextAttackTime(const Actor& actor, int index, int attacks)
	{
		ieDword planned = actor.round5e.start + Rules5e::AttackOffset(actor.round5e.delay, index, attacks, static_cast<int>(RoundSize()));
		// who came late may hurry, but not attack several times at once
		return std::max(planned, Now() + RoundSize() / (2 * attacks));
	}

	int CastingDelay(Actor& actor, const ResRef& spell)
	{
		EnsureRound(actor);
		ieDword due = FirstAttackTime(actor, 1);
		// at least one tick, the engine treats 0 as not cast by the actor
		int delay = due > Now() ? static_cast<int>(due - Now()) : 1;
		Log(COMBAT, "5e", "cast actor={} spell={} start={} time={} delay={}", actor.GetGlobalID(), spell, actor.round5e.start, Now(), delay);
		return delay;
	}

}

}
