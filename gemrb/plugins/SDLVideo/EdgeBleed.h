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

// IWD5E: new file, helper for RenderScale

#ifndef EDGE_BLEED_H
#define EDGE_BLEED_H

#include <algorithm>
#include <cstdint>

namespace GemRB {

/**
 * Give fully transparent pixels the average colour of their visible neighbours, keeping them transparent.
 * Linear filtering mixes the colours of neighbouring pixels even if they are transparent,
 * so sprites drawn enlarged would otherwise get an outline in their colour key (green).
 * @param pixels ARGB8888, @param stride pixels per row
 */
inline void BleedEdgeColors(uint32_t* pixels, int width, int height, int stride) noexcept
{
	for (int y = 0; y < height; ++y) {
		for (int x = 0; x < width; ++x) {
			uint32_t& pixel = pixels[y * stride + x];
			if (pixel >> 24) continue;

			// only visible pixels are read and only transparent ones are written, so this can be done in place
			uint32_t r = 0;
			uint32_t g = 0;
			uint32_t b = 0;
			uint32_t weight = 0;
			for (int ny = std::max(y - 1, 0); ny <= std::min(y + 1, height - 1); ++ny) {
				for (int nx = std::max(x - 1, 0); nx <= std::min(x + 1, width - 1); ++nx) {
					const uint32_t other = pixels[ny * stride + nx];
					const uint32_t alpha = other >> 24;
					r += alpha * ((other >> 16) & 0xff);
					g += alpha * ((other >> 8) & 0xff);
					b += alpha * (other & 0xff);
					weight += alpha;
				}
			}
			pixel = weight ? (r / weight) << 16 | (g / weight) << 8 | (b / weight) : 0;
		}
	}
}

}

#endif
