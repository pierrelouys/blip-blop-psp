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
#include "psp_render_scale.h"
#include <algorithm>
#include "ben_debug.h"
#include <SDL2/SDL.h>

#include "couille.h"

int vbuffer_wide = WANTED_VBUFFER_WIDE;
int	next_x = 0;
int	xTex = 0;
int	n_img = 0;
int n_cache = 0;

//-----------------------------------------------------------------------------

void drawScrolling()
{
	Rect		r;

	// Pour éviter les mauvaises surprises
	//
	if (offset < 0)
		offset = 0;
	else if (offset > level_size - 640)
		offset = level_size - 640;

	int	x1 = offset % vbuffer_wide;
	int x2 = (offset + 640) % vbuffer_wide;
	int x3 = (offset + vbuffer_wide - 2) % vbuffer_wide;

	r.top	= 0;
	r.bottom = 480;

	

	while (n_img < ((offset + vbuffer_wide - 2) / 640) || (n_img < scr_level_size && (next_x != ((x3 + 1) % vbuffer_wide)) && (next_x != ((x3) % vbuffer_wide)))) {

		/*static int counter = 0;
		char buf[128];
		sprintf(buf, "test/%d.bmp", counter);
		if (counter >200 && counter<250)
			SDL_SaveBMP(videoA->Get(), buf);
		counter++;*/

		r.left	= xTex;
		r.right = xTex + 2;

#if defined(__PSP__)
        // The source strip and cache destination have different coordinate
        // origins. After 9/16 scaling, a two-logical-pixel source strip can
        // be 1 or 2 physical pixels wide independently of the destination
        // step. A plain blit then leaves gaps or overwrites adjacent columns,
        // producing vertical bands in the level background. Scale each tiny
        // source strip to the exact destination interval instead.
        SDL_Surface* source = pbk_decor[num_decor[n_img]]->Surf()->Get();
        SDL_Surface* target = videoA->Get();
        if (source && target) {
            const int sourceLeft = PSPScaleCoord(xTex);
            const int sourceRight = PSPScaleCoord(xTex + 2);
            const int destLeft = PSPScaleCoord(next_x);
            const int destRight = PSPScaleCoord(next_x + 2);
            const int sourceHeight = std::min(PSPScaleExtent(480), source->h);
            SDL_Rect sourceRect = {sourceLeft, 0, sourceRight - sourceLeft,
                                   sourceHeight};
            SDL_Rect destRect = {destLeft, 0, destRight - destLeft,
                                 sourceHeight};
            if (sourceRect.w > 0 && destRect.w > 0 && sourceHeight > 0 &&
                SDL_BlitScaled(source, &sourceRect, target, &destRect) != 0) {
                debug << "SDL_BlitScaled scrolling strip failed: " << SDL_GetError() << "\n";
            }
        }
#else
        videoA->BltFast(next_x, 0, pbk_decor[num_decor[n_img]]->Surf(), &r,
                        DDBLTFAST_WAIT | DDBLTFAST_NOCOLORKEY);
#endif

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

	if (x1 <= vbuffer_wide - 640) {
		r.left	= x1;
		r.right = x1 + 640;

		backSurface->BltFast(0, 0, videoA, &r, DDBLTFAST_WAIT | DDBLTFAST_NOCOLORKEY);
	} else {
		r.left	= x1;
		r.right = vbuffer_wide;

		backSurface->BltFast(0, 0, videoA, &r, DDBLTFAST_WAIT | DDBLTFAST_NOCOLORKEY);

		r.left	= 0;
		r.right = x2;

		backSurface->BltFast(vbuffer_wide - x1, 0, videoA, &r, DDBLTFAST_WAIT | DDBLTFAST_NOCOLORKEY);
	}
}

//-----------------------------------------------------------------------------

void updateScrolling(bool forceOk)
{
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
		x_moy -= 320;	// Pour centrer (320=640/2)

		if (x_moy > offset) {
			if ((x_moy - offset) >= 2)
				offset += 2;
			else
				offset = x_moy;
		}
	}

	if (offset < 0)
		offset = 0;
	else if (offset > level_size - 640)
		offset = level_size - 640;
}
