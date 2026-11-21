#pragma once

#include "graphics.h"
#include <SDL2/SDL.h>

#include "sdl_pixelformat.h"
#include "sdl_surfaceinfo.h"
#include "psp_render_scale.h"
#include "bb_perf.h"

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

		public:
		//Surface();

		Surface(SDL_Surface* surf) {
			surface = surf;
			backBuffer = 0;
			if (surface) SDL_SetSurfaceAlphaMod(surface, 0xff);
		}

		Surface(SDL_Surface* surf, Surface* bb) {
			surface = surf;
			backBuffer = bb;
			if (surface) SDL_SetSurfaceAlphaMod(surface, 0xff);
		}

		inline void SetBackBuffer(Surface* b)
		{
			backBuffer = b;
		}

		inline SDL_Surface *Get(){ return surface; };

		// Callers pass 32-bit style colours (e.g. 0xFF000000 for opaque black).
		// SDL_FillRect replicates the value across a 32-bit word on 16-bit
		// surfaces, so stray high bits would paint the odd pixels with junk.
		inline Uint32 FitFillColor(Uint32 color) const
		{
			if (surface && surface->format && surface->format->BytesPerPixel == 2)
				return color & 0xFFFFu;
			return color;
		}
		inline void BltFast(int x, int y, SDL::Surface *surf /*This is the Source Surface! Damn, DD!*/, Rect *r, int flags=0)
		{
                        (void)flags;
			/*static int test_i = 1;
			char buf[128];
			sprintf(buf, "test/%d.bmp", test_i);
			SDL_SaveBMP(surf->Get(), buf);
			test_i++;*/

			SDL_Rect rect,position;
			position.x = PSPScaleCoord(x);
			position.y = PSPScaleCoord(y);
			if (r == 0)
			{
				BB_PerfBlit(surf->Get()->w, surf->Get()->h);
				SDL_BlitSurface(surf->Get(), 0, surface, &position);
			}
			else
			{
				rect.x = PSPScaleCoord(r->left);
				rect.y = PSPScaleCoord(r->top);
				rect.w = PSPScaleCoord(r->right) - rect.x;
				rect.h = PSPScaleCoord(r->bottom) - rect.y;
				BB_PerfBlit(rect.w, rect.h);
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
				rect->x = PSPScaleCoord(src->left);
				rect->y = PSPScaleCoord(src->top);
				rect->w = PSPScaleCoord(src->right) - rect->x;
				rect->h = PSPScaleCoord(src->bottom) - rect->y;
			}
			if (dest)
			{
				position = new SDL_Rect;
				position->x = PSPScaleCoord(dest->left);
				position->y = PSPScaleCoord(dest->top);
				position->w = PSPScaleCoord(dest->right) - position->x;
				position->h = PSPScaleCoord(dest->bottom) - position->y;
			}
			if (surf)
			{
				SDL_BlitSurface(surf->Get(), rect, surface, position);
			}
			else
			{
				if (pad)
					SDL_FillRect(surface, rect, FitFillColor(pad->dwFillColor));
				else
					SDL_FillRect(surface, rect, FitFillColor(0x000000));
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
				SDL_FillRect(surface, 0, FitFillColor(color));
			}
			else
			{
				SDL_Rect rect;
				rect.x = PSPScaleCoord(r->left);
				rect.y = PSPScaleCoord(r->top);
				rect.w = PSPScaleCoord(r->right) - rect.x;
				rect.h = PSPScaleCoord(r->bottom) - rect.y;
				SDL_FillRect(surface, &rect, FitFillColor(color));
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
