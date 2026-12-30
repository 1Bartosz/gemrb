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
#include "Death5e.h"

#include "damages.h"
#include "ie_stats.h"

#include "Combat5e.h"
#include "DisplayMessage.h"
#include "Effect.h"
#include "EffectQueue.h"
#include "Game.h"
#include "Interface.h"
#include "Map.h"
#include "Rules5e.h"

#include "GUI/GameControl.h"
#include "GameScript/GSUtils.h"
#include "Logging/Logging.h"
#include "Scriptable/Actor.h"

#include <algorithm>
#include <utility>

namespace GemRB {

namespace Combat5e {

	// variables of the actor, they are saved with it
	static const ieVariable VAR_SUCCESSES = "5E_DEATH_OK";
	static const ieVariable VAR_FAILURES = "5E_DEATH_BAD"; // exists as long as the actor is down
	static const ieVariable VAR_STABLE = "5E_STABLE"; // game time of waking up, 0: not stable

	// parameter1: hit points per round, parameter2: damage types that stop it
	static EffectRef fx_regeneration_ref = { "5e:Regeneration", -1 };

	static const struct {
		const char16_t* bloodied = u"Bloodied";
		const char16_t* down = u"Unconscious and dying";
		const char16_t* stable = u"Unconscious but stable";
		const char16_t* regenerates = u"Unconscious";
		const char16_t* awake = u"Conscious again";
		const char16_t* deathSave = u"Death save";
		const char16_t* successes = u"successes";
		const char16_t* failures = u"failures";
	} texts;

	static ieDword Now()
	{
		return core->GetGame()->GameTime;
	}

	static int HitPoints(const Actor& actor)
	{
		return static_cast<int>(actor.GetBase(IE_HITPOINTS));
	}

	static int MaxHitPoints(const Actor& actor)
	{
		return static_cast<int>(actor.GetStat(IE_MAXHITPOINTS));
	}

	static bool IsDead(const Actor& actor)
	{
		return actor.GetInternalFlag() & IF_REALLYDIED || actor.GetBase(IE_STATE_ID) & STATE_DEAD;
	}

	static ieDword GetVariable(const Actor& actor, const ieVariable& name)
	{
		auto found = actor.locals.find(name);
		return found == actor.locals.end() ? 0 : found->second;
	}

	static void Display(const Actor& actor, String text)
	{
		if (!core->HasFeedback(FT_STATES) || core->GetGameControl()->InDialog()) return;
		displaymsg->DisplayStringName(std::move(text), GUIColors::WHITE, &actor);
	}

	static void LogDown(const Actor& actor, const char* state)
	{
		Log(COMBAT, "5e", "down actor={} state={} ok={} bad={} time={}", actor.GetGlobalID(), state,
		    GetVariable(actor, VAR_SUCCESSES), GetVariable(actor, VAR_FAILURES), Now());
	}

	template<typename F>
	static bool ForRegeneration(const Actor& actor, const F& use)
	{
		const ieDword opcode = EffectQueue::ResolveEffect(fx_regeneration_ref);
		auto iter = actor.fxqueue.GetFirstEffect();
		while (const Effect* fx = actor.fxqueue.GetNextEffect(iter)) {
			if (fx->Opcode == opcode && IsActive(*fx) && use(*fx)) return true;
		}
		return false;
	}

	static bool Regenerates(const Actor& actor)
	{
		return ForRegeneration(actor, [](const Effect&) { return true; });
	}

	bool SurvivesZero(const Actor& actor)
	{
		return Enabled() && !IsDead(actor) && (actor.InParty || Regenerates(actor));
	}

	bool IsDown(const Actor& actor)
	{
		return HitPoints(actor) <= 0 && SurvivesZero(actor);
	}

	static void ClearDeathSaves(Actor& actor)
	{
		actor.locals.erase(VAR_SUCCESSES);
		actor.locals.erase(VAR_FAILURES);
		actor.locals.erase(VAR_STABLE);
	}

	static void AddFailures(Actor& actor, int count, Scriptable* hitter)
	{
		ieDword& failures = actor.locals[VAR_FAILURES];
		failures += count;
		if (failures < Rules5e::DEATH_SAVES) return;
		LogDown(actor, "dead");
		ClearDeathSaves(actor);
		actor.Die(hitter);
	}

