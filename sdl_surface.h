#pragma once

#include "graphics.h"
#include <SDL2/SDL.h>
#include <cmath>
#include <algorithm>

// Assets produced by scale_blipblop_assets.py use the fit-to-PSP scale.
// Keep their small decoded surfaces in memory, but draw them at their original
// logical size so game coordinates, hotspots and collision geometry stay valid.
#ifndef BB_PRESCALED_ASSETS
#define BB_PRESCALED_ASSETS 1
#endif
#ifndef BB_PRESCALED_ASSET_SCALE
#define BB_PRESCALED_ASSET_SCALE (270.0f / 480.0f)
#endif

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
		float assetScale; // 1.0 for normal surfaces; <1 for downscaled source art
		int logicalWidthOverride;
		int logicalHeightOverride;

		static int mapLogicalEdgeToSource(int edge, int logicalExtent, int sourceExtent, bool roundUp) {
			if (logicalExtent <= 0 || sourceExtent <= 0) return 0;
			const long long numerator = (long long)edge * sourceExtent;
			if (roundUp) return (int)((numerator + logicalExtent - 1) / logicalExtent);
			return (int)(numerator / logicalExtent);
		}

		bool blitPrescaledAsset(SDL::Surface* source, const SDL_Rect* logicalSrc, SDL_Rect* logicalDst) {
			if (!source || !source->surface || !surface) return false;
			const int logicalW = source->LogicalWidth();
			const int logicalH = source->LogicalHeight();
			if (logicalW <= 0 || logicalH <= 0) return false;

			SDL_Rect srcRect;
			if (logicalSrc) {
				srcRect.x = mapLogicalEdgeToSource(logicalSrc->x, logicalW, source->surface->w, false);
				srcRect.y = mapLogicalEdgeToSource(logicalSrc->y, logicalH, source->surface->h, false);
				const int right = mapLogicalEdgeToSource(logicalSrc->x + logicalSrc->w, logicalW, source->surface->w, true);
				const int bottom = mapLogicalEdgeToSource(logicalSrc->y + logicalSrc->h, logicalH, source->surface->h, true);
				srcRect.w = std::max(0, std::min(source->surface->w, right) - srcRect.x);
				srcRect.h = std::max(0, std::min(source->surface->h, bottom) - srcRect.y);
			} else {
				srcRect.x = 0; srcRect.y = 0;
				srcRect.w = source->surface->w; srcRect.h = source->surface->h;
			}
			if (srcRect.w <= 0 || srcRect.h <= 0) return true;

			SDL_Rect dstRect;
			if (logicalDst) {
				dstRect = *logicalDst;
			} else {
				dstRect.x = 0; dstRect.y = 0;
				dstRect.w = logicalSrc ? logicalSrc->w : logicalW;
				dstRect.h = logicalSrc ? logicalSrc->h : logicalH;
			}
			return SDL_BlitScaled(source->surface, &srcRect, surface, &dstRect) == 0;
		}

		public:
		//Surface();

		Surface(SDL_Surface* surf) {
			surface = surf;
			backBuffer = 0;
			assetScale = 1.0f;
			logicalWidthOverride = logicalHeightOverride = 0;
			if (surface) SDL_SetSurfaceAlphaMod(surface, 0xff);
		}

		Surface(SDL_Surface* surf, Surface* bb) {
			surface = surf;
			backBuffer = bb;
			assetScale = 1.0f;
			logicalWidthOverride = logicalHeightOverride = 0;
			if (surface) SDL_SetSurfaceAlphaMod(surface, 0xff);
		}

		void MarkPrescaledAsset() {
#if BB_PRESCALED_ASSETS
			if (surface) assetScale = (BB_PRESCALED_ASSET_SCALE > 0.0f && BB_PRESCALED_ASSET_SCALE <= 1.0f) ? BB_PRESCALED_ASSET_SCALE : 1.0f;
#else
			assetScale = 1.0f;
#endif
		}

		bool IsPrescaledAsset() const { return assetScale < 0.99999f; }
		void SetLogicalSize(int width, int height) {
			if (width > 0 && height > 0) { logicalWidthOverride = width; logicalHeightOverride = height; }
		}
		int LogicalWidth() const {
			if (!surface) return 0;
			if (logicalWidthOverride > 0) return logicalWidthOverride;
			return assetScale <= 0.0f ? 0 : (int)(surface->w / assetScale + 0.5f);
		}
		int LogicalHeight() const {
			if (!surface) return 0;
			if (logicalHeightOverride > 0) return logicalHeightOverride;
			return assetScale <= 0.0f ? 0 : (int)(surface->h / assetScale + 0.5f);
		}
		int AssetCoordinateToLogical(int value) const {
			if (!IsPrescaledAsset()) return value;
			const float v = value / assetScale;
			return (int)(v >= 0.0f ? v + 0.5f : v - 0.5f);
		}

		inline void SetBackBuffer(Surface* b)
		{
			backBuffer = b;
		}

		inline SDL_Surface *Get(){ return surface; };
		inline void BltFast(int x, int y, SDL::Surface *surf /*This is the Source Surface! Damn, DD!*/, Rect *r, int flags=0)
		{
                        (void)flags;
			if (surf && surf->IsPrescaledAsset()) {
				SDL_Rect srcRect;
				const SDL_Rect* srcPtr = 0;
				SDL_Rect dstRect;
				dstRect.x = x; dstRect.y = y;
				if (r) {
					srcRect.x = r->left; srcRect.y = r->top;
					srcRect.w = r->right - r->left; srcRect.h = r->bottom - r->top;
					srcPtr = &srcRect;
					dstRect.w = srcRect.w; dstRect.h = srcRect.h;
				} else {
				dstRect.w = surf->LogicalWidth(); dstRect.h = surf->LogicalHeight();
				}
				if (!blitPrescaledAsset(surf, srcPtr, &dstRect)) {
					debug << "Errore SDL_BlitScaled in sdl_surface.h - " << SDL_GetError() << "\n";
					exit(0);
				}
				return;
			}

			SDL_Rect rect,position;
			position.x = x;
			position.y = y;
			if (r == 0)
			{
				SDL_BlitSurface(surf->Get(), 0, surface, &position);
			}
			else
			{
				rect.x = r->left;
				rect.y = r->top;
				rect.w = r->right - r->left;
				rect.h = r->bottom - r->top;
				/*SDL_BlitSurface(SDL_Surface*    src,
				const SDL_Rect* srcrect,
				SDL_Surface*    dst,
				SDL_Rect*       dstrect)*/
				int ret=SDL_BlitSurface(surf->Get(), &rect, surface, &position);
				if (ret != 0)
				{
					debug <<"Errore SDL_BlitSurface in sdl_surface.h - "<< SDL_GetError() << "\n";
					exit(0);
				}

				/*static int test_i = 1;
				char buf[128];
				sprintf(buf, "test/%d.bmp", test_i);
				SDL_SaveBMP(surf->Get(), buf);
				test_i++;*/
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
				if (surf->IsPrescaledAsset() && dest) {
					SDL_Rect logicalSrc;
					const SDL_Rect* logicalSrcPtr = 0;
					if (src) {
						logicalSrc.x = src->left; logicalSrc.y = src->top;
						logicalSrc.w = src->right - src->left; logicalSrc.h = src->bottom - src->top;
						logicalSrcPtr = &logicalSrc;
					}
					SDL_Rect logicalDst = {dest->left, dest->top, dest->right - dest->left, dest->bottom - dest->top};
					if (!blitPrescaledAsset(surf, logicalSrcPtr, &logicalDst))
						debug << "Errore SDL_BlitScaled in sdl_surface.h - " << SDL_GetError() << "\n";
				} else {
					SDL_BlitSurface(surf->Get(), rect, surface, position);
				}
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
