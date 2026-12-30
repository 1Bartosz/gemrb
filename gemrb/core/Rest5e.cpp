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
#include "Rest5e.h"

#include "ie_stats.h"

#include "Combat5e.h"
#include "Conditions5e.h"
#include "Death5e.h"
#include "DisplayMessage.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Map.h"
#include "Orientation.h"
#include "Rules5e.h"
#include "TableMgr.h"

#include "GameScript/GameScript.h"
#include "Logging/Logging.h"
#include "Scriptable/Actor.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace GemRB {

namespace Combat5e {

	// variables of the actor, they are saved with it
	static const ieVariable VAR_DICE_SPENT = "5E_DICE_SPENT";
	static const ieVariable VAR_NEXT_REST = "5E_NEXT_REST"; // game time, no long rest before it
	// variable of the area: there were enemies
	static const ieVariable VAR_HOSTILES = "5E_HOSTILES";

	constexpr int SHORT_REST = 1; // hours
	constexpr int LONG_REST = 8;
	constexpr int BETWEEN_LONG_RESTS = 16;

	static const struct {
		const char16_t* dying = u"The party cannot rest while somebody is dying.";
		const char16_t* forbidden = u"The party cannot make camp here, only take a short rest.";
		const char16_t* notCleared = u"A long rest needs an inn, a temple or an area that you have cleared of enemies. The party can take a short rest here.";
		const char16_t* enemies = u"The party cannot make camp, there are still enemies in this area. The nearest one is to the";
		const char16_t* tooSoon = u"Hours until the party can take another long rest:";
		const char16_t* shortRest = u"The party has taken a short rest.";
		const char16_t* interrupted = u"The rest was interrupted.";
		const char16_t* regains = u"hit points regained, hit dice left:";
	} texts;

	// eight parts of the 16 orientations
	static const char16_t* directions[] = { u"south", u"south-west", u"west", u"north-west", u"north", u"north-east", u"east", u"south-east" };

	static String refusal;

	static ieDword Now()
	{
		return core->GetGame()->GameTime;
	}

	static ieDword GetVariable(const Actor& actor, const ieVariable& name)
	{
		auto found = actor.locals.find(name);
		return found == actor.locals.end() ? 0 : found->second;
	}

	static void Display(String text)
	{
		displaymsg->DisplayString(std::move(text), GUIColors::WHITE, nullptr);
	}

	RestRule GetRestRule(const Map& area)
	{
		static const std::pair<const char*, RestRule> names[] = {
			{ "safe", RestRule::Safe },
			{ "allowed", RestRule::Allowed },
			{ "forbidden", RestRule::Forbidden },
			{ "respawn", RestRule::Respawn }
		};
		AutoTable table = gamedata->LoadTable("5erest", true);
		if (!table) return RestRule::Cleared;
		auto row = table->GetRowIndex(area.GetScriptRef());
		if (row == TableMgr::npos) return RestRule::Cleared;
		const std::string& value = table->QueryField(row, 0);
		for (const auto& name : names) {
			if (value == name.first) return name.second;
		}
		return RestRule::Cleared;
	}

	// not yet scheduled ones do not count
	static bool IsActiveEnemy(const Actor& actor)
	{
		if (actor.InParty || actor.GetStat(IE_EA) < EA_EVILCUTOFF) return false;
		if (actor.GetStat(IE_STATE_ID) & STATE_DEAD || actor.GetInternalFlag() & IF_REALLYDIED) return false;
		return !actor.GetStat(IE_AVATARREMOVAL) && actor.Schedule(Now(), true);
	}

	void NoteEnemy(Map& area, const Actor& actor)
	{
		if (IsActiveEnemy(actor)) area.locals[VAR_HOSTILES] = 1;
	}

	static const Actor* FindNearestEnemy(const Map& area, const Point& place)
	{
		const Actor* nearest = nullptr;
		unsigned int best = 0;
		for (const Actor* actor : area.GetAllActors()) {
			if (!IsActiveEnemy(*actor)) continue;
			unsigned int distance = Distance(actor->Pos, place);
			if (nearest && distance >= best) continue;
			nearest = actor;
			best = distance;
		}
		return nearest;
	}

	static bool Refuse(const char* reason, String text)
	{
		Log(COMBAT, "5e", "norest reason={} time={}", reason, Now());
		refusal = std::move(text);
		return false;
	}

	String TakeRestRefusal()
	{
		return std::exchange(refusal, String());
	}

	static bool CanCamp(const Map& area)
	{
		RestRule rule = GetRestRule(area);
		if (rule == RestRule::Safe || rule == RestRule::Allowed) return true;
		if (rule == RestRule::Forbidden) return Refuse("forbidden", texts.forbidden);

		const Point& place = core->GetGame()->GetPC(0, true)->Pos;
		const Actor* enemy = FindNearestEnemy(area, place);
		if (enemy) {
			int direction = (static_cast<int>(GetOrient(place, enemy->Pos)) + 1) / 2 % 8;
			return Refuse("enemies", fmt::format(u"{} {}.", texts.enemies, directions[direction]));
		}
		auto hostiles = area.locals.find(VAR_HOSTILES);
		bool cleared = hostiles != area.locals.end() && hostiles->second;
		return cleared || Refuse("not-cleared", texts.notCleared);
	}