	void Stabilize(Actor& actor)
	{
		if (!IsDown(actor) || GetVariable(actor, VAR_STABLE)) return;
		int hours = core->Roll(1, 4, 0);
		actor.locals[VAR_SUCCESSES] = 0;
		actor.locals[VAR_FAILURES] = 0;
		actor.locals[VAR_STABLE] = Now() + hours * core->Time.hour_size;
		LogDown(actor, "stable");
		Display(actor, texts.stable);
	}

	void TryStabilize(Actor& actor, const Actor* helper, int dc)
	{
		if (!IsDown(actor)) return;
		if (dc) {
			// Medicine; skills with proficiency come with the classes
			int wisdom = helper ? Rules5e::AbilityModifier(static_cast<int>(helper->GetStat(IE_WIS))) : 0;
			int d20 = core->Roll(1, 20, 0);
			bool success = d20 + wisdom >= dc;
			Log(COMBAT, "5e", "medicine actor={} target={} d20={} ability={} dc={} result={}",
			    helper ? helper->GetGlobalID() : 0, actor.GetGlobalID(), d20, wisdom, dc, success ? "success" : "fail");
			if (!success) return;
		}
		Stabilize(actor);
	}

	static bool criticalDamage = false;

	void SetCriticalDamage(bool critical)
	{
		criticalDamage = critical;
	}

	void LoseHitPoints(Actor& actor, int damage, int damageType, bool critical, Scriptable* hitter)
	{
		if (!Enabled() || damage <= 0 || IsDead(actor)) return;
		actor.health5e.damageTypes |= damageType;
		if (!SurvivesZero(actor)) return;
		// the body stays whole, it can be raised
		if (actor.InParty) actor.LastDamageType &= ~DAMAGE_CHUNKING;
		if (Regenerates(actor)) EnsureRound(actor);
		int hitPoints = HitPoints(actor);
		if (!actor.InParty || damage < hitPoints) return;

		if (Rules5e::IsMassiveDamage(hitPoints, damage, MaxHitPoints(actor))) {
			LogDown(actor, "massive");
			ClearDeathSaves(actor);
			actor.Die(hitter);
		} else if (hitPoints <= 0) {
			// a stable creature starts again
			if (GetVariable(actor, VAR_STABLE)) actor.locals[VAR_STABLE] = 0;
			int failures = Rules5e::FailuresFromDamage(critical || criticalDamage);
			Log(COMBAT, "5e", "downhit actor={} damage={} failures={} time={}", actor.GetGlobalID(), damage, failures, Now());
			AddFailures(actor, failures, hitter);
		}
	}

	static void Fall(Actor& actor)
	{
		actor.locals[VAR_SUCCESSES] = 0;
		actor.locals[VAR_FAILURES] = 0;
		actor.locals[VAR_STABLE] = 0;
		LogDown(actor, "start");
		if (actor.InParty) Display(actor, texts.down);

		actor.StopAttack();
		actor.ClearActions();
		actor.ClearPath(true);
		actor.SetModal(Modal::None);
		core->GetGame()->SelectActor(&actor, false, SELECT_NORMAL);
		// the first save is at the end of this round
		EnsureRound(actor);
	}

	static void UpdateBloodied(Actor& actor)
	{
		HealthState& state = actor.health5e;
		bool bloodied = Rules5e::IsBloodied(HitPoints(actor), MaxHitPoints(actor));
		if (state.known && bloodied != state.bloodied) {
			Log(COMBAT, "5e", "bloodied actor={} state={} hp={} max={} time={}",
			    actor.GetGlobalID(), bloodied ? "start" : "end", HitPoints(actor), MaxHitPoints(actor), Now());
			if (bloodied && !IsDown(actor)) {
				actor.overHead.SetText(texts.bloodied);
				Display(actor, texts.bloodied);
			}
		}
		state.known = true;
		state.bloodied = bloodied;
	}

	void UpdateHealth(Actor& actor)
	{
		if (IsDead(actor)) {
			actor.health5e = HealthState();
			return;
		}
		UpdateBloodied(actor);

		bool before = actor.locals.find(VAR_FAILURES) != actor.locals.end();
		bool down = IsDown(actor);
		if (down && !before) Fall(actor);
		if (!down && before) {
			LogDown(actor, "end");
			ClearDeathSaves(actor);
			if (actor.InParty) Display(actor, texts.awake);
		}
		if (!down) return;

		unsigned int stance = actor.GetStance();
		if (stance != IE_ANI_SLEEP && stance != IE_ANI_TWITCH && stance != IE_ANI_DIE) actor.SetStance(IE_ANI_SLEEP);
		ieDword stable = GetVariable(actor, VAR_STABLE);
		if (stable && Now() >= stable) actor.SetBase(IE_HITPOINTS, 1);
	}

