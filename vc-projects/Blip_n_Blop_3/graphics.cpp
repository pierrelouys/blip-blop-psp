#include "graphics.h"

#include "errors.h"

#include <string>

extern SDL::Surface* backSurface;

Graphics::~Graphics() {
    if (frameTexture_) {
        SDL_DestroyTexture(frameTexture_);
        frameTexture_ = nullptr;
    }
#ifdef BLIP_PSP
    if (pspFrameSurface_) {
        SDL_FreeSurface(pspFrameSurface_);
        pspFrameSurface_ = nullptr;
    }
#endif
    renderer_.reset();
    window_.reset();
    SDL_Quit();
}

void Graphics::Init() {
#ifdef BLIP_PSP
    // Match the working PSP SDL2 sample for the critical video/input path.
    // Keep audio separate so an unavailable PSP audio device cannot abort
    // SDL video initialization before a window and renderer exist.
    const Uint32 wanted = SDL_INIT_VIDEO | SDL_INIT_TIMER |
                          SDL_INIT_GAMECONTROLLER;
#else
    const Uint32 wanted = SDL_INIT_EVERYTHING;
#endif
    if (SDL_Init(wanted) == -1) {
        throw std::runtime_error(std::string("Can't initialize SDL: ") +
                                 SDL_GetError());
    }
#ifdef BLIP_PSP
    // The samples create the native 480x272 window and accelerated renderer
    // immediately after SDL_Init. Do the same before any game data is opened.
    SetGfxMode(480, 272, 32, true);
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        debug << "SDL audio subsystem unavailable; continuing without audio: "
              << SDL_GetError() << "\n";
    }
#endif
}

void Graphics::ToggleFullscreen() {
#ifdef BLIP_PSP
    // The PSP is always fullscreen; toggling would recreate the video device.
    return;
#else
    SetGfxMode(x_, y_, d_, !fullscreen_);
#endif
}

void Graphics::SetGfxMode(int x, int y, int d, bool fullscreen) {
    x_ = x;
    y_ = y;
    d_ = d;
#ifdef BLIP_PSP
    fullscreen_ = true;
    // The PSP backend has one fixed display. Init() has already created it;
    // the legacy game later requests its original 640x480 mode here.
    if (window_ && renderer_) {
        return;
    }

    const int displayWidth = 480;
    const int displayHeight = 272;
    const Uint32 windowFlags = 0;
#else
    const int displayWidth = x;
    const int displayHeight = y;
    fullscreen_ = fullscreen;
    const Uint32 windowFlags = SDL_WINDOW_SHOWN |
                               (fullscreen ? SDL_WINDOW_FULLSCREEN : 0);
#endif

    if (frameTexture_) {
        SDL_DestroyTexture(frameTexture_);
        frameTexture_ = nullptr;
    }
#ifdef BLIP_PSP
    if (pspFrameSurface_) {
        SDL_FreeSurface(pspFrameSurface_);
        pspFrameSurface_ = nullptr;
    }
    pspTextureFormat_ = SDL_PIXELFORMAT_UNKNOWN;
#endif
    streamingTextureFailed_ = false;
    renderer_.reset();
    window_.reset(SDL_ErrWrap(SDL_CreateWindow(
        "Blip&Blop", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
        displayWidth, displayHeight, windowFlags)));

#ifdef BLIP_PSP
    // This is the renderer creation sequence used by PSP SDL2 samples.
    SDL_Renderer* renderer = SDL_CreateRenderer(
        window_.get(), -1, SDL_RENDERER_ACCELERATED);
#else
    SDL_Renderer* renderer = SDL_CreateRenderer(
        window_.get(), -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer)
        renderer = SDL_CreateRenderer(window_.get(), -1, SDL_RENDERER_ACCELERATED);
    if (!renderer)
        renderer = SDL_CreateRenderer(window_.get(), -1, SDL_RENDERER_SOFTWARE);
#endif
    if (!renderer) {
        throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") +
                                 SDL_GetError());
    }
    renderer_.reset(renderer);
    SDL_SetRenderDrawBlendMode(renderer_.get(), SDL_BLENDMODE_NONE);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

    SDL_RendererInfo rendererInfo;
    if (SDL_GetRendererInfo(renderer_.get(), &rendererInfo) == 0) {
        debug << "Graphics::SetGfxMode: renderer="
              << (rendererInfo.name ? rendererInfo.name : "(unknown)")
              << ", texture formats=" << rendererInfo.num_texture_formats
              << "\n";
#ifdef BLIP_PSP
        // Prefer the exact 32-bit format used by the legacy surface when the
        // backend advertises it. Otherwise use the renderer's first supported
        // format and let SDL_BlitScaled perform the pixel conversion.
        pspTextureFormat_ = SDL_PIXELFORMAT_ABGR8888;
        bool formatSupported = false;
        for (Uint32 i = 0; i < rendererInfo.num_texture_formats; ++i) {
            if (rendererInfo.texture_formats[i] == pspTextureFormat_) {
                formatSupported = true;
                break;
            }
        }
        if (!formatSupported && rendererInfo.num_texture_formats > 0) {
            pspTextureFormat_ = rendererInfo.texture_formats[0];
        }
#endif
    }
