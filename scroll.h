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

// On PSP, the scroll-cache width must be a multiple of 16 logical pixels.
// The renderer scales 9/16 and wraps cache coordinates; an unaligned width
// (840 % 16 == 8) resets the fractional scaling phase at every wrap, so the
// 2-pixel strips no longer line up with their source columns.
#if defined(__PSP__)
#define WANTED_VBUFFER_WIDE	832
#else
#define WANTED_VBUFFER_WIDE	840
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