	bool HasHealthRounds(const Actor& actor)
	{
		if (IsDown(actor) && !GetVariable(actor, VAR_STABLE)) return true;
		return Enabled() && !IsDead(actor) && HitPoints(actor) < MaxHitPoints(actor) && Regenerates(actor);
	}

	void EndHealthRound(Actor& actor)
	{
		if (!actor.InParty || !IsDown(actor) || GetVariable(actor, VAR_STABLE)) return;
		int d20 = core->Roll(1, 20, 0);
		int modifier = -Rules5e::ExhaustionPenalty(ExhaustionLevel(actor));
		auto save = Rules5e::ResolveDeathSave(d20, modifier);
		ieDword& successes = actor.locals[VAR_SUCCESSES];
		successes += save.successes;
		int failures = static_cast<int>(GetVariable(actor, VAR_FAILURES)) + save.failures;
		Log(COMBAT, "5e", "deathsave actor={} d20={} exh={} ok={} bad={} time={}", actor.GetGlobalID(), d20, modifier, successes, failures, Now());
		Display(actor, fmt::format(u"{}: {} ({} {}, {} {})", texts.deathSave, d20, successes, texts.successes, failures, texts.failures));
		if (save.recovers) {
			actor.SetBase(IE_HITPOINTS, 1);
		} else if (successes >= Rules5e::DEATH_SAVES) {
			Stabilize(actor);
		} else if (save.failures) {
			AddFailures(actor, save.failures, nullptr);
		}
	}

	void StartHealthRound(Actor& actor)
	{
		if (!Enabled() || IsDead(actor)) return;
		unsigned int types = std::exchange(actor.health5e.damageTypes, 0);
		int points = 0;
		bool blocked = false;
		ForRegeneration(actor, [&](const Effect& fx) {
			if (fx.Parameter2 & types) {
				blocked = true;
			} else {
				points += static_cast<int>(fx.Parameter1);
			}
			return false;
		});
		int before = HitPoints(actor);
		int missing = MaxHitPoints(actor) - before;
		if (missing <= 0 || (!points && !blocked)) return;

		int healed = std::min(points, missing);
		if (healed) actor.SetBase(IE_HITPOINTS, before + healed);
		Log(COMBAT, "5e", "regeneration actor={} before={} points={} blocked={} time={}", actor.GetGlobalID(), before, healed, int(blocked), Now());
		if (before <= 0 && !healed && !actor.InParty) {
			LogDown(actor, "dead");
			actor.Die(nullptr);
		}
	}

	static bool AreEnemies(const Actor& first, const Actor& second)
	{
		ieDword one = first.GetStat(IE_EA);
		ieDword two = second.GetStat(IE_EA);
		return (one <= EA_GOODCUTOFF && two >= EA_EVILCUTOFF) || (one >= EA_EVILCUTOFF && two <= EA_GOODCUTOFF);
	}

	Actor* FindOtherTarget(const Actor& attacker, const Actor& target)
	{
		// the player decides for the party
		if (attacker.InParty || !IsDown(target) || !AreEnemies(attacker, target)) return nullptr;
		const Map* map = attacker.GetCurrentArea();
		if (!map) return nullptr;

		Actor* nearest = nullptr;
		unsigned int best = 0;
		int i = map->GetActorCount(true);
		while (i--) {
			Actor* other = map->GetActor(i, true);
			if (other == &target || !AreEnemies(attacker, *other) || IsDown(*other)) continue;
			if (!CanSee(&attacker, other, true, GA_NO_DEAD | GA_NO_UNSCHEDULED | GA_NO_HIDDEN)) continue;
			unsigned int distance = PersonalDistance(&attacker, other);
			if (nearest && distance >= best) continue;
			nearest = other;
			best = distance;
		}
		return nearest;
	}

	bool IgnoresDown(const Actor& attacker, const Actor& target)
	{
		return FindOtherTarget(attacker, target);
	}

	String HealthText(const Actor& actor)
	{
		if (!Enabled() || IsDead(actor)) return String();
		if (IsDown(actor) && !actor.InParty) return texts.regenerates;
		if (IsDown(actor)) return GetVariable(actor, VAR_STABLE) ? texts.stable : texts.down;
		if (actor.HasVisibleHP() && Rules5e::IsBloodied(HitPoints(actor), MaxHitPoints(actor))) return texts.bloodied;
		return String();
	}

}

}
