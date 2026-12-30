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

// IWD5E: new file, development aid for the FrameDump option

#ifndef FRAME_DUMP_H
#define FRAME_DUMP_H

#include <SDL.h>
#include <string>

namespace GemRB {

/** Save every 30th picture with all its windows in full resolution, always to the same BMP file. */
template<typename Draw>
void DumpFrame(SDL_Renderer* renderer, int width, int height, int scale, const std::string& path, const Draw& draw)
{
	static unsigned int frame = 0;
	if (++frame % 30 != 0) return;

	const int w = width * scale;
	const int h = height * scale;
	SDL_Texture* picture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
	SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 24, SDL_PIXELFORMAT_BGR24);
	if (picture && surface) {
		SDL_Texture* target = SDL_GetRenderTarget(renderer);
		SDL_SetRenderTarget(renderer, picture);
		SDL_RenderSetScale(renderer, float(scale), float(scale));
		SDL_SetRenderDrawColor(renderer, 0, 0, 0, SDL_ALPHA_OPAQUE);
		SDL_RenderClear(renderer);
		draw();
		SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_BGR24, surface->pixels, surface->pitch);
		SDL_SetRenderTarget(renderer, target);
		SDL_SaveBMP(surface, path.c_str());
	}
	SDL_FreeSurface(surface);
	SDL_DestroyTexture(picture);
}

}

#endif
