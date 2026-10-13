/******************************************************************
*
*
*		----------------
*		    Scroll.h
*		----------------
*
*
*		Fonctions pour le scroll. Gère le scrolling
*		avec le super buffer qui marche bizarrement sur cette
*		merde de GeForce.
*
*
*		Prosper / LOADED -   V 0.1 - 3 Juillet 2000
*
*
*
******************************************************************/

// Keep the PSP scroll ring wider than the expanded gameplay view. The
// 960-logical-pixel width is a multiple of 16, preserving the 9/16 scaler's
// fractional phase when the cache wraps. Desktop dimensions remain unchanged.
#if defined(__PSP__)
#define WANTED_VBUFFER_WIDE 960
#else
#define WANTED_VBUFFER_WIDE 840
#endif

extern int	vbuffer_wide;
extern int	next_x;
extern int	xTex;
extern int	n_img;
extern int	n_cache;


// Gère le scroll
//
void updateScrolling(bool forceOk = true);
void drawScrolling();