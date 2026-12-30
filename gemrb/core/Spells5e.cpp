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
#include "Spells5e.h"

#include "ie_stats.h"

#include "Combat5e.h"
#include "DisplayMessage.h"
#include "Effect.h"
#include "EffectQueue.h"
#include "Game.h"
#include "Interface.h"
#include "Map.h"
#include "Projectile.h"
#include "Rules5e.h"
#include "Spell.h"

#include "GUI/GameControl.h"
#include "Logging/Logging.h"
#include "Scriptable/Actor.h"

#include <algorithm>

namespace GemRB {

namespace Combat5e {

	// SPL header flag
	static constexpr ieDword SPELL_CONCENTRATION5E = 1 << 28;
	static constexpr ieDword SOURCE_SPELL = 2;
	static constexpr unsigned int CONSTITUTION_SAVE = 2;

	// parameter1: game time of the start
	static EffectRef fx_concentration_ref = { "5e:Concentration", -1 };
	static EffectRef fx_temporary_hp_ref = { "5e:TemporaryHP", -1 };

	static const struct {
		const char16_t* start = u"Concentrating on";
		const char16_t* end = u"Concentration ended";
		const char16_t* temporary = u"Temporary hit points:";
		const char16_t* absorbed = u"Temporary hit points absorb";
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

	static Effect* FindActive(Actor& actor, EffectRef& ref)
	{
		const ieDword opcode = EffectQueue::ResolveEffect(ref);
		auto iter = actor.fxqueue.GetFirstEffect();
		while (Effect* fx = actor.fxqueue.GetNextEffect(iter)) {
			if (fx->Opcode == opcode && IsActive(*fx)) return fx;
		}
		return nullptr;
	}

	static void LogConcentration(const Actor& actor, const ResRef& spell, const char* state, const char* reason)
	{
		Log(COMBAT, "5e", "conc actor={} spell={} state={} reason={} time={}", actor.GetGlobalID(), spell, state, reason, Now());
	}

	void StartCasting(Actor& caster, const Spell& spell)
	{
		if (Enabled() && spell.Flags & SPELL_CONCENTRATION5E) EndConcentration(caster, "new");
	}

	void Concentrate(Scriptable* self, const Spell& spell, const SPLExtHeader& header)
	{
		Actor* caster = Scriptable::As<Actor>(self);
		if (!caster || !Enabled() || !(spell.Flags & SPELL_CONCENTRATION5E)) return;
		const Effect* old = FindActive(*caster, fx_concentration_ref);
		// some spells make several projectiles at once
		if (old && old->SourceRef == spell.Name && old->Parameter1 == Now()) return;
		EndConcentration(*caster, "new");

		ieDword seconds = 0;
		for (const Effect& feature : header.features) {
			if (feature.TimingMode == FX_DURATION_INSTANT_LIMITED) seconds = std::max(seconds, feature.Duration);
		}
		Effect* fx = EffectQueue::CreateEffect(fx_concentration_ref, Now(), 0, seconds ? FX_DURATION_INSTANT_LIMITED : FX_DURATION_INSTANT_PERMANENT);
		if (!fx) return;
		fx->Duration = seconds;
		fx->SourceRef = spell.Name;
		fx->unknown2 = GetPermanentID(*caster);
		core->ApplyEffect(fx, caster, caster);
		LogConcentration(*caster, spell.Name, "start", "cast");
		Display(*caster, fmt::format(u"{} {}", texts.start, core->GetString(spell.SpellName)));
	}

	static bool HasSpellEffect(Projectile& projectile, const ResRef& spell)
	{
		const EffectQueue& queue = projectile.GetEffects();
		auto iter = queue.GetFirstEffect();
		while (const Effect* fx = queue.GetNextEffect(iter)) {
			if (fx->SourceType == SOURCE_SPELL && fx->SourceRef == spell) return true;
		}
		return false;
	}

	// effects on creatures and areas like webs, in all areas that are in memory
	static void RemoveSpellEverywhere(Actor& caster, const ResRef& spell)
	{
		const ieWord id = GetPermanentID(caster);
		const Game* game = core->GetGame();
		for (size_t index = 0; index < game->GetLoadedMapCount(); index++) {
			const Map* map = game->GetMap(static_cast<unsigned int>(index));
			if (!map) continue;
			int i = map->GetActorCount(true);
			while (i--) {
				RemoveSpell(*map->GetActor(i, true), spell, id);
			}
			proIterator iter;
			size_t count = map->GetProjectileCount(iter);
			while (count--) {
				Projectile* projectile = map->GetNextProjectile(iter);
				++iter;
				if (projectile->GetCaster() == caster.GetGlobalID() && HasSpellEffect(*projectile, spell)) projectile->Cleanup();
			}
		}
		RemoveSpell(caster, spell, id);
	}

	void EndConcentration(Actor& actor, const char* reason)
	{
		if (!Enabled()) return;
		actor.concentration5e.damage.clear();
		while (Effect* fx = FindActive(actor, fx_concentration_ref)) {
			const ResRef spell = fx->SourceRef;
			fx->TimingMode = FX_DURATION_JUST_EXPIRED;
			LogConcentration(actor, spell, "end", reason);
			Display(actor, texts.end);
			RemoveSpellEverywhere(actor, spell);
		}
	}

	void UpdateConcentration(Actor& actor)
	{
		const Effect* fx = FindActive(actor, fx_concentration_ref);
		if (!fx) {
			actor.concentration5e.damage.clear();
			return;
		}
		if (actor.GetStat(IE_STATE_ID) & STATE_DEAD) {
			EndConcentration(actor, "dead");
			return;
		}
		if (!CanAct(actor)) {
			EndConcentration(actor, "incapacitated");
			return;
		}

		const ResRef spell = fx->SourceRef;
		std::vector<std::pair<ieDword, int>> hits;
		hits.swap(actor.concentration5e.damage);
		for (const auto& hit : hits) {
			int dc = Rules5e::ConcentrationDC(hit.second);
			SaveDice dice { core->Roll(1, 20, 0), core->Roll(1, 20, 0) };
			bool success = RollSave(actor, CONSTITUTION_SAVE, dice, dc, true);
			Log(COMBAT, "5e", "conccheck actor={} spell={} hitter={} damage={} dc={} time={} result={}",
			    actor.GetGlobalID(), spell, hit.first, hit.second, dc, Now(), success ? "success" : "fail");
			if (success) continue;
			EndConcentration(actor, "damage");
			return;
		}
	}

	bool PrepareEffects(EffectQueue& queue)
	{
		if (!Enabled()) return true;
		auto iter = queue.GetFirstEffect();
		while (Effect* fx = queue.GetNextEffect(iter)) {
			if (fx->SourceType != SOURCE_SPELL || !(fx->SourceFlags & SPELL_CONCENTRATION5E)) continue;
			Actor* caster = core->GetGame()->GetActorByGlobalID(fx->CasterID);
			if (!caster) continue; // a trap
			const Effect* active = FindActive(*caster, fx_concentration_ref);
			if (!active || active->SourceRef != fx->SourceRef) return false;
			fx->unknown2 = GetPermanentID(*caster);
		}
		return true;
	}

	static bool spellCritical = false;

	void ReportSpellCritical()
	{
		spellCritical = true;
	}

	bool TakeSpellCritical()
	{
		return std::exchange(spellCritical, false);
	}

	void DoubleDamageDice(Effect& fx)
	{
		static EffectRef fx_damage_ref = { "Damage", -1 };
		if (static_cast<int>(fx.Opcode) != EffectQueue::ResolveEffect(fx_damage_ref)) return;
		fx.DiceThrown = Rules5e::DamageDiceCount(static_cast<int>(fx.DiceThrown), true);
	}

	int TakeDamage(Actor& target, int damage, const Scriptable* hitter)
	{
		if (!Enabled() || damage <= 0) return damage;

		if (FindActive(target, fx_concentration_ref)) {
			// a weapon with extra damage is still one source
			auto& hits = target.concentration5e.damage;
			ieDword id = hitter ? hitter->GetGlobalID() : 0;
			auto entry = std::find_if(hits.begin(), hits.end(), [id](const auto& hit) { return hit.first == id; });
			if (entry == hits.end()) {
				hits.emplace_back(id, damage);
			} else {
				entry->second += damage;
			}
		}

		Effect* fx = FindActive(target, fx_temporary_hp_ref);
		if (!fx) return damage;
		int before = static_cast<int>(fx->Parameter1);
		auto outcome = Rules5e::AbsorbDamage(before, damage);
		fx->Parameter1 = outcome.temporary;
		if (outcome.temporary <= 0) fx->TimingMode = FX_DURATION_JUST_EXPIRED;
		Log(COMBAT, "5e", "temphp actor={} state=damage before={} left={} damage={} after={} time={}",
		    target.GetGlobalID(), before, outcome.temporary, damage, outcome.damage, Now());
		Display(target, fmt::format(u"{} {} ({})", texts.absorbed, damage - outcome.damage, outcome.temporary));
		return outcome.damage;
	}

	bool AddTemporaryHP(Actor& target, const Effect& added)
	{
		Effect* old = FindActive(target, fx_temporary_hp_ref);
		int before = old ? static_cast<int>(old->Parameter1) : 0;
		int points = static_cast<int>(added.Parameter1);
		bool better = Rules5e::ReplacesTemporaryHP(before, points);
		Log(COMBAT, "5e", "temphp actor={} state={} before={} left={} damage=0 after=0 time={}",
		    target.GetGlobalID(), better ? "new" : "kept", before, better ? points : before, Now());
		if (!better) return false;
		if (old) old->TimingMode = FX_DURATION_JUST_EXPIRED;
		Display(target, fmt::format(u"{} {}", texts.temporary, points));
		return true;
	}

	void RemoveTemporaryHP(Actor& actor)
	{
		actor.fxqueue.RemoveAllEffects(fx_temporary_hp_ref);
	}

}

}
