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
// 5e conditions of actors: the ones of the engine (sleep, stun, web...) and new ones from effects.
// Attack and save modifiers of conditions are in Rules5e, the design in docs/FIELDS-5E.md of the
// IWD 5e project.

#ifndef CONDITIONS5E_H
#define CONDITIONS5E_H

#include "exports.h"
#include "ie_types.h"

#include "Region.h"

namespace GemRB {

class Actor;
class ITMExtHeader;
class Scriptable;
class Spell;
struct Effect;

namespace Combat5e {

	// parameter2 of the effect 5e:Condition
	enum class Condition : ieDword {
		Prone = 1,
		Grappled = 2,
		Frightened = 3,
		Charmed = 4,
		Poisoned = 5,
		Incapacitated = 6
	};

	// not saved, everything here follows from the effects again after loading
	struct ConditionState {
		unsigned int known = 0; // Rules5e::Condition bits of the previous tick
		ieDword standingSince = 0; // game time when a prone actor started to stand up, 0: lying
	};

	// false for effects that wait for their delay or have expired
	bool IsActive(const Effect& fx);

	// Rules5e::Condition bits, without Invisible: that one depends on the observer
	unsigned int GetConditions(const Actor& actor);
	// only what matters in an attack against the target
	unsigned int GetAttackerConditions(const Actor& attacker, const Actor& target);
	// one of them on the side of the party, the other one hostile
	bool AreEnemies(const Actor& first, const Actor& second);
	// actions, bonus actions and reactions
	bool CanAct(const Actor& actor);
	// an enemy next to somebody with a ranged weapon
	bool IsThreatened(const Actor& shooter);

	// called on every tick
	void UpdateConditions(Actor& actor);
	// the scale is the time per distance, 0 if the actor cannot move to the next step at all
	unsigned int WalkScale(const Actor& actor, unsigned int scale, const Point* nextStep);

	bool IsCharmedBy(const Actor& actor, const Scriptable* other);
	// for scripts: a charmed creature looks for other enemies
	bool AvoidsTarget(const Scriptable* sender, const Actor* target);
	// true if charm forbids it; tells the player why
	bool ForbidsAttack(const Actor& actor, const Scriptable* target);
	bool ForbidsSpell(const Actor& actor, const Scriptable* target, const Spell& spell);
	bool ForbidsItem(const Actor& actor, const Scriptable* target, const ITMExtHeader& header);

	int ExhaustionLevel(const Actor& actor);
	GEM_EXPORT void ChangeExhaustion(Actor& actor, int change, Scriptable* source);
	// one level for each day without a long rest
	void UpdateExhaustion(Actor& actor);
	void LongRest(Actor& actor);
	// time that nobody in the game has noticed, for example in cutscenes
	void SkipTime(Actor& actor, ieDword ticks);

	// global IDs change when a game is loaded, these numbers do not
	GEM_EXPORT ieWord GetPermanentID(Actor& actor);
	// effects remember their caster by the permanent number
	GEM_EXPORT void MarkCaster(Effect& fx);
	// also the other effects of the same spell from the same caster
	GEM_EXPORT void MarkSpell(Actor& target, Effect& fx);

	// all effects of a spell from the caster with this permanent number
	void RemoveSpell(Actor& actor, const ResRef& spell, ieWord caster);
	bool HasRepeatedSaves(const Actor& actor);
	// at the end of the actor's round; a success removes the whole spell
	void RollRepeatedSaves(Actor& actor);

}

}

#endif
