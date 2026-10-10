#include "graphics.h"

#include "errors.h"

extern SDL::Surface* backSurface;

Graphics::~Graphics() {
    if (frameTexture_) {
        SDL_DestroyTexture(frameTexture_);
        frameTexture_ = nullptr;
    }
    if (presentationSurface_) {
        SDL_FreeSurface(presentationSurface_);
        presentationSurface_ = nullptr;
    }
}

void Graphics::Init() {
    if (SDL_Init(SDL_INIT_EVERYTHING) == -1) {
        throw std::runtime_error(std::string("Can't initialize SDL: ") +
                                 SDL_GetError());
    }
}

void Graphics::ToggleFullscreen() { SetGfxMode(x_, y_, d_, !fullscreen_); }

void Graphics::SetGfxMode(int x, int y, int d, bool fullscreen) {
    x_ = x;
    y_ = y;
    d_ = d;
    fullscreen_ = fullscreen;

    // Tear down renderer-owned objects before replacing the renderer.
    if (frameTexture_) {
        SDL_DestroyTexture(frameTexture_);
        frameTexture_ = nullptr;
    }
    frameTextureWidth_ = 0;
    frameTextureHeight_ = 0;
    frameTextureFormat_ = SDL_PIXELFORMAT_UNKNOWN;
    renderer_.reset();
    window_.reset();

#if defined(__PSP__)
    // SDL2's PSP video driver exposes the physical 480x272 display. The game
    // continues drawing to its original 640x480 software surface.
    window_.reset(SDL_ErrWrap(SDL_CreateWindow(
        "Blip'n Blop", 0, 0, 480, 272, SDL_WINDOW_SHOWN)));
#else
    const Uint32 windowFlags = SDL_WINDOW_SHOWN |
        (fullscreen ? SDL_WINDOW_FULLSCREEN : 0);
    window_.reset(SDL_ErrWrap(SDL_CreateWindow(
        "Blip'n Blop", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
        x, y, windowFlags)));
#endif

    SDL_Renderer* renderer = SDL_CreateRenderer(
        window_.get(), -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) {
        // A number of SDL backends do not expose an accelerated renderer; keep
        // a software fallback for those environments.
        SDL_ClearError();
        renderer = SDL_CreateRenderer(window_.get(), -1, SDL_RENDERER_SOFTWARE);
    }
    renderer_.reset(SDL_ErrWrap(renderer));
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

#if defined(__PSP__)
    SDL_RenderSetLogicalSize(renderer_.get(), 480, 272);
    if (presentationSurface_) {
        SDL_FreeSurface(presentationSurface_);
    }
    // RGB565 is native to the PSP GE and cuts the scanout texture footprint
    // in half versus uploading a 32-bit 640x480 frame.
    presentationSurface_ = SDL_CreateRGBSurface(
        0, 480, 272, 16, 0xF800, 0x07E0, 0x001F, 0);
    if (!presentationSurface_) {
        throw std::runtime_error(std::string("Can't create PSP presentation surface: ") +
                                 SDL_GetError());
    }
#else
    SDL_RenderSetLogicalSize(renderer_.get(), 640, 480);
    if (presentationSurface_) {
        SDL_FreeSurface(presentationSurface_);
        presentationSurface_ = nullptr;
    }
#endif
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
    if (!renderer_ || !backSurface || !backSurface->Get()) {
        return;
    }

    SDL_Surface* frame = backSurface->Get();
#if defined(__PSP__)
    if (!presentationSurface_) {
        return;
    }
    SDL_FillRect(presentationSurface_, nullptr,
                 SDL_MapRGB(presentationSurface_->format, 0, 0, 0));
    // Preserve the game's 4:3 composition on the PSP's 16:9 panel. The active
    // 363x272 image is centered and the side bars are black.
    SDL_Rect destination;
    destination.x = 58;
    destination.y = 0;
    destination.w = 363;
    destination.h = 272;
    if (SDL_BlitScaled(frame, nullptr, presentationSurface_, &destination) != 0) {
        debug << "SDL_BlitScaled failed: " << SDL_GetError() << "\n";
        return;
    }
    frame = presentationSurface_;
#endif

    const Uint32 format = frame->format->format;
    if (!frameTexture_ || frameTextureWidth_ != frame->w ||
        frameTextureHeight_ != frame->h || frameTextureFormat_ != format) {
        if (frameTexture_) {
            SDL_DestroyTexture(frameTexture_);
        }
        frameTexture_ = SDL_ErrWrap(SDL_CreateTexture(
            renderer_.get(), format, SDL_TEXTUREACCESS_STREAMING,
            frame->w, frame->h));
        SDL_SetTextureBlendMode(frameTexture_, SDL_BLENDMODE_NONE);
        frameTextureWidth_ = frame->w;
        frameTextureHeight_ = frame->h;
        frameTextureFormat_ = format;
    }

    // Reuse one streaming texture instead of allocating a new GPU texture every
    // frame. This matters on the PSP-1000's small RAM/VRAM budget.
    if (SDL_UpdateTexture(frameTexture_, nullptr, frame->pixels, frame->pitch) != 0) {
        debug << "SDL_UpdateTexture failed: " << SDL_GetError() << "\n";
        return;
    }
    SDL_SetRenderDrawColor(renderer_.get(), 0, 0, 0, 255);
    SDL_RenderClear(renderer_.get());
    SDL_RenderCopy(renderer_.get(), frameTexture_, nullptr, nullptr);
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
    rect.x = r2.left;
    rect.y = r2.top;
    rect.w = r2.right - r2.left;
    rect.h = r2.bottom - r2.top;

    SDL_SetRenderDrawColor(renderer_.get(), r, g, b, 255);
    SDL_RenderDrawRect(renderer_.get(), &rect);
}
