#include "bb_diag.h"
/******************************************************************
*
*
*		----------------
*		  LGXpacker.cpp
*		----------------
*
*		Classe LGXpacker
*
*		La classe LGXpacker permet de charger
*		et de lire des images LGX.
*
*		! ATTENTION !
*		Le LGX ne fonctionne qu'en mode 16 bits!!!
*
*
*
*		Prosper / LOADED -   V 0.1 - 23 Juin 2000
*
*
*
******************************************************************/

//-----------------------------------------------------------------------------
//		Protection pour ne pas déclarer 'ddraw' 2 fois (une fois dans le .h)
//-----------------------------------------------------------------------------

#define LGXPACKER_CPP_FILE

//-----------------------------------------------------------------------------
//		Headers
//-----------------------------------------------------------------------------

#include <fstream>

#include <fcntl.h>
#include <stdio.h>
#include <string.h>

#include "ben_debug.h"
#include "dd_gfx.h"
#include "lgx_packer.h"

//-----------------------------------------------------------------------------
//		Objet 'LGXpaker' global REEL
//-----------------------------------------------------------------------------

LGXpacker	LGXpaker;

//-----------------------------------------------------------------------------
//		LGXpacker::LGXpacker() - met les pointeurs à NULL
//-----------------------------------------------------------------------------

LGXpacker::LGXpacker() : tab_0(NULL), tab_1(NULL), tableFormat(NULL)
{
}

//-----------------------------------------------------------------------------
//		LGXpacker::~LGXpacker()
//-----------------------------------------------------------------------------

LGXpacker::~LGXpacker()
{
	if (tab_0 != NULL || tab_1 != NULL) {
		debug << "LGXpacker non désaloué\n";
		closePaker();
	}
}

//-----------------------------------------------------------------------------
//		LGXpacker::init() - récupère les capacités de la carte graphique
//-----------------------------------------------------------------------------

bool LGXpacker::init(SDL::Surface * surf)
{
	int		mask;
	int		cpt;

	// On vérifie qu'on nous envoit pas n'importe quoi

	if (surf == NULL) {
		debug << "LGXpacker::init() / Surface nulle!\n";
		return false;
	}

	// On veut le format des pixels de la surface

	SDL::PixelFormat pf;

	if (surf->GetPixelFormat(&pf) == false) {
		debug << "LGXpacker::init() / ne peut pas obtenir le PIXELFORMAT\n";
		return false;
	}

	// Maintenant, on va décortiquer tout ça pour avoir des infos pratiques

	tableFormat = surf->Get()->format;

	if (pf.dwRBitMask == 0 || pf.dwGBitMask == 0 || pf.dwBBitMask == 0) {
		debug << "LGXpacker::init() / Masques RGB à 0\n";
		return false;
	}


	// D'abord le rouge (R)

	mask = rMask = pf.dwRBitMask;
	cpt = 0;

	while ((mask & 1) == 0) {
		mask = mask >> 1;
		cpt++;
	}

	rDecal = cpt;
	rMax = mask;


	// Now le vert (G)

	mask = gMask = pf.dwGBitMask;
	cpt = 0;

	while ((mask & 1) == 0) {
		mask = mask >> 1;
		cpt++;
	}

	gDecal = cpt;
	gMax = mask;


	// Enfin le bleu (B)

	mask = bMask = pf.dwBBitMask;
	cpt = 0;

	while ((mask & 1) == 0) {
		mask = mask >> 1;
		cpt++;
	}

	bDecal = cpt;
	bMax = mask;


#if !defined(__PSP__)
	// Desktop builds retain the legacy lookup tables. PSP decoded pictures
	// are RGB565, so their LGX 16-bit source pixels can be converted directly
	// without these 384 KiB of 32-bit tables.

	tab_0 = new unsigned int[0x10000];
	if (tab_0 == NULL) {
		debug << "Impossible d'allouer la mémoire de décompression\n";
		return false;
	}

	for (int r = 0; r <= LGX_RMAX_0; r++)
		for (int g = 0; g <= LGX_GMAX_0; g++)
			for (int b = 0; b <= LGX_BMAX_0; b++) {
				cpt = (r << LGX_RDECAL_0) | (g << LGX_GDECAL_0) | (b << LGX_BDECAL_0);
				tab_0[cpt] = (((r * rMax) / LGX_RMAX_0) << rDecal) |
				             (((g * gMax) / LGX_GMAX_0) << gDecal) |
				             (((b * bMax) / LGX_BMAX_0) << bDecal) |
				             pf.dwABitMask;
			}

	tab_1 = new unsigned int[0x8000];
	if (tab_1 == NULL) {
		debug << "Impossible d'allouer la mémoire de décompression\n";
		delete [] tab_0;
		tab_0 = NULL;
		return false;
	}

	for (int r = 0; r <= LGX_RMAX_1; r++)
		for (int g = 0; g <= LGX_GMAX_1; g++)
			for (int b = 0; b <= LGX_BMAX_1; b++) {
				cpt = (r << LGX_RDECAL_1) | (g << LGX_GDECAL_1) | (b << LGX_BDECAL_1);
				tab_1[cpt] = (((r * rMax) / LGX_RMAX_1) << rDecal) |
				             (((g * gMax) / LGX_GMAX_1) << gDecal) |
				             (((b * bMax) / LGX_BMAX_1) << bDecal) |
				             pf.dwABitMask;
			}
#endif

	// half_tone used to be a 128 KiB lookup table. halfTone() now computes
	// values from the actual SDL pixel format and never reads that table, so
	// do not allocate it (especially on the 32 MiB PSP-1000).
	return true;
}

