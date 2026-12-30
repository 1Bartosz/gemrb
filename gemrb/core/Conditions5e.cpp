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
#include "Conditions5e.h"

#include "ie_stats.h"

#include "Combat5e.h"
#include "DisplayMessage.h"
#include "Effect.h"
#include "EffectQueue.h"
#include "Game.h"
#include "Interface.h"
#include "Item.h"
#include "Map.h"
#include "Rest5e.h"
#include "Rules5e.h"
#include "Spell.h"
#include "Spells5e.h"

#include "GUI/GameControl.h"
#include "GameScript/GSUtils.h"
#include "Logging/Logging.h"
#include "Scriptable/Actor.h"

#include <algorithm>

namespace GemRB {

namespace Combat5e {

	static constexpr ieByte PORTRAIT_ICON_FATIGUE = 39;

	// local variables of actors
	static const ieVariable VAR_ID = "5E_ID";
	static const ieVariable VAR_LONG_REST = "5E_LONG_REST"; // game time of the last one
	static const ieVariable VAR_DAYS_AWAKE = "5E_DAYS_AWAKE"; // already counted as exhaustion
	// global variable
	static const ieVariable VAR_NEXT_ID = "5E_NEXT_ID";

	static EffectRef fx_condition_ref = { "5e:Condition", -1 };
	static EffectRef fx_repeat_save_ref = { "5e:RepeatSave", -1 };

	static const struct {
		Rules5e::Condition bit;
		const char* name; // for the log
		const char16_t* text; // for the message window, only of the new ones
	} conditions[] = {
		{ Rules5e::Blinded, "blinded", nullptr },
		{ Rules5e::Paralyzed, "paralyzed", nullptr },
		{ Rules5e::Petrified, "petrified", nullptr },
		{ Rules5e::Poisoned, "poisoned", nullptr },
		{ Rules5e::Restrained, "restrained", nullptr },
		{ Rules5e::Stunned, "stunned", nullptr },
		{ Rules5e::Unconscious, "unconscious", nullptr },
		{ Rules5e::Prone, "prone", u"Prone" },
		{ Rules5e::Grappled, "grappled", u"Grappled" },
		{ Rules5e::Frightened, "frightened", u"Frightened" },
		{ Rules5e::Charmed, "charmed", u"Charmed" },
		{ Rules5e::Incapacitated, "incapacitated", u"Incapacitated" }
	};

	static const struct {
		const char16_t* ended = u"No longer";
		const char16_t* charmed = u"Charmed: cannot harm this target";
		const char16_t* exhaustion = u"Exhaustion level";
	} texts;

	static ieDword Now()
	{
		return core->GetGame()->GameTime;
	}

	static void Display(const Actor& actor, String text)
	{
		if (!core->HasFeedback(FT_STATES) || core->GetGameControl()->InDialog()) return;
		displaymsg->DisplayStringName(std::move(text), GUIColors::WHITE, &actor);
	}

	bool IsActive(const Effect& fx)
	{
		const int mode = fx.TimingMode & 0xff;
		if (mode >= FX_DURATION_DELAY_LIMITED && mode <= FX_DURATION_AFTER_EXPIRES) return false;
		return mode != FX_DURATION_JUST_EXPIRED;
	}

	static ieWord FindPermanentID(const Actor& actor)
	{
		auto entry = actor.locals.find(VAR_ID);
		return entry == actor.locals.end() ? 0 : static_cast<ieWord>(entry->second);
	}

	ieWord GetPermanentID(Actor& actor)
	{
		ieWord id = FindPermanentID(actor);
		if (id) return id;

		// 0 means nobody
		auto& last = core->GetGame()->locals[VAR_NEXT_ID];
		last = last % 0xffff + 1;
		actor.locals[VAR_ID] = last;
		return static_cast<ieWord>(last);
	}

	void MarkCaster(Effect& fx)
	{
		if (fx.unknown2) return;
		Actor* caster = core->GetGame()->GetActorByGlobalID(fx.CasterID);
		if (caster) fx.unknown2 = GetPermanentID(*caster);
	}

