#include "graphics.h"

#include "errors.h"

extern SDL::Surface* backSurface;

Graphics::~Graphics() {
    debug << "Graphics::~Graphics: enter\n";
    for (int i = 0; i < 6; ++i) {
        if (frameTiles_[i]) SDL_DestroyTexture(frameTiles_[i]);
        frameTiles_[i] = nullptr;
    }
    if (frameTexture_) SDL_DestroyTexture(frameTexture_);
    frameTexture_ = nullptr;
    renderer_.reset();
    window_.reset();
    debug << "Graphics::~Graphics: resources released; SDL_Quit next\n";
    SDL_Quit();
    debug << "Graphics::~Graphics: done\n";
}

void Graphics::Init() {
    debug << "Graphics::Init: enter\n";
#ifdef BLIP_PSP
    const Uint32 wanted = SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER |
                          SDL_INIT_EVENTS | SDL_INIT_JOYSTICK;
#else
    const Uint32 wanted = SDL_INIT_EVERYTHING;
#endif
    debug << "Graphics::Init: SDL_Init flags=" << wanted << " before call\n";
    const int initResult = SDL_Init(wanted);
    debug << "Graphics::Init: SDL_Init returned " << initResult
          << ", error=\"" << SDL_GetError() << "\"\n";
    if (initResult == -1) {
        throw std::runtime_error(std::string("Can't initialize SDL: ") + SDL_GetError());
    }
    debug << "Graphics::Init: video driver="
          << (SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "(none)")
          << ", audio driver="
          << (SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "(none)")
          << "\nGraphics::Init: exit\n";
}

void Graphics::ToggleFullscreen() {
#ifdef BLIP_PSP
    debug << "Graphics::ToggleFullscreen ignored on PSP\n";
#else
    SetGfxMode(x_, y_, d_, !fullscreen_);
#endif
}

