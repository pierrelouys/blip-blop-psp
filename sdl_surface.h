#pragma once

#include "graphics.h"
#include "bb_diag.h"
#include <SDL2/SDL.h>
#include <algorithm>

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
		int logicalWidth;
		int logicalHeight;

		bool HasScaledStorage() const {
			return surface && (logicalWidth != surface->w || logicalHeight != surface->h);
		}

		void MapLogicalRectToStorage(const SDL_Rect& logical, SDL_Rect& stored) const {
			const int left = std::max(0, std::min(logicalWidth, logical.x));
			const int top = std::max(0, std::min(logicalHeight, logical.y));
			const int right = std::max(left, std::min(logicalWidth, logical.x + logical.w));
			const int bottom = std::max(top, std::min(logicalHeight, logical.y + logical.h));
			stored.x = (int)(((long long)left * surface->w) / logicalWidth);
			stored.y = (int)(((long long)top * surface->h) / logicalHeight);
			int storedRight = (int)(((long long)right * surface->w) / logicalWidth);
			int storedBottom = (int)(((long long)bottom * surface->h) / logicalHeight);
			// Use half-open floor-mapped intervals so adjacent narrow source
			// strips (notably the two-pixel scrolling-background strips) tile
			// without overlapping source pixels. Keep a sample for any nonempty
			// logical interval that rounds to zero stored pixels.
			if (right > left && storedRight <= stored.x) storedRight = stored.x + 1;
			if (bottom > top && storedBottom <= stored.y) storedBottom = stored.y + 1;
			stored.w = std::max(0, std::min(surface->w, storedRight) - stored.x);
			stored.h = std::max(0, std::min(surface->h, storedBottom) - stored.y);
		}

		public:
		//Surface();

		Surface(SDL_Surface* surf, int logicalW = 0, int logicalH = 0) {
			surface = surf;
			backBuffer = 0;
			logicalWidth = (surf && logicalW > 0) ? logicalW : (surf ? surf->w : 0);
			logicalHeight = (surf && logicalH > 0) ? logicalH : (surf ? surf->h : 0);
			if (surface) SDL_SetSurfaceAlphaMod(surface, 0xff);
		}

		Surface(SDL_Surface* surf, Surface* bb) {
			surface = surf;
			backBuffer = bb;
			logicalWidth = surf ? surf->w : 0;
			logicalHeight = surf ? surf->h : 0;
			if (surface) SDL_SetSurfaceAlphaMod(surface, 0xff);
		}

		inline void SetBackBuffer(Surface* b)
		{
			backBuffer = b;
		}

		inline SDL_Surface *Get(){ return surface; };
		inline int LogicalWidth() const { return logicalWidth; }
		inline int LogicalHeight() const { return logicalHeight; }

		inline void BltFast(int x, int y, SDL::Surface *surf /*source*/, Rect *r, int flags=0)
		{
                        (void)flags;
			if (!surface || !surf || !surf->Get()) return;
			SDL_Surface *source = surf->Get();
			SDL_Rect logicalRect;
			logicalRect.x = r ? r->left : 0;
			logicalRect.y = r ? r->top : 0;
			logicalRect.w = r ? r->right - r->left : surf->LogicalWidth();
			logicalRect.h = r ? r->bottom - r->top : surf->LogicalHeight();
			if (logicalRect.w <= 0 || logicalRect.h <= 0) return;

			SDL_Rect position;
			position.x = x;
			position.y = y;
			if (surf->HasScaledStorage()) {
				SDL_Rect storedRect;
				surf->MapLogicalRectToStorage(logicalRect, storedRect);
				if (storedRect.w <= 0 || storedRect.h <= 0) return;
				position.w = logicalRect.w;
				position.h = logicalRect.h;
				if (SDL_BlitScaled(source, &storedRect, surface, &position) != 0) {
                    // A failed scaled blit must not silently terminate the PSP
                    // process via exit(0). Log a bounded number of detailed
                    // failures and skip only this image while startup continues.
                    static unsigned int scaledBlitFailures = 0;
                    if (scaledBlitFailures < 8) {
                        BB_DiagPrintf(
                            "[BB-DIAG] surface.scaled-blit failed #%u src=%dx%d logical=%dx%d rect=%d,%d %dx%d dst=%dx%d pos=%d,%d %dx%d error='%s'\n",
                            scaledBlitFailures + 1, source->w, source->h,
                            surf->LogicalWidth(), surf->LogicalHeight(),
                            storedRect.x, storedRect.y, storedRect.w, storedRect.h,
                            surface->w, surface->h, position.x, position.y,
                            position.w, position.h, SDL_GetError());
                        fflush(stderr);
                    }
                    ++scaledBlitFailures;
				}
			} else if (r == 0) {
				SDL_BlitSurface(source, 0, surface, &position);
			} else {
				SDL_Rect rect = {r->left, r->top, r->right - r->left, r->bottom - r->top};
				int ret = SDL_BlitSurface(source, &rect, surface, &position);
				if (ret != 0) {
					debug << "Errore SDL_BlitSurface in sdl_surface.h - " << SDL_GetError() << "\n";
					exit(0);
				}
			}
		}

		inline void Blt(Rect *src, SDL::Surface *surf, Rect *dest, int flags = 0, DDBLTFX *pad = 0)
		{
                        (void)flags;
			if (!surf) {
				SDL_Rect fillRect;
				SDL_Rect *fill = 0;
				if (src) {
					fillRect.x = src->left; fillRect.y = src->top;
					fillRect.w = src->right - src->left; fillRect.h = src->bottom - src->top;
					fill = &fillRect;
				}
				SDL_FillRect(surface, fill, pad ? pad->dwFillColor : 0x000000);
				return;
			}
			if (!surface || !surf->Get()) return;
			SDL_Surface *source = surf->Get();
			SDL_Rect sourceLogical;
			sourceLogical.x = src ? src->left : 0;
			sourceLogical.y = src ? src->top : 0;
			sourceLogical.w = src ? src->right - src->left : surf->LogicalWidth();
			sourceLogical.h = src ? src->bottom - src->top : surf->LogicalHeight();
			SDL_Rect sourceStored;
			SDL_Rect *sourcePtr = 0;
			SDL_Rect position;
			SDL_Rect *positionPtr = 0;
			if (src) { sourceStored = {src->left, src->top, sourceLogical.w, sourceLogical.h}; sourcePtr = &sourceStored; }
			if (dest) {
				position.x = dest->left; position.y = dest->top;
				position.w = dest->right - dest->left; position.h = dest->bottom - dest->top;
				positionPtr = &position;
			}
			if (surf->HasScaledStorage()) {
				if (!src) { sourceLogical.x = 0; sourceLogical.y = 0; }
				surf->MapLogicalRectToStorage(sourceLogical, sourceStored);
				sourcePtr = &sourceStored;
				if (!positionPtr) {
					position.x = 0; position.y = 0;
					position.w = sourceLogical.w; position.h = sourceLogical.h;
					positionPtr = &position;
				}
				SDL_BlitScaled(source, sourcePtr, surface, positionPtr);
			} else {
				SDL_BlitSurface(source, sourcePtr, surface, positionPtr);
			}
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