	void MarkSpell(Actor& target, Effect& fx)
	{
		MarkCaster(fx);
		if (!fx.unknown2 || fx.SourceRef.IsEmpty()) return;
		auto iter = target.fxqueue.GetFirstEffect();
		while (Effect* other = target.fxqueue.GetNextEffect(iter)) {
			if (!other->unknown2 && other->CasterID == fx.CasterID && other->SourceRef == fx.SourceRef) {
				other->unknown2 = fx.unknown2;
			}
		}
	}

	// somebody in the same area who made the effect, dead or alive
	static const Actor* FindSource(const Actor& actor, const Effect& fx)
	{
		const Map* map = actor.GetCurrentArea();
		if (!fx.unknown2 || !map) return nullptr;
		int i = map->GetActorCount(true);
		while (i--) {
			const Actor* other = map->GetActor(i, true);
			if (FindPermanentID(*other) == fx.unknown2) return other;
		}
		return nullptr;
	}

	// calls the function for every active effect of the condition until it returns true
	template<typename FUNCTION>
	static bool AnyCondition(const Actor& actor, Condition condition, FUNCTION matches)
	{
		const ieDword opcode = EffectQueue::ResolveEffect(fx_condition_ref);
		auto iter = actor.fxqueue.GetFirstEffect();
		while (const Effect* fx = actor.fxqueue.GetNextEffect(iter)) {
			if (fx->Opcode != opcode || Condition(fx->Parameter2) != condition || !IsActive(*fx)) continue;
			if (matches(*fx)) return true;
		}
		return false;
	}

	static unsigned int GetEffectConditions(const Actor& actor)
	{
		const ieDword opcode = EffectQueue::ResolveEffect(fx_condition_ref);
		unsigned int found = 0;
		auto iter = actor.fxqueue.GetFirstEffect();
		while (const Effect* fx = actor.fxqueue.GetNextEffect(iter)) {
			if (fx->Opcode != opcode || !IsActive(*fx)) continue;
			switch (Condition(fx->Parameter2)) {
				case Condition::Prone:
					found |= Rules5e::Prone;
					break;
				case Condition::Grappled:
					found |= Rules5e::Grappled;
					break;
				case Condition::Frightened:
					found |= Rules5e::Frightened;
					break;
				case Condition::Charmed:
					found |= Rules5e::Charmed;
					break;
				case Condition::Poisoned:
					found |= Rules5e::Poisoned;
					break;
				case Condition::Incapacitated:
					found |= Rules5e::Incapacitated;
					break;
			}
		}
		return found;
	}

	unsigned int GetConditions(const Actor& actor)
	{
		unsigned int found = GetEffectConditions(actor);
		ieDword state = actor.GetStat(IE_STATE_ID);
		if (state & STATE_BLIND) found |= Rules5e::Blinded;
		if (state & STATE_POISONED) found |= Rules5e::Poisoned;
		if (state & (STATE_PETRIFIED | STATE_FROZEN)) found |= Rules5e::Petrified;

		// these overlap: stun, web and hold all set IE_HELD, sleep and web also STATE_HELPLESS
		if (state & STATE_SLEEP || IsDown(actor)) {
			found |= Rules5e::Unconscious;
		} else if (state & STATE_STUNNED) {
			found |= Rules5e::Stunned;
		} else if (actor.GetStat(IE_WEB) || actor.GetStat(IE_ENTANGLE)) {
			found |= Rules5e::Restrained;
		} else if (actor.GetStat(IE_HELD) || state & STATE_HELPLESS) {
			found |= Rules5e::Paralyzed;
		}
		return found;
	}

	unsigned int GetAttackerConditions(const Actor& attacker, const Actor& target)
	{
		unsigned int found = GetConditions(attacker);
		if (found & Rules5e::Frightened) {
			bool seen = AnyCondition(attacker, Condition::Frightened, [&attacker](const Effect& fx) {
				const Actor* source = FindSource(attacker, fx);
				return source && CanSee(&attacker, source, true, GA_NO_DEAD);
			});
			if (!seen) found &= ~Rules5e::Frightened;
		}
		if (found & Rules5e::Grappled) {
			bool byOther = AnyCondition(attacker, Condition::Grappled, [&attacker, &target](const Effect& fx) {
				return FindSource(attacker, fx) != &target;
			});
			if (!byOther) found &= ~Rules5e::Grappled;
		}
		return found;
	}

