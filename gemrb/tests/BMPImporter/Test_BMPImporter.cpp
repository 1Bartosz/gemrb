/* GemRB - Infinity Engine Emulator
 * Copyright (C) 2024 The GemRB Project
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
 */

#include "../../core/Streams/FileStream.h"
#include "../../core/Streams/MemoryStream.h"
#include "../../plugins/BMPImporter/BMPImporter.h"

#include <cstdlib>
#include <cstring>
#include <gtest/gtest.h>

namespace GemRB {

static const path_t resources = PathJoin("tests", "resources", "BMPImporter");
static const path_t SAMPLE_FILE = PathJoin(resources, "sample.bmp");
static const path_t SAMPLE_FILE_8B = PathJoin(resources, "sample_8bit.bmp");
static const path_t SAMPLE_FILE_V3 = PathJoin(resources, "sample_v3.bmp");
static const path_t SAMPLE_FILE_V5 = PathJoin(resources, "sample_v5.bmp");

class BMPImporterTest : public testing::TestWithParam<path_t> {
protected:
	BMPImporter unit;
	const path_t path;

public:
	void SetUp() override
	{
		auto stream = new FileStream {};

		assert(stream->Open(GetParam()));
		assert(unit.Open(stream));
	}
};

// More like a smoke test
TEST_P(BMPImporterTest, GetPalette)
{
	Palette pal;
	EXPECT_EQ(unit.GetPalette(2, pal), -1);
}

TEST_P(BMPImporterTest, FilesWithoutMarkKeepTheirSize)
{
	EXPECT_EQ(unit.GetPixelScale(), 1);
	EXPECT_GT(unit.GetSize().w, 0);
}

// IWD5E: HD images
static bool ImportMarked(BMPImporter& unit, const char* mark, int width)
{
	constexpr int height = 2;
	const int row = (width * 3 + 3) / 4 * 4;
	const int fileSize = 54 + row * height;
	char* data = static_cast<char*>(calloc(fileSize, 1));
	auto put = [data](int offset, int value) { data[offset] = char(value); };
	memcpy(data, "BM", 2);
	memcpy(data + 6, mark, 4);
	put(2, fileSize);
	put(10, 54);
	put(14, 40);
	put(18, width);
	put(22, height);
	put(26, 1);
	put(28, 24);
	return unit.Open(new MemoryStream("marked.bmp", data, fileSize));
}

TEST(BMPImporterScaleTest, MarkGivesSizeInGamePixels)
{
	BMPImporter unit;
	ASSERT_TRUE(ImportMarked(unit, "HDx2", 4));
	EXPECT_EQ(unit.GetPixelScale(), 2);
	EXPECT_EQ(unit.GetSize(), Size(2, 1));
}

TEST(BMPImporterScaleTest, UnknownMarkIsIgnored)
{
	BMPImporter unit;
	ASSERT_TRUE(ImportMarked(unit, "HDx9", 4));
	EXPECT_EQ(unit.GetPixelScale(), 1);
	EXPECT_EQ(unit.GetSize(), Size(4, 2));
}

TEST(BMPImporterScaleTest, OddSizeIsRejected)
{
	BMPImporter unit;
	EXPECT_FALSE(ImportMarked(unit, "HDx2", 5));
}

INSTANTIATE_TEST_SUITE_P(
	BMPImporterInstances,
	BMPImporterTest,
	testing::Values(
		SAMPLE_FILE,
		SAMPLE_FILE_8B,
		SAMPLE_FILE_V3,
		SAMPLE_FILE_V5));

}
