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

#include "../../core/Rules5e.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace GemRB {

using Fields = std::map<std::string, std::string>;

static std::vector<std::string> Split(const std::string& text, char separator)
{
	std::vector<std::string> parts;
	std::stringstream stream(text);
	std::string part;
	while (std::getline(stream, part, separator)) {
		parts.push_back(part);
	}
	return parts;
}

static Fields ParseFields(const std::string& text)
{
	Fields fields;
	for (const auto& pair : Split(text, ';')) {
		size_t pos = pair.find('=');
		fields[pair.substr(0, pos)] = pair.substr(pos + 1);
	}
	return fields;
}

static std::string ResultName(Rules5e::AttackResult result)
{
	switch (result) {
		case Rules5e::AttackResult::Miss:
			return "miss";
		case Rules5e::AttackResult::Hit:
			return "hit";
		default:
			return "crit";
	}
}

static unsigned int ParseCondition(const std::string& name)
{
	static const std::map<std::string, unsigned int> conditions = {
		{ "none", 0 },
		{ "blinded", Rules5e::Blinded },
		{ "invisible", Rules5e::Invisible },
		{ "paralyzed", Rules5e::Paralyzed },
		{ "petrified", Rules5e::Petrified },
		{ "poisoned", Rules5e::Poisoned },
		{ "restrained", Rules5e::Restrained },
		{ "stunned", Rules5e::Stunned },
		{ "unconscious", Rules5e::Unconscious },
		{ "prone", Rules5e::Prone },
		{ "grappled", Rules5e::Grappled },
		{ "frightened", Rules5e::Frightened },
		{ "charmed", Rules5e::Charmed },
		{ "incapacitated", Rules5e::Incapacitated }
	};
	return conditions.at(name);
}

// saves, armor, resistances and conditions
static Fields EvaluateDefense(const std::string& function, const Fields& input)
{
	auto number = [&input](const char* name) { return std::stoi(input.at(name)); };
	using std::to_string;

	if (function == "martial") {
		static const std::map<std::string, Rules5e::MartialAccess> access = {
			{ "none", Rules5e::MartialAccess::None },
			{ "all", Rules5e::MartialAccess::All },
			{ "light", Rules5e::MartialAccess::Light },
			{ "finesse_light", Rules5e::MartialAccess::FinesseOrLight }
		};
		bool proficient = Rules5e::HasMartialProficiency(access.at(input.at("access")), number("light"), number("finesse"));
		return { { "proficient", to_string(int(proficient)) } };
	} else if (function == "conditions") {
		auto modifiers = Rules5e::ConditionModifiers(ParseCondition(input.at("attacker")), ParseCondition(input.at("target")), number("near"));
		return { { "advantage", to_string(int(modifiers.advantage)) },
			 { "disadvantage", to_string(int(modifiers.disadvantage)) },
			 { "autocrit", to_string(int(modifiers.autoCritical)) } };
	} else if (function == "save-conditions") {
		static const std::vector<std::string> abilities = { "str", "dex", "con", "int", "wis", "cha" };
		auto position = std::find(abilities.begin(), abilities.end(), input.at("ability"));
		auto modifiers = Rules5e::ConditionSaveModifiers(ParseCondition(input.at("condition")), static_cast<int>(position - abilities.begin()));
		return { { "advantage", to_string(int(modifiers.advantage)) },
			 { "disadvantage", to_string(int(modifiers.disadvantage)) },
			 { "autofail", to_string(int(modifiers.autoFailure)) } };
	} else if (function == "incapacitated") {
		return { { "incapacitated", to_string(int(Rules5e::IsIncapacitated(ParseCondition(input.at("condition"))))) } };
	} else if (function == "exhaustion") {
		int level = number("level");
		return { { "penalty", to_string(Rules5e::ExhaustionPenalty(level)) },
			 { "scale", to_string(Rules5e::ExhaustedWalkScale(number("scale"), level)) } };
	} else if (function == "shield-helps") {
		return { { "helps", to_string(int(Rules5e::ShieldHelps(number("total"), number("ac"), number("bonus")))) } };
	} else if (function == "hit-die") {
		int constitution = number("con");
		return { { "worth", to_string(int(Rules5e::WorthHitDie(number("missing"), number("die"), constitution))) },
			 { "healed", to_string(Rules5e::HitDieHealing(number("roll"), constitution)) } };
	} else if (function == "bloodied") {
		return { { "bloodied", to_string(int(Rules5e::IsBloodied(number("hp"), number("max")))) } };
	} else if (function == "death-save") {
		auto save = Rules5e::ResolveDeathSave(number("d20"), number("modifier"));
		return { { "ok", to_string(save.successes) }, { "bad", to_string(save.failures) }, { "recovers", to_string(int(save.recovers)) } };
	} else if (function == "death-hit") {
		return { { "bad", to_string(Rules5e::FailuresFromDamage(number("critical"))) } };
	} else if (function == "massive-damage") {
		return { { "dead", to_string(int(Rules5e::IsMassiveDamage(number("hp"), number("damage"), number("max")))) } };
	} else if (function == "concentration-dc") {
		return { { "dc", to_string(Rules5e::ConcentrationDC(number("damage"))) } };
	} else if (function == "temporary-hp") {
		auto outcome = Rules5e::AbsorbDamage(number("points"), number("damage"));
		return { { "left", to_string(outcome.temporary) }, { "damage", to_string(outcome.damage) } };
	} else if (function == "temporary-hp-new") {
		return { { "replaced", to_string(int(Rules5e::ReplacesTemporaryHP(number("current"), number("added")))) } };
	} else if (function == "resistance-code") {
		int value = Rules5e::ResistanceFromCode(number("code"));
		EXPECT_EQ(Rules5e::ResistanceToCode(value), static_cast<unsigned int>(number("code")));
		return { { "resist", to_string(value) } };
	} else if (function == "initiative") {
		return { { "delay", to_string(Rules5e::InitiativeDelay(number("first"), number("second"), number("bonus"), number("advantage"), number("disadvantage"))) } };
	} else if (function == "attack-offset") {
		return { { "offset", to_string(Rules5e::AttackOffset(number("delay"), number("index"), number("attacks"), number("round"))) } };
	} else if (function == "save") {
		auto outcome = Rules5e::ResolveSave(number("d20"), number("bonus"), number("dc"));
		return { { "total", to_string(outcome.total) }, { "result", outcome.success ? "success" : "fail" } };
	} else if (function == "dc") {
		return { { "dc", to_string(Rules5e::SaveDC(number("prof"), number("modifier"))) } };
	} else if (function == "armor") {
		return { { "ac", to_string(Rules5e::ArmorBase(number("base"), Rules5e::ArmorCategory(number("category")), number("dex"))) } };
	} else if (function == "resist") {
		return { { "damage", to_string(Rules5e::ApplyResistance(number("damage"), number("resist"))) } };
	} else if (function == "combine") {
		int combined = Rules5e::CombineResistances(number("first"), number("second"));
		EXPECT_EQ(combined, Rules5e::CombineResistances(number("second"), number("first")));
		return { { "resist", to_string(combined) } };
	}
	return { { "unknown function", function } };
}

