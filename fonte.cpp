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
#include "bb_diag.h"
#include "fonte.h"


//-----------------------------------------------------------------------------

Fonte::~Fonte()
{
    if (!filename_.empty())
        BB_AssetEvent("UNLOAD", "font-bank", filename_.c_str(), 0, -1,
                      "font object destroyed; glyph bytes logged individually");
    for (std::size_t i = 0; i < pictab_.size(); ++i) {
        if (!pictab_[i] || !pictab_[i]->Surf() || !pictab_[i]->Surf()->Get()) continue;
        SDL_Surface* surface = pictab_[i]->Surf()->Get();
        const long long bytes = surface->pitch > 0 && surface->h > 0
            ? static_cast<long long>(surface->pitch) * surface->h : 0;
        char name[256];
        std::snprintf(name, sizeof(name), "%.190s#glyph[%lu]", filename_.c_str(),
                      static_cast<unsigned long>(i));
        BB_AssetEvent("UNLOAD", "font-glyph", name, bytes, -1,
                      "decoded glyph surface pixel buffer released; SDL metadata excluded");
    }
}

bool Fonte::load(const char * fic, int flags)
{
        if (!filename_.empty())
            BB_AssetEvent("UNLOAD", "font-bank", filename_.c_str(), 0, -1,
                          "font bank replaced by reload; glyph buffers logged individually");
        for (std::size_t i = 0; i < pictab_.size(); ++i) {
            if (!pictab_[i] || !pictab_[i]->Surf() || !pictab_[i]->Surf()->Get()) continue;
            SDL_Surface* surface = pictab_[i]->Surf()->Get();
            const long long bytes = surface->pitch > 0 && surface->h > 0
                ? static_cast<long long>(surface->pitch) * surface->h : 0;
            char name[256];
            std::snprintf(name, sizeof(name), "%.190s#glyph[%lu]", filename_.c_str(),
                          static_cast<unsigned long>(i));
            BB_AssetEvent("UNLOAD", "font-glyph", name, bytes, -1,
                          "glyph surface replaced by font reload");
        }
        pictab_.clear();
        std::ifstream fh(fic, std::ios::binary);

	if (!fh.good()) {
                BB_AssetEvent("FAIL", "font-bank", fic, -1,
                              BB_AssetFileSize(fic), "could not open font bank");
		debug << "Fonte::load->Ne peut pas ouvrir " << fic << "\n";
		return false;
	}

        fh.read(reinterpret_cast<char*>(&h), sizeof(h));
        fh.read(reinterpret_cast<char*>(&spc), sizeof(spc));


        pictab_.resize(256);
        for (int i = 1; i < 256; i++) {
            int taille;
            fh.read(reinterpret_cast<char*>(&taille), sizeof(taille));

            if (taille == 0) {
                continue;
            }

            void* ptr = malloc(taille);

            fh.read(reinterpret_cast<char*>(ptr), taille);

            int version = 0;
            SDL::Surface* surf = LGXpaker.loadLGX(ptr, flags, &version);

            free(ptr);

            pictab_[i] = std::make_unique<Picture>();
            pictab_[i]->SetSurface(surf);
            pictab_[i]->SetSpot(0, 0);
            pictab_[i]->SetLGXColorKey(version);
            if (surf && surf->Get()) {
                SDL_Surface* surface = surf->Get();
                const long long bytes = surface->pitch > 0 && surface->h > 0
                    ? static_cast<long long>(surface->pitch) * surface->h : 0;
                char name[256];
                std::snprintf(name, sizeof(name), "%.190s#glyph[%d]", fic, i);
                BB_AssetEvent("LOAD", "font-glyph", name, bytes, taille,
                              "decoded glyph pixel buffer; pitch*height, SDL metadata excluded");
            }
            //pictab[i]->SetColorKey(RGB(250, 206, 152));

            /*static int test_i = 1;
              char buf[128];
              sprintf(buf, "test/%d.bmp", test_i);
              SDL_SaveBMP(surf->Get(), buf);
              test_i++;*/

        }

        filename_ = fic;
        BB_AssetEvent("LOAD", "font-bank", filename_.c_str(), 0,
                      BB_AssetFileSize(fic), "glyph surfaces logged individually");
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


	for (int i = 1; i < 256; i++) {

                fh.read(reinterpret_cast<char*>(&taille), sizeof(taille));
        if (!fh || taille < 0) {
            debug << "Fonte::restoreAll()->Taille de glyphe invalide " << i << "\n";
            return false;
        }

		if (taille == 0) {
			continue;
		}

		ptr = malloc(static_cast<size_t>(taille));
        if (!ptr) {
            debug << "Fonte::restoreAll()->Mémoire insuffisante pour le glyphe " << i << "\n";
            return false;
        }

                fh.read(reinterpret_cast<char*>(ptr), taille);
        if (!fh) {
            free(ptr);
            debug << "Fonte::restoreAll()->Lecture impossible du glyphe " << i << "\n";
            return false;
        }

        // Release the old glyph before decoding its replacement to keep the
        // PSP-1000 peak restore memory as low as possible.
        if (pictab_[i]) pictab_[i]->Close();
        int version = 0;
		surf = LGXpaker.loadLGX(ptr, flag_fic, &version);

		free(ptr);
        if (!surf || !surf->Get()) {
            if (surf) surf->Release();
            debug << "Fonte::restoreAll()->Impossible de décoder le glyphe " << i << "\n";
            return false;
        }
        if (!pictab_[i]) pictab_[i] = std::make_unique<Picture>();
		pictab_[i]->SetSurface(surf);
		pictab_[i]->SetSpot(0, 0);
		pictab_[i]->SetLGXColorKey(version);
	}

	return true;
}
