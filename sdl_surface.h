#pragma once

#include "graphics.h"
#include <SDL2/SDL.h>
#include <cstddef>
#include <new>

#include "sdl_pixelformat.h"
#include "sdl_surfaceinfo.h"

#ifndef DDLOCK_WAIT // not used by SDL
#define DDLOCK_SURFACEMEMORYPTR 0x1
#define DDLOCK_WAIT 0x2
#define DDLOCK_WRITEONLY 0x4
#endif

namespace SDL
{

	class Surface
	{
		private:
		SDL_Surface *surface;
		Surface *backBuffer;
        // P8I surfaces are immutable after decode. Cache their palette mapping
        // to the PSP's RGB565 backbuffer so each blit only does indexed lookup
        // and transparency testing, not SDL's generic palette conversion.
        bool palette565Valid;
        Uint32 palette565Rmask, palette565Gmask, palette565Bmask;
        Uint16* palette565;

        bool BlitIndexed8To565(SDL::Surface* sourceWrapper, SDL_Surface* source,
                               const SDL_Rect* requested, int destX, int destY) {
            if (!source || !source->format || !source->format->palette ||
                !surface || !surface->format ||
                source->format->BytesPerPixel != 1 ||
                source->format->palette->ncolors < 256 ||
                static_cast<std::size_t>(source->w) * static_cast<std::size_t>(source->h) < 1024U ||
                surface->format->BytesPerPixel != 2 ||
                surface->format->Rmask != 0xF800 ||
                surface->format->Gmask != 0x07E0 ||
                surface->format->Bmask != 0x001F) return false;

            SDL_BlendMode blendMode = SDL_BLENDMODE_NONE;
            Uint8 redMod = 255, greenMod = 255, blueMod = 255, alphaMod = 255;
            if (SDL_GetSurfaceBlendMode(source, &blendMode) != 0 ||
                blendMode != SDL_BLENDMODE_NONE ||
                SDL_GetSurfaceColorMod(source, &redMod, &greenMod, &blueMod) != 0 ||
                SDL_GetSurfaceAlphaMod(source, &alphaMod) != 0 ||
                redMod != 255 || greenMod != 255 || blueMod != 255 || alphaMod != 255)
                return false;

            int sourceX = requested ? requested->x : 0;
            int sourceY = requested ? requested->y : 0;
            int width = requested ? requested->w : source->w;
            int height = requested ? requested->h : source->h;
            if (width <= 0 || height <= 0) return true;

            // Clip the source rectangle first, shifting the destination by the
            // same amount so the visible pixels retain their original position.
            if (sourceX < 0) { const int shift = -sourceX; sourceX = 0; destX += shift; width -= shift; }
            if (sourceY < 0) { const int shift = -sourceY; sourceY = 0; destY += shift; height -= shift; }
            if (sourceX + width > source->w) width = source->w - sourceX;
            if (sourceY + height > source->h) height = source->h - sourceY;
            if (width <= 0 || height <= 0) return true;

            SDL_Rect clip;
            SDL_GetClipRect(surface, &clip);
            if (destX < clip.x) { const int shift = clip.x - destX; sourceX += shift; width -= shift; destX = clip.x; }
            if (destY < clip.y) { const int shift = clip.y - destY; sourceY += shift; height -= shift; destY = clip.y; }
            if (destX + width > clip.x + clip.w) width = clip.x + clip.w - destX;
            if (destY + height > clip.y + clip.h) height = clip.y + clip.h - destY;
            if (width <= 0 || height <= 0) return true;

            const SDL_PixelFormat* targetFormat = surface->format;
            // Cache per source image, not per destination: otherwise each frame
            // would rebuild a 256-entry table whenever the sprite changes.
            if (!sourceWrapper->palette565)
                sourceWrapper->palette565 = new (std::nothrow) Uint16[256];
            if (!sourceWrapper->palette565) return false;  // SDL fallback if allocation fails
            if (!sourceWrapper->palette565Valid ||
                sourceWrapper->palette565Rmask != targetFormat->Rmask ||
                sourceWrapper->palette565Gmask != targetFormat->Gmask ||
                sourceWrapper->palette565Bmask != targetFormat->Bmask) {
                const SDL_Palette* palette = source->format->palette;
                for (int i = 0; i < 256; ++i) {
                    const SDL_Color& color = palette->colors[i];
                    sourceWrapper->palette565[i] = static_cast<Uint16>(SDL_MapRGB(
                        surface->format, color.r, color.g, color.b));
                }
                sourceWrapper->palette565Rmask = targetFormat->Rmask;
                sourceWrapper->palette565Gmask = targetFormat->Gmask;
                sourceWrapper->palette565Bmask = targetFormat->Bmask;
                sourceWrapper->palette565Valid = true;
            }

            Uint32 colorKey = 0;
            const bool hasColorKey = SDL_GetColorKey(source, &colorKey) == 0;
            const bool lockSource = SDL_MUSTLOCK(source) != 0;
            const bool lockDest = SDL_MUSTLOCK(surface) != 0;
            if (lockSource && SDL_LockSurface(source) != 0) return false;
            if (lockDest && SDL_LockSurface(surface) != 0) {
                if (lockSource) SDL_UnlockSurface(source);
                return false;
            }

            const Uint8* sourcePixels = static_cast<const Uint8*>(source->pixels);
            Uint8* destPixels = static_cast<Uint8*>(surface->pixels);
            for (int row = 0; row < height; ++row) {
                const Uint8* src = sourcePixels +
                    static_cast<std::size_t>(sourceY + row) * source->pitch + sourceX;
                Uint16* dst = reinterpret_cast<Uint16*>(destPixels +
                    static_cast<std::size_t>(destY + row) * surface->pitch) + destX;
                if (hasColorKey) {
                    for (int col = 0; col < width; ++col) {
                        const Uint8 index = src[col];
                        if (index != static_cast<Uint8>(colorKey)) dst[col] = sourceWrapper->palette565[index];
                    }
                } else {
                    for (int col = 0; col < width; ++col) dst[col] = sourceWrapper->palette565[src[col]];
                }
            }

            if (lockDest) SDL_UnlockSurface(surface);
            if (lockSource) SDL_UnlockSurface(source);
            return true;
        }