	bool CanAct(const Actor& actor)
	{
		return !Rules5e::IsIncapacitated(GetConditions(actor));
	}

	bool AreEnemies(const Actor& first, const Actor& second)
	{
		auto isGood = [](const Actor& actor) { return actor.GetStat(IE_EA) <= EA_GOODCUTOFF; };
		auto isEvil = [](const Actor& actor) { return actor.GetStat(IE_EA) >= EA_EVILCUTOFF; };
		return (isGood(first) && isEvil(second)) || (isEvil(first) && isGood(second));
	}

	bool IsThreatened(const Actor& shooter)
	{
		constexpr unsigned int reach = 5;
		constexpr unsigned int largestCreature = 10;
		constexpr int flags = GA_NO_SELF | GA_NO_DEAD | GA_NO_UNSCHEDULED | GA_NO_LOS;
		const Map* map = shooter.GetCurrentArea();
		if (!map) return false;
		for (const Actor* other : map->GetAllActorsInRadius(shooter.Pos, flags, reach + largestCreature, &shooter)) {
			if (!AreEnemies(shooter, *other) || !WithinPersonalRange(&shooter, other, reach)) continue;
			unsigned int found = GetConditions(*other);
			if (Rules5e::IsIncapacitated(found) || found & Rules5e::Blinded || shooter.IsInvisibleTo(other, 3)) continue;
			return true;
		}
		return false;
	}

	// a grapple needs a grappler who can act and is close enough
	static void EndBrokenGrapples(Actor& actor)
	{
		const ieDword opcode = EffectQueue::ResolveEffect(fx_condition_ref);
		auto iter = actor.fxqueue.GetFirstEffect();
		while (Effect* fx = actor.fxqueue.GetNextEffect(iter)) {
			if (fx->Opcode != opcode || Condition(fx->Parameter2) != Condition::Grappled || !IsActive(*fx)) continue;
			if (!fx->unknown2) continue; // not from a creature
			const Actor* source = FindSource(actor, *fx);
			bool holds = source && !(source->GetStat(IE_STATE_ID) & STATE_DEAD) && CanAct(*source);
			if (holds) {
				int reach = Clamp(static_cast<int>(source->GetWeaponRange(false)), 5, 10);
				holds = WithinPersonalRange(source, &actor, reach);
			}
			if (!holds) fx->TimingMode = FX_DURATION_JUST_EXPIRED;
		}
	}

	static bool IsLying(const Actor& actor)
	{
		unsigned int stance = actor.GetStance();
		return stance == IE_ANI_SLEEP || stance == IE_ANI_TWITCH || stance == IE_ANI_DIE;
	}

	static void UpdateProne(Actor& actor, unsigned int found)
	{
		ConditionState& state = actor.conditions5e;
		// nobody can stand up without speed
		constexpr unsigned int noSpeed = Rules5e::Grappled | Rules5e::Restrained;
		if (!(found & Rules5e::Prone) || Rules5e::IsIncapacitated(found) || found & noSpeed) {
			state.standingSince = 0;
			return;
		}
		if (!state.standingSince) {
			state.standingSince = Now();
		} else if (Now() - state.standingSince >= core->Time.round_size / 2) {
			actor.fxqueue.RemoveAllEffectsWithParam(fx_condition_ref, ieDword(Condition::Prone));
			if (IsLying(actor)) actor.SetStance(IE_ANI_GET_UP);
		}
	}

