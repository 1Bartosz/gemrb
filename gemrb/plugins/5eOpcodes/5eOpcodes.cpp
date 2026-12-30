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
// Effects of the 5e rules. Their numbers come from the effects.ids of the IWD 5e data pipeline;
// other games do not list the names, so there these effects do not exist.

#include "Combat5e.h"
#include "Conditions5e.h"
#include "EffectQueue.h"
#include "Game.h"
#include "Interface.h"
#include "Round5e.h"
#include "Spell.h"
#include "Spells5e.h"

#include "Scriptable/Actor.h"

using namespace GemRB;

#define PI_CHARMED  0
#define PI_POISONED 6
#define PI_HELD     13
#define PI_PANIC    36

// 0x160 5e:Condition, parameter2: Combat5e::Condition; what it does follows from being in the queue
static int fx_condition(Scriptable* /*Owner*/, Actor* target, Effect* fx)
{
	if (!target) return FX_NOT_APPLIED;
	Combat5e::MarkCaster(*fx);

	switch (Combat5e::Condition(fx->Parameter2)) {
		case Combat5e::Condition::Grappled:
			target->AddPortraitIcon(PI_HELD);
			break;
		case Combat5e::Condition::Frightened:
			target->AddPortraitIcon(PI_PANIC);
			break;
		case Combat5e::Condition::Charmed:
			target->AddPortraitIcon(PI_CHARMED);
			break;
		case Combat5e::Condition::Poisoned:
			target->AddPortraitIcon(PI_POISONED);
			break;
		default:
			break;
	}
	return FX_APPLIED;
}

// 0x161 5e:RepeatSave, parameter1: DC (0: of the caster), parameter2: ability as in the save type
static int fx_repeat_save(Scriptable* /*Owner*/, Actor* target, Effect* fx)
{
	if (!target) return FX_NOT_APPLIED;
	// the caster may be gone when the target rolls
	if (!fx->Parameter1) fx->Parameter1 = Combat5e::EffectDC(*target, fx);
	Combat5e::MarkSpell(*target, *fx);
	// also after loading a game
	if (!target->round5e.start) Combat5e::EnsureRound(*target);
	return FX_APPLIED;
}

// 0x162 5e:Concentration: on the caster, the spell is in SourceRef; Combat5e::Concentrate makes it
static int fx_concentration(Scriptable* /*Owner*/, Actor* target, Effect* /*fx*/)
{
	return target ? FX_APPLIED : FX_NOT_APPLIED;
}

// 0x163 5e:TemporaryHP, parameter1 and dice: points
static int fx_temporary_hp(Scriptable* /*Owner*/, Actor* target, Effect* fx)
{
	if (!target || !fx->Parameter1) return FX_NOT_APPLIED;
	if (fx->FirstApply && !Combat5e::AddTemporaryHP(*target, *fx)) return FX_NOT_APPLIED;
	return FX_APPLIED;
}

// 0x164 5e:SpellAttack, parameter1: fixed bonus (0: of the caster), parameter2: 0 ranged, 1 melee
// the first effect of a spell, a miss ends the rest
static int fx_spell_attack(Scriptable* /*Owner*/, Actor* target, Effect* fx)
{
	if (!target) return FX_NOT_APPLIED;
	const Actor* caster = Scriptable::As<const Actor>(GetCasterObject());
	// also a miss is an attack; hostile spells have told the target already
	if (caster && caster != target && !(fx->SourceFlags & SF_HOSTILE)) target->AttackedBy(caster);

	auto result = Combat5e::RollSpellAttack(caster, *target, fx->SourceRef, fx->Parameter2 == 1, static_cast<int>(fx->Parameter1));
	if (result == Rules5e::AttackResult::Miss) return FX_ABORT;
	if (result == Rules5e::AttackResult::Critical) Combat5e::ReportSpellCritical();
	return FX_NOT_APPLIED;
}

// 0x165 5e:Regeneration, parameter1: hit points per round, parameter2: damage types that stop it
static int fx_regeneration(Scriptable* /*Owner*/, Actor* target, Effect* /*fx*/)
{
	return target ? FX_APPLIED : FX_NOT_APPLIED;
}

// 0x168 5e:Stabilize, parameter1: DC of the caster's Medicine check, 0: no check
static int fx_stabilize(Scriptable* /*Owner*/, Actor* target, Effect* fx)
{
	if (target) Combat5e::TryStabilize(*target, Scriptable::As<const Actor>(GetCasterObject()), static_cast<int>(fx->Parameter1));
	return FX_NOT_APPLIED;
}

// 0x169 5e:Disengage, the action of the button
static int fx_disengage(Scriptable* /*Owner*/, Actor* target, Effect* /*fx*/)
{
	if (target) Combat5e::OrderDisengage(*target);
	return FX_NOT_APPLIED;
}

// 0x16A 5e:Shield, parameter1: bonus to armor class until the next round of the target
static int fx_shield(Scriptable* /*Owner*/, Actor* target, Effect* fx)
{
	if (target) Combat5e::RaiseShield(*target, static_cast<int>(fx->Parameter1));
	return FX_NOT_APPLIED;
}

// 0x166 5e:Resistance, parameter1: Rules5e::Resistance, parameter2: bit of the damage type
static int fx_resistance(Scriptable* /*Owner*/, Actor* target, Effect* fx)
{
	if (!target) return FX_NOT_APPLIED;
	Combat5e::AddResistance(*target, static_cast<int>(fx->Parameter2), static_cast<int>(fx->Parameter1));
	return FX_APPLIED;
}

// 0x167 5e:Exhaustion, parameter1: change of the level
static int fx_exhaustion(Scriptable* Owner, Actor* target, Effect* fx)
{
	if (target) Combat5e::ChangeExhaustion(*target, static_cast<int>(fx->Parameter1), Owner);
	return FX_NOT_APPLIED;
}

static EffectDesc effectnames[] = {
	EffectDesc("5e:Condition", fx_condition, 0, -1),
	EffectDesc("5e:RepeatSave", fx_repeat_save, 0, -1),
	EffectDesc("5e:Concentration", fx_concentration, 0, -1),
	EffectDesc("5e:TemporaryHP", fx_temporary_hp, EFFECT_DICED, -1),
	EffectDesc("5e:SpellAttack", fx_spell_attack, 0, -1),
	EffectDesc("5e:Resistance", fx_resistance, 0, -1),
	EffectDesc("5e:Regeneration", fx_regeneration, 0, -1),
	EffectDesc("5e:Stabilize", fx_stabilize, 0, -1),
	EffectDesc("5e:Disengage", fx_disengage, 0, -1),
	EffectDesc("5e:Shield", fx_shield, 0, -1),
	EffectDesc("5e:Exhaustion", fx_exhaustion, 0, -1),
	EffectDesc(nullptr, nullptr, 0, 0)
};

static void Register5eOpcodes(const CoreSettings&)
{
	core->RegisterOpcodes(sizeof(effectnames) / sizeof(EffectDesc) - 1, effectnames);
}

#include "plugindef.h"

GEMRB_PLUGIN(0x5E0FC0DE, "Effect opcodes for the 5e rules")
PLUGIN_INITIALIZER(Register5eOpcodes)
END_PLUGIN()