		public:
		//Surface();

		Surface(SDL_Surface* surf)
            : surface(surf), backBuffer(0), palette565Valid(false),
              palette565Rmask(0), palette565Gmask(0), palette565Bmask(0), palette565(0) {
			if (surface) SDL_SetSurfaceAlphaMod(surface, 0xff);
		}

		Surface(SDL_Surface* surf, Surface* bb)
            : surface(surf), backBuffer(bb), palette565Valid(false),
              palette565Rmask(0), palette565Gmask(0), palette565Bmask(0), palette565(0) {
			if (surface) SDL_SetSurfaceAlphaMod(surface, 0xff);
		}

        ~Surface() {
            delete[] palette565;
            palette565 = 0;
        }

		inline void SetBackBuffer(Surface* b)
		{
			backBuffer = b;
		}

		inline SDL_Surface *Get(){ return surface; };
		inline void BltFast(int x, int y, SDL::Surface *surf /*This is the Source Surface! Damn, DD!*/, Rect *r, int flags=0)
		{
                        (void)flags;
                        if (!surf || !surf->Get() || !surface) return;
                        SDL_Rect rect;
                        SDL_Rect* sourceRect = 0;
                        if (r != 0) {
                            rect.x = r->left;
                            rect.y = r->top;
                            rect.w = r->right - r->left;
                            rect.h = r->bottom - r->top;
                            sourceRect = &rect;
                        }
                        // The PSP renderer's target is RGB565. Convert indexed
                        // P8I pixels with a cached 256-entry palette table rather
                        // than SDL's generic per-blit indexed-to-truecolor path.
                        if (BlitIndexed8To565(surf, surf->Get(), sourceRect, x, y)) return;

			SDL_Rect position;
			position.x = x;
			position.y = y;
                        const int ret = SDL_BlitSurface(surf->Get(), sourceRect, surface, &position);
                        if (ret != 0) {
                            debug << "Errore SDL_BlitSurface in sdl_surface.h - " << SDL_GetError() << "\n";
                            exit(0);
                        }
		}

