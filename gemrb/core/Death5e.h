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

// Zero hit points in 5e: party members lie unconscious and roll death saves instead of dying,
// creatures with regeneration wait for their next round. Everything follows from the hit points,
// so healing ends it without any further work. The design is in docs/FIELDS-5E.md of the IWD 5e project.

#ifndef DEATH5E_H
#define DEATH5E_H

#include "exports.h"
#include "ie_types.h"

#include "Strings/String.h"

namespace GemRB {

class Actor;
class Scriptable;

namespace Combat5e {

	// not saved
	struct HealthState {
		bool known = false; // the first look at a creature is no news
		bool bloodied = false;
		unsigned int damageTypes = 0; // since the start of the last round
	};

	// no hit points, but not dead
	GEM_EXPORT bool IsDown(const Actor& actor);
	// true if losing the last hit point does not kill
	bool SurvivesZero(const Actor& actor);

	// damage after resistances and temporary hit points, before it is subtracted
	void LoseHitPoints(Actor& actor, int damage, int damageType, bool critical, Scriptable* hitter);
	// the critical hit of a spell attack, for the damage effects that follow
	void SetCriticalDamage(bool critical);

	// called on every tick
	void UpdateHealth(Actor& actor);
	// the actor needs rounds also outside of combat
	bool HasHealthRounds(const Actor& actor);
	void EndHealthRound(Actor& actor);
	void StartHealthRound(Actor& actor);

	// a successful check or magic ends the death saves
	GEM_EXPORT void Stabilize(Actor& actor);
	// dc 0: no check
	GEM_EXPORT void TryStabilize(Actor& actor, const Actor* helper, int dc);

	// for scripts: enemies leave the fallen alone while they see somebody else
	bool IgnoresDown(const Actor& attacker, const Actor& target);
	// who is attacked instead, or null
	Actor* FindOtherTarget(const Actor& attacker, const Actor& target);

	// for tooltips, empty without anything special
	String HealthText(const Actor& actor);

}

}

#endif
