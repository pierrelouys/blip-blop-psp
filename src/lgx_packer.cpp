#include "bb_diag.h"
#include "psp_image_format.h"
#include "psp_render_scale.h"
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
#include <algorithm>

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

LGXpacker::LGXpacker() : tab_0(NULL), tab_1(NULL), half_tone(NULL), tableFormat(NULL)
{
}

//-----------------------------------------------------------------------------
//		LGXpacker::~LGXpacker()
//-----------------------------------------------------------------------------

LGXpacker::~LGXpacker()
{
	if (tab_0 != NULL || tab_1 != NULL || half_tone != NULL) {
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


	// On précalcule les conversions des 65536 valeurs possibles
	// pour accélerer la décompression (putain ça c'est de l'optimisation! :)

	//
	// ************************ VERSION 0 ****************************
	//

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
							 pf.dwABitMask;	//Alpha fix
			}


	//
	// ************************ VERSION 1 ****************************
	//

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
							 pf.dwABitMask;	//Alpha fix;
			}

	// ************************ HALF TONE ****************************
	half_tone = new unsigned short[0x10000];
	if (half_tone == NULL) {
		debug << "Impossible d'allouer la mémoire HALF TONE\n";
		delete [] tab_0; tab_0 = NULL;
		delete [] tab_1; tab_1 = NULL;
		return false;
	}
	for (int i = 0; i <= 0xFFFF; i++) {
		int r = i & rMask;
		int g = i & gMask;
		int b = i & bMask;
		r = (r >> 1) & rMask;
		g = (g >> 1) & gMask;
		b = (b >> 1) & bMask;
		half_tone[i] = (unsigned short)(r | g | b);
	}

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
	if (half_tone != NULL) {
		delete [] half_tone;
		half_tone = NULL;
	}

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
    BB_DiagPrintf( "[BB-DIAG] lgx: decoder entry ptr=%p flags=%d tables=%p/%p\n", ptr, flags, (void*)tab_0, (void*)tab_1);
    fflush(stderr);
	if (ptr == NULL) {
        BB_DiagPrintf( "[BB-DIAG] lgx: null image pointer\n"); fflush(stderr);
        return NULL;
    }
	if (tab_0 == NULL || tab_1 == NULL) {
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

	auto storePixel = [&](size_t index, unsigned int colour) {
		unsigned char *dst = dstPixels + (index / (size_t)xs) * dstPitch +
		                     (index % (size_t)xs) * (size_t)bytesPerPixel;
		if (bytesPerPixel == 2) {
			// Lookup tables use the primary surface pixel format. PSP primary
			// buffers remain 32-bit, while compressed LGX assets can be RGB565.
			Uint8 r = 0, g = 0, b = 0;
			SDL_GetRGB((Uint32)colour, tableFormat, &r, &g, &b);
			const Uint16 pixel = (Uint16)SDL_MapRGB(surf->Get()->format, r, g, b);
			memcpy(dst, &pixel, sizeof(pixel));
		} else {
			memcpy(dst, &colour, sizeof(colour));
		}
	};

	if (version != NULL)
		*version = lh->version;

	if (lh->version == 0) {
		while (produced < totalPixels) {
			d = *(data++);
			storePixel(produced++, tab_0[d]);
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
				const unsigned int colour = tab_1[colourIndex];
				for (size_t i = 0; i < run; ++i)
					storePixel(produced++, colour);
			} else {
				storePixel(produced++, tab_1[d]);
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


// Decode the PSP indexed format produced by tools/assetconv/assetconv.cpp.
// Payload: 10-byte P8I header, optionally a 5-byte v2 logical-size/source-
// format extension, then a 768-byte RGB palette and PackBits-style byte RLE.
SDL::Surface * LGXpacker::loadP8I(void * ptr, size_t size, int flags, int * version)
{
    (void)flags;
    if (!ptr || size < sizeof(LGX_HEADER) + 768) return NULL;
    const LGX_HEADER *h = static_cast<const LGX_HEADER *>(ptr);
    if (h->id[0] != 'P' || h->id[1] != '8' || h->id[2] != 'I' ||
        (h->version != 0 && h->version != 1 && h->version != 2) || h->depth != 8 ||
        h->xsize == 0 || h->ysize == 0) return NULL;
    const size_t extensionBytes = h->version == 2 ? 5U : 0U;
    if (h->version == 2) {
        int logicalWidth = 0, logicalHeight = 0, sourceVersion = 0;
        if (!PSPReadP8ILogicalSize(ptr, size, &logicalWidth, &logicalHeight, &sourceVersion)) return NULL;
    }
    const size_t paletteOffset = sizeof(LGX_HEADER) + extensionBytes;
    const size_t pixels = (size_t)h->xsize * (size_t)h->ysize;
    if (pixels > 16U * 1024U * 1024U ||
        size < paletteOffset + 768U) return NULL;
    const unsigned char *bytes = static_cast<const unsigned char *>(ptr);
    const unsigned char *paletteBytes = bytes + paletteOffset;
    const unsigned char *encoded = paletteBytes + 768;
    const size_t encodedSize = size - paletteOffset - 768;

    SDL_Surface *raw = SDL_CreateRGBSurface(0, h->xsize, h->ysize, 8, 0, 0, 0, 0);
    if (!raw) {
        BB_DiagPrintf("[BB-DIAG] p8i: SDL_CreateRGBSurface failed %ux%u: %s\n",
                      (unsigned)h->xsize, (unsigned)h->ysize, SDL_GetError());
        return NULL;
    }
    SDL_Color colors[256];
    for (int i = 0; i < 256; ++i) {
        colors[i].r = paletteBytes[i * 3 + 0];
        colors[i].g = paletteBytes[i * 3 + 1];
        colors[i].b = paletteBytes[i * 3 + 2];
        colors[i].a = 255;
    }
    if (!raw->format->palette || SDL_SetPaletteColors(raw->format->palette, colors, 0, 256) != 0) {
        BB_DiagPrintf("[BB-DIAG] p8i: palette setup failed: %s\n", SDL_GetError());
        SDL_FreeSurface(raw);
        return NULL;
    }
    if (SDL_LockSurface(raw) != 0) {
        BB_DiagPrintf("[BB-DIAG] p8i: surface lock failed: %s\n", SDL_GetError());
        SDL_FreeSurface(raw);
        return NULL;
    }
    size_t in = 0, out = 0;
    bool ok = true;
    unsigned char *dst = static_cast<unsigned char *>(raw->pixels);
    // Row-wise fill: runs are written with memset/memcpy one scanline segment
    // at a time, tracking (row pointer, column) instead of dividing the pixel
    // index by the width for every pixel. Output is byte-identical.
    const size_t width = (size_t)h->xsize;
    const size_t pitch = (size_t)raw->pitch;
    unsigned char *rowPtr = dst;
    size_t col = 0;
    while (out < pixels && in < encodedSize) {
        const unsigned char token = encoded[in++];
        if (token & 0x80) {
            size_t count = (size_t)(token & 0x7f) + 1;
            if (in >= encodedSize || count > pixels - out) { ok = false; break; }
            const unsigned char value = encoded[in++];
            out += count;
            while (count) {
                const size_t n = count < width - col ? count : width - col;
                std::memset(rowPtr + col, value, n);
                col += n;
                count -= n;
                if (col == width) { col = 0; rowPtr += pitch; }
            }
        } else {
            size_t count = (size_t)token + 1;
            if (count > encodedSize - in || count > pixels - out) { ok = false; break; }
            out += count;
            while (count) {
                const size_t n = count < width - col ? count : width - col;
                std::memcpy(rowPtr + col, encoded + in, n);
                in += n;
                col += n;
                count -= n;
                if (col == width) { col = 0; rowPtr += pitch; }
            }
        }
    }
    ok = ok && out == pixels && in == encodedSize;
    SDL_UnlockSurface(raw);
    if (!ok) {
        BB_DiagPrintf("[BB-DIAG] p8i: invalid RLE stream produced=%lu expected=%lu consumed=%lu encoded=%lu\n",
                      (unsigned long)out, (unsigned long)pixels,
                      (unsigned long)in, (unsigned long)encodedSize);
        SDL_FreeSurface(raw);
        return NULL;
    }
    SDL::Surface *wrapper = NULL;
    try { wrapper = new SDL::Surface(raw); }
    catch (...) { SDL_FreeSurface(raw); return NULL; }
    if (version) {
        int logicalWidth = 0, logicalHeight = 0, sourceVersion = 0;
        *version = PSPReadP8ILogicalSize(ptr, size, &logicalWidth, &logicalHeight, &sourceVersion)
                       ? sourceVersion : h->version;
    }
    return wrapper;
}

//-----------------------------------------------------------------------------
//		LGXpacker::loadLGX() - charge une image LGX à partir d'un fichier
//-----------------------------------------------------------------------------

SDL::Surface * LGXpacker::loadLGX(const char * fic, int flags)
{
	if (tab_0 == NULL || tab_1 == NULL) {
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
// LGXpaker::keyPixel16()
//
// A 16-bit surface stores decoded LGX pixels after they pass through tab_0/tab_1
// and a round trip through 8-bit components. Version 1 images are 5-5-5, so their
// green is widened to 6 bits by the table; the key colour (246,205,148) mapped
// directly to 5-6-5 lands one step away from that and never matches. Building the
// key through the same path as the pixels makes it match exactly.
//-----------------------------------------------------------------------------

bool LGXpacker::keyPixel16(SDL_PixelFormat * fmt, Pixel rgb, Uint32 * out)
{
	if (fmt == NULL || out == NULL || fmt->BytesPerPixel != 2 ||
	    tab_0 == NULL || tab_1 == NULL || tableFormat == NULL)
		return false;

	const int r = rgb & 0xFF;
	const int g = (rgb >> 8) & 0xFF;
	const int b = (rgb >> 16) & 0xFF;
	if (r != 246 || b != 148 || (g != 205 && g != 210))
		return false;

	unsigned int colour;
	if (g == 205) {
		colour = tab_1[((r >> 3) << LGX_RDECAL_1) | ((g >> 3) << LGX_GDECAL_1) |
		               ((b >> 3) << LGX_BDECAL_1)];
	} else {
		colour = tab_0[((r >> 3) << LGX_RDECAL_0) | ((g >> 2) << LGX_GDECAL_0) |
		               ((b >> 3) << LGX_BDECAL_0)];
	}
	Uint8 rr = 0, gg = 0, bb = 0;
	SDL_GetRGB((Uint32)colour, tableFormat, &rr, &gg, &bb);
	*out = SDL_MapRGB(fmt, rr, gg, bb);
	return true;
}


//-----------------------------------------------------------------------------
// LGXpaker::halfTone()
//-----------------------------------------------------------------------------

void LGXpacker::halfTone(SDL::Surface * surf, Rect * r)
{
    if (!surf || !surf->Get() || !r) return;

    SDL_Surface* raw = surf->Get();
    // Rects use the original 640x480 logical coordinate system on PSP.
    int left = PSPScaleCoord(r->left);
    int top = PSPScaleCoord(r->top);
    int right = PSPScaleCoord(r->right);
    int bottom = PSPScaleCoord(r->bottom);
    left = std::max(0, std::min(raw->w, left));
    top = std::max(0, std::min(raw->h, top));
    right = std::max(0, std::min(raw->w, right));
    bottom = std::max(0, std::min(raw->h, bottom));
    if (left >= right || top >= bottom || !raw->pixels || !raw->format) return;

    const int bpp = raw->format->BytesPerPixel;
    if (bpp <= 0 || bpp > 4) return;
    SDL::SurfaceInfo ddsd;
    if (surf->Lock(&ddsd, DDLOCK_SURFACEMEMORYPTR, NULL) == false)
        return;

    unsigned char* base = static_cast<unsigned char*>(ddsd.lpSurface);
    SDL_PixelFormat* fmt = raw->format;
    if (bpp == 2 || bpp == 4) {
        // Fast path for PSP RGB565 and desktop 32-bit surfaces. Shading is
        // applied only to the actual text-height region by RPGPlayer, not a
        // tall fixed rectangle every frame.
        // Halve every colour channel at once: shifting the whole pixel right by
        // one moves each channel down a bit, and `keep` selects, per channel,
        // every bit except its top one (the bit that received the neighbouring
        // channel's lowest bit). Alpha is passed through. Same result as halving
        // R, G and B separately, without per-pixel mask/shift work.
        Uint32 keep = 0;
        keep |= (fmt->Rmask >> 1) & fmt->Rmask;
        keep |= (fmt->Gmask >> 1) & fmt->Gmask;
        keep |= (fmt->Bmask >> 1) & fmt->Bmask;
        const Uint32 alphaMask = fmt->Amask;
        const bool aligned = ((reinterpret_cast<uintptr_t>(base) | (uintptr_t)ddsd.lPitch) &
                              (uintptr_t)(bpp - 1)) == 0;
        for (int y = top; y < bottom; ++y) {
            unsigned char* row = base + y * ddsd.lPitch;
            if (aligned && bpp == 4) {
                Uint32* p = reinterpret_cast<Uint32*>(row) + left;
                Uint32* e = reinterpret_cast<Uint32*>(row) + right;
                for (; p < e; ++p) *p = ((*p >> 1) & keep) | (*p & alphaMask);
            } else if (aligned && bpp == 2) {
                Uint16* p = reinterpret_cast<Uint16*>(row) + left;
                Uint16* e = reinterpret_cast<Uint16*>(row) + right;
                for (; p < e; ++p) {
                    const Uint32 pixel = *p;
                    *p = static_cast<Uint16>(((pixel >> 1) & keep) | (pixel & alphaMask));
                }
            } else {
                for (int x = left; x < right; ++x) {
                    Uint32 pixel = 0;
                    memcpy(&pixel, row + x * bpp, static_cast<size_t>(bpp));
                    const Uint32 shaded = ((pixel >> 1) & keep) | (pixel & alphaMask);
                    memcpy(row + x * bpp, &shaded, static_cast<size_t>(bpp));
                }
            }
        }
    } else {
        // Preserve the old format-generic behavior for 8/24-bit surfaces.
        for (int y = top; y < bottom; ++y) {
            unsigned char* row = base + y * ddsd.lPitch;
            for (int x = left; x < right; ++x) {
                Uint32 pixel = 0;
                memcpy(&pixel, row + x * bpp, static_cast<size_t>(bpp));
                Uint8 red = 0, green = 0, blue = 0, alpha = 255;
                SDL_GetRGBA(pixel, fmt, &red, &green, &blue, &alpha);
                const Uint32 shaded = SDL_MapRGBA(fmt, red / 2, green / 2,
                                                  blue / 2, alpha);
                memcpy(row + x * bpp, &shaded, static_cast<size_t>(bpp));
            }
        }
    }
    surf->Unlock();
}
