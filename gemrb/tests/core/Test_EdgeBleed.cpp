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
 */

// IWD5E: new file, tests for the RenderScale helper

#include "../../plugins/SDLVideo/EdgeBleed.h"

#include <gtest/gtest.h>
#include <vector>

namespace GemRB {

constexpr uint32_t KEY = 0x0000ff00; // transparent green
constexpr uint32_t RED = 0xffff0000;
constexpr uint32_t BLUE = 0xff0000ff;

TEST(EdgeBleedTest, TransparentEdgesTakeTheColorOfVisibleNeighbours)
{
	std::vector<uint32_t> pixels { RED, KEY, BLUE, KEY, KEY, KEY };
	BleedEdgeColors(pixels.data(), 3, 2, 3);
	const std::vector<uint32_t> expected { RED, 0x007f007f, BLUE, 0x00ff0000, 0x007f007f, 0x000000ff };
	EXPECT_EQ(pixels, expected);
}

TEST(EdgeBleedTest, FaintNeighboursCountLess)
{
	std::vector<uint32_t> pixels { 0x01000000, KEY, 0xfeff0000 };
	BleedEdgeColors(pixels.data(), 3, 1, 3);
	EXPECT_EQ(pixels[1], 0x00fe0000u);
}

TEST(EdgeBleedTest, DistantPixelsLoseTheKeyAndPaddingIsUntouched)
{
	// the last column is padding, outside of the image
	std::vector<uint32_t> pixels { RED, KEY, KEY, KEY, BLUE };
	BleedEdgeColors(pixels.data(), 4, 1, 5);
	const std::vector<uint32_t> expected { RED, 0x00ff0000, 0, 0, BLUE };
	EXPECT_EQ(pixels, expected);
}

}
