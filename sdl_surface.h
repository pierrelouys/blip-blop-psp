#pragma once

#include "graphics.h"
#include <SDL2/SDL.h>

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
		// The game keeps its original 640x480 logical coordinates. On PSP the
		// backing surface is only 363x272 (the same 4:3 image, scaled to 272p).
		// Keeping logical dimensions here lets physics, hotspots, clip rectangles,
		// and font layout remain consistent while every blit targets the smaller
		// pixel buffer.
		int logicalWidth;
		int logicalHeight;

	public:
		static int PixelX(int x) {
#if defined(__PSP__)
			// Use one uniform 17/30 scale on both axes (272 / 480).
			return (int)(((long long)x * 17 + (x >= 0 ? 15 : -15)) / 30);
#else
			return x;
#endif
		}
		static int PixelY(int y) {
#if defined(__PSP__)
			return (int)(((long long)y * 17 + (y >= 0 ? 15 : -15)) / 30);
#else
			return y;
#endif
		}

		Surface(SDL_Surface* surf) {
			surface = surf;
			backBuffer = 0;
			logicalWidth = surf ? surf->w : 0;
			logicalHeight = surf ? surf->h : 0;
			if (surface) SDL_SetSurfaceAlphaMod(surface, 0xff);
		}

		Surface(SDL_Surface* surf, Surface* bb) {
			surface = surf;
			backBuffer = bb;
			logicalWidth = surf ? surf->w : 0;
			logicalHeight = surf ? surf->h : 0;
			if (surface) SDL_SetSurfaceAlphaMod(surface, 0xff);
		}

		inline void SetBackBuffer(Surface* b) { backBuffer = b; }
		inline SDL_Surface *Get() { return surface; }
		inline int LogicalWidth() const { return logicalWidth; }
		inline int LogicalHeight() const { return logicalHeight; }

		// Used for frame/scroll buffers created directly at their smaller size.
		inline void SetLogicalSize(int w, int h) {
			logicalWidth = w;
			logicalHeight = h;
		}

		// Shrink a fully decoded asset after its packed source buffer has been
		// released. The resulting SDL surface retains the original logical size.
		bool DownscaleForPSP() {
#if defined(__PSP__)
			if (!surface || logicalWidth <= 0 || logicalHeight <= 0) return false;
			const int targetW = PixelX(logicalWidth);
			const int targetH = PixelY(logicalHeight);
			if (targetW <= 0 || targetH <= 0) return false;
			if (surface->w == targetW && surface->h == targetH) return true;
			SDL_PixelFormat *fmt = surface->format;
			SDL_Surface *small = SDL_CreateRGBSurface(0, targetW, targetH,
					fmt->BitsPerPixel, fmt->Rmask, fmt->Gmask, fmt->Bmask, fmt->Amask);
			if (!small) return false;
			if (fmt->palette && small->format->palette) {
				if (SDL_SetPaletteColors(small->format->palette,
						fmt->palette->colors, 0, fmt->palette->ncolors) != 0) {
					SDL_FreeSurface(small);
					return false;
				}
			}
			Uint32 key = 0;
			const bool hasColorKey = (SDL_GetColorKey(surface, &key) == 0);
			// Transparent pixels skipped by the blitter must leave key-colour
			// pixels behind, otherwise they become opaque black after scaling.
			if (hasColorKey) SDL_FillRect(small, NULL, key);
			if (SDL_BlitScaled(surface, NULL, small, NULL) != 0) {
				SDL_FreeSurface(small);
				return false;
			}
			if (hasColorKey) SDL_SetColorKey(small, SDL_TRUE, key);
			SDL_BlendMode blend;
			if (SDL_GetSurfaceBlendMode(surface, &blend) == 0) SDL_SetSurfaceBlendMode(small, blend);
			Uint8 alpha = 255, red = 255, green = 255, blue = 255;
			SDL_GetSurfaceAlphaMod(surface, &alpha);
			SDL_GetSurfaceColorMod(surface, &red, &green, &blue);
			SDL_SetSurfaceAlphaMod(small, alpha);
			SDL_SetSurfaceColorMod(small, red, green, blue);
			SDL_FreeSurface(surface);
			surface = small;
#endif
			return true;
		}

		inline void BltFast(int x, int y, SDL::Surface *surf, Rect *r, int flags=0)
		{
			(void)flags;
			if (!surface || !surf || !surf->Get()) return;
			Rect source = r ? *r : Rect{0, 0, surf->LogicalWidth(), surf->LogicalHeight()};
			SDL_Rect srcRect = { PixelX(source.left), PixelY(source.top),
				PixelX(source.right) - PixelX(source.left),
				PixelY(source.bottom) - PixelY(source.top) };
			// Keep each already-downscaled sprite a stable pixel size while its
			// logical position moves through the shared 17/30 coordinate mapping.
			SDL_Rect dstRect = { PixelX(x), PixelY(y), srcRect.w, srcRect.h };
			if (srcRect.w <= 0 || srcRect.h <= 0 || dstRect.w <= 0 || dstRect.h <= 0) return;
			if (SDL_BlitSurface(surf->Get(), &srcRect, surface, &dstRect) != 0) {
				debug << "Errore SDL_BlitSurface in sdl_surface.h - " << SDL_GetError() << "\n";
				exit(0);
			}
		}

		inline void Blt(Rect *src, SDL::Surface *surf, Rect *dest, int flags = 0, DDBLTFX *pad = 0)
		{
			(void)flags;
			if (!surface) return;
			if (!surf || !surf->Get()) {
				const Uint32 fillColor = pad ? pad->dwFillColor : 0x000000;
				if (!src) { SDL_FillRect(surface, NULL, fillColor); return; }
				SDL_Rect fill = { PixelX(src->left), PixelY(src->top),
					PixelX(src->right) - PixelX(src->left),
					PixelY(src->bottom) - PixelY(src->top) };
				SDL_FillRect(surface, &fill, fillColor);
				return;
			}
			Rect source = src ? *src : Rect{0, 0, surf->LogicalWidth(), surf->LogicalHeight()};
			const int x = dest ? dest->left : 0;
			const int y = dest ? dest->top : 0;
			SDL_Rect sourceRect = { PixelX(source.left), PixelY(source.top),
				PixelX(source.right) - PixelX(source.left),
				PixelY(source.bottom) - PixelY(source.top) };
			SDL_Rect destRect = { PixelX(x), PixelY(y), sourceRect.w, sourceRect.h };
			if (sourceRect.w <= 0 || sourceRect.h <= 0 || destRect.w <= 0 || destRect.h <= 0) return;
			if (SDL_BlitSurface(surf->Get(), &sourceRect, surface, &destRect) != 0) {
				debug << "Errore SDL_BlitSurface in sdl_surface.h - " << SDL_GetError() << "\n";
			}
		}

		inline void Release() {
			if (surface) SDL_FreeSurface(surface);
			surface = 0;
			delete this;
		}
		inline bool Restore() { return true; }

		inline void FillRect(Rect *r, unsigned int color) {
			if (!surface) return;
			if (!r) { SDL_FillRect(surface, NULL, color); return; }
			SDL_Rect rect = { PixelX(r->left), PixelY(r->top),
				PixelX(r->right) - PixelX(r->left),
				PixelY(r->bottom) - PixelY(r->top) };
			SDL_FillRect(surface, &rect, color);
		}

		bool GetPixelFormat(SDL::PixelFormat* format) {
			*format = SDL::PixelFormat(surface->format);
			return true;
		}
		bool Lock(SDL::SurfaceInfo* info, int flags, void*) {
			(void)flags;
			if (SDL_LockSurface(surface) != 0) return false;
			info->lpSurface = surface->pixels;
			info->lPitch = surface->pitch;
			return true;
		}
		void Unlock() { SDL_UnlockSurface(surface); }
		bool IsLost() { return false; }
	};

};
