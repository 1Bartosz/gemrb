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

// 5e combat between actors: collects the inputs from their stats and items, rolls and logs.
// The rules themselves are in Rules5e, the data fields in docs/FIELDS-5E.md of the IWD 5e project.

#ifndef COMBAT5E_H
#define COMBAT5E_H

#include "Rules5e.h"

namespace GemRB {

class Actor;
struct WeaponInfo;

namespace Combat5e {

	struct Attack {
		Rules5e::AttackResult result;
		int damage;
	};

	bool Enabled();
	int ProficiencyBonus(const Actor& actor);
	Attack RollAttack(const Actor& attacker, const WeaponInfo& weapon, const Actor& target);

}

}

#endif
