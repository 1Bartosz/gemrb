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

// What 5e spells do besides saving throws: concentration, temporary hit points and critical hits
// of spell attacks. The numbers are in Rules5e, the design in docs/FIELDS-5E.md of the IWD 5e project.

#ifndef SPELLS5E_H
#define SPELLS5E_H

#include "exports.h"
#include "ie_types.h"

#include <utility>
#include <vector>

namespace GemRB {

class Actor;
class EffectQueue;
class SPLExtHeader;
class Scriptable;
class Spell;
struct Effect;

namespace Combat5e {

	// not saved: damage of this tick by who dealt it, there is one saving throw for each of them
	struct ConcentrationState {
		std::vector<std::pair<ieDword, int>> damage;
	};

	// a new spell with concentration ends the old one, already when the casting starts
	void StartCasting(Actor& caster, const Spell& spell);
	// when the spell takes effect
	void Concentrate(Scriptable* caster, const Spell& spell, const SPLExtHeader& header);
	// ends the spell everywhere
	void EndConcentration(Actor& actor, const char* reason);
	// called on every tick
	void UpdateConcentration(Actor& actor);

	// before a queue of effects reaches a target; false if its caster lost concentration on the way
	bool PrepareEffects(EffectQueue& queue);
	// the spell attack opcode reports a critical hit to the queue it is in
	GEM_EXPORT void ReportSpellCritical();
	bool TakeSpellCritical();
	void DoubleDamageDice(Effect& fx);

	// temporary hit points go first; returns what is left for the real ones
	int TakeDamage(Actor& target, int damage, const Scriptable* hitter);
	// false if the target has better ones already
	GEM_EXPORT bool AddTemporaryHP(Actor& target, const Effect& fx);
	void RemoveTemporaryHP(Actor& actor);

}

}

#endif