#ifdef BLIP_PSP
    if (pspTextureFormat_ == SDL_PIXELFORMAT_UNKNOWN) {
        pspTextureFormat_ = SDL_PIXELFORMAT_ABGR8888;
    }
    pspFrameSurface_ = SDL_CreateRGBSurfaceWithFormat(
        0, displayWidth, displayHeight, SDL_BITSPERPIXEL(pspTextureFormat_),
        pspTextureFormat_);
    if (!pspFrameSurface_) {
        throw std::runtime_error(std::string("SDL_CreateRGBSurfaceWithFormat failed: ") +
                                 SDL_GetError());
    }
    frameTexture_ = SDL_CreateTexture(
        renderer_.get(), pspTextureFormat_, SDL_TEXTUREACCESS_STREAMING,
        displayWidth, displayHeight);
    if (!frameTexture_) {
        throw std::runtime_error(std::string("SDL_CreateTexture failed: ") +
                                 SDL_GetError());
    }
    SDL_SetTextureBlendMode(frameTexture_, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer_.get(), 0, 0, 0, 255);
    SDL_RenderClear(renderer_.get());
    SDL_RenderPresent(renderer_.get());
#endif
    debug << "Graphics::SetGfxMode: renderer initialized\n";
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
    back = CreateSurface(640, 480);
    tmp->SetBackBuffer(back);
    return tmp;
    // return 0;
}

SDL::Surface* Graphics::CreateSurface(int x, int y) {
    return CreateSurface(x, y, 0);
}

SDL::Surface* Graphics::CreateSurface(int x, int y, int flags) {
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

    SDL::Surface* tmp = new SDL::Surface(surf);
    tmp->FillRect(0, 0xFF000000);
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
    if (!renderer_ || !backSurface || !backSurface->Get())
        return;

    SDL_Surface* frame = backSurface->Get();
#ifdef BLIP_PSP
    // The PSP renderer's texture limit is respected by scaling the legacy
    // 640x480 software frame to one 480x272 streaming texture. The calls below
    // intentionally follow the sample's clear -> copy -> present loop.
    if (!pspFrameSurface_ || !frameTexture_) {
        debug << "PSP frame surface/texture was not initialized\n";
        SDL_RenderPresent(renderer_.get());
        return;
    }

    SDL_RenderClear(renderer_.get());
    if (SDL_BlitScaled(frame, NULL, pspFrameSurface_, NULL) != 0) {
        debug << "PSP frame scale failed: " << SDL_GetError() << "\n";
    } else if (SDL_UpdateTexture(frameTexture_, NULL,
                                 pspFrameSurface_->pixels,
                                 pspFrameSurface_->pitch) != 0) {
        debug << "PSP frame upload failed: " << SDL_GetError() << "\n";
    } else if (SDL_RenderCopy(renderer_.get(), frameTexture_, NULL, NULL) != 0) {
        debug << "PSP frame copy failed: " << SDL_GetError() << "\n";
    }
    SDL_RenderPresent(renderer_.get());
#else
    if (!frameTexture_ && !streamingTextureFailed_) {
        frameTexture_ = SDL_CreateTexture(
            renderer_.get(), frame->format->format, SDL_TEXTUREACCESS_STREAMING,
            frame->w, frame->h);
        if (!frameTexture_) {
            // Some renderers do not implement streaming textures. Retain a
            // compatibility fallback, although it is intentionally slower.
            streamingTextureFailed_ = true;
            debug << "Streaming frame texture unavailable: " << SDL_GetError()
                  << "\n";
        } else {
            SDL_SetTextureBlendMode(frameTexture_, SDL_BLENDMODE_NONE);
        }
    }

    SDL_RenderClear(renderer_.get());
    if (frameTexture_ &&
        SDL_UpdateTexture(frameTexture_, NULL, frame->pixels, frame->pitch) == 0) {
        SDL_RenderCopy(renderer_.get(), frameTexture_, NULL, NULL);
    } else {
        if (frameTexture_) {
            SDL_DestroyTexture(frameTexture_);
            frameTexture_ = nullptr;
            streamingTextureFailed_ = true;
        }
        SDL_Texture* fallback = SDL_CreateTextureFromSurface(renderer_.get(), frame);
        if (fallback) {
            SDL_RenderCopy(renderer_.get(), fallback, NULL, NULL);
            SDL_DestroyTexture(fallback);
        } else {
            debug << "Frame upload failed: " << SDL_GetError() << "\n";
        }
    }
    SDL_RenderPresent(renderer_.get());
#endif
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