//-----------------------------------------------------------------------------
//		LGXpacker::closePaker() - libère la mémoire utilisée
//-----------------------------------------------------------------------------

void LGXpacker::closePaker()
{
	if (tab_0 != NULL) {
		delete [] tab_0;
		tab_0 = NULL;
	}

	if (tab_1 != NULL) {
		delete [] tab_1;
		tab_1 = NULL;
	}
	tableFormat = NULL;

}

//-----------------------------------------------------------------------------
// LGXpaker::createLGX_0()
//-----------------------------------------------------------------------------

#if 0
//FOR NOW, this can't work. windows.h's GetPixel is needed.
bool LGXpacker::createLGX_0(HDC hdc, const char * fic, int xs, int ys)
{
	void *	ptr;
	FILE *	f;
	int		taille;

	if ((taille = createLGX_0(hdc, xs, ys, ptr)) == 0 || ptr == NULL)
		return false;

	if ((f = fopen(fic, "wb")) == NULL) {
		return false;
	}

	fwrite(ptr, 1, taille, f);
	fclose(f);

	free(ptr);

	return true;
}

//-----------------------------------------------------------------------------
// LGXpaker::createLGX_1()
//-----------------------------------------------------------------------------

bool LGXpacker::createLGX_1(HDC hdc, const char * fic, int xs, int ys)
{
	void *	ptr;
	FILE *	f;
	int		taille;

	if ((taille = createLGX_1(hdc, xs, ys, ptr)) == 0 || ptr == NULL)
		return false;

	if ((f = fopen(fic, "wb")) == NULL) {
		return false;
	}

	fwrite(ptr, 1, taille, f);
	fclose(f);

	free(ptr);

	return true;
}


//-----------------------------------------------------------------------------
// LGXpaker::createLGX_0()
//-----------------------------------------------------------------------------

int LGXpacker::createLGX_0(HDC hdc, int xs, int ys, void * & ptr)
{
	unsigned int	pixval;
	int				rval;
	int				gval;
	int				bval;

	unsigned char*	ptrd;	// Pointeur sur les données
	LGX_HEADER *	lh;
	int				taille = xs * ys * 2 + sizeof(LGX_HEADER);

	ptr = malloc(taille);
	if (ptr == NULL) {
		return 0;
	}

	lh = (LGX_HEADER *) ptr;

	lh->id[0] = 'L';
	lh->id[1] = 'G';
	lh->id[2] = 'X';
	lh->version = 0;
	lh->xsize = xs;
	lh->ysize = ys;
	lh->depth = 16;

	ptrd = (unsigned char*)ptr + sizeof(LGX_HEADER);

	// Remarque : bizarrement, les couleurs sont données dans l'ordre BGR
	// et pas RGB, bien que ce ne soit pas le cas de D3D (???)

	int		x = 0;
	int		y = 0;

	taille = 0; // Now, taille va valoir la taille effective du fichier

	while (y < ys) {
		pixval = GetPixel(hdc, x, y);


		// On convertit la valeur RGB au format LGX

		rval = ((pixval & 0xFF) * LGX_RMAX_0) / 0xFF;
		gval = (((pixval >> 8) & 0xFF) * LGX_GMAX_0) / 0xFF;
		bval = (((pixval >> 16) & 0xFF) * LGX_BMAX_0) / 0xFF;


		taille++;		// 1 mot inscrit


		*((unsigned short*)ptrd) = (unsigned short)((rval << LGX_RDECAL_0) | (gval << LGX_GDECAL_0) | (bval << LGX_BDECAL_0));
		ptrd += 2;

		x++;

		if (x == xs) {
			x = 0;
			y++;
		}

	}

	return ((taille << 1) + sizeof(LGX_HEADER)); // Il faut * taille par 2 car on a compté les mots
}
#endif

