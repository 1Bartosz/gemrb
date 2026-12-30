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

// 5e rests: a short one of an hour, where characters spend their hit dice, and a long one that
// restores everything but needs a safe place or an area cleared of enemies.
// The design is in docs/FIELDS-5E.md of the IWD 5e project.

#ifndef REST5E_H
#define REST5E_H

#include "exports.h"

#include "Strings/String.h"

namespace GemRB {

class Actor;
class Map;

namespace Combat5e {

	// how a long rest is possible in an area, from 5erest.2da
	enum class RestRule {
		Cleared, // the default
		Safe, // inns and temples
		Allowed, // also with enemies, e.g. because nobody can reach them
		Forbidden,
		Respawn // cleared, but new enemies may come
	};
	RestRule GetRestRule(const Map& area);

	// called for every creature on every tick
	void NoteEnemy(Map& area, const Actor& actor);

	// false: the reason waits in TakeRestRefusal; inn: the place does not matter
	bool CanRest(const Map& area, bool isShort, bool inn);
	// empty if the last refusal has another reason; asking forgets it
	GEM_EXPORT String TakeRestRefusal();

	// passes the time; false if enemies interrupted it. Scripts rest without any checks.
	bool RestParty(Map& area, bool isShort, bool inn, bool scripted);

	// a part of every long rest, also of those from scripts for a single actor
	void RestoreHitDice(Actor& actor);

}

}

#endif