	void UpdateConditions(Actor& actor)
	{
		ConditionState& state = actor.conditions5e;
		if (actor.GetStat(IE_STATE_ID) & STATE_DEAD || actor.GetInternalFlag() & IF_REALLYDIED) {
			state = ConditionState();
			return;
		}

		EndBrokenGrapples(actor);
		unsigned int found = GetConditions(actor);
		// who wakes up is still lying on the ground
		if (state.known & ~found & Rules5e::Unconscious && !(found & Rules5e::Prone)) {
			Effect* fx = EffectQueue::CreateEffect(fx_condition_ref, 0, ieDword(Condition::Prone), FX_DURATION_INSTANT_PERMANENT);
			core->ApplyEffect(fx, &actor, &actor);
			found = GetConditions(actor);
			// the sleep effect of the engine gets up at once
			if (actor.GetStance() == IE_ANI_GET_UP) actor.SetStance(IE_ANI_TWITCH);
		}

		for (const auto& condition : conditions) {
			bool now = found & condition.bit;
			if (now == bool(state.known & condition.bit)) continue;
			Log(COMBAT, "5e", "condition actor={} name={} state={} time={}", actor.GetGlobalID(), condition.name, now ? "start" : "end", Now());
			if (condition.text) {
				Display(actor, now ? String(condition.text) : fmt::format(u"{} {}", texts.ended, condition.text));
			}
		}
		if (found & ~state.known & Rules5e::Prone && !IsLying(actor)) actor.SetStance(IE_ANI_SLEEP);
		state.known = found;
		UpdateProne(actor, found);
	}

	unsigned int WalkScale(const Actor& actor, unsigned int scale, const Point* nextStep)
	{
		unsigned int found = GetConditions(actor);
		if (found & (Rules5e::Grappled | Rules5e::Prone | Rules5e::Restrained)) return 0;
		if (found & Rules5e::Frightened && nextStep) {
			bool closer = AnyCondition(actor, Condition::Frightened, [&actor, nextStep](const Effect& fx) {
				const Actor* source = FindSource(actor, fx);
				if (!source || source->GetStat(IE_STATE_ID) & STATE_DEAD) return false;
				return SquaredDistance(*nextStep, source->Pos) < SquaredDistance(actor.Pos, source->Pos);
			});
			if (closer) return 0;
		}
		return Rules5e::ExhaustedWalkScale(scale, ExhaustionLevel(actor));
	}

	bool IsCharmedBy(const Actor& actor, const Scriptable* other)
	{
		if (!other || other->Type != ST_ACTOR || other == &actor) return false;
		return AnyCondition(actor, Condition::Charmed, [&actor, other](const Effect& fx) {
			return FindSource(actor, fx) == other;
		});
	}

	bool AvoidsTarget(const Scriptable* sender, const Actor* target)
	{
		if (!Enabled() || !sender || !target) return false;
		const Actor* actor = Scriptable::As<const Actor>(sender);
		if (!actor || !AreEnemies(*actor, *target)) return false;
		return IsCharmedBy(*actor, target) || IgnoresDown(*actor, *target);
	}

	static bool Forbid(const Actor& actor, const Scriptable& target, const char* kind)
	{
		Log(COMBAT, "5e", "blocked actor={} target={} kind={} time={}", actor.GetGlobalID(), target.GetGlobalID(), kind, Now());
		if (actor.InParty) Display(actor, texts.charmed);
		return true;
	}

	bool ForbidsAttack(const Actor& actor, const Scriptable* target)
	{
		return Enabled() && IsCharmedBy(actor, target) && Forbid(actor, *target, "attack");
	}

	bool ForbidsSpell(const Actor& actor, const Scriptable* target, const Spell& spell)
	{
		if (!Enabled() || !IsCharmedBy(actor, target)) return false;
		return (spell.Flags & SF_HOSTILE || spell.ContainsDamageOpcode()) && Forbid(actor, *target, "spell");
	}

	bool ForbidsItem(const Actor& actor, const Scriptable* target, const ITMExtHeader& header)
	{
		if (!Enabled() || !IsCharmedBy(actor, target)) return false;
		// items have no flag for it
		static EffectRef fx_damage_ref = { "Damage", -1 };
		const ieDword damage = EffectQueue::ResolveEffect(fx_damage_ref);
		bool harmful = std::any_of(header.features.begin(), header.features.end(), [damage](const Effect* fx) {
			return fx->Opcode == damage || fx->SavingThrowType;
		});
		return harmful && Forbid(actor, *target, "item");
	}

	int ExhaustionLevel(const Actor& actor)
	{
		return Clamp(static_cast<int>(actor.GetStat(IE_FATIGUE)), 0, Rules5e::DeadlyExhaustion);
	}

