#include "graphics.h"

#include "errors.h"

#include <string>

#ifdef BLIP_PSP
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

extern SDL::Surface* backSurface;

Graphics::~Graphics() {
    if (frameTexture_) {
        SDL_DestroyTexture(frameTexture_);
        frameTexture_ = nullptr;
    }
    for (int i = 0; i < 6; ++i) {
        if (frameTiles_[i]) {
            SDL_DestroyTexture(frameTiles_[i]);
            frameTiles_[i] = nullptr;
        }
    }
    renderer_.reset();
    window_.reset();
    SDL_Quit();
}

#ifdef BLIP_PSP
namespace {
// Diagnostic only: repeat the same native file-open that succeeds before
// SDL startup. The last printed stage distinguishes an SDL subsystem that
// changes PSP file-I/O behavior from a later game-loading problem.
void pspProbeFileOpenAfterSDL(const char* stage) {
    debug << "\nSDL FILEIO PROBE " << stage << ": before open(data/bb.scr)\n";
    errno = 0;
    const int fd = ::open("data/bb.scr", O_RDONLY);
    const int savedErrno = errno;
    debug << "SDL FILEIO PROBE " << stage << ": open returned fd=" << fd
          << " errno=" << savedErrno << "\n";
    if (fd >= 0) {
        const int closeResult = ::close(fd);
        debug << "SDL FILEIO PROBE " << stage << ": close returned="
              << closeResult << "\n";
    }
}
}
#endif