static Fields Evaluate(const std::string& function, const Fields& input)
{
	auto number = [&input](const char* name) { return std::stoi(input.at(name)); };
	using std::to_string;

	if (function == "modifier") {
		return { { "modifier", to_string(Rules5e::AbilityModifier(number("score"))) } };
	} else if (function == "proficiency") {
		return { { "bonus", to_string(Rules5e::ProficiencyBonus(number("level"))) } };
	} else if (function == "d20") {
		return { { "d20", to_string(Rules5e::SelectD20(number("first"), number("second"), number("advantage"), number("disadvantage"))) } };
	} else if (function == "attack") {
		bool autoCritical = input.count("autocrit") && number("autocrit");
		auto outcome = Rules5e::ResolveAttack(number("d20"), number("bonus"), number("ac"), autoCritical);
		return { { "total", to_string(outcome.total) }, { "result", ResultName(outcome.result) } };
	} else if (function == "ability") {
		bool dexterity = Rules5e::AttackUsesDexterity(number("str"), number("dex"), number("strength"), number("finesse"));
		return { { "ability", dexterity ? "dex" : "str" } };
	} else if (function == "dice") {
		return { { "count", to_string(Rules5e::DamageDiceCount(number("count"), number("critical"))) } };
	} else if (function == "damage") {
		return { { "damage", to_string(Rules5e::DamageTotal(number("dice"), number("bonus"))) } };
	}
	return EvaluateDefense(function, input);
}

// the cases live in the main IWD 5e repository (data/rules5e-cases.csv), shared with its simulator
TEST(Rules5eTest, HitFrameReached)
{
	EXPECT_FALSE(Rules5e::HitFrameReached(0, 0, 8));
	EXPECT_FALSE(Rules5e::HitFrameReached(3, 7, 8));
	EXPECT_TRUE(Rules5e::HitFrameReached(7, 8, 8));
	EXPECT_TRUE(Rules5e::HitFrameReached(8, 8, 8)); // first seen on it
	EXPECT_TRUE(Rules5e::HitFrameReached(6, 10, 8)); // skipped
	EXPECT_TRUE(Rules5e::HitFrameReached(7, 1, 8)); // skipped and started again
	EXPECT_FALSE(Rules5e::HitFrameReached(9, 11, 8)); // the end of an earlier blow
	EXPECT_FALSE(Rules5e::HitFrameReached(11, 2, 8));
}

TEST(Rules5eTest, SharedCases)
{
	const char* path = std::getenv("IWD5E_RULES_CASES");
	if (!path) GTEST_SKIP() << "IWD5E_RULES_CASES is not set";

	std::ifstream file(path);
	ASSERT_TRUE(file.is_open()) << path;
	std::string line;
	std::getline(file, line);
	ASSERT_EQ(line, "id,function,input,expected,source");
	int count = 0;
	while (std::getline(file, line)) {
		auto columns = Split(line, ',');
		ASSERT_EQ(columns.size(), 5u) << line;
		EXPECT_EQ(Evaluate(columns[1], ParseFields(columns[2])), ParseFields(columns[3])) << line;
		count++;
	}
	EXPECT_GT(count, 0);
}

}
