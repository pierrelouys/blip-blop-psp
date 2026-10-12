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
    for (std::size_t i = 0; i < pspPictab_.size(); ++i) {
        if (!pspPictab_[i] || !pspPictab_[i]->Surf() || !pspPictab_[i]->Surf()->Get()) continue;
        SDL_Surface* surface = pspPictab_[i]->Surf()->Get();
        const long long bytes = surface->pitch > 0 && surface->h > 0 ? static_cast<long long>(surface->pitch) * surface->h : 0;
        char name[256];
        std::snprintf(name, sizeof(name), "%.180s#psp-ui-glyph[%lu]", filename_.c_str(), static_cast<unsigned long>(i));
        BB_AssetEvent("UNLOAD", "font-ui-glyph", name, bytes, -1, "enlarged PSP UI glyph released");
    }
    for (std::size_t i = 0; i < dialoguePictab_.size(); ++i) {
        if (!dialoguePictab_[i] || !dialoguePictab_[i]->Surf() || !dialoguePictab_[i]->Surf()->Get()) continue;
        SDL_Surface* surface = dialoguePictab_[i]->Surf()->Get();
        const long long bytes = surface->pitch > 0 && surface->h > 0
            ? static_cast<long long>(surface->pitch) * surface->h : 0;
        char name[256];
        std::snprintf(name, sizeof(name), "%.180s#dialogue-glyph[%lu]", filename_.c_str(),
                      static_cast<unsigned long>(i));
        BB_AssetEvent("UNLOAD", "font-dialogue-glyph", name, bytes, -1,
                      "larger cached PSP dialogue glyph released");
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
        for (std::size_t i = 0; i < dialoguePictab_.size(); ++i) {
            if (!dialoguePictab_[i] || !dialoguePictab_[i]->Surf() || !dialoguePictab_[i]->Surf()->Get()) continue;
            SDL_Surface* surface = dialoguePictab_[i]->Surf()->Get();
            const long long bytes = surface->pitch > 0 && surface->h > 0
                ? static_cast<long long>(surface->pitch) * surface->h : 0;
            char name[256];
            std::snprintf(name, sizeof(name), "%.180s#dialogue-glyph[%lu]", filename_.c_str(),
                          static_cast<unsigned long>(i));
            BB_AssetEvent("UNLOAD", "font-dialogue-glyph", name, bytes, -1,
                          "larger cached dialogue glyph replaced by font reload");
        }
        pictab_.clear();
        dialoguePictab_.clear();
        pspPictab_.clear();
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
        dialoguePictab_.resize(256);
        pspPictab_.resize(256);
        for (int i = 1; i < 256; i++) {
            int taille;
            fh.read(reinterpret_cast<char*>(&taille), sizeof(taille));

            if (taille == 0) {
                continue;
            }

            void* ptr = malloc(taille);

            fh.read(reinterpret_cast<char*>(ptr), taille);

            int logicalWidth = 0, logicalHeight = 0, sourceVersion = 1;
            bool hasLogicalSize = PSPReadP8ILogicalSize(ptr, (std::size_t)taille,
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
            // Original .lft banks are deliberately kept unconverted. For their
            // native LGX glyphs, use decoded dimensions as logical dimensions;
            // the PSP caches below then perform the one required 9/16 resize.
            if (!hasLogicalSize && surf && surf->Get()) {
                logicalWidth = surf->Get()->w;
                logicalHeight = surf->Get()->h;
                hasLogicalSize = logicalWidth > 0 && logicalHeight > 0;
            }
#endif

            pictab_[i] = std::make_unique<Picture>();
            pictab_[i]->SetSurface(surf);
            if (hasLogicalSize) pictab_[i]->SetLogicalSize(logicalWidth, logicalHeight);
            pictab_[i]->SetSpot(0, 0);
            // P8I v2 records the original LGX format, which defines the key color.
            pictab_[i]->SetColorKey(sourceVersion == 0 ? RGB(246, 210, 148)
                                                        : RGB(246, 205, 148));
#if defined(__PSP__)
            if (pspEnlarge_ && hasLogicalSize && surf && surf->Get()) {
                // Enlarge only the dialogue copy. The ordinary RPG font remains
                // original-size for credits, prompts, score text and other fixed layouts.
                const int enlargedWidth = dialogueMetric(logicalWidth);
                const int enlargedHeight = dialogueMetric(logicalHeight);
                const int physicalWidth = PSPScaleCoord(enlargedWidth);
                const int physicalHeight = PSPScaleCoord(enlargedHeight);
                if (physicalWidth > 0 && physicalHeight > 0) {
                    SDL::Surface* enlarged = ScaleFontGlyphNearest(surf, physicalWidth, physicalHeight);
                    if (enlarged) {
                        dialoguePictab_[i] = std::make_unique<Picture>();
                        dialoguePictab_[i]->SetSurface(enlarged);
                        dialoguePictab_[i]->SetLogicalSize(enlargedWidth, enlargedHeight);
                        dialoguePictab_[i]->SetSpot(0, 0);
                        dialoguePictab_[i]->SetColorKey(sourceVersion == 0 ? RGB(246, 210, 148)
                                                                            : RGB(246, 205, 148));
                        SDL_Surface* dialogueSurface = dialoguePictab_[i]->Surf()->Get();
                        const long long dialogueBytes = dialogueSurface && dialogueSurface->pitch > 0 && dialogueSurface->h > 0
                            ? static_cast<long long>(dialogueSurface->pitch) * dialogueSurface->h : 0;
                        char dialogueName[256];
                        std::snprintf(dialogueName, sizeof(dialogueName), "%.175s#dialogue-glyph[%d]", fic, i);
                        BB_AssetEvent("LOAD", "font-dialogue-glyph", dialogueName, dialogueBytes, taille,
                                      "additional enlarged glyph cached for PSP dialogue only");
                    }
                }
            }
#endif
#if defined(__PSP__)
            // Enlarge every font bank for the PSP, not just RPG dialogue. Keep
            // the original glyphs for the larger dialogue cache above and use
            // a separate 125% cache for HUD, menus, prompts, credits and labels.
            if (hasLogicalSize && surf && surf->Get()) {
                const int uiWidth = (logicalWidth * 5 + 2) / 4;
                const int uiHeight = (logicalHeight * 5 + 2) / 4;
                const int physicalWidth = PSPScaleCoord(uiWidth);
                const int physicalHeight = PSPScaleCoord(uiHeight);
                if (physicalWidth > 0 && physicalHeight > 0) {
                    SDL::Surface* enlarged = ScaleFontGlyphNearest(surf, physicalWidth, physicalHeight);
                    if (enlarged) {
                        pspPictab_[i] = std::make_unique<Picture>();
                        pspPictab_[i]->SetSurface(enlarged);
                        pspPictab_[i]->SetLogicalSize(uiWidth, uiHeight);
                        pspPictab_[i]->SetSpot(0, 0);
                        pspPictab_[i]->SetColorKey(sourceVersion == 0 ? RGB(246, 210, 148) : RGB(246, 205, 148));
                        SDL_Surface* uiSurface = enlarged->Get();
                        const long long uiBytes = uiSurface && uiSurface->pitch > 0 && uiSurface->h > 0 ? static_cast<long long>(uiSurface->pitch) * uiSurface->h : 0;
                        char uiName[256];
                        std::snprintf(uiName, sizeof(uiName), "%.175s#psp-ui-glyph[%d]", fic, i);
                        BB_AssetEvent("LOAD", "font-ui-glyph", uiName, uiBytes, taille, "125% PSP glyph cache for all regular UI text");
                    }
                }
            }
#endif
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
        // Match spaces and line advance to the 125% glyph cache used by every
        // ordinary font rendering path.
        if (value > 0) return (value * 5 + 2) / 4;
#endif
        return value;
}

const Picture* Fonte::regularGlyph(unsigned char c) const
{
#if defined(__PSP__)
        if (c < pspPictab_.size() && pspPictab_[c]) return pspPictab_[c].get();
#endif
        return c < pictab_.size() ? pictab_[c].get() : NULL;
}

int Fonte::regularLineAdvance() const
{
        int glyphHeight = 0;
#if defined(__PSP__)
        for (std::size_t i = 0; i < pspPictab_.size(); ++i)
                if (pspPictab_[i]) glyphHeight = std::max(glyphHeight, pspPictab_[i]->ySize());
#endif
        if (glyphHeight == 0) {
                for (std::size_t i = 0; i < pictab_.size(); ++i)
                        if (pictab_[i]) glyphHeight = std::max(glyphHeight, pictab_[i]->ySize());
        }
        // Bitmap glyphs need visible leading, especially on the enlarged PSP
        // dialogue face. Keep this spacing consistent across multiline printers.
        return std::max(layoutMetric(h), glyphHeight) + (glyphHeight > 0 ? 6 : 0);
}

int Fonte::dialogueMetric(int value) const
{
#if defined(__PSP__)
        if (pspEnlarge_ && value > 0)
                return (value * 8 + 2) / 5; // 160%, rounded to nearest logical pixel.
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
                } else if (const Picture* glyph = regularGlyph(c)) {
                        drawGlyph(surf, glyph, curx, y);
                        curx += glyph->xSize();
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
                } else if (const Picture* glyph = regularGlyph(c)) {
                        const int glyphWidth = glyph->xSize();
                        if (curx + glyphWidth > ym) {
                                cury += regularLineAdvance();
                                drawGlyph(surf, glyph, x, cury);
                                curx = x + glyphWidth;
                        } else {
                                drawGlyph(surf, glyph, curx, cury);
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
		else if (const Picture* glyph = regularGlyph(static_cast<unsigned char>(c)))
			l += glyph->xSize();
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
		else if (const Picture* glyph = regularGlyph(static_cast<unsigned char>(c)))
			l += glyph->xSize();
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
                        cury += regularLineAdvance();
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
bool Fonte::printMWBounded(SDL::Surface *surf, int x, int y, const char *srcText,
                           int right, int bottom, int maxLineWidth)
{
        if (!surf || !surf->Get() || !srcText || !*srcText || right <= x || bottom <= y)
                return false;

        bool useLargeDialogueFont = pspEnlarge_ && dialoguePictab_.size() == pictab_.size();
        if (useLargeDialogueFont) {
                useLargeDialogueFont = false;
                for (std::size_t i = 0; i < dialoguePictab_.size(); ++i) {
                        if (dialoguePictab_[i]) { useLargeDialogueFont = true; break; }
                }
        }
        const auto glyphFor = [&](unsigned char c) -> const Picture* {
                if (useLargeDialogueFont && c < dialoguePictab_.size() && dialoguePictab_[c])
                        return dialoguePictab_[c].get();
                return c < pictab_.size() ? pictab_[c].get() : NULL;
        };
        const auto metricFor = [&](int value) -> int {
                return useLargeDialogueFont ? dialogueMetric(value) : value;
        };
        const auto charWidth = [&](unsigned char c) -> int {
                if (c == ' ' || c == '\t') return metricFor(spc);
                const Picture* glyph = glyphFor(c);
                return glyph ? glyph->xSize() : 0;
        };
        const auto measure = [&](const std::string& value) -> int {
                int result = 0;
                for (std::size_t i = 0; i < value.size(); ++i)
                        result += charWidth(static_cast<unsigned char>(value[i]));
                return result;
        };

        int glyphHeight = 0;
        for (std::size_t i = 0; i < 256; ++i) {
                if (const Picture* glyph = glyphFor(static_cast<unsigned char>(i)))
                        glyphHeight = std::max(glyphHeight, glyph->ySize());
        }
        if (glyphHeight <= 0) glyphHeight = metricFor(h);
        const int lineHeight = std::max(glyphHeight, metricFor(h)) + (glyphHeight > 0 ? 6 : 0);
        if (glyphHeight <= 0 || lineHeight <= 0) return false;
        const int availableWidth = right - x;
        const int preferredWidth = maxLineWidth > 0
                ? std::min(availableWidth, maxLineWidth) : availableWidth;
        const std::string text(srcText);

        // Lay out the entire string before drawing. The old renderer stopped as
        // soon as it reached the bottom of the 100px dialogue bands, silently
        // dropping the remainder of a speech line. If a preferred narrow column
        // would create too many rows, widen it (up to the real box width) before
        // giving up vertical space. Every dialogue string uses this same path.
        const auto wrapAtWidth = [&](int wrapWidth) -> std::vector<std::string> {
                std::vector<std::string> lines;
                std::string line;
                int lineWidth = 0;
                std::size_t pos = 0;

                const auto pushLine = [&]() {
                        lines.push_back(line);
                        line.clear();
                        lineWidth = 0;
                };
                const auto appendWord = [&](const std::string& word) {
                        const int wordWidth = measure(word);
                        const int spaceWidth = line.empty() ? 0 : metricFor(spc);
                        if (wordWidth <= wrapWidth) {
                                if (!line.empty() && lineWidth + spaceWidth + wordWidth > wrapWidth)
                                        pushLine();
                                if (!line.empty()) {
                                        line.push_back(' ');
                                        lineWidth += metricFor(spc);
                                }
                                line += word;
                                lineWidth += wordWidth;
                                return;
                        }

                        // An unbroken token (URL, code, or unusually long word)
                        // must not run through a portrait or outside the box.
                        if (!line.empty()) pushLine();
                        for (std::size_t i = 0; i < word.size(); ++i) {
                                const unsigned char c = static_cast<unsigned char>(word[i]);
                                const int width = charWidth(c);
                                if (width > 0 && !line.empty() && lineWidth + width > wrapWidth)
                                        pushLine();
                                line.push_back(word[i]);
                                lineWidth += width;
                        }
                };

                while (pos < text.size()) {
                        if (text[pos] == '\r' || text[pos] == '\n') {
                                pushLine();
                                if (text[pos] == '\r' && pos + 1 < text.size() && text[pos + 1] == '\n')
                                        pos += 2;
                                else
                                        ++pos;
                                continue;
                        }
                        while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t')) ++pos;
                        if (pos >= text.size()) break;
                        std::size_t end = pos;
                        while (end < text.size() && text[end] != ' ' && text[end] != '\t' &&
                               text[end] != '\r' && text[end] != '\n') ++end;
                        appendWord(text.substr(pos, end - pos));
                        pos = end;
                }
                if (!line.empty() || lines.empty()) lines.push_back(line);
                return lines;
        };

        const int maxLines = std::max(0, (bottom - y - glyphHeight) / lineHeight + 1);
        if (maxLines == 0) return false;
        int wrapWidth = preferredWidth;
        std::vector<std::string> lines = wrapAtWidth(wrapWidth);
        while (lines.size() > static_cast<std::size_t>(maxLines) && wrapWidth < availableWidth) {
                wrapWidth = std::min(availableWidth, wrapWidth + 16);
                lines = wrapAtWidth(wrapWidth);
        }

        const std::size_t linesToDraw = std::min(lines.size(), static_cast<std::size_t>(maxLines));
        for (std::size_t row = 0; row < linesToDraw; ++row) {
                int curx = x;
                const int cury = y + static_cast<int>(row) * lineHeight;
                const std::string& line = lines[row];
                for (std::size_t i = 0; i < line.size(); ++i) {
                        const unsigned char c = static_cast<unsigned char>(line[i]);
                        if (c == ' ' || c == '\t') {
                                curx += metricFor(spc);
                        } else if (const Picture* glyph = glyphFor(c)) {
                                if (curx + glyph->xSize() > right) break;
                                drawGlyph(surf, glyph, curx, cury);
                                curx += glyph->xSize();
                        }
                }
        }
        return lines.size() <= linesToDraw;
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
		else if (const Picture* glyph = regularGlyph(static_cast<unsigned char>(c)))
			l += glyph->xSize();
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


		pictab_[i]->SetSurface(surf);
		if (hasLogicalSize) pictab_[i]->SetLogicalSize(logicalWidth, logicalHeight);
		pictab_[i]->SetSpot(0, 0);
		pictab_[i]->SetColorKey(sourceVersion == 0 ? RGB(246, 210, 148)
		                                            : RGB(246, 205, 148));
#if defined(__PSP__)
                if (pspEnlarge_ && hasLogicalSize && surf && surf->Get()) {
                        const int enlargedWidth = dialogueMetric(logicalWidth);
                        const int enlargedHeight = dialogueMetric(logicalHeight);
                        const int physicalWidth = PSPScaleCoord(enlargedWidth);
                        const int physicalHeight = PSPScaleCoord(enlargedHeight);
                        if (physicalWidth > 0 && physicalHeight > 0) {
                                SDL::Surface* enlarged = ScaleFontGlyphNearest(surf, physicalWidth, physicalHeight);
                                if (enlarged) {
                                        if (dialoguePictab_.size() < 256) dialoguePictab_.resize(256);
                                        dialoguePictab_[i].reset(new Picture());
                                        dialoguePictab_[i]->SetSurface(enlarged);
                                        dialoguePictab_[i]->SetLogicalSize(enlargedWidth, enlargedHeight);
                                        dialoguePictab_[i]->SetSpot(0, 0);
                                        dialoguePictab_[i]->SetColorKey(sourceVersion == 0 ? RGB(246, 210, 148)
                                                                                        : RGB(246, 205, 148));
                                }
                        }
                }
#endif
	}

	return true;
}