//-----------------------------------------------------------------------------
// LGXpaker::createLGX_1()
//-----------------------------------------------------------------------------

#if 0
int LGXpacker::createLGX_1(HDC hdc, int xs, int ys, void * & ptr)
{
	unsigned int	pixval;
	unsigned short	LGXpixval;
	unsigned short	LGXpixval2;
	int				rval;
	int				gval;
	int				bval;

	unsigned char*	ptrd;	// Pointeur sur les données
	LGX_HEADER *	lh;
	int				taille = xs * ys * 2 + sizeof(LGX_HEADER);

	ptr = malloc(taille);
	if (ptr == NULL) {
		return 0;
	}

	lh = (LGX_HEADER *) ptr;

	lh->id[0] = 'L';
	lh->id[1] = 'G';
	lh->id[2] = 'X';
	lh->version = 1;
	lh->xsize = xs;
	lh->ysize = ys;
	lh->depth = 16;

	ptrd = (unsigned char*)ptr + sizeof(LGX_HEADER);

	// Remarque : bizarrement, les couleurs sont données dans l'ordre BGR
	// et pas RGB, bien que ce ne soit pas le cas de D3D (???)

	int		x = 0;
	int		y = 0;
	unsigned short		cpt;

	taille = 0; // Now, taille va valoir la taille effective du fichier

	while (y < ys) {
		pixval = GetPixel(hdc, x, y);

		rval = ((pixval & 0xFF) * LGX_RMAX_1) / 0xFF;
		gval = (((pixval >> 8) & 0xFF) * LGX_GMAX_1) / 0xFF;
		bval = (((pixval >> 16) & 0xFF) * LGX_BMAX_1) / 0xFF;

		LGXpixval = (unsigned short)((rval << LGX_RDECAL_1) | (gval << LGX_GDECAL_1) | (bval << LGX_BDECAL_1));

		cpt = 0;

		do {

			x++;

			if (x == xs) {
				x = 0;
				y++;
			}

			cpt++;

			pixval = GetPixel(hdc, x, y);

			rval = ((pixval & 0xFF) * LGX_RMAX_1) / 0xFF;
			gval = (((pixval >> 8) & 0xFF) * LGX_GMAX_1) / 0xFF;
			bval = (((pixval >> 16) & 0xFF) * LGX_BMAX_1) / 0xFF;

			LGXpixval2 = (unsigned short)((rval << LGX_RDECAL_1) | (gval << LGX_GDECAL_1) | (bval << LGX_BDECAL_1));


		} while (y < ys && LGXpixval == LGXpixval2 && cpt < 0x7FFF);




		if (cpt >= 2) {
			*((unsigned short*)ptrd) = (unsigned short)((unsigned short)0x8000 | cpt);
			ptrd += 2;
			taille += 2;	// 2 mots inscrits
		} else {
			taille++;		// 1 mot inscrit
		}


		// Dans tous les cas on fait ça...
		*((unsigned short*)ptrd) = LGXpixval;
		ptrd += 2;


	}

	return ((taille << 1) + sizeof(LGX_HEADER)); // Il faut * taille par 2 car on a compté les mots
}
#endif



//-----------------------------------------------------------------------------
//		LGXpacker::loadLGX() - charge un fichier LGX à partir de l'emplacement
//							   mémoire précisé
//-----------------------------------------------------------------------------

