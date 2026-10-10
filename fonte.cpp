/******************************************************************
*
*
*		----------------
*		  Fonte.h
*		----------------
*
*		Classe Fonte
*
*		Affiche du joli texte
*
*
*		Prosper / LOADED -   V 0.2
*
*
*
******************************************************************/

//-----------------------------------------------------------------------------
//		Headers
//-----------------------------------------------------------------------------

#include <fstream>

#include "graphics.h"
#include <string.h>
#include <fstream>
#include <fcntl.h>
#include <stdio.h>

#include "lgx_packer.h"
#include "ben_debug.h"
#include "fonte.h"
#include <utility>
#include <vector>

struct FntScaleInfo {
    int lineHeight;
    int spaceWidth;
    std::vector<std::pair<int, int> > glyphSize;
};

static bool ReadFntScaleInfo(const char* fontPath, FntScaleInfo& info) {
    if (!fontPath) return false;
    std::string sidecarPath(fontPath);
    sidecarPath += ".bbscale";
    std::ifstream meta(sidecarPath.c_str(), std::ios::binary);
    if (!meta.good()) return false;
    char magic[4] = {0, 0, 0, 0};
    meta.read(magic, sizeof(magic));
    meta.read(reinterpret_cast<char*>(&info.lineHeight), sizeof(int));
    meta.read(reinterpret_cast<char*>(&info.spaceWidth), sizeof(int));
    if (!meta || memcmp(magic, "BFT1", 4) != 0 || info.lineHeight < 0 || info.spaceWidth < 0)
        return false;
    std::vector<std::pair<int, int> > sizes(256, std::make_pair(0, 0));
    for (int glyph = 1; glyph < 256; ++glyph) {
        int width = 0, height = 0;
        meta.read(reinterpret_cast<char*>(&width), sizeof(int));
        meta.read(reinterpret_cast<char*>(&height), sizeof(int));
        if (!meta || width < 0 || height < 0 || ((width == 0) != (height == 0)))
            return false;
        sizes[(size_t)glyph] = std::make_pair(width, height);
    }
    info.glyphSize.swap(sizes);
    return true;
}

//-----------------------------------------------------------------------------

bool Fonte::load(const char * fic, int flags)
{
        pictab_.clear();
        std::ifstream fh(fic, std::ios::binary);

	if (!fh.good()) {
		debug << "Fonte::load->Ne peut pas ouvrir " << fic << "\n";
		return false;
	}

        fh.read(reinterpret_cast<char*>(&h), sizeof(h));
        fh.read(reinterpret_cast<char*>(&spc), sizeof(spc));
        FntScaleInfo scaleInfo;
        const bool hasScaleInfo = ReadFntScaleInfo(fic, scaleInfo);
        // Prefer exact original metrics from the sidecar; old scaled asset sets
        // without sidecars fall back to the known uniform scale factor.
        if (hasScaleInfo) {
            h = scaleInfo.lineHeight;
            spc = scaleInfo.spaceWidth;
        } else {
#if BB_PRESCALED_ASSETS
            h = (int)(h / BB_PRESCALED_ASSET_SCALE + 0.5f);
            spc = (int)(spc / BB_PRESCALED_ASSET_SCALE + 0.5f);
#endif
        }

        pictab_.resize(256);
        for (int i = 1; i < 256; i++) {
            int taille;
            fh.read(reinterpret_cast<char*>(&taille), sizeof(taille));

            if (taille == 0) {
                continue;
            }

            void* ptr = malloc(taille);

            fh.read(reinterpret_cast<char*>(ptr), taille);

            SDL::Surface* surf = LGXpaker.loadLGX(ptr, flags);
            if (surf) {
                surf->MarkPrescaledAsset();
                if (hasScaleInfo && scaleInfo.glyphSize[(size_t)i].first > 0)
                    surf->SetLogicalSize(scaleInfo.glyphSize[(size_t)i].first,
                                         scaleInfo.glyphSize[(size_t)i].second);
            }

            free(ptr);

            pictab_[i] = std::make_unique<Picture>();
            pictab_[i]->SetSurface(surf);
            pictab_[i]->SetSpot(0, 0);
            //		pictab[i]->SetColorKey( RGB( 250, 212, 152));
            pictab_[i]->SetColorKey(RGB( 246, 205, 148));
            //pictab[i]->SetColorKey(RGB(250, 206, 152));

            /*static int test_i = 1;
              char buf[128];
              sprintf(buf, "test/%d.bmp", test_i);
              SDL_SaveBMP(surf->Get(), buf);
              test_i++;*/

        }

        filename_ = fic;
        flag_fic = flags;
        return true;
}

//-----------------------------------------------------------------------------

void Fonte::print(SDL::Surface * surf, int x, int y, const char * txt)
{
	if (txt == NULL)
		return;

	int		curx;	// X courant
	int		c;

	curx = x;

	for (unsigned int i = 0; i < strlen(txt); i++) {
		c = (unsigned char) txt[i];
		if (c == ' ') {
			curx += spc;
		} else if (pictab_[c] != NULL) {
			pictab_[c]->BlitTo(surf, curx, y);
			curx += pictab_[c]->xSize();
		}
	}
}


//-----------------------------------------------------------------------------