	bool CanRest(const Map& area, bool isShort, bool inn)
	{
		refusal.clear();
		const Game* game = core->GetGame();
		bool ready = false;
		ieDword wait = BETWEEN_LONG_RESTS * core->Time.hour_size;
		int i = game->GetPartySize(true);
		while (i--) {
			const Actor& actor = *game->GetPC(i, true);
			// the stable ones rest like everybody else
			if (IsDown(actor) && HasHealthRounds(actor)) return Refuse("dying", texts.dying);
			ieDword next = GetVariable(actor, VAR_NEXT_REST);
			ieDword left = next > Now() ? next - Now() : 0;
			wait = std::min(wait, left);
			ready |= !left;
		}
		if (isShort) return true;

		if (!inn && !CanCamp(area)) return false;
		if (ready) return true;
		ieDword hour = core->Time.hour_size;
		return Refuse("too-soon", fmt::format(u"{} {}.", texts.tooSoon, (wait + hour - 1) / hour));
	}

	static int HitPoints(const Actor& actor)
	{
		return static_cast<int>(actor.GetBase(IE_HITPOINTS));
	}

	static void LogRest(const Actor& actor, const char* kind, int before)
	{
		Log(COMBAT, "5e", "rest actor={} kind={} before={} hp={} max={} dice={} spent={} time={}", actor.GetGlobalID(), kind, before,
		    HitPoints(actor), actor.GetStat(IE_MAXHITPOINTS), actor.GetXPLevel(true), GetVariable(actor, VAR_DICE_SPENT), Now());
	}

	// automatic, until there is a window to choose
	static void SpendHitDice(Actor& actor)
	{
		int before = HitPoints(actor);
		int maximum = static_cast<int>(actor.GetStat(IE_MAXHITPOINTS));
		int die = HitDie(actor);
		int constitution = Rules5e::AbilityModifier(static_cast<int>(actor.GetStat(IE_CON)));
		int available = static_cast<int>(actor.GetXPLevel(true));
		int spent = static_cast<int>(GetVariable(actor, VAR_DICE_SPENT));
		// a stable character wakes up first
		int hitPoints = std::max(before, 1);
		while (spent < available && Rules5e::WorthHitDie(maximum - hitPoints, die, constitution)) {
			int roll = core->Roll(1, die, 0);
			int healed = Rules5e::HitDieHealing(roll, constitution);
			hitPoints = std::min(hitPoints + healed, maximum);
			spent++;
			Log(COMBAT, "5e", "hitdie actor={} die={} roll={} ability={} healed={} hp={} spent={} time={}",
			    actor.GetGlobalID(), die, roll, constitution, healed, hitPoints, spent, Now());
		}
		if (hitPoints != before) {
			actor.locals[VAR_DICE_SPENT] = spent;
			actor.SetBase(IE_HITPOINTS, hitPoints);
			displaymsg->DisplayStringName(fmt::format(u"{} {} {}", hitPoints - before, texts.regains, available - spent), GUIColors::WHITE, &actor);
		}
		LogRest(actor, "short", before);
	}

	static void LongRestActor(Actor& actor)
	{
		int before = HitPoints(actor);
		actor.Heal(0);
		// spells, charges, exhaustion and hit dice
		actor.Rest(LONG_REST);
		actor.PartyRested();
		LogRest(actor, "long", before);
	}

	void RestoreHitDice(Actor& actor)
	{
		actor.locals[VAR_DICE_SPENT] = 0;
		actor.locals[VAR_NEXT_REST] = Now() + BETWEEN_LONG_RESTS * core->Time.hour_size;
	}

	bool RestParty(Map& area, bool isShort, bool inn, bool scripted)
	{
		Game* game = core->GetGame();
		std::vector<Actor*> resting;
		std::vector<Actor*> ready;
		for (int i = 0; i < game->GetPartySize(true); i++) {
			Actor* actor = game->GetPC(i, true);
			actor->ClearPath();
			actor->SetModal(Modal::None, false);
			resting.push_back(actor);
			if (!isShort && (scripted || GetVariable(*actor, VAR_NEXT_REST) <= Now())) ready.push_back(actor);
		}

		int hours = isShort ? SHORT_REST : LONG_REST;
		ieDword start = Now();
		RestRule rule = GetRestRule(area);
		// camps are safe
		bool encounters = !inn && !scripted && (isShort ? rule != RestRule::Safe : rule == RestRule::Respawn);
		auto hostiles = area.locals.find(VAR_HOSTILES);
		if (isShort && rule != RestRule::Respawn && hostiles != area.locals.end() && hostiles->second && !FindNearestEnemy(area, resting.front()->Pos)) {
			encounters = false;
		}
		bool interrupted = false;
		if (encounters) {
			Trigger day;
			day.int0Parameter = 0; // TIMEOFDAY_DAY
			area.CheckRestInterruptsAndPassTime(resting.front()->Pos, hours, GameScript::TimeOfDay(nullptr, &day), &interrupted);
		} else {
			game->AdvanceTime(hours * core->Time.hour_size);
		}

		if (interrupted) {
			bool partial = !isShort && Now() - start >= core->Time.hour_size;
			Log(COMBAT, "5e", "restend kind={} result={} start={} time={}", isShort ? "short" : "long", partial ? "partial" : "interrupted", start, Now());
			Display(texts.interrupted);
			if (partial) {
				for (Actor* actor : resting) SpendHitDice(*actor);
			}
			return false;
		}

		for (Actor* actor : resting) {
			if (std::find(ready.begin(), ready.end(), actor) != ready.end()) {
				LongRestActor(*actor);
			} else {
				SpendHitDice(*actor);
			}
		}
		for (int i = 0; !isShort && i < game->GetNPCCount(); i++) {
			Actor* npc = game->GetNPC(i);
			if (npc->GetBase(IE_EA) == EA_FAMILIAR) LongRestActor(*npc);
		}
		if (isShort) Display(texts.shortRest);
		Log(COMBAT, "5e", "restend kind={} result=done start={} time={}", isShort ? "short" : "long", start, Now());
		return true;
	}

}

}