		inline void Blt(Rect *src, SDL::Surface *surf, Rect *dest, int flags = 0, DDBLTFX *pad = 0)
		{
                        (void)flags;
			/*
			TODO: IF flags contains DDBLT_COLORFILL then i must fill the surface with the color of
			*/
			SDL_Rect *rect=0, *position=0;
			if (src)
			{
				rect = new SDL_Rect;
				rect->x = src->left;
				rect->y = src->top;
				rect->w = src->right - src->left;
				rect->h = src->bottom - src->top;
			}
			if (dest)
			{
				position = new SDL_Rect;
				position->x = dest->left;
				position->y = dest->top;
				position->w = dest->right - dest->left;
				position->h = dest->bottom - dest->top;
			}
			if (surf)
			{
				SDL_BlitSurface(surf->Get(), rect, surface, position);
			}
			else
			{
				if (pad)
					SDL_FillRect(surface, rect, pad->dwFillColor);
				else
					SDL_FillRect(surface, rect, 0x000000);
			}
			if (rect)
				delete rect;
			if (position)
				delete position;

			/*else
			{
				SDL_BlitSurface(0, rect, surface, position);
			}*/

			/*if (src!=0&&dest!=0)
			{
				SDL_Rect rect, position;
				rect.x = src->left;
				rect.y = src->top;
				rect.w = src->right - src->left;
				rect.h = src->bottom - src->top;
				position.x = dest->left;
				position.y = dest->top;
				position.w = dest->right - dest->left;
				position.h = dest->bottom - dest->top;
				SDL_BlitSurface(surface, &rect, surf->Get(), &position);
			}
			else if (src!=0)
			{
				SDL_Rect rect, position;
				position.x = dest->left;
				position.y = dest->top;
				position.w = dest->right - dest->left;
				position.h = dest->bottom - dest->top;
				SDL_BlitSurface(surface, 0, surf->Get(), &position);
			}
			else if (dest != 0)
			{
				SDL_Rect rect, position;
				rect.x = src->left;
				rect.y = src->top;
				rect.w = src->right - src->left;
				rect.h = src->bottom - src->top;
				SDL_BlitSurface(surf->Get(), &rect, surface, 0);
			}
			else
			{
				SDL_BlitSurface(surf->Get(), 0, surface, 0);
			}*/
		}

		/*inline void Blt(RECT *src, SDL::Surface *surf, RECT *dest, DDBLTFX *pad = 0, int flags = 0)
		{
			//Call the original function with the last 2 arguments swapped
			Blt(src, surf, dest, flags,pad);
		}*/

		inline void Release()
		{
			if (surface) SDL_FreeSurface(surface);
			surface = 0;
            delete[] palette565;
            palette565 = 0;
			delete this;
		}
		inline bool Restore()
		{
			return true;
		}

		inline void FillRect(Rect *r,unsigned int color)
		{
			if (!r)
			{
				SDL_FillRect(surface, 0, color);
			}
			else
			{
				SDL_Rect rect;
				rect.x = r->left;
				rect.y = r->top;
				rect.w = r->right - r->left;
				rect.h = r->bottom - r->top;
				SDL_FillRect(surface, &rect, color);
			}

		}

		bool GetPixelFormat(SDL::PixelFormat* format)
		{
			*format = SDL::PixelFormat(surface->format);
			return true;
		}

		bool Lock(SDL::SurfaceInfo* info, int flags, void*)
		{
                        (void)flags;
			if (SDL_LockSurface(surface) != 0) {
				return false;
			}
			info->lpSurface = surface->pixels;
			info->lPitch = surface->pitch;
			return true;
		}

		void Unlock()
		{
			SDL_UnlockSurface(surface);
		}

		bool IsLost() {
			return false;
		}
	};

};