SDL::Surface * LGXpacker::loadLGX(void * ptr, int flags, int * version)
{
#if defined(__PSP__)
    BB_DiagPrintf("[BB-DIAG] lgx: decoder entry ptr=%p flags=%d mode=direct-pixel\n", ptr, flags);
#else
    BB_DiagPrintf("[BB-DIAG] lgx: decoder entry ptr=%p flags=%d tables=%p/%p\n", ptr, flags, (void*)tab_0, (void*)tab_1);
#endif
    fflush(stderr);
	if (ptr == NULL) {
        BB_DiagPrintf( "[BB-DIAG] lgx: null image pointer\n"); fflush(stderr);
        return NULL;
    }
#if defined(__PSP__)
	if (tableFormat == NULL) {
#else
	if (tab_0 == NULL || tab_1 == NULL) {
#endif
		debug << "LGXpaker::loadLGX() - LGXpaker non initialisé!\n";
		return NULL;
	}

	SDL::Surface *	surf;

	LGX_HEADER *	lh = (LGX_HEADER *) ptr;


	// On vérifie qu'il s'agit bien d'un fichier LGX

	if (lh->id[0] != 'L' || lh->id[1] != 'G' || lh->id[2] != 'X') {
		debug << "LGXpacker::LoadLGX() / Format de fichier erroné!\n";
		return NULL;
	}

	int		xs = lh->xsize;
	int		ys = lh->ysize;
    BB_DiagPrintf( "[BB-DIAG] lgx: header version=%u dims=%dx%d depth=%u\n", (unsigned int)(unsigned char)lh->version, xs, ys, (unsigned int)lh->depth);
    fflush(stderr);

	// On crée la surface correspondante

    BB_DiagPrintf( "[BB-DIAG] lgx: DDCreateSurface begin dims=%dx%d flags=%d\n", xs, ys, flags);
    fflush(stderr);
	surf = DDCreateSurface(xs, ys, flags);
    BB_DiagPrintf( "[BB-DIAG] lgx: DDCreateSurface end wrapper=%p\n", (void*)surf);
    fflush(stderr);
	if (surf == NULL || surf->Get() == NULL) {
        BB_DiagPrintf( "[BB-DIAG] lgx: surface creation failed wrapper=%p sdl=%p error='%s'\n", (void*)surf, surf ? (void*)surf->Get() : NULL, SDL_GetError());
        fflush(stderr);
        if (surf != NULL) surf->Release();
		debug << "LGXpacker::LoadLGX() / Ne peut pas créer la surface\n";
		return NULL;
	}


	// Maintenant on veut l'adresse de la surface

	SDL::SurfaceInfo	ddsd;

    BB_DiagPrintf( "[BB-DIAG] lgx: surface Lock begin surface=%p\n", (void*)surf->Get()); fflush(stderr);
	if (surf->Lock(&ddsd, DDLOCK_WAIT | DDLOCK_WRITEONLY | DDLOCK_SURFACEMEMORYPTR, NULL) != DD_OK) {
        BB_DiagPrintf( "[BB-DIAG] lgx: surface Lock FAILED error='%s'\n", SDL_GetError()); fflush(stderr);
		debug << "LGXpacker::LoadLGX() / Impossible d'obtenir l'adresse de la surface\n";
        surf->Release();
		return NULL;
	}
    BB_DiagPrintf( "[BB-DIAG] lgx: surface Lock ok pixels=%p pitch=%d\n", ddsd.lpSurface, ddsd.lPitch); fflush(stderr);


	// Decode according to the actual SDL surface format. PSP surfaces use
	// RGB565 to reduce intro-bank memory use; non-PSP builds keep 32bpp.
	const int bytesPerPixel = surf->Get()->format->BytesPerPixel;
	if (bytesPerPixel != 2 && bytesPerPixel != 4) {
        BB_DiagPrintf( "[BB-DIAG] lgx: unsupported surface bpp=%d\n", bytesPerPixel);
        fflush(stderr);
        surf->Unlock();
        surf->Release();
        return NULL;
    }
	const size_t totalPixels = (size_t)xs * (size_t)ys;
	unsigned short * data = (unsigned short *)((char *) ptr + sizeof(LGX_HEADER));
	unsigned short d;
	unsigned char * dstPixels = (unsigned char *)ddsd.lpSurface;
	const size_t dstPitch = (size_t)ddsd.lPitch;
	size_t produced = 0;
	bool decodeOk = true;

	auto storePixel = [&](size_t index, unsigned int sourcePixel) {
		unsigned char *dst = dstPixels + (index / (size_t)xs) * dstPitch +
		                     (index % (size_t)xs) * (size_t)bytesPerPixel;
#if defined(__PSP__)
		// LGX v0 stores RGB565 directly. LGX v1 stores RGB555; expand its
		// 5-bit green channel to 6 bits. All PSP asset surfaces are requested
		// with non-zero DirectDraw flags and therefore use RGB565 (16 bpp).
		if (bytesPerPixel == 2) {
			Uint16 pixel;
			if (lh->version == 0) {
				pixel = (Uint16)sourcePixel;
			} else {
				const Uint16 r = (Uint16)((sourcePixel >> 10) & 0x1f);
				const Uint16 g5 = (Uint16)((sourcePixel >> 5) & 0x1f);
				const Uint16 b = (Uint16)(sourcePixel & 0x1f);
				// Preserve the legacy lookup path's 5-bit -> 8-bit -> 6-bit
				// quantization exactly (important for existing sprite colours).
				const Uint16 g6 = (Uint16)((((Uint32)g5 * 255U) / 31U) >> 2);
				pixel = (Uint16)((r << 11) | (g6 << 5) | b);
			}
			memcpy(dst, &pixel, sizeof(pixel));
		} else {
			Uint8 r, g, b;
			if (lh->version == 0) {
				r = (Uint8)((((sourcePixel >> 11) & 0x1f) * 255U) / 31U);
				g = (Uint8)((((sourcePixel >> 5) & 0x3f) * 255U) / 63U);
				b = (Uint8)(((sourcePixel & 0x1f) * 255U) / 31U);
			} else {
				r = (Uint8)((((sourcePixel >> 10) & 0x1f) * 255U) / 31U);
				g = (Uint8)((((sourcePixel >> 5) & 0x1f) * 255U) / 31U);
				b = (Uint8)(((sourcePixel & 0x1f) * 255U) / 31U);
			}
			const Uint32 pixel = SDL_MapRGB(surf->Get()->format, r, g, b);
			memcpy(dst, &pixel, sizeof(pixel));
		}
#else
		if (bytesPerPixel == 2) {
			Uint8 r = 0, g = 0, b = 0;
			SDL_GetRGB((Uint32)sourcePixel, tableFormat, &r, &g, &b);
			const Uint16 pixel = (Uint16)SDL_MapRGB(surf->Get()->format, r, g, b);
			memcpy(dst, &pixel, sizeof(pixel));
		} else {
			memcpy(dst, &sourcePixel, sizeof(sourcePixel));
		}
#endif
	};

	if (version != NULL)
		*version = lh->version;

	if (lh->version == 0) {
		while (produced < totalPixels) {
			d = *(data++);
#if defined(__PSP__)
			storePixel(produced++, d);
#else
			storePixel(produced++, tab_0[d]);
#endif
		}
	} else if (lh->version == 1) {
		while (produced < totalPixels) {
			d = *(data++);
			if (d & 0x8000) {
				const unsigned short colourIndex = *(data++);
				const size_t run = (size_t)(d & 0x7fff);
				if (run == 0 || colourIndex >= 0x8000 || run > totalPixels - produced) {
					decodeOk = false;
					break;
				}
#if defined(__PSP__)
				const unsigned int colour = colourIndex;
#else
				const unsigned int colour = tab_1[colourIndex];
#endif
				for (size_t i = 0; i < run; ++i)
					storePixel(produced++, colour);
			} else {
#if defined(__PSP__)
				storePixel(produced++, d);
#else
				storePixel(produced++, tab_1[d]);
#endif
			}
		}
	} else {
		decodeOk = false;
	}
	if (!decodeOk || produced != totalPixels) {
        BB_DiagPrintf( "[BB-DIAG] lgx: decode bounds/version failure produced=%lu expected=%lu version=%d\n",
                (unsigned long)produced, (unsigned long)totalPixels, (int)lh->version);
        fflush(stderr);
        surf->Unlock();
        surf->Release();
        return NULL;
    }

	surf->Unlock();
    BB_DiagPrintf( "[BB-DIAG] lgx: decode complete dims=%dx%d\n", xs, ys); fflush(stderr);

	static int counter = 0;
	char buf[128];
	sprintf(buf, "test/%d.bmp",counter);
	/*if (counter >200&&counter<250)
		SDL_SaveBMP(surf->Get(), buf);*/

	counter++;

	return surf;


}


//-----------------------------------------------------------------------------
//		LGXpacker::loadLGX() - charge une image LGX à partir d'un fichier
//-----------------------------------------------------------------------------

SDL::Surface * LGXpacker::loadLGX(const char * fic, int flags)
{
#if defined(__PSP__)
	if (tableFormat == NULL) {
#else
	if (tab_0 == NULL || tab_1 == NULL) {
#endif
		debug << "LGXpaker::loadLGX() - LGXpaker non initialisé!\n";
		return NULL;
	}

	SDL::Surface *	surf;
        std::ifstream fh(fic, std::ios::binary);

	if (!fh.good()) {
		debug << "LGXpacker::loadLGX() / Ne peut pas ouvrir le fichier " << fic << "\n";
		return NULL;
	}

        fh.seekg(0, std::ios::end);
        int size = fh.tellg();
        fh.seekg(0, std::ios::beg);
        void * ptr = malloc(size);

        if (!ptr) {
            BB_DiagPrintf( "[BB-DIAG] lgx: file buffer allocation failed path=%s size=%d\n", fic, size);
            fflush(stderr);
            return NULL;
        }
        fh.read(reinterpret_cast<char*>(ptr), size);
        if (!fh) {
            free(ptr);
            return NULL;
        }

	surf = loadLGX(ptr, flags);
        free(ptr);
	return surf;

}

//-----------------------------------------------------------------------------
// LGXpaker::fincColor()
//-----------------------------------------------------------------------------

int LGXpacker::findColor(Pixel rgb)
{
	int red =  rgb & 0x000000FF;
	int gre = (rgb & 0x0000FF00) >> 8;
	int ble = (rgb & 0x00FF0000) >> 16;

//	debug<<red<<" "<<gre<<" "<<ble<<"\n";

	red = ((float(red) * float(rMax)) / float(0xFF));
	gre = (gre * gMax) / 0xFF;
	ble = (ble * bMax) / 0xFF;

//	debug<<red<<" "<<gre<<" "<<ble<<"\n";

//	char buff[29];

	int end = (red << rDecal) | (gre << gDecal) | (ble << bDecal);
	/*
		sprintf( buff, "%X", end);
		debug<<buff<<"\n";
	*/
	return (end);
}


//-----------------------------------------------------------------------------
// LGXpaker::halfTone()
//-----------------------------------------------------------------------------

void LGXpacker::halfTone(SDL::Surface * surf, Rect * r)
{
	SDL::SurfaceInfo ddsd;

	if (surf->Lock(&ddsd, DDLOCK_SURFACEMEMORYPTR, NULL) == false)
		return;

	const int bpp = surf->Get()->format->BytesPerPixel;
        unsigned char* base = (unsigned char*)ddsd.lpSurface;
        if (bpp == 2) {
            SDL_PixelFormat *fmt = surf->Get()->format;
            for (int y = r->top; y < r->bottom; ++y) {
                unsigned short* row = (unsigned short*)(base + y * ddsd.lPitch);
                for (int x = r->left; x < r->right; ++x) {
                    Uint8 red = 0, green = 0, blue = 0;
                    SDL_GetRGB(row[x], fmt, &red, &green, &blue);
                    row[x] = (Uint16)SDL_MapRGB(fmt, red / 2, green / 2, blue / 2);
                }
            }
        } else if (bpp == 4) {
            for (int y = r->top; y < r->bottom; ++y) {
                unsigned int* row = (unsigned int*)(base + y * ddsd.lPitch);
                for (int x = r->left; x < r->right; ++x) {
                    unsigned int v = row[x];
                    row[x] = 0xFF000000 | ((v & 0xFF) >> 1) |
                             ((((v & 0xFF00) >> 1)) & 0xFF00) |
                             ((((v & 0xFF0000) >> 1)) & 0xFF0000);
                }
            }
        }

        surf->Unlock();
	/*
	Improvement not working (but should)
	In the menu and pause menu the screen gets darker (OK)
	In the dialogs, the screen goes black (NOT OK)
	*/
	//surf->FillRect(0, 0x88000000);
}