void Graphics::SetGfxMode(int x, int y, int d, bool fullscreen) {
    debug << "Graphics::SetGfxMode: enter requested=" << x << "x" << y
          << " depth=" << d << " fullscreen=" << fullscreen << "\n";
    x_ = x; y_ = y; d_ = d;
#ifdef BLIP_PSP
    const int displayWidth = 480, displayHeight = 272;
    const Uint32 windowFlags = 0;
    fullscreen_ = true;
#else
    const int displayWidth = x, displayHeight = y;
    const Uint32 windowFlags = SDL_WINDOW_SHOWN |
        (fullscreen ? SDL_WINDOW_FULLSCREEN : 0);
    fullscreen_ = fullscreen;
#endif
    if (frameTexture_) { SDL_DestroyTexture(frameTexture_); frameTexture_ = nullptr; }
    for (int i = 0; i < 6; ++i) {
        if (frameTiles_[i]) SDL_DestroyTexture(frameTiles_[i]);
        frameTiles_[i] = nullptr;
    }
    streamingTextureFailed_ = false;
    flipCount_ = 0;
    renderer_.reset();
    window_.reset();

    debug << "Graphics::SetGfxMode: before SDL_CreateWindow " << displayWidth
          << "x" << displayHeight << " flags=" << windowFlags << "\n";
    SDL_Window* createdWindow = SDL_CreateWindow("Blip&Blop",
        SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
        displayWidth, displayHeight, windowFlags);
    debug << "Graphics::SetGfxMode: SDL_CreateWindow="
          << (createdWindow ? "ok" : "NULL") << ", error=\""
          << SDL_GetError() << "\"\n";
    window_.reset(SDL_ErrWrap(createdWindow));

    debug << "Graphics::SetGfxMode: before accelerated+vsync SDL_CreateRenderer\n";
    SDL_Renderer* renderer = SDL_CreateRenderer(window_.get(), -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    debug << "Graphics::SetGfxMode: accelerated+vsync renderer="
          << (renderer ? "ok" : "NULL") << ", error=\"" << SDL_GetError() << "\"\n";
    if (!renderer) {
        debug << "Graphics::SetGfxMode: trying accelerated renderer\n";
        renderer = SDL_CreateRenderer(window_.get(), -1, SDL_RENDERER_ACCELERATED);
        debug << "Graphics::SetGfxMode: accelerated renderer="
              << (renderer ? "ok" : "NULL") << ", error=\"" << SDL_GetError() << "\"\n";
    }
    if (!renderer) {
        debug << "Graphics::SetGfxMode: trying software renderer\n";
        renderer = SDL_CreateRenderer(window_.get(), -1, SDL_RENDERER_SOFTWARE);
        debug << "Graphics::SetGfxMode: software renderer="
              << (renderer ? "ok" : "NULL") << ", error=\"" << SDL_GetError() << "\"\n";
    }
    renderer_.reset(SDL_ErrWrap(renderer));
    SDL_SetRenderDrawBlendMode(renderer_.get(), SDL_BLENDMODE_NONE);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_RendererInfo info;
    if (SDL_GetRendererInfo(renderer_.get(), &info) == 0) {
        debug << "Graphics::SetGfxMode: renderer name="
              << (info.name ? info.name : "(unknown)") << " maxTexture="
              << info.max_texture_width << "x" << info.max_texture_height
              << " formats=" << info.num_texture_formats << "\n";
    } else {
        debug << "Graphics::SetGfxMode: SDL_GetRendererInfo failed: " << SDL_GetError() << "\n";
    }
    debug << "Graphics::SetGfxMode: exit\n";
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
    debug << "Graphics::CreateSurface: SDL_CreateRGBSurface " << x << "x" << y << " bpp=32 before\n";
    SDL_Surface* surf = SDL_CreateRGBSurface(0, x, y, 32, rmask, gmask, bmask, amask);
    if (!surf) {
        debug << "Graphics::CreateSurface: FAILED " << x << "x" << y << ": " << SDL_GetError() << "\n";
        return nullptr;
    }
    debug << "Graphics::CreateSurface: OK pitch=" << surf->pitch << " format="
          << SDL_GetPixelFormatName(surf->format->format) << " bytesPerPixel="
          << static_cast<int>(surf->format->BytesPerPixel) << "\n";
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
    debug << "Graphics::CreateSDLSurface: SDL_CreateRGBSurface " << x << "x" << y << " before\n";
    SDL_Surface* surf = SDL_CreateRGBSurface(0, x, y, 32, rmask, gmask, bmask, amask);
    debug << "Graphics::CreateSDLSurface: result=" << (surf ? "ok" : "NULL")
          << ", error=\"" << SDL_GetError() << "\"\n";
    return surf;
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
    ++flipCount_;
    const bool traceFrame = flipCount_ <= 10 || (flipCount_ % 120 == 0);
    if (traceFrame) debug << "Graphics::Flip[" << flipCount_ << "]: enter\n";
    if (!renderer_) {
        if (traceFrame) debug << "Graphics::Flip: no renderer\n";
        return;
    }
    if (!backSurface || !backSurface->Get()) {
        if (traceFrame) debug << "Graphics::Flip: no backSurface\n";
        return;
    }
    SDL_Surface* frame = backSurface->Get();
    if (traceFrame) debug << "Graphics::Flip: source=" << frame->w << "x" << frame->h
                          << " pitch=" << frame->pitch << " format="
                          << SDL_GetPixelFormatName(frame->format->format) << "\n";
#ifdef BLIP_PSP
    const int tileSize = 256;
    const int columns = (frame->w + tileSize - 1) / tileSize;
    const int rows = (frame->h + tileSize - 1) / tileSize;
    if (columns * rows > 6) {
        debug << "Graphics::Flip: frame needs " << columns * rows << " tiles; max=6\n";
        return;
    }
    SDL_RenderClear(renderer_.get());
    SDL_Rect source, destination;
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < columns; ++col) {
            const int index = row * columns + col;
            const int srcX = col * tileSize, srcY = row * tileSize;
            const int tileW = (srcX + tileSize <= frame->w) ? tileSize : frame->w - srcX;
            const int tileH = (srcY + tileSize <= frame->h) ? tileSize : frame->h - srcY;
            if (!frameTiles_[index]) {
                if (traceFrame) debug << "Graphics::Flip: create tile " << index << " before\n";
                frameTiles_[index] = SDL_CreateTexture(renderer_.get(), frame->format->format,
                    SDL_TEXTUREACCESS_STREAMING, tileSize, tileSize);
                if (!frameTiles_[index]) {
                    debug << "Graphics::Flip: SDL_CreateTexture tile " << index << " failed: " << SDL_GetError() << "\n";
                    return;
                }
                SDL_SetTextureBlendMode(frameTiles_[index], SDL_BLENDMODE_NONE);
                if (traceFrame) debug << "Graphics::Flip: create tile " << index << " OK\n";
            }
            source.x = 0; source.y = 0; source.w = tileW; source.h = tileH;
            const Uint8* pixels = static_cast<const Uint8*>(frame->pixels) +
                srcY * frame->pitch + srcX * frame->format->BytesPerPixel;
            if (traceFrame) debug << "Graphics::Flip: update tile " << index << " " << tileW << "x" << tileH << " before\n";
            if (SDL_UpdateTexture(frameTiles_[index], &source, pixels, frame->pitch) != 0) {
                debug << "Graphics::Flip: SDL_UpdateTexture tile " << index << " failed: " << SDL_GetError() << "\n";
                return;
            }
            destination.x = srcX * 480 / frame->w;
            destination.y = srcY * 272 / frame->h;
            destination.w = (srcX + tileW) * 480 / frame->w - destination.x;
            destination.h = (srcY + tileH) * 272 / frame->h - destination.y;
            if (traceFrame) debug << "Graphics::Flip: RenderCopy tile " << index << " before dest="
                                  << destination.x << "," << destination.y << " " << destination.w << "x" << destination.h << "\n";
            if (SDL_RenderCopy(renderer_.get(), frameTiles_[index], &source, &destination) != 0) {
                debug << "Graphics::Flip: SDL_RenderCopy tile " << index << " failed: " << SDL_GetError() << "\n";
                return;
            }
        }
    }
    if (traceFrame) debug << "Graphics::Flip: SDL_RenderPresent before\n";
    SDL_RenderPresent(renderer_.get());
    if (traceFrame) debug << "Graphics::Flip: SDL_RenderPresent done\n";
