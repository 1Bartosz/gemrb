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

// IWD5E: new file, tests for HD fonts

#include "../../core/GUI/TextSystem/Font.h"

#include <cstdlib>
#include <cstring>
#include <gtest/gtest.h>
#include <vector>

namespace GemRB {

// a letter whose stored pixels hold their own number, starting from a given one
static Holder<Sprite2D> MakeLetter(const Holder<Palette>& palette, const Region& frame, int scale, uint8_t first)
{
	const Region stored(frame.x * scale, frame.y * scale, frame.w * scale, frame.h * scale);
	const int count = stored.w * stored.h;
	uint8_t* pixels = static_cast<uint8_t*>(malloc(count));
	for (int i = 0; i < count; ++i) {
		pixels[i] = uint8_t(first + i);
	}
	auto sprite = MakeHolder<Sprite2D>(stored, pixels, PixelFormat::Paletted8Bit(palette, true, 0));
	if (scale > 1) sprite->SetPixelScale(scale);
	return sprite;
}

static std::vector<int> PixelsOf(const Glyph& glyph)
{
	std::vector<int> result;
	for (int y = 0; y < glyph.size.h * glyph.pixelScale; ++y) {
		for (int x = 0; x < glyph.size.w * glyph.pixelScale; ++x) {
			result.push_back(glyph.pixels[y * glyph.pitch + x]);
		}
	}
	return result;
}

static std::vector<int> Numbers(int first, int count)
{
	std::vector<int> result;
	for (int i = 0; i < count; ++i) {
		result.push_back(first + i);
	}
	return result;
}

class FontScaleTest : public testing::TestWithParam<int> {};

TEST_P(FontScaleTest, LettersKeepTheirPixelsAndGameSize)
{
	const int scale = GetParam();
	const auto palette = MakeHolder<Palette>();
	// as high as the line, so the page never has to grow
	Font font(palette, 3, 3, false);
	font.CreateGlyphForCharSprite('a', MakeLetter(palette, Region(0, 3, 2, 3), scale, 1));
	font.CreateGlyphForCharSprite('b', MakeLetter(palette, Region(0, 3, 4, 3), scale, 101));

	const Glyph& a = font.GetGlyph('a');
	const Glyph& b = font.GetGlyph('b');
	EXPECT_EQ(a.size, Size(2, 3));
	EXPECT_EQ(b.size, Size(4, 3));
	EXPECT_EQ(b.pos, Point(0, 0));
	EXPECT_EQ(b.pixelScale, scale);
	EXPECT_EQ(PixelsOf(a), Numbers(1, 6 * scale * scale));
	EXPECT_EQ(PixelsOf(b), Numbers(101, 12 * scale * scale));
	EXPECT_EQ(font.StringSize(u"ab").w, 6);
}

INSTANTIATE_TEST_SUITE_P(Scales, FontScaleTest, testing::Values(1, 2, 3));

}