	void ChangeExhaustion(Actor& actor, int change, Scriptable* source)
	{
		int before = Clamp(static_cast<int>(actor.GetBase(IE_FATIGUE)), 0, Rules5e::DeadlyExhaustion);
		int level = Clamp(before + change, 0, Rules5e::DeadlyExhaustion);
		if (level == before || actor.GetStat(IE_STATE_ID) & STATE_DEAD) return;

		actor.SetBase(IE_FATIGUE, level);
		Log(COMBAT, "5e", "exhaustion actor={} before={} level={} time={}", actor.GetGlobalID(), before, level, Now());
		Display(actor, fmt::format(u"{} {}", texts.exhaustion, level));
		if (level == Rules5e::DeadlyExhaustion) actor.Die(source);
	}

	void UpdateExhaustion(Actor& actor)
	{
		if (actor.GetStat(IE_STATE_ID) & STATE_DEAD) return;
		auto rested = actor.locals.find(VAR_LONG_REST);
		if (rested == actor.locals.end()) {
			// a new character or a game from before 5e, where the stat had another meaning
			actor.locals[VAR_LONG_REST] = Now();
			actor.SetBase(IE_FATIGUE, 0);
			return;
		}

		ieDword days = Now() > rested->second ? (Now() - rested->second) / (24 * core->Time.hour_size) : 0;
		ieDword& counted = actor.locals[VAR_DAYS_AWAKE];
		if (days > counted) {
			int change = static_cast<int>(days - counted);
			counted = days;
			ChangeExhaustion(actor, change, nullptr);
		}

		if (ExhaustionLevel(actor)) actor.AddPortraitIcon(PORTRAIT_ICON_FATIGUE);
	}

	void LongRest(Actor& actor)
	{
		// the days before it are over, also when the time passed all at once
		actor.locals[VAR_LONG_REST] = Now();
		actor.locals[VAR_DAYS_AWAKE] = 0;
		RestoreHitDice(actor);
		ChangeExhaustion(actor, -1, nullptr);
		RemoveTemporaryHP(actor);
	}

	void SkipTime(Actor& actor, ieDword ticks)
	{
		auto rested = actor.locals.find(VAR_LONG_REST);
		if (rested != actor.locals.end()) rested->second += ticks;
	}

	bool HasRepeatedSaves(const Actor& actor)
	{
		return actor.fxqueue.HasEffect(fx_repeat_save_ref);
	}

	static unsigned int SaveType(const Effect& fx)
	{
		for (unsigned int type = 0; type < SaveCount; type++) {
			if (fx.Parameter2 & (1 << type)) return type;
		}
		Log(COMBAT, "5e", "warn reason=repeated-save-without-ability source={}", fx.SourceRef);
		return 0;
	}

	void RemoveSpell(Actor& actor, const ResRef& spell, ieWord caster)
	{
		auto iter = actor.fxqueue.GetFirstEffect();
		while (Effect* fx = actor.fxqueue.GetNextEffect(iter)) {
			if (fx->SourceRef == spell && fx->unknown2 == caster) fx->TimingMode = FX_DURATION_JUST_EXPIRED;
		}
	}

	void RollRepeatedSaves(Actor& actor)
	{
		const ieDword opcode = EffectQueue::ResolveEffect(fx_repeat_save_ref);
		auto iter = actor.fxqueue.GetFirstEffect();
		while (Effect* fx = actor.fxqueue.GetNextEffect(iter)) {
			if (fx->Opcode != opcode || !IsActive(*fx)) continue;
			SaveDice dice { core->Roll(1, 20, 0), core->Roll(1, 20, 0) };
			bool success = RollSave(actor, SaveType(*fx), dice, static_cast<int>(fx->Parameter1), true, ResistsMagic(actor, fx));
			Log(COMBAT, "5e", "repeat actor={} spell={} caster={} time={} result={}",
			    actor.GetGlobalID(), fx->SourceRef, fx->unknown2, Now(), success ? "success" : "fail");
			if (!success) continue;
			fx->TimingMode = FX_DURATION_JUST_EXPIRED;
			if (!fx->SourceRef.IsEmpty()) RemoveSpell(actor, fx->SourceRef, fx->unknown2);
		}
	}

}

}
