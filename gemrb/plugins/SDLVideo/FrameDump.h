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

/** Save every 30th frame of a render buffer in its full resolution, always to the same BMP file. */
inline void DumpFrame(SDL_Renderer* renderer, SDL_Texture* buffer, const std::string& path)
{
	static unsigned int frame = 0;
	if (++frame % 30 != 0) return;

	int w = 0;
	int h = 0;
	SDL_QueryTexture(buffer, nullptr, nullptr, &w, &h);
	SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 24, SDL_PIXELFORMAT_BGR24);
	if (!surface) return;

	SDL_Texture* target = SDL_GetRenderTarget(renderer);
	SDL_SetRenderTarget(renderer, buffer);
	SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_BGR24, surface->pixels, surface->pitch);
	SDL_SetRenderTarget(renderer, target);
	SDL_SaveBMP(surface, path.c_str());
	SDL_FreeSurface(surface);
}

}

#endif