void Fonte::printM(SDL::Surface * surf, int x, int y, const char * txt, int ym)
{
	if (txt == NULL)
		return;

	int		curx;	// X courant
	int		cury;	// Y courant
	int		nx;		// Next x (pour ne pas le calculer 2 fois)
	unsigned int		c;

	curx = x;
	cury = y;


	for (unsigned int i = 0; i < strlen(txt); i++) {
		c = (unsigned char) txt[i];

		if (c == ' ') {
			curx += spc;
		} else if (pictab_[c] != NULL) {
			// Calcul du X suivant
			nx = curx + pictab_[c]->xSize();

			// Ligne suivante ?
			if (nx >= ym) {
				cury += h;
				pictab_[c]->BlitTo(surf, x, cury);
				curx = x + pictab_[c]->xSize();
			} else {	// Non, on continue..
				pictab_[c]->BlitTo(surf, curx, cury);
				curx = nx;
			}
		}
	}
}


//-----------------------------------------------------------------------------

void Fonte::printR(SDL::Surface * surf, int x, int y, const char * txt)
{
	if (txt == NULL)
		return;

	int		l = 0;	// Longueur en pixels de la chaîne
	int		c;

	for (unsigned int i = 0; i < strlen(txt); i++) {
		c = (unsigned char) txt[i];

		if (c == ' ')
			l += spc;
		else if (pictab_[c] != NULL)
			l += pictab_[c]->xSize();
	}

	print(surf, x - l, y, txt);
}


//-----------------------------------------------------------------------------

void Fonte::printC(SDL::Surface * surf, int xtaille, int y, const char * txt)
{
	if (txt == NULL)
		return;

	int		l = 0;	// Longueur en pixels de la chaîne
	int		c;

	for (unsigned int i = 0; i < strlen(txt); i++) {
		c = (unsigned char) txt[i];

		if (c == ' ')
			l += spc;
		else if (pictab_[c] != NULL)
			l += pictab_[c]->xSize();
	}

	print(surf, xtaille - (l >> 1), y, txt);
}

//-----------------------------------------------------------------------------

void Fonte::printMW(SDL::Surface * surf, int x, int y, const char * srctxt, int ym)
{
	static const char delim [] = " ";

	if (srctxt == NULL)
		return;

	int		curx;	// X courant
	int		cury;	// Y courant
	int		nx;		// Next x (pour ne pas le calculer 2 fois)

	curx = x;
	cury = y;

	char * txt = new char[strlen(srctxt) + 1];
	char * token;

	strcpy(txt, srctxt);
	token = strtok(txt, delim);

	while (token != NULL) {
		nx = width(token);

		if (curx + nx > ym) {
			cury += h;
			print(surf, x, cury, token);
			curx = x + nx;
		} else {
			print(surf, curx, cury, token);
			curx += nx;
		}

		curx += spc;

		token = strtok(NULL, delim);
	}
}


//-----------------------------------------------------------------------------

int Fonte::width(const char * txt)
{
	if (txt == NULL)
		return 0;

	int		l = 0;	// Longueur en pixels de la chaîne
	int		c;

	for (unsigned int i = 0; i < strlen(txt); i++) {
		c = (unsigned char) txt[i];

		if (c == ' ')
			l += spc;
		else if (pictab_[c] != NULL)
			l += pictab_[c]->xSize();
	}

	return l;
}

//-----------------------------------------------------------------------------

bool Fonte::restoreAll()
{
	if (filename_.empty())
		return true;

	SDL::Surface *	surf;

	int			taille;
	void *		ptr;


        std::fstream fh(filename_.c_str(), std::ios::binary);

	if (!fh.good()) {
		debug << "Fonte::restoreAll()->Ne peut pas ouvrir " << filename_ << "\n";
		return false;
	}


        fh.read(reinterpret_cast<char*>(&h), sizeof(h));
        fh.read(reinterpret_cast<char*>(&spc), sizeof(spc));
        FntScaleInfo scaleInfo;
        const bool hasScaleInfo = ReadFntScaleInfo(filename_.c_str(), scaleInfo);
        if (hasScaleInfo) {
            h = scaleInfo.lineHeight;
            spc = scaleInfo.spaceWidth;
        } else {
#if BB_PRESCALED_ASSETS
            h = (int)(h / BB_PRESCALED_ASSET_SCALE + 0.5f);
            spc = (int)(spc / BB_PRESCALED_ASSET_SCALE + 0.5f);
#endif
        }

	for (int i = 1; i < 256; i++) {

                fh.read(reinterpret_cast<char*>(&taille), sizeof(taille));

		if (taille == 0) {
			continue;
		}

		ptr = malloc(taille);

                fh.read(reinterpret_cast<char*>(ptr), taille);

		surf = LGXpaker.loadLGX(ptr, flag_fic);
		if (surf) {
			surf->MarkPrescaledAsset();
			if (hasScaleInfo && scaleInfo.glyphSize[(size_t)i].first > 0)
				surf->SetLogicalSize(scaleInfo.glyphSize[(size_t)i].first,
							 scaleInfo.glyphSize[(size_t)i].second);
		}

		free(ptr);

		pictab_[i]->SetSurface(surf);
		pictab_[i]->SetSpot(0, 0);
		pictab_[i]->SetColorKey(RGB(246, 205, 148));
	}

	return true;
}
