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
#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>
#include <SDL2/SDL.h>

#include "graphics.h"
#include <string.h>
#include <fstream>
#include <fcntl.h>
#include <stdio.h>

#include "lgx_packer.h"
#include "ben_debug.h"
#include "bb_diag.h"
#include "psp_asset_paths.h"
#include "psp_image_format.h"
#include "psp_render_scale.h"
#include "fonte.h"

#if defined(__PSP__)
namespace {
// Enlarge a converted font glyph once at load time. The regular Picture/SDL
// blitter then draws it using the same source-rectangle and coordinate rules as
// every other game image. Avoid SDL_BlitScaled here: it is not supported by all
// SDL builds used for the PSP port.
static SDL::Surface* ScaleFontGlyphNearest(SDL::Surface* wrapped, int newWidth, int newHeight)
{
    if (!wrapped || !wrapped->Get() || newWidth <= 0 || newHeight <= 0)
        return NULL;

    SDL_Surface* source = wrapped->Get();
    if (source->w == newWidth && source->h == newHeight)
        return NULL;

    SDL_Surface* scaled = SDL_CreateRGBSurface(
        0, newWidth, newHeight, source->format->BitsPerPixel,
        source->format->Rmask, source->format->Gmask,
        source->format->Bmask, source->format->Amask);
    if (!scaled)
        return NULL;

    if (source->format->palette && scaled->format->palette) {
        const int colors = std::min(source->format->palette->ncolors,
                                    scaled->format->palette->ncolors);
        if (colors > 0 && SDL_SetPaletteColors(scaled->format->palette,
                source->format->palette->colors, 0, colors) != 0) {
            SDL_FreeSurface(scaled);
            return NULL;
        }
    }

    if (SDL_LockSurface(source) != 0) {
        SDL_FreeSurface(scaled);
        return NULL;
    }
    if (SDL_LockSurface(scaled) != 0) {
        SDL_UnlockSurface(source);
        SDL_FreeSurface(scaled);
        return NULL;
    }

    const int bytesPerPixel = source->format->BytesPerPixel;
    if (bytesPerPixel < 1 || bytesPerPixel > 4) {
        SDL_UnlockSurface(scaled);
        SDL_UnlockSurface(source);
        SDL_FreeSurface(scaled);
        return NULL;
    }

    const unsigned char* srcPixels = static_cast<const unsigned char*>(source->pixels);
    unsigned char* dstPixels = static_cast<unsigned char*>(scaled->pixels);
    for (int y = 0; y < newHeight; ++y) {
        const int sourceY = (y * source->h) / newHeight;
        const unsigned char* srcRow = srcPixels + sourceY * source->pitch;
        unsigned char* dstRow = dstPixels + y * scaled->pitch;
        for (int x = 0; x < newWidth; ++x) {
            const int sourceX = (x * source->w) / newWidth;
            std::memcpy(dstRow + x * bytesPerPixel,
                        srcRow + sourceX * bytesPerPixel,
                        static_cast<std::size_t>(bytesPerPixel));
        }
    }

    SDL_UnlockSurface(scaled);
    SDL_UnlockSurface(source);
    SDL_SetSurfaceBlendMode(scaled, SDL_BLENDMODE_NONE);

    try {
        return new SDL::Surface(scaled);
    } catch (...) {
        SDL_FreeSurface(scaled);
        return NULL;
    }
}
} // namespace
#endif // defined(__PSP__)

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
        pspEnlarge_ = false;
#if defined(__PSP__)
        // RPG text is the compact 16-logical-pixel face. Menu/cool fonts are
        // already 24px tall and keep their original spacing to avoid overlap.
        pspEnlarge_ = fic && std::string(fic).find("rpg.lft") != std::string::npos;
