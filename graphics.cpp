#include "graphics.h"

#include "errors.h"
#include <stdio.h>

#if defined(__PSP__)
#include <pspkernel.h>
PSP_MODULE_INFO("BlipBlop", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
#endif

static SDL_Texture* g_frameTexture = 0;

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
    debug << "CreatePrimary() - Creating a 640 x 480 Surface"
          << "\n";
    return CreateSurface(640, 480, 0);
    // return 0;
}

SDL::Surface* Graphics::CreatePrimary(SDL::Surface*& back) {
    debug << "Graphics::CreatePrimary(SDL::Surface * & back) - Creating a "
             "640x480 surface"
          << "\n";
    SDL::Surface* tmp = CreateSurface(640, 480);
    if (!tmp) {
        back = 0;
        return 0;
    }
    back = CreateSurface(640, 480);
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
        fprintf(stderr, "[BB-DIAG] surface.create failed %dx%d depth=%d: %s\n",
                x, y, depth, SDL_GetError());
        fflush(stderr);
        return 0;
    }

    SDL::Surface* tmp = 0;
    try {
        tmp = new SDL::Surface(surf);
    } catch (...) {
        SDL_FreeSurface(surf);
        fprintf(stderr, "[BB-DIAG] surface.wrapper allocation failed %dx%d\n", x, y);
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
            fprintf(stderr, "[BB-DIAG] render.flip missing renderer/backSurface\n");
            fflush(stderr);
            warned = true;
        }
        return;
    }
    SDL_Surface* frame = backSurface->Get();
    if (!g_frameTexture) {
        fprintf(stderr, "[BB-DIAG] render.texture create begin frame=%dx%d format=%s pitch=%d\n",
                frame->w, frame->h,
                SDL_GetPixelFormatName(frame->format->format), frame->pitch);
        fflush(stderr);
        g_frameTexture = SDL_CreateTexture(renderer_.get(), frame->format->format,
                                           SDL_TEXTUREACCESS_STREAMING,
                                           frame->w, frame->h);
        fprintf(stderr, "[BB-DIAG] render.texture create result=%p error='%s'\n",
                (void*)g_frameTexture, SDL_GetError());
        fflush(stderr);
    }
    if (!g_frameTexture) return;

    if (SDL_UpdateTexture(g_frameTexture, NULL, frame->pixels, frame->pitch) != 0) {
        static bool warnedUpdate = false;
        if (!warnedUpdate) {
            fprintf(stderr, "[BB-DIAG] render.update failed: %s\n", SDL_GetError());
            fflush(stderr);
            warnedUpdate = true;
        }
        return;
    }
    SDL_RenderClear(renderer_.get());
#if defined(__PSP__)
    // Preserve the original 4:3 game canvas on the PSP's 480x272 display.
    SDL_Rect dst = {59, 0, 362, 272};
    const int copyResult = SDL_RenderCopy(renderer_.get(), g_frameTexture, NULL, &dst);
#else
    const int copyResult = SDL_RenderCopy(renderer_.get(), g_frameTexture, NULL, NULL);
#endif
    if (copyResult != 0) {
        static bool warnedCopy = false;
        if (!warnedCopy) {
            fprintf(stderr, "[BB-DIAG] render.copy failed: %s\n", SDL_GetError());
            fflush(stderr);
            warnedCopy = true;
        }
        return;
    }
    SDL_RenderPresent(renderer_.get());
    // SDL_Delay(1);

    // SDL_SaveBMP(backSurface->Get(), "test/draw.bmp");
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
    rect.x = r2.left;
    rect.y = r2.top;
    rect.w = r2.right - r2.left;
    rect.h = r2.bottom - r2.top;

    SDL_SetRenderDrawColor(renderer_.get(), r, g, b, 255);
    SDL_RenderDrawRect(renderer_.get(), &rect);
}
