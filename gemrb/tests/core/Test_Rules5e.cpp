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
		auto outcome = Rules5e::ResolveAttack(number("d20"), number("bonus"), number("ac"));
		return { { "total", to_string(outcome.total) }, { "result", ResultName(outcome.result) } };
	} else if (function == "ability") {
		bool dexterity = Rules5e::AttackUsesDexterity(number("str"), number("dex"), number("strength"), number("finesse"));
		return { { "ability", dexterity ? "dex" : "str" } };
	} else if (function == "dice") {
		return { { "count", to_string(Rules5e::DamageDiceCount(number("count"), number("critical"))) } };
	} else if (function == "damage") {
		return { { "damage", to_string(Rules5e::DamageTotal(number("dice"), number("bonus"))) } };
	}
	return { { "unknown function", function } };
}

// the cases live in the main IWD 5e repository (data/rules5e-cases.csv), shared with its simulator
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
