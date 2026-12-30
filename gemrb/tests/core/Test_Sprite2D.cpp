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

// IWD5E: new file, tests for HD sprites

#include "../../core/Sprite2D.h"

#include <cstdlib>
#include <cstring>
#include <gtest/gtest.h>

namespace GemRB {

// a 2x2 sprite in game pixels, stored with 4x4 pixels; the color key covers the top right game pixel
static Sprite2D MakeSprite()
{
	const uint8_t source[16] = {
		1, 1, 0, 0,
		1, 1, 0, 0,
		2, 2, 3, 3,
		2, 2, 3, 3
	};
	void* pixels = malloc(sizeof(source));
	memcpy(pixels, source, sizeof(source));

	auto palette = MakeHolder<Palette>();
	for (uint8_t i = 0; i < 4; ++i) {
		palette->SetColor(i, Color(i, 0, 0, 0xff));
	}
	Sprite2D sprite(Region(6, -4, 4, 4), pixels, PixelFormat::Paletted8Bit(palette, true, 0));
	sprite.SetPixelScale(2);
	return sprite;
}

TEST(Sprite2DTest, FrameOfHDSpriteIsInGamePixels)
{
	const Sprite2D sprite = MakeSprite();
	EXPECT_EQ(sprite.Frame, Region(3, -2, 2, 2));
	EXPECT_EQ(sprite.PixelSize(), Size(4, 4));
}

TEST(Sprite2DTest, PixelsOfHDSpriteAreFoundInGamePixels)
{
	const Sprite2D sprite = MakeSprite();
	EXPECT_EQ(sprite.GetPixel(Point(0, 0)).r, 1);
	EXPECT_EQ(sprite.GetPixel(Point(0, 1)).r, 2);
	EXPECT_EQ(sprite.GetPixel(Point(1, 1)).r, 3);
	EXPECT_TRUE(sprite.IsPixelTransparent(Point(1, 0)));
	EXPECT_FALSE(sprite.IsPixelTransparent(Point(0, 0)));
}

}
