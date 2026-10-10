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

	//
	// ************************ HALF TONE ****************************
	//
	half_tone = new unsigned short[0x10000];
	if (half_tone == NULL) {
		debug << "Impossible d'allouer la mémoire HALF TONE\n";
		delete [] tab_0;
		tab_0 = NULL;
		delete [] tab_1;
		tab_1 = NULL;
		return false;
	}

	int		r;
	int		g;
	int		b;

	for (int i = 0; i <= 0xFFFF; i++) {
		r = i & rMask;
		g = i & gMask;
		b = i & bMask;

		r = (r >> 1) & rMask;
		g = (g >> 1) & gMask;
		b = (b >> 1) & bMask;

		half_tone[i] = r | g | b;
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
    fprintf(stderr, "[BB-DIAG] lgx: decoder entry ptr=%p flags=%d tables=%p/%p\n", ptr, flags, (void*)tab_0, (void*)tab_1);
    fflush(stderr);
	if (ptr == NULL) {
        fprintf(stderr, "[BB-DIAG] lgx: null image pointer\n"); fflush(stderr);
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
    fprintf(stderr, "[BB-DIAG] lgx: header version=%u dims=%dx%d depth=%u\n", (unsigned int)(unsigned char)lh->version, xs, ys, (unsigned int)lh->depth);
    fflush(stderr);

    // PSP asset-converter format: LGX v2 / depth 8. Payload is 256
    // little-endian RGB565 palette entries followed by width*height indices.
    // Palette entry zero is reserved for the legacy transparent color key.
    if ((unsigned char)lh->version == 2 && lh->depth == 8) {
        const size_t pixelCount = (size_t)xs * (size_t)ys;
        const unsigned char* bytes = static_cast<const unsigned char*>(ptr);
        const unsigned char* payload = bytes + sizeof(LGX_HEADER);
        const unsigned int paletteCount = (unsigned int)payload[0] |
                                          ((unsigned int)payload[1] << 8);
        if (paletteCount == 0 || paletteCount > 256) {
            fprintf(stderr, "[BB-DIAG] lgx: indexed8 invalid palette count=%u\\n", paletteCount);
            fflush(stderr);
            return NULL;
        }
        const size_t paletteBytes = (size_t)paletteCount * sizeof(unsigned short);
        const unsigned char* paletteData = payload + sizeof(unsigned short);
        const unsigned char* indexData = paletteData + paletteBytes;
        SDL_Surface* indexed = SDL_CreateRGBSurface(0, xs, ys, 8, 0, 0, 0, 0);
        if (!indexed || !indexed->format || !indexed->format->palette ||
            indexed->format->palette->ncolors < (int)paletteCount) {
            fprintf(stderr, "[BB-DIAG] lgx: indexed8 surface create failed %dx%d: %s\n",
                    xs, ys, SDL_GetError());
            fflush(stderr);
            if (indexed) SDL_FreeSurface(indexed);
            return NULL;
        }
        SDL_Color colours[256];
        for (unsigned int i = 0; i < paletteCount; ++i) {
            const unsigned short p = (unsigned short)paletteData[i * 2] |
                                     ((unsigned short)paletteData[i * 2 + 1] << 8);
            colours[i].r = (Uint8)((((p >> 11) & 31) * 255 + 15) / 31);
            colours[i].g = (Uint8)((((p >> 5) & 63) * 255 + 31) / 63);
            colours[i].b = (Uint8)(((p & 31) * 255 + 15) / 31);
            colours[i].a = 255;
        }
        if (SDL_SetPaletteColors(indexed->format->palette, colours, 0, (int)paletteCount) != 0) {
            fprintf(stderr, "[BB-DIAG] lgx: indexed8 palette setup failed: %s\n", SDL_GetError());
            fflush(stderr);
            SDL_FreeSurface(indexed);
            return NULL;
        }
        if (SDL_LockSurface(indexed) != 0) {
            fprintf(stderr, "[BB-DIAG] lgx: indexed8 lock failed: %s\n", SDL_GetError());
            fflush(stderr);
            SDL_FreeSurface(indexed);
            return NULL;
        }
        for (int y = 0; y < ys; ++y) {
            memcpy((unsigned char*)indexed->pixels + (size_t)y * (size_t)indexed->pitch,
                   indexData + (size_t)y * (size_t)xs, (size_t)xs);
        }
        for (size_t i = 0; i < pixelCount; ++i) {
            if (indexData[i] >= paletteCount) {
                fprintf(stderr, "[BB-DIAG] lgx: indexed8 pixel index out of range at %lu value=%u palette=%u\\n",
                        (unsigned long)i, (unsigned int)indexData[i], paletteCount);
                SDL_UnlockSurface(indexed);
                SDL_FreeSurface(indexed);
                fflush(stderr);
                return NULL;
            }
        }
        SDL_UnlockSurface(indexed);
        SDL::Surface* wrapped = NULL;
        try {
            wrapped = new SDL::Surface(indexed);
        } catch (...) {
            SDL_FreeSurface(indexed);
            return NULL;
        }
        if (version) *version = 2;
        fprintf(stderr, "[BB-DIAG] lgx: indexed8 decoded %dx%d palette=256 pixels=%lu bytes=%lu\n",
                xs, ys, (unsigned long)pixelCount, (unsigned long)pixelCount);
        fflush(stderr);
        return wrapped;
    }

	// On crée la surface correspondante

    fprintf(stderr, "[BB-DIAG] lgx: DDCreateSurface begin dims=%dx%d flags=%d\n", xs, ys, flags);
    fflush(stderr);
	surf = DDCreateSurface(xs, ys, flags);
    fprintf(stderr, "[BB-DIAG] lgx: DDCreateSurface end wrapper=%p\n", (void*)surf);
    fflush(stderr);
	if (surf == NULL || surf->Get() == NULL) {
        fprintf(stderr, "[BB-DIAG] lgx: surface creation failed wrapper=%p sdl=%p error='%s'\n", (void*)surf, surf ? (void*)surf->Get() : NULL, SDL_GetError());
        fflush(stderr);
        if (surf != NULL) surf->Release();
		debug << "LGXpacker::LoadLGX() / Ne peut pas créer la surface\n";
		return NULL;
	}


	// Maintenant on veut l'adresse de la surface

	SDL::SurfaceInfo	ddsd;

    fprintf(stderr, "[BB-DIAG] lgx: surface Lock begin surface=%p\n", (void*)surf->Get()); fflush(stderr);
	if (surf->Lock(&ddsd, DDLOCK_WAIT | DDLOCK_WRITEONLY | DDLOCK_SURFACEMEMORYPTR, NULL) != DD_OK) {
        fprintf(stderr, "[BB-DIAG] lgx: surface Lock FAILED error='%s'\n", SDL_GetError()); fflush(stderr);
		debug << "LGXpacker::LoadLGX() / Impossible d'obtenir l'adresse de la surface\n";
        surf->Release();
		return NULL;
	}
    fprintf(stderr, "[BB-DIAG] lgx: surface Lock ok pixels=%p pitch=%d\n", ddsd.lpSurface, ddsd.lPitch); fflush(stderr);


	// Decode according to the actual SDL surface format. PSP surfaces use
	// RGB565 to reduce intro-bank memory use; non-PSP builds keep 32bpp.
	const int bytesPerPixel = surf->Get()->format->BytesPerPixel;
	if (bytesPerPixel != 2 && bytesPerPixel != 4) {
        fprintf(stderr, "[BB-DIAG] lgx: unsupported surface bpp=%d\n", bytesPerPixel);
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
        fprintf(stderr, "[BB-DIAG] lgx: decode bounds/version failure produced=%lu expected=%lu version=%d\n",
                (unsigned long)produced, (unsigned long)totalPixels, (int)lh->version);
        fflush(stderr);
        surf->Unlock();
        surf->Release();
        return NULL;
    }

	surf->Unlock();
    fprintf(stderr, "[BB-DIAG] lgx: decode complete dims=%dx%d\n", xs, ys); fflush(stderr);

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
            fprintf(stderr, "[BB-DIAG] lgx: file buffer allocation failed path=%s size=%d\n", fic, size);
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
        if (bpp == 1 && surf->Get()->format->palette) {
            // Indexed LGX v2: darken the palette instead of rewriting every
            // pixel index. Preserve entry zero, which is the transparent key.
            SDL_Palette* palette = surf->Get()->format->palette;
            SDL_Color colours[256];
            const int count = palette->ncolors < 256 ? palette->ncolors : 256;
            for (int i = 0; i < count; ++i) {
                colours[i] = palette->colors[i];
                if (i != 0) {
                    colours[i].r = (Uint8)(colours[i].r / 2);
                    colours[i].g = (Uint8)(colours[i].g / 2);
                    colours[i].b = (Uint8)(colours[i].b / 2);
                }
            }
            SDL_SetPaletteColors(palette, colours, 0, count);
        } else if (bpp == 2) {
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
