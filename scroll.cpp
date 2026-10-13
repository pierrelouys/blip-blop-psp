/******************************************************************
*
*
*		------------------
*		    Scroll.cpp
*		------------------
*
*
*		Fonctions pour le scroll. Gère le scrolling
*		avec le super buffer qui marche bizarrement sur cette
*		merde de GeForce.
*
*
*		Prosper / LOADED -   V 0.1 - 2 Aout 2000
*
*
*
******************************************************************/


//-----------------------------------------------------------------------------
//		Headers
//-----------------------------------------------------------------------------

#include "graphics.h"
#include "sprite.h"
#include "globals.h"
#include "scroll.h"
#include "ben_debug.h"
#include "psp_render_scale.h"
#include <SDL2/SDL.h>

#include "couille.h"

int vbuffer_wide = WANTED_VBUFFER_WIDE;
int	next_x = 0;
int	xTex = 0;
int	n_img = 0;
int n_cache = 0;

static int currentLogicalViewWidth() {
#if defined(__PSP__)
    return GetActiveGameViewWidth();
#else
    return 640;
#endif
}

//-----------------------------------------------------------------------------

void drawScrolling()
{
	Rect		r;

	// Pour éviter les mauvaises surprises
	//
#if defined(__PSP__)
    // The full stage target is cleared here. The scrolling background fills
    // the 480x270 region; drawAll duplicates its last row to reach 272 pixels.
    if (IsPspStageViewEnabled() && backSurface)
        backSurface->FillRect(nullptr, 0xff000000);
#endif
	const int viewWidth = currentLogicalViewWidth();
	const int maxOffset = level_size > viewWidth ? level_size - viewWidth : 0;
	if (offset < 0)
		offset = 0;
	else if (offset > maxOffset)
		offset = maxOffset;

	int	x1 = offset % vbuffer_wide;
	int x2 = (offset + viewWidth) % vbuffer_wide;
	int x3 = (offset + vbuffer_wide - 2) % vbuffer_wide;

	r.top	= 0;
	r.bottom = 480;

	

	// The circular cache normally fills a look-ahead region wider than the
	// visible level. At the final stage edge that look-ahead can extend beyond
	// num_decor; never read imaginary screens (which made the background wrap
	// or repeat near the end). The visible camera is already clamped to the
	// final valid viewport, so loading stops once all real screens are cached.
	while (n_img < scr_level_size &&
	       (n_img < ((offset + vbuffer_wide - 2) / 640) ||
	        ((next_x != ((x3 + 1) % vbuffer_wide)) &&
	         (next_x != (x3 % vbuffer_wide))))) {

		/*static int counter = 0;
		char buf[128];
		sprintf(buf, "test/%d.bmp", counter);
		if (counter >200 && counter<250)
			SDL_SaveBMP(videoA->Get(), buf);
		counter++;*/

		r.left	= xTex;
		r.right = xTex + 2;

		videoA->BltFast(next_x, 0, pbk_decor[num_decor[n_img]]->Surf(), &r, DDBLTFAST_WAIT | DDBLTFAST_NOCOLORKEY);

		xTex += 2;

		if (xTex == 640) {
			xTex = 0;
			n_img += 1;
		}

		next_x += 2;

		if (next_x == vbuffer_wide) {
			next_x = 0;
			n_cache += 1;
		}
	}

	if (x1 <= vbuffer_wide - viewWidth) {
		r.left	= x1;
		r.right = x1 + viewWidth;

		backSurface->BltFast(0, 0, videoA, &r, DDBLTFAST_WAIT | DDBLTFAST_NOCOLORKEY);
	} else {
		r.left	= x1;
		r.right = vbuffer_wide;

		backSurface->BltFast(0, 0, videoA, &r, DDBLTFAST_WAIT | DDBLTFAST_NOCOLORKEY);

		r.left	= 0;
		r.right = x2;

#if defined(__PSP__)
		// Use the exact physical split point calculated by the first blit.
		// Independently rounding (vbuffer_wide - x1) can place this blit one
		// pixel to the right when x1 is 8 modulo 16, leaving a vertical seam
		// in the scrolling background near the end of a stage.
		SDL_Rect sourceRect;
		sourceRect.x = 0;
		sourceRect.y = 0;
		sourceRect.w = PSPScaleCoord(r.right) - PSPScaleCoord(r.left);
		sourceRect.h = PSPScaleCoord(r.bottom) - PSPScaleCoord(r.top);
		SDL_Rect destinationRect;
		destinationRect.x = PSPScaleExtent(vbuffer_wide) - PSPScaleCoord(x1);
		destinationRect.y = 0;
		destinationRect.w = 0;
		destinationRect.h = 0;
		if (SDL_BlitSurface(videoA->Get(), &sourceRect,
		                    backSurface->Get(), &destinationRect) != 0) {
			debug << "Errore SDL_BlitSurface in scroll.cpp - " << SDL_GetError() << "\n";
		}
#else
		backSurface->BltFast(vbuffer_wide - x1, 0, videoA, &r, DDBLTFAST_WAIT | DDBLTFAST_NOCOLORKEY);
#endif
	}
}

//-----------------------------------------------------------------------------

void updateScrolling(bool forceOk)
{
	const int viewWidth = currentLogicalViewWidth();
	if (scroll_locked) {
		if (offset < x_lock)
			offset = x_lock;
	} else if (scroll_speed != 0 && forceOk) {
		offset += scroll_speed;
	} else if (list_joueurs.size() > 0) {
		Sprite *	s;
		int			x_moy = 0;

                for (Couille* s : list_joueurs) {
			x_moy += s->x;
		}

		x_moy /= list_joueurs.size();
		x_moy -= viewWidth / 2;	// Center the player in the active stage viewport.

		if (x_moy > offset) {
			if ((x_moy - offset) >= 2)
				offset += 2;
			else
				offset = x_moy;
		}
	}

	const int maxOffset = level_size > viewWidth ? level_size - viewWidth : 0;
	if (offset < 0)
		offset = 0;
	else if (offset > maxOffset)
		offset = maxOffset;
}