#endif
        const std::string resolvedFontPath = PSPResolveAssetPath(fic);
        std::ifstream fh(resolvedFontPath.c_str(), std::ios::binary);

	if (!fh.good()) {
                BB_AssetEvent("FAIL", "font-bank", resolvedFontPath.c_str(), -1,
                              BB_AssetFileSize(fic), "could not open font bank");
		debug << "Fonte::load->Ne peut pas ouvrir " << resolvedFontPath << "\n";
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

            int logicalWidth = 0, logicalHeight = 0, sourceVersion = 1;
            const bool hasLogicalSize = PSPReadP8ILogicalSize(ptr, (std::size_t)taille,
                                                              &logicalWidth, &logicalHeight,
                                                              &sourceVersion);
            const unsigned char* raw = static_cast<const unsigned char*>(ptr);
            const bool isP8I = taille >= 3 && raw[0] == 'P' && raw[1] == '8' && raw[2] == 'I';
            if (!hasLogicalSize && taille >= 4 && raw[0] == 'L' && raw[1] == 'G' && raw[2] == 'X')
                sourceVersion = raw[3];
            SDL::Surface* surf = isP8I
                ? LGXpaker.loadP8I(ptr, (std::size_t)taille, flags, 0)
                : LGXpaker.loadLGX(ptr, flags);

            free(ptr);

#if defined(__PSP__)
            if (pspEnlarge_ && hasLogicalSize && surf && surf->Get()) {
                const int enlargedWidth = layoutMetric(logicalWidth);
                const int enlargedHeight = layoutMetric(logicalHeight);
                const int physicalWidth = PSPScaleCoord(enlargedWidth);
                const int physicalHeight = PSPScaleCoord(enlargedHeight);
                if (physicalWidth > 0 && physicalHeight > 0) {
                    if (surf->Get()->w != physicalWidth || surf->Get()->h != physicalHeight) {
                        SDL::Surface* enlarged = ScaleFontGlyphNearest(
                            surf, physicalWidth, physicalHeight);
                        if (enlarged) {
                            surf->Release();
                            surf = enlarged;
                            logicalWidth = enlargedWidth;
                            logicalHeight = enlargedHeight;
                        }
                    } else {
                        logicalWidth = enlargedWidth;
                        logicalHeight = enlargedHeight;
                    }
                }
            }
#endif

            pictab_[i] = std::make_unique<Picture>();
            pictab_[i]->SetSurface(surf);
            if (hasLogicalSize) pictab_[i]->SetLogicalSize(logicalWidth, logicalHeight);
            pictab_[i]->SetSpot(0, 0);
            // P8I v2 records the original LGX format, which defines the key color.
            pictab_[i]->SetColorKey(sourceVersion == 0 ? RGB(246, 210, 148)
                                                        : RGB(246, 205, 148));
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

        filename_ = resolvedFontPath;
        BB_AssetEvent("LOAD", "font-bank", filename_.c_str(), 0,
                      BB_AssetFileSize(filename_.c_str()), "glyph surfaces logged individually");
        flag_fic = flags;
        return true;
}

//-----------------------------------------------------------------------------

int Fonte::layoutMetric(int value) const
{
#if defined(__PSP__)
        if (pspEnlarge_ && value > 0)
                return (value * 6 + 2) / 5; // 120%, round to nearest logical pixel.
#endif
        return value;
}

void Fonte::drawGlyph(SDL::Surface *surf, const Picture *glyph, int x, int y) const
{
        if (surf && glyph)
                glyph->BlitTo(surf, x, y);
}

//-----------------------------------------------------------------------------

void Fonte::print(SDL::Surface * surf, int x, int y, const char * txt)
{
        if (txt == NULL)
                return;

        int curx = x;
        for (unsigned int i = 0; i < strlen(txt); i++) {
                const unsigned char c = static_cast<unsigned char>(txt[i]);
                if (c == ' ') {
                        curx += layoutMetric(spc);
                } else if (pictab_[c] != NULL) {
                        drawGlyph(surf, pictab_[c].get(), curx, y);
                        curx += pictab_[c]->xSize();
                }
        }
}

