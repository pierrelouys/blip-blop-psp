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

        struct DialogueLayoutCacheEntry {
                std::string text;
                int x = 0, y = 0, right = 0, bottom = 0, maxLineWidth = 0;
                int glyphHeight = 0, lineHeight = 0, textHeight = 0;
                bool useLargeDialogueFont = false;
                bool complete = true;
                std::vector<std::string> lines;
        };
        // RPG scenes redraw every frame. Cache wrapping by text + geometry so
        // rendering only blits glyphs, rather than allocating and rewrapping each frame.
        std::vector<DialogueLayoutCacheEntry> dialogueLayoutCache_;

        struct CenteredCaptionCacheEntry {
                std::string text;
                int maxLineWidth = 0;
                std::vector<std::string> lines;
        };
        std::vector<CenteredCaptionCacheEntry> centeredCaptionCache_;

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
	// Center each wrapped line; used for cinematic title-card text.
	void printCWrapped(SDL::Surface *surf, int centerX, int y, const char *txt,
	                   int maxLineWidth);


	// Affiche texte multiligne
	//
	void printM(SDL::Surface * surf, int x, int y, const char * txt, int ym);


	// Affiche texte multiligne sans couper les mots
	//
	void printMW(SDL::Surface * surf, int x, int y, const char * txt, int ym);
	// Print wrapped dialogue inside logical bounds [x,right) x [y,bottom).
	bool printMWBounded(SDL::Surface *surf, int x, int y, const char *txt,
	                    int right, int bottom, int maxLineWidth = 0,
	                    bool render = true, int *usedHeight = NULL);
	// Build or retrieve the cached layout without drawing; used to size the
	// translucent dialogue panel to the actual number of rendered text rows.
	int measureMWBounded(SDL::Surface *surf, int x, int y, const char *txt,
	                     int right, int bottom, int maxLineWidth = 0);


	// Renvoie la longueur en pixels d'un texte donné
	//
	int width(const char * txt);


	// What's the fuck up ?
	//
	bool restoreAll();
};
