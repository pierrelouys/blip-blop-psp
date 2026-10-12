#include "bb_diag.h"
#include "graphics.h"

#include "errors.h"
#include "psp_render_scale.h"
#include <stdio.h>

#if defined(__PSP__)
#include <pspkernel.h>
PSP_MODULE_INFO("BlipBlop", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
#endif

// PSP GE textures are power-of-two padded. The PSP render target is only
// 360x270, so one 512x512 texture is sufficient; only the live pixel rectangle
// is uploaded, then presented in a centered 360x270 viewport.
static SDL_Texture* g_frameTexture = 0;
#if defined(__PSP__)
static SDL_Texture* g_frameTextureRight = 0;
#endif

extern SDL::Surface* backSurface;

void Graphics::Init() {
    if (SDL_Init(SDL_INIT_EVERYTHING) == -1) {
        throw std::runtime_error(std::string("Can't initialize SDL") +
                                 SDL_GetError());
    }
}

void Graphics::ToggleFullscreen() { SetGfxMode(x_, y_, d_, !fullscreen_); }
void Graphics::SetGfxMode(int x, int y, int d, bool fullscreen) {
    x_ = x;
    y_ = y;
    d_ = d;
    fullscreen_ = fullscreen;
    if (g_frameTexture) {
        SDL_DestroyTexture(g_frameTexture);
        g_frameTexture = 0;
    }
#if defined(__PSP__)
    if (g_frameTextureRight) {
        SDL_DestroyTexture(g_frameTextureRight);
        g_frameTextureRight = 0;
    }
#endif
#if defined(__PSP__)
    const int screenW = 480, screenH = 272;
    window_.reset(SDL_ErrWrap(SDL_CreateWindow(
        "Blip&Blop", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
        screenW, screenH, SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN)));
#else
    window_.reset(SDL_ErrWrap(SDL_CreateWindow(
        "Blip&Blop", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        x, y, SDL_WINDOW_SHOWN | (fullscreen * SDL_WINDOW_FULLSCREEN))));
#endif

    renderer_.reset(SDL_ErrWrap(SDL_CreateRenderer(
        window_.get(),
        -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC)));
}

SDL::Surface* Graphics::CreatePrimary() {
    /**/
    debug << "CreatePrimary() - Creating 640x480 desktop / PSP 360x270 render surface"
          << "\n";
#if defined(__PSP__)
    return CreateSurface(360, 270, 0);
#else
    return CreateSurface(640, 480, 0);
#endif
    // return 0;
}

SDL::Surface* Graphics::CreatePrimary(SDL::Surface*& back) {
    debug << "Graphics::CreatePrimary(SDL::Surface * & back) - Creating render surface"
          << "\n";
#if defined(__PSP__)
    SDL::Surface* tmp = CreateSurface(360, 270);
#else
    SDL::Surface* tmp = CreateSurface(640, 480);
#endif
    if (!tmp) {
        back = 0;
        return 0;
    }
#if defined(__PSP__)
    back = CreateSurface(360, 270);
#else
    back = CreateSurface(640, 480);
#endif
    if (!back) {
        tmp->Release();
        return 0;
    }
    tmp->SetBackBuffer(back);
    return tmp;
}

SDL::Surface* Graphics::CreateSurface(int x, int y) {
    return CreateSurface(x, y, 0);
}

SDL::Surface* Graphics::CreateSurface(int x, int y, int flags) {
    (void)flags;
    // Dimensions are literal here. Only the primary/back buffers and the two
    // world-render caches are explicitly allocated at 9/16 on PSP; image
    // decoder surfaces must retain their own physical dimensions.
    Uint32 rmask, gmask, bmask, amask;
    int depth;

#if defined(__PSP__)
    // Keep the primary/back buffers in 32-bit format for SDL_Renderer
    // presentation. Decoded/off-screen surfaces can use RGB565 to save RAM.
    // The primary/back buffers are the surfaces created with flags == 0.
    if (flags == 0) {
        depth = 32;
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
        rmask = 0xff000000;
        gmask = 0x00ff0000;
        bmask = 0x0000ff00;
        amask = 0x000000ff;
#else
        rmask = 0x000000ff;
        gmask = 0x0000ff00;
        bmask = 0x00ff0000;
        amask = 0xff000000;
#endif
    } else {
        depth = 16;
        rmask = 0xF800;
        gmask = 0x07E0;
        bmask = 0x001F;
        amask = 0;
    }
#else
    depth = 32;
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
    rmask = 0xff000000;
    gmask = 0x00ff0000;
    bmask = 0x0000ff00;
    amask = 0x000000ff;
#else
    rmask = 0x000000ff;
    gmask = 0x0000ff00;
    bmask = 0x00ff0000;
    amask = 0xff000000;
#endif
#endif
    SDL_Surface* surf =
        SDL_CreateRGBSurface(0, x, y, depth, rmask, gmask, bmask, amask);
    if (!surf) {
        BB_DiagPrintf( "[BB-DIAG] surface.create failed %dx%d depth=%d: %s\n",
                x, y, depth, SDL_GetError());
        fflush(stderr);
        return 0;
    }

    SDL::Surface* tmp = 0;
    try {
        tmp = new SDL::Surface(surf);
    } catch (...) {
        SDL_FreeSurface(surf);
        BB_DiagPrintf( "[BB-DIAG] surface.wrapper allocation failed %dx%d\n", x, y);
        fflush(stderr);
        return 0;
    }
    // Zero is opaque black for RGB565 and avoids a 32-bit-only fill literal.
    tmp->FillRect(0, 0);
    return tmp;
}

SDL_Surface* Graphics::CreateSDLSurface(int x, int y) {
    Uint32 rmask, gmask, bmask, amask;

#if SDL_BYTEORDER == SDL_BIG_ENDIAN
    rmask = 0xff000000;
    gmask = 0x00ff0000;
    bmask = 0x0000ff00;
    amask = 0x000000ff;
#else
    rmask = 0x000000ff;
    gmask = 0x0000ff00;
    bmask = 0x00ff0000;
    amask = 0xff000000;
#endif
    SDL_Surface* surf =
        SDL_CreateRGBSurface(0, x, y, 32, rmask, gmask, bmask, amask);
    return (surf);
}

SDL::Surface* Graphics::LoadBMP(char* file) { return this->LoadBMP(file, 0); }

SDL::Surface* Graphics::LoadBMP(char* file, int flags) {
    /*SDL_Surface *bmp = 0;
      bmp = SDL_LoadBMP(file);
      if (bmp == 0){
      std::cout << SDL_GetError() << std::endl;
      return 0;
      }
      SDL_Texture *tex = 0;
      tex = SDL_CreateTextureFromSurface(ren, bmp);
      SDL_FreeSurface(bmp);
      return new SDL::Surface(tex);*/
    SDL_Surface* bmp = 0;
    bmp = SDL_LoadBMP(file);
    if (bmp == 0) {
        std::cout << SDL_GetError() << std::endl;
        return 0;
    }
    return new SDL::Surface(bmp);
}

bool Graphics::SetColorKey(SDL::Surface* surf, Pixel rgb) {
    SDL_SetColorKey(surf->Get(),
                    SDL_TRUE,
                    SDL_MapRGB(surf->Get()->format,
                               (rgb & 0xFF),
                               ((rgb >> 8) & 0xFF),
                               ((rgb >> 16) & 0xFF)));
    // TODO: set color key
    return true;
}

void Graphics::Flip() {
    if (!renderer_ || !backSurface || !backSurface->Get()) {
        static bool warned = false;
        if (!warned) {
            BB_DiagPrintf( "[BB-DIAG] render.flip missing renderer/backSurface\n");
            fflush(stderr);
            warned = true;
        }
        return;
    }

    SDL_Surface* frame = backSurface->Get();
    if (!frame->format || !frame->pixels || frame->w <= 0 || frame->h <= 0) {
        BB_DiagPrintf( "[BB-DIAG] render.flip invalid frame surface\n");
        fflush(stderr);
        return;
    }

#if defined(__PSP__)
    // The PSP frame buffer is already 360x270. Pad the streaming texture to
    // powers of two for the GE, but always present only the live pixel region.
    const int leftWidth = (frame->w > 512) ? 512 : frame->w;
    const int rightWidth = frame->w - leftWidth;
    if (!g_frameTexture) {
        BB_DiagPrintf(
                "[BB-DIAG] render.texture left create begin dims=%dx%d format=%s pitch=%d\n",
                leftWidth, frame->h,
                SDL_GetPixelFormatName(frame->format->format), frame->pitch);
        fflush(stderr);
        // PSP textures are most portable when their allocated dimensions are
        // powers of two. Pad the 480px frame height to 512; only upload/copy
        // the actual 480 rows below.
        const int textureWidth = (leftWidth <= 256) ? 256 : 512;
        const int textureHeight = (frame->h <= 256) ? 256 : 512;
        g_frameTexture = SDL_CreateTexture(renderer_.get(),
                                           frame->format->format,
                                           SDL_TEXTUREACCESS_STREAMING,
                                           textureWidth, textureHeight);
        BB_DiagPrintf( "[BB-DIAG] render.texture left result=%p error='%s'\n",
                (void*)g_frameTexture, SDL_GetError());
        fflush(stderr);
    }
    if (rightWidth > 0 && !g_frameTextureRight) {
        BB_DiagPrintf( "[BB-DIAG] render.texture right create begin dims=%dx%d\n",
                rightWidth, frame->h);
        fflush(stderr);
        const int textureHeight = (frame->h <= 256) ? 256 : 512;
        g_frameTextureRight = SDL_CreateTexture(renderer_.get(),
                                                frame->format->format,
                                                SDL_TEXTUREACCESS_STREAMING,
                                                rightWidth, textureHeight);
        BB_DiagPrintf( "[BB-DIAG] render.texture right result=%p error='%s'\n",
                (void*)g_frameTextureRight, SDL_GetError());
        fflush(stderr);
    }
    if (!g_frameTexture || (rightWidth > 0 && !g_frameTextureRight)) {
        static bool warnedCreate = false;
        if (!warnedCreate) {
            BB_DiagPrintf(
                    "[BB-DIAG] render.texture create failed left=%p right=%p: %s\n",
                    (void*)g_frameTexture, (void*)g_frameTextureRight, SDL_GetError());
            fflush(stderr);
            warnedCreate = true;
        }
        return;
    }

    SDL_Rect leftSource = {0, 0, leftWidth, frame->h};
    if (SDL_UpdateTexture(g_frameTexture, &leftSource, frame->pixels, frame->pitch) != 0) {
        static bool warnedLeftUpdate = false;
        if (!warnedLeftUpdate) {
            BB_DiagPrintf( "[BB-DIAG] render.texture left update failed: %s\n",
                    SDL_GetError());
            fflush(stderr);
            warnedLeftUpdate = true;
        }
        return;
    }
    if (rightWidth > 0) {
        const int bytesPerPixel = frame->format->BytesPerPixel;
        if (bytesPerPixel <= 0 || frame->pitch < frame->w * bytesPerPixel) {
            BB_DiagPrintf(
                    "[BB-DIAG] render.texture invalid frame pitch=%d width=%d bpp=%d\n",
                    frame->pitch, frame->w, bytesPerPixel);
            fflush(stderr);
            return;
        }
        const Uint8* rightPixels =
            static_cast<const Uint8*>(frame->pixels) + leftWidth * bytesPerPixel;
        SDL_Rect rightSource = {0, 0, rightWidth, frame->h};
        if (SDL_UpdateTexture(g_frameTextureRight, &rightSource, rightPixels, frame->pitch) != 0) {
            static bool warnedRightUpdate = false;
            if (!warnedRightUpdate) {
                BB_DiagPrintf( "[BB-DIAG] render.texture right update failed: %s\n",
                        SDL_GetError());
                fflush(stderr);
                warnedRightUpdate = true;
            }
            return;
        }
    }

    SDL_RenderClear(renderer_.get());
    if (rightWidth > 0) {
        // 360x270 is a centered 4:3 viewport on the 480x272 PSP screen.
        // The 512/128 source split scales exactly to 288/72 destination pixels.
        SDL_Rect dstLeft = {60, 1, 288, 270};
        SDL_Rect dstRight = {348, 1, 72, 270};
        SDL_Rect srcLeft = {0, 0, leftWidth, frame->h};
        SDL_Rect srcRight = {0, 0, rightWidth, frame->h};
        if (SDL_RenderCopy(renderer_.get(), g_frameTexture, &srcLeft, &dstLeft) != 0) {
            static bool warnedLeftCopy = false;
            if (!warnedLeftCopy) {
                BB_DiagPrintf( "[BB-DIAG] render.texture left copy failed: %s\n",
                        SDL_GetError());
                fflush(stderr);
                warnedLeftCopy = true;
            }
            return;
        }
        if (SDL_RenderCopy(renderer_.get(), g_frameTextureRight, &srcRight, &dstRight) != 0) {
            static bool warnedRightCopy = false;
            if (!warnedRightCopy) {
                BB_DiagPrintf( "[BB-DIAG] render.texture right copy failed: %s\n",
                        SDL_GetError());
                fflush(stderr);
                warnedRightCopy = true;
            }
            return;
        }
    } else {
        SDL_Rect dst = {60, 1, 360, 270};
        SDL_Rect source = {0, 0, frame->w, frame->h};
        if (SDL_RenderCopy(renderer_.get(), g_frameTexture, &source, &dst) != 0) {
            static bool warnedCopy = false;
            if (!warnedCopy) {
                BB_DiagPrintf( "[BB-DIAG] render.copy failed: %s\n", SDL_GetError());
                fflush(stderr);
                warnedCopy = true;
            }
            return;
        }
    }
#else
    if (!g_frameTexture) {
        BB_DiagPrintf(
                "[BB-DIAG] render.texture create begin frame=%dx%d format=%s pitch=%d\n",
                frame->w, frame->h,
                SDL_GetPixelFormatName(frame->format->format), frame->pitch);
        fflush(stderr);
        g_frameTexture = SDL_CreateTexture(renderer_.get(), frame->format->format,
                                           SDL_TEXTUREACCESS_STREAMING,
                                           frame->w, frame->h);
        BB_DiagPrintf( "[BB-DIAG] render.texture create result=%p error='%s'\n",
                (void*)g_frameTexture, SDL_GetError());
        fflush(stderr);
    }
    if (!g_frameTexture) return;

    if (SDL_UpdateTexture(g_frameTexture, NULL, frame->pixels, frame->pitch) != 0) {
        static bool warnedUpdate = false;
        if (!warnedUpdate) {
            BB_DiagPrintf( "[BB-DIAG] render.update failed: %s\n", SDL_GetError());
            fflush(stderr);
            warnedUpdate = true;
        }
        return;
    }
    SDL_RenderClear(renderer_.get());
    if (SDL_RenderCopy(renderer_.get(), g_frameTexture, NULL, NULL) != 0) {
        static bool warnedCopy = false;
        if (!warnedCopy) {
            BB_DiagPrintf( "[BB-DIAG] render.copy failed: %s\n", SDL_GetError());
            fflush(stderr);
            warnedCopy = true;
        }
        return;
    }
#endif
    SDL_RenderPresent(renderer_.get());
}

void Graphics::FlipV() {
    Flip();
    // SDL_RenderPresent(renderer);
}

void Graphics::Clear(int r, int g, int b) {
    SDL_SetRenderDrawColor(renderer_.get(), r, g, b, 255);
    SDL_RenderClear(renderer_.get());
    SDL_RenderPresent(renderer_.get());
}

void Graphics::Clear(int c) {
    int r = (c >> 16) & 0xFF;
    int g = (c >> 8) & 0xFF;
    int b = (c >> 0) & 0xFF;

    SDL_SetRenderDrawColor(renderer_.get(), r, g, b, 255);
    SDL_RenderClear(renderer_.get());
    SDL_RenderPresent(renderer_.get());
}

void Graphics::Clear(RenderRect r2) {
    int r = (r2.dwFillColor >> 16) & 0xFF;
    int g = (r2.dwFillColor >> 8) & 0xFF;
    int b = (r2.dwFillColor >> 0) & 0xFF;

    SDL_Rect rect;
#if defined(__PSP__)
    // Graphics::Clear(RenderRect) draws on the physical PSP window rather
    // than a logical software surface, so include the centered viewport offset.
    rect.x = 60 + PSPScaleCoord(r2.left);
    rect.y = 1 + PSPScaleCoord(r2.top);
    rect.w = PSPScaleCoord(r2.right) - PSPScaleCoord(r2.left);
    rect.h = PSPScaleCoord(r2.bottom) - PSPScaleCoord(r2.top);
#else
    rect.x = r2.left;
    rect.y = r2.top;
    rect.w = r2.right - r2.left;
    rect.h = r2.bottom - r2.top;
#endif

    SDL_SetRenderDrawColor(renderer_.get(), r, g, b, 255);
    SDL_RenderDrawRect(renderer_.get(), &rect);
}
