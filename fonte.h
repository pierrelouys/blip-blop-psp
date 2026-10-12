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

#pragma once

#include <vector>
#include <memory>
#include <string>

#include "picture.h"
#include "dd_gfx.h"

//-----------------------------------------------------------------------------
//		Définition de la classe Fonte
//-----------------------------------------------------------------------------

class /* Poele en */ Fonte
{
private:
        std::vector<std::unique_ptr<Picture>> pictab_;
        // Larger PSP-only glyph copies used exclusively by bounded RPG dialogue.
        // Keeping the ordinary glyphs untouched protects fixed-position UI text.
        std::vector<std::unique_ptr<Picture>> dialoguePictab_;
        // PSP-wide enlarged glyph cache used by every non-dialogue text path.
        std::vector<std::unique_ptr<Picture>> pspPictab_;
	int			spc;		// Largeur d'un espace
	int			h;			// Hauteur d'un saut de ligne
        std::string filename_;
	int			flag_fic;
        bool pspEnlarge_ = false;

        // PSP dialogue glyphs are 160% size; ordinary text keeps original metrics.
        int layoutMetric(int value) const;
        const Picture* regularGlyph(unsigned char c) const;
        int regularLineAdvance() const;
        int dialogueMetric(int value) const;
        void drawGlyph(SDL::Surface *surf, const Picture *glyph, int x, int y) const;

public:
	~Fonte();
	//	Charge un ficher FNT
	//
	bool load(const char * f, int flags = DDSURF_BEST);


	// Affiche du texte normal
	//
	void print(SDL::Surface * surf, int x, int y, const char * txt);


	// Affiche texte justifié à droite
	//
	void printR(SDL::Surface * surf, int x, int y, const char * txt);


	// Affiche texte centré
	//
	void printC(SDL::Surface * surf, int xtaille, int y, const char * txt);


	// Affiche texte multiligne
	//
	void printM(SDL::Surface * surf, int x, int y, const char * txt, int ym);


	// Affiche texte multiligne sans couper les mots
	//
	void printMW(SDL::Surface * surf, int x, int y, const char * txt, int ym);
	// Print wrapped dialogue inside logical bounds [x,right) x [y,bottom).
	// maxLineWidth is a preferred line width; it may be widened to keep long
	// dialogue fully visible inside the vertical bounds.
	bool printMWBounded(SDL::Surface *surf, int x, int y, const char *txt,
	                    int right, int bottom, int maxLineWidth = 0);


	// Renvoie la longueur en pixels d'un texte donné
	//
	int width(const char * txt);


	// What's the fuck up ?
	//
	bool restoreAll();
};