//-----------------------------------------------------------------------------

void Fonte::printM(SDL::Surface * surf, int x, int y, const char * txt, int ym)
{
        if (txt == NULL)
                return;

        int curx = x;
        int cury = y;
        for (unsigned int i = 0; i < strlen(txt); i++) {
                const unsigned char c = static_cast<unsigned char>(txt[i]);
                if (c == ' ') {
                        curx += layoutMetric(spc);
                } else if (pictab_[c] != NULL) {
                        const int glyphWidth = pictab_[c]->xSize();
                        if (curx + glyphWidth > ym) {
                                cury += layoutMetric(h);
                                drawGlyph(surf, pictab_[c].get(), x, cury);
                                curx = x + glyphWidth;
                        } else {
                                drawGlyph(surf, pictab_[c].get(), curx, cury);
                                curx += glyphWidth;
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
			l += layoutMetric(spc);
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
			l += layoutMetric(spc);
		else if (pictab_[c] != NULL)
			l += pictab_[c]->xSize();
	}

	print(surf, xtaille - (l >> 1), y, txt);
}

//-----------------------------------------------------------------------------

void Fonte::printMW(SDL::Surface * surf, int x, int y, const char * srctxt, int ym)
{
        static const char delim[] = " ";
        if (srctxt == NULL)
                return;

        int curx = x;
        int cury = y;
        std::string text(srctxt);
        std::size_t pos = 0;
        while (pos < text.size()) {
                while (pos < text.size() && text[pos] == ' ') ++pos;
                if (pos >= text.size()) break;
                std::size_t end = text.find(delim[0], pos);
                if (end == std::string::npos) end = text.size();
                const std::string token = text.substr(pos, end - pos);
                const int tokenWidth = width(token.c_str());
                const int spaceWidth = layoutMetric(spc);
                if (curx != x && curx + spaceWidth + tokenWidth > ym) {
                        cury += layoutMetric(h);
                        curx = x;
                } else if (curx != x) {
                        curx += spaceWidth;
                }
                print(surf, curx, cury, token.c_str());
                curx += tokenWidth;
                pos = end;
        }
}

// Render RPG dialogue without allowing enlarged text to leak into portraits,
// adjacent dialogue boxes, or beyond the screen. Bounds are in the game's
// original 640x480 logical coordinate system; the surface clip is physical.
void Fonte::printMWBounded(SDL::Surface *surf, int x, int y, const char *srcText,
                           int right, int bottom)
{
        if (!surf || !surf->Get() || !srcText || right <= x || bottom <= y)
                return;

        int glyphHeight = 0;
        for (std::size_t i = 0; i < pictab_.size(); ++i) {
                if (pictab_[i])
                        glyphHeight = std::max(glyphHeight, pictab_[i]->ySize());
        }
        if (glyphHeight <= 0) glyphHeight = layoutMetric(h);
        const int lineHeight = std::max(1, layoutMetric(h));
        const int availableWidth = right - x;
        int curx = x;
        int cury = y;
        bool lineHasText = false;
        bool exhausted = false;
        const std::string text(srcText);
        std::size_t pos = 0;

        while (pos < text.size() && !exhausted) {
                if (text[pos] == '\n' || text[pos] == '\r') {
                        while (pos < text.size() &&
                               (text[pos] == '\n' || text[pos] == '\r')) ++pos;
                        cury += lineHeight;
                        curx = x;
                        lineHasText = false;
                        if (cury + glyphHeight > bottom) break;
                        continue;
                }
                while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t')) ++pos;
                if (pos >= text.size()) break;
                std::size_t end = pos;
                while (end < text.size() && text[end] != ' ' && text[end] != '\t' &&
                       text[end] != '\r' && text[end] != '\n') ++end;
                const std::string word = text.substr(pos, end - pos);
                const int wordWidth = width(word.c_str());
                const int spaceWidth = lineHasText ? layoutMetric(spc) : 0;

                if (wordWidth <= availableWidth) {
                        if (lineHasText && curx + spaceWidth + wordWidth > right) {
                                cury += lineHeight;
                                curx = x;
                                lineHasText = false;
                        } else {
                                curx += spaceWidth;
                        }
                        if (cury + glyphHeight > bottom) break;
                        print(surf, curx, cury, word.c_str());
                        curx += wordWidth;
                        lineHasText = true;
                } else {
                        // Split unusually long tokens so neither their glyphs nor
                        // their measured width can overrun the text-box right edge.
                        if (lineHasText) {
                                cury += lineHeight;
                                curx = x;
                                lineHasText = false;
                        }
                        for (std::size_t i = 0; i < word.size(); ++i) {
                                const unsigned char ch = static_cast<unsigned char>(word[i]);
                                const int charWidth = pictab_[ch] ? pictab_[ch]->xSize() : 0;
                                if (charWidth <= 0) continue;
                                if (curx + charWidth > right && curx > x) {
                                        cury += lineHeight;
                                        curx = x;
                                }
                                if (curx + charWidth > right || cury + glyphHeight > bottom) {
                                        exhausted = true;
                                        break;
                                }
                                drawGlyph(surf, pictab_[ch].get(), curx, cury);
                                curx += charWidth;
                                lineHasText = true;
                        }
                }
                pos = end;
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
			l += layoutMetric(spc);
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

		if (taille == 0) {
			continue;
		}

		ptr = malloc(taille);

                fh.read(reinterpret_cast<char*>(ptr), taille);

		int logicalWidth = 0, logicalHeight = 0, sourceVersion = 1;
		const bool hasLogicalSize = PSPReadP8ILogicalSize(ptr, (std::size_t)taille,
		                                                  &logicalWidth, &logicalHeight,
		                                                  &sourceVersion);
		const unsigned char* raw = static_cast<const unsigned char*>(ptr);
		const bool isP8I = taille >= 3 && raw[0] == 'P' && raw[1] == '8' && raw[2] == 'I';
		if (!hasLogicalSize && taille >= 4 && raw[0] == 'L' && raw[1] == 'G' && raw[2] == 'X')
			sourceVersion = raw[3];
		surf = isP8I ? LGXpaker.loadP8I(ptr, (std::size_t)taille, flag_fic, 0)
		             : LGXpaker.loadLGX(ptr, flag_fic);

		free(ptr);

#if defined(__PSP__)
                if (pspEnlarge_ && hasLogicalSize && surf && surf->Get()) {
                        const int enlargedWidth = layoutMetric(logicalWidth);
                        const int enlargedHeight = layoutMetric(logicalHeight);
                        const int physicalWidth = PSPScaleCoord(enlargedWidth);
                        const int physicalHeight = PSPScaleCoord(enlargedHeight);
                        if (physicalWidth > 0 && physicalHeight > 0) {
                                if (surf->Get()->w != physicalWidth || surf->Get()->h != physicalHeight) {
                                        SDL::Surface* enlarged = ScaleFontGlyphNearest(
                                                surf, physicalWidth, physicalHeight);
                                        if (enlarged) {
                                                surf->Release();
                                                surf = enlarged;
                                                logicalWidth = enlargedWidth;
                                                logicalHeight = enlargedHeight;
                                        }
                                } else {
                                        logicalWidth = enlargedWidth;
                                        logicalHeight = enlargedHeight;
                                }
                        }
                }
#endif

		pictab_[i]->SetSurface(surf);
		if (hasLogicalSize) pictab_[i]->SetLogicalSize(logicalWidth, logicalHeight);
		pictab_[i]->SetSpot(0, 0);
		pictab_[i]->SetColorKey(sourceVersion == 0 ? RGB(246, 210, 148)
		                                            : RGB(246, 205, 148));
	}

	return true;
}