void Graphics::Init() {
#ifdef BLIP_PSP
    // Probe SDL's independently initializable subsystems before VIDEO.
    // SDL_INIT_VIDEO can also initialize dependencies, including event/timer
    // infrastructure, and the PSP SDL video backend starts its input thread.
    debug << "Graphics::Init: before SDL_Init(0)\n";
    if (SDL_Init(0) < 0) {
        throw std::runtime_error(std::string("Can't initialize SDL: ") +
                                 SDL_GetError());
    }
    debug << "Graphics::Init: SDL_Init(0) returned\n";
    pspProbeFileOpenAfterSDL("after SDL_Init(0), no subsystems");

    struct SubsystemProbe {
        Uint32 flag;
        const char* name;
    };
    // The previous run showed file open stops immediately after TIMER
    // initialization returns. SDL2's timer subsystem starts its SDLTimer
    // worker thread, so omit TIMER here to see whether the game can continue
    // through the other subsystems and reach normal initialization.
    // This game uses SDL_GetTicks/SDL_Delay but contains no SDL_AddTimer call.
    debug << "Graphics::Init: intentionally skipping SDL_INIT_TIMER for this test\n";
    // The last hardware run could open/close data/bb.scr after the other
    // tested subsystems, but the probe immediately after JOYSTICK init did
    // not return. Skip only the explicit JOYSTICK initialization here.
    // Keep GAMECONTROLLER enabled, since its previous probe completed.
    // input.cpp is instrumented separately below in case SDL initializes
    // joystick support on demand later in Input::open().
    const SubsystemProbe subsystems[] = {
        {SDL_INIT_EVENTS, "EVENTS"},
        {SDL_INIT_AUDIO, "AUDIO"},
        {SDL_INIT_GAMECONTROLLER, "GAMECONTROLLER"},
    };
    for (const SubsystemProbe& subsystem : subsystems) {
        debug << "Graphics::Init: before SDL_InitSubSystem(" << subsystem.name
              << ")\n";
        const int result = SDL_InitSubSystem(subsystem.flag);
        debug << "Graphics::Init: SDL_InitSubSystem(" << subsystem.name
              << ") returned " << result << "\n";
        if (result < 0) {
            throw std::runtime_error(std::string("Can't initialize SDL ") +
                                     subsystem.name + ": " + SDL_GetError());
        }
        const std::string stage = std::string("after ") + subsystem.name;
        pspProbeFileOpenAfterSDL(stage.c_str());
    }

    debug << "Graphics::Init: before SDL_InitSubSystem(VIDEO)\n";
    const int videoResult = SDL_InitSubSystem(SDL_INIT_VIDEO);
    debug << "Graphics::Init: SDL_InitSubSystem(VIDEO) returned "
          << videoResult << "\n";
    if (videoResult < 0) {
        throw std::runtime_error(std::string("Can't initialize SDL VIDEO: ") +
                                 SDL_GetError());
    }

    // The previous diagnostic stopped at the post-VIDEO open. Test whether
    // file I/O recovers when VIDEO is shut down (which also stops the PSP
    // backend's input polling thread). Then restore VIDEO for normal startup.
    debug << "Graphics::Init: before SDL_QuitSubSystem(VIDEO) control test\n";
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    debug << "Graphics::Init: SDL_QuitSubSystem(VIDEO) returned\n";
    pspProbeFileOpenAfterSDL("after VIDEO quit (control test)");

    debug << "Graphics::Init: before restoring SDL VIDEO\n";
    const int videoRestoreResult = SDL_InitSubSystem(SDL_INIT_VIDEO);
    debug << "Graphics::Init: restoring SDL VIDEO returned "
          << videoRestoreResult << "\n";
    if (videoRestoreResult < 0) {
        throw std::runtime_error(std::string("Can't restore SDL VIDEO: ") +
                                 SDL_GetError());
    }
#else
    if (SDL_Init(SDL_INIT_EVERYTHING) == -1) {
        throw std::runtime_error(std::string("Can't initialize SDL: ") +
                                 SDL_GetError());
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
    const int displayWidth = 480;
    const int displayHeight = 272;
    fullscreen_ = true;
    const Uint32 windowFlags = 0; // SDL PSP uses a single full-screen display.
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
    for (int i = 0; i < 6; ++i) {
        if (frameTiles_[i]) {
            SDL_DestroyTexture(frameTiles_[i]);
            frameTiles_[i] = nullptr;
        }
    }
    streamingTextureFailed_ = false;
    renderer_.reset();
    window_.reset(SDL_ErrWrap(SDL_CreateWindow(
        "Blip&Blop", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
        displayWidth, displayHeight, windowFlags)));

    // SDL's PSP renderer backend varies between SDK package revisions. Prefer
    // GE acceleration and vsync, but fall back rather than failing at startup.
    SDL_Renderer* renderer = SDL_CreateRenderer(
        window_.get(), -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer)
        renderer = SDL_CreateRenderer(window_.get(), -1, SDL_RENDERER_ACCELERATED);
    if (!renderer)
        renderer = SDL_CreateRenderer(window_.get(), -1, SDL_RENDERER_SOFTWARE);
    if (!renderer) {
        debug << "Graphics::SetGfxMode: all SDL renderer backends failed: "
              << SDL_GetError() << "\n";
    }
    renderer_.reset(SDL_ErrWrap(renderer));
    SDL_SetRenderDrawBlendMode(renderer_.get(), SDL_BLENDMODE_NONE);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_RendererInfo rendererInfo;
    if (SDL_GetRendererInfo(renderer_.get(), &rendererInfo) == 0) {
        debug << "Graphics::SetGfxMode: renderer="
              << (rendererInfo.name ? rendererInfo.name : "(unknown)")
              << ", texture formats=" << rendererInfo.num_texture_formats
              << "\n";
    }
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
    // The original game renders into 640x480, wider than a native PSP GE
    // texture. Upload fixed 256x256 chunks and composite them at 480x272.
    // Keeping tiles power-of-two also avoids backend-specific NPOT handling.
    const int tileSize = 256;
    const int columns = (frame->w + tileSize - 1) / tileSize;
    const int rows = (frame->h + tileSize - 1) / tileSize;
    if (columns * rows > 6) {
        debug << "Frame larger than PSP tile cache supports\n";
        return;
    }

    SDL_Rect source;
    SDL_Rect destination;
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < columns; ++col) {
            const int index = row * columns + col;
            const int srcX = col * tileSize;
            const int srcY = row * tileSize;
            const int tileW = (srcX + tileSize <= frame->w) ? tileSize : frame->w - srcX;
            const int tileH = (srcY + tileSize <= frame->h) ? tileSize : frame->h - srcY;
            if (!frameTiles_[index]) {
                frameTiles_[index] = SDL_CreateTexture(
                    renderer_.get(), frame->format->format,
                    SDL_TEXTUREACCESS_STREAMING, tileSize, tileSize);
                if (!frameTiles_[index]) {
                    debug << "Cannot create PSP frame tile: " << SDL_GetError() << "\n";
                    for (int i = 0; i < 6; ++i) {
                        if (frameTiles_[i]) {
                            SDL_DestroyTexture(frameTiles_[i]);
                            frameTiles_[i] = nullptr;
                        }
                    }
                    return;
                }
                SDL_SetTextureBlendMode(frameTiles_[index], SDL_BLENDMODE_NONE);
            }

            source.x = 0;
            source.y = 0;
            source.w = tileW;
            source.h = tileH;
            const Uint8* pixels = static_cast<const Uint8*>(frame->pixels) +
                                  srcY * frame->pitch +
                                  srcX * frame->format->BytesPerPixel;
            if (SDL_UpdateTexture(frameTiles_[index], &source, pixels, frame->pitch) != 0) {
                debug << "PSP frame tile upload failed: " << SDL_GetError() << "\n";
                return;
            }

            destination.x = srcX * 480 / frame->w;
            destination.y = srcY * 272 / frame->h;
            destination.w = (srcX + tileW) * 480 / frame->w - destination.x;
            destination.h = (srcY + tileH) * 272 / frame->h - destination.y;
            if (SDL_RenderCopy(renderer_.get(), frameTiles_[index], &source, &destination) != 0) {
                debug << "PSP frame tile draw failed: " << SDL_GetError() << "\n";
                return;
            }
        }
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