#else
    if (!frameTexture_ && !streamingTextureFailed_) {
        debug << "Graphics::Flip: create streaming texture " << frame->w << "x" << frame->h << " before\n";
        frameTexture_ = SDL_CreateTexture(renderer_.get(), frame->format->format,
            SDL_TEXTUREACCESS_STREAMING, frame->w, frame->h);
        debug << "Graphics::Flip: create streaming texture " << (frameTexture_ ? "OK" : "failed")
              << ", error=\\\"" << SDL_GetError() << "\\\"\n";
        if (!frameTexture_) streamingTextureFailed_ = true;
        else SDL_SetTextureBlendMode(frameTexture_, SDL_BLENDMODE_NONE);
    }
    SDL_RenderClear(renderer_.get());
    if (frameTexture_ && SDL_UpdateTexture(frameTexture_, NULL, frame->pixels, frame->pitch) == 0) {
        SDL_RenderCopy(renderer_.get(), frameTexture_, NULL, NULL);
    } else {
        debug << "Graphics::Flip: streaming upload failed: " << SDL_GetError() << "\n";
        if (frameTexture_) { SDL_DestroyTexture(frameTexture_); frameTexture_ = nullptr; }
        streamingTextureFailed_ = true;
        SDL_Texture* fallback = SDL_CreateTextureFromSurface(renderer_.get(), frame);
        debug << "Graphics::Flip: fallback texture=" << (fallback ? "OK" : "failed")
              << ", error=\\\"" << SDL_GetError() << "\\\"\n";
        if (fallback) { SDL_RenderCopy(renderer_.get(), fallback, NULL, NULL); SDL_DestroyTexture(fallback); }
    }
    SDL_RenderPresent(renderer_.get());
    if (traceFrame) debug << "Graphics::Flip: present done\n";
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
