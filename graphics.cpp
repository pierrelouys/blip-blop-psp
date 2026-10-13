#include "bb_diag.h"
#include "graphics.h"

#include "errors.h"
#include "psp_render_scale.h"
#include <stdio.h>

#if defined(__PSP__)
#include <pspkernel.h>
#include <pspgu.h>
#include <pspge.h>
#include <pspdisplay.h>
#include <psputils.h>
#include <malloc.h>
#include <cstring>
PSP_MODULE_INFO("BlipBlop", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
#else
static SDL_Texture* g_frameTexture = 0;
#endif

extern SDL::Surface* backSurface;

#if defined(__PSP__)
namespace {
const int kPspScreenWidth = 480;
const int kPspScreenHeight = 272;
const int kPspUiViewportX = 60;
const int kPspUiViewportY = 1;
const int kPspUiViewportWidth = 360;
const int kPspUiViewportHeight = 270;
const int kPspStageLogicalWidth = 853;
const int kPspLegacyLogicalWidth = 640;
const int kPspGuBufferWidth = 512;
const int kPspTextureWidth = 512;
// The PSP has 2 MiB of embedded RAM. Split the 480x272 CPU-rendered frame
// into 256-row and 16-row textures so both textures and the double display
// buffers fit in VRAM; a single 512x512x32-bit texture would not.
const int kPspTopTextureHeight = 256;
const int kPspBottomTextureHeight = 16;
const unsigned int kPspListBytes = 256 * 1024;
const unsigned int kPspFramebufferBytes =
    kPspGuBufferWidth * kPspScreenHeight * sizeof(unsigned int);
const unsigned int kPspTopTextureBytes =
    kPspTextureWidth * kPspTopTextureHeight * sizeof(unsigned int);

unsigned int* g_guList = 0;
unsigned int* g_guTextureTop = 0;
unsigned int* g_guTextureBottom = 0;
void* g_guFramebuffer0 = 0;
void* g_guFramebuffer1 = 0;
bool g_guInitialized = false;
bool g_guReady = false;
bool g_guDisplayEnabled = false;
bool g_pspStageViewEnabled = false;

struct GuTextureVertex {
    float u, v;
    float x, y, z;
};

static bool InitPspGu() {
    if (g_guReady) return true;

    // Display buffers and the two texture pages are carved out of EDRAM. This
    // keeps the texture source in fast VRAM instead of sampling main RAM.
    const unsigned int vramRequired = 2 * kPspFramebufferBytes +
                                     kPspTopTextureBytes +
                                     kPspTextureWidth * kPspBottomTextureHeight *
                                         sizeof(unsigned int);
    if (sceGeEdramGetSize() < vramRequired) {
        BB_DiagPrintf("[BB-DIAG] GU init failed: EDRAM size=%u, required=%u\n",
                      sceGeEdramGetSize(), vramRequired);
        return false;
    }
    unsigned char* vram = static_cast<unsigned char*>(sceGeEdramGetAddr());
    if (!vram) {
        BB_DiagPrintf("[BB-DIAG] GU init failed: no EDRAM base address\n");
        return false;
    }

    // IMPORTANT: sceGuDrawBuffer/sceGuDispBuffer take VRAM-relative offsets,
    // not CPU pointers. sceGuDisplay and sceGuSwapBuffers add the EDRAM base
    // address internally. Passing `vram` here adds that base twice and makes
    // the display fetch pixels from an invalid address (full-screen artifacts).
    g_guFramebuffer0 = reinterpret_cast<void*>(0u);
    g_guFramebuffer1 = reinterpret_cast<void*>(kPspFramebufferBytes);

    // Texture pointers use the opposite convention: sceGuTexImage expects the
    // GE-visible address, so keep these as absolute addresses in EDRAM.
    g_guTextureTop = reinterpret_cast<unsigned int*>(
        vram + 2 * kPspFramebufferBytes);
    g_guTextureBottom = reinterpret_cast<unsigned int*>(
        vram + 2 * kPspFramebufferBytes + kPspTopTextureBytes);

    g_guList = static_cast<unsigned int*>(memalign(16, kPspListBytes));
    if (!g_guList) {
        BB_DiagPrintf("[BB-DIAG] GU init failed: could not allocate display list\n");
        return false;
    }

    const int guResult = sceGuInit();
    if (guResult < 0) {
        BB_DiagPrintf("[BB-DIAG] sceGuInit failed: %d\n", guResult);
        free(g_guList);
        g_guList = 0;
        return false;
    }
    g_guInitialized = true;

    sceGuStart(GU_DIRECT, g_guList);
    sceGuDrawBuffer(GU_PSM_8888, g_guFramebuffer0, kPspGuBufferWidth);
    sceGuDispBuffer(kPspScreenWidth, kPspScreenHeight,
                    g_guFramebuffer1, kPspGuBufferWidth);
    sceGuOffset(2048 - (kPspScreenWidth / 2),
                2048 - (kPspScreenHeight / 2));
    sceGuViewport(2048, 2048, kPspScreenWidth, kPspScreenHeight);
    sceGuScissor(0, 0, kPspScreenWidth, kPspScreenHeight);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuClearColor(0xff000000);
    sceGuClear(GU_COLOR_BUFFER_BIT);
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    // Keep the display dark until the first complete game frame is swapped in.
    sceGuDisplay(GU_FALSE);

    g_guReady = true;
    return true;
}

static void CopyTextureRows(unsigned int* texture, int textureHeight,
                            const SDL_Surface* frame, int firstSourceRow,
                            int rowCount) {
    const unsigned int* sourceBase =
        static_cast<const unsigned int*>(frame->pixels);
    const int sourceStride = frame->pitch / static_cast<int>(sizeof(unsigned int));
    for (int row = 0; row < rowCount; ++row) {
        unsigned int* destination = texture + row * kPspTextureWidth;
        const unsigned int* source =
            sourceBase + (firstSourceRow + row) * sourceStride;
        std::memcpy(destination, source,
                    static_cast<std::size_t>(frame->w) * sizeof(unsigned int));
        const unsigned int edge = destination[frame->w - 1];
        for (int x = frame->w; x < kPspTextureWidth; ++x)
            destination[x] = edge;
    }
    // The bottom tile is 16 rows in a 16-row texture. If fewer rows are
    // requested, duplicate its last source row to avoid sampling stale RAM.
    for (int row = rowCount; row < textureHeight; ++row) {
        unsigned int* destination = texture + row * kPspTextureWidth;
        const unsigned int* previous = destination - kPspTextureWidth;
        std::memcpy(destination, previous,
                    kPspTextureWidth * sizeof(unsigned int));
    }
}

static void DrawPspTexturedQuad(const void* texture, int textureHeight,
                                int sourceWidth, int sourceHeight,
                                float left, float right,
                                float top, float bottom) {
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, kPspTextureWidth, textureHeight,
                  kPspTextureWidth, texture);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    // Put GE source vertices in GU-managed display-list memory. A local stack
    // array is not guaranteed to be cache-visible to the GE when the list runs.
    GuTextureVertex* vertices = static_cast<GuTextureVertex*>(
        sceGuGetMemory(2 * sizeof(GuTextureVertex)));
    if (!vertices) return;
    vertices[0] = GuTextureVertex{
        0.0f, 0.0f, left, top, 0.0f};
    vertices[1] = GuTextureVertex{
        static_cast<float>(sourceWidth), static_cast<float>(sourceHeight),
        right, bottom, 0.0f};

    // Vertices already contain PSP screen-space coordinates; without
    // GU_TRANSFORM_2D the GU interprets them as clip-space 3D coordinates and
    // the quad is clipped away, resulting in a black screen.
    sceGuDrawArray(GU_SPRITES,
                   GU_TEXTURE_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                   2, 0, vertices);
}

static void PspGuClear(unsigned int red, unsigned int green, unsigned int blue) {
    if (!g_guReady) return;
    const unsigned int guColor = 0xff000000u | (blue << 16) |
                                 (green << 8) | red;
    sceGuStart(GU_DIRECT, g_guList);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuClearColor(guColor);
    sceGuClear(GU_COLOR_BUFFER_BIT);
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
    if (!g_guDisplayEnabled) {
        sceGuDisplay(GU_TRUE);
        g_guDisplayEnabled = true;
    }
}
} // namespace
#endif

void SetPspStageViewEnabled(bool enabled) {
#if defined(__PSP__)
    if (g_pspStageViewEnabled && !enabled && backSurface && backSurface->Get()) {
        SDL_Surface* frame = backSurface->Get();
        if (frame->pixels && frame->format &&
            frame->format->BytesPerPixel == static_cast<int>(sizeof(unsigned int)) &&
            frame->w >= kPspScreenWidth && frame->h >= kPspScreenHeight) {
            // Preserve the old view centered on the stage for score cards and
            // loading transitions. memmove safely handles overlapping rows.
            const int sourceX = (kPspScreenWidth - kPspUiViewportWidth) / 2;
            const int sourceY = (kPspScreenHeight - kPspUiViewportHeight) / 2;
            const std::size_t rowBytes =
                static_cast<std::size_t>(kPspUiViewportWidth) * sizeof(unsigned int);
            unsigned char* pixels = static_cast<unsigned char*>(frame->pixels);
            for (int y = 0; y < kPspUiViewportHeight; ++y) {
                unsigned char* destination = pixels + y * frame->pitch;
                const unsigned char* source = pixels + (y + sourceY) * frame->pitch +
                                              sourceX * sizeof(unsigned int);
                std::memmove(destination, source, rowBytes);
            }
        }
    }
    g_pspStageViewEnabled = enabled;
#else
    (void)enabled;
#endif
}

bool IsPspStageViewEnabled() {
#if defined(__PSP__)
    return g_pspStageViewEnabled;
#else
    return false;
#endif
}

int GetActiveGameViewWidth() {
#if defined(__PSP__)
    return g_pspStageViewEnabled ? kPspStageLogicalWidth : kPspLegacyLogicalWidth;
#else
    return 640;
#endif
}

void Graphics::Init() {
#if defined(__PSP__)
    // Do not initialize SDL video on PSP: the screen and frame presentation
    // are exclusively managed by GU. SDL still supplies timers/events/audio.
    if (SDL_Init(SDL_INIT_TIMER | SDL_INIT_AUDIO | SDL_INIT_EVENTS) == -1) {
        throw std::runtime_error(std::string("Can't initialize SDL support services: ") +
                                 SDL_GetError());
    }
    if (!InitPspGu()) {
        SDL_Quit();
        throw std::runtime_error("Can't initialize PSP GU renderer");
    }
#else
    if (SDL_Init(SDL_INIT_EVERYTHING) == -1) {
        throw std::runtime_error(std::string("Can't initialize SDL") +
                                 SDL_GetError());
    }
#endif
}

Graphics::~Graphics() {
#if defined(__PSP__)
    if (g_guInitialized) {
        sceGuDisplay(GU_FALSE);
        sceGuTerm();
        g_guInitialized = false;
        g_guReady = false;
        g_guDisplayEnabled = false;
    }
    if (g_guList) {
        free(g_guList);
        g_guList = 0;
    }
    SDL_Quit();
#endif
}

void Graphics::ToggleFullscreen() {
#if defined(__PSP__)
    // The PSP has one fixed physical display mode.
    fullscreen_ = true;
#else
    SetGfxMode(x_, y_, d_, !fullscreen_);
#endif
}

void Graphics::SetGfxMode(int x, int y, int d, bool fullscreen) {
    x_ = x;
    y_ = y;
    d_ = d;
    fullscreen_ = fullscreen;
#if defined(__PSP__)
    // GU owns the PSP display; no SDL_Window, SDL_Renderer or SDL_Texture is
    // created on this platform.
    (void)fullscreen;
#else
    if (g_frameTexture) {
        SDL_DestroyTexture(g_frameTexture);
        g_frameTexture = 0;
    }
    window_.reset(SDL_ErrWrap(SDL_CreateWindow(
        "Blip&Blop", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        x, y, SDL_WINDOW_SHOWN | (fullscreen * SDL_WINDOW_FULLSCREEN))));

    renderer_.reset(SDL_ErrWrap(SDL_CreateRenderer(
        window_.get(),
        -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC)));
#endif
}

SDL::Surface* Graphics::CreatePrimary() {
    /**/
    debug << "CreatePrimary() - Creating 640x480 desktop / PSP 480x272 render surface"
          << "\n";
#if defined(__PSP__)
    return CreateSurface(480, 272, 0);
#else
    return CreateSurface(640, 480, 0);
#endif
    // return 0;
}

SDL::Surface* Graphics::CreatePrimary(SDL::Surface*& back) {
    debug << "Graphics::CreatePrimary(SDL::Surface * & back) - Creating render surface"
          << "\n";
#if defined(__PSP__)
    SDL::Surface* tmp = CreateSurface(480, 272);
#else
    SDL::Surface* tmp = CreateSurface(640, 480);
#endif
    if (!tmp) {
        back = 0;
        return 0;
    }
#if defined(__PSP__)
    back = CreateSurface(480, 272);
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
    // Keep the PSP primary/back buffers in 32-bit format for GU texture input.
    // Decoded/off-screen surfaces can use RGB565 to save RAM.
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
#if defined(__PSP__)
    if (!g_guReady || !backSurface || !backSurface->Get()) {
        static bool warned = false;
        if (!warned) {
            BB_DiagPrintf("[BB-DIAG] GU flip missing renderer/backSurface\n");
            fflush(stderr);
            warned = true;
        }
        return;
    }

    SDL_Surface* frame = backSurface->Get();
    if (!frame->format || !frame->pixels || frame->w <= 0 || frame->h <= 0 ||
        frame->w > kPspTextureWidth || frame->h > 272 ||
        frame->format->BytesPerPixel != static_cast<int>(sizeof(unsigned int)) ||
        frame->pitch < frame->w * static_cast<int>(sizeof(unsigned int))) {
        static bool warned = false;
        if (!warned) {
            BB_DiagPrintf("[BB-DIAG] GU flip unsupported frame dimensions/format: %dx%d pitch=%d bpp=%d\n",
                          frame->w, frame->h, frame->pitch,
                          frame->format ? frame->format->BytesPerPixel : 0);
            fflush(stderr);
            warned = true;
        }
        return;
    }

    // Software rendering keeps the legacy 9/16 pixel scale. Stages sample all
    // 480x272 pixels; menus, loading screens and cinematics sample the old
    // 360x270 surface area and center it, with no stretch or resampling.
    const int viewportX = g_pspStageViewEnabled ? 0 : kPspUiViewportX;
    const int viewportY = g_pspStageViewEnabled ? 0 : kPspUiViewportY;
    const int viewportWidth = g_pspStageViewEnabled ? kPspScreenWidth
                                                     : kPspUiViewportWidth;
    const int viewportHeight = g_pspStageViewEnabled ? kPspScreenHeight
                                                      : kPspUiViewportHeight;
    const int topRows = viewportHeight < kPspTopTextureHeight
                            ? viewportHeight : kPspTopTextureHeight;
    const int bottomRows = viewportHeight - topRows;

    // The textures are split only to fit inside the PSP's 2 MiB EDRAM budget.
    // Upload every source row, but sample only the legacy crop when not in a stage.
    CopyTextureRows(g_guTextureTop, kPspTopTextureHeight, frame, 0,
                    kPspTopTextureHeight);
    CopyTextureRows(g_guTextureBottom, kPspBottomTextureHeight, frame,
                    kPspTopTextureHeight, kPspBottomTextureHeight);
    sceKernelDcacheWritebackAll();

    const float splitY = static_cast<float>(viewportY + topRows);
    sceGuStart(GU_DIRECT, g_guList);
    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuClearColor(0xff000000);
    sceGuClear(GU_COLOR_BUFFER_BIT);
    sceGuEnable(GU_TEXTURE_2D);
    DrawPspTexturedQuad(g_guTextureTop, kPspTopTextureHeight,
                        viewportWidth, topRows,
                        static_cast<float>(viewportX),
                        static_cast<float>(viewportX + viewportWidth),
                        static_cast<float>(viewportY), splitY);
    if (bottomRows > 0) {
        DrawPspTexturedQuad(g_guTextureBottom, kPspBottomTextureHeight,
                            viewportWidth, bottomRows,
                            static_cast<float>(viewportX),
                            static_cast<float>(viewportX + viewportWidth),
                            splitY,
                            static_cast<float>(viewportY + viewportHeight));
    }
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
    if (!g_guDisplayEnabled) {
        sceGuDisplay(GU_TRUE);
        g_guDisplayEnabled = true;
    }
#else
    if (!renderer_ || !backSurface || !backSurface->Get()) {
        static bool warned = false;
        if (!warned) {
            BB_DiagPrintf("[BB-DIAG] render.flip missing renderer/backSurface\n");
            fflush(stderr);
            warned = true;
        }
        return;
    }

    SDL_Surface* frame = backSurface->Get();
    if (!frame->format || !frame->pixels || frame->w <= 0 || frame->h <= 0) {
        BB_DiagPrintf("[BB-DIAG] render.flip invalid frame surface\n");
        fflush(stderr);
        return;
    }

    if (!g_frameTexture) {
        BB_DiagPrintf(
                "[BB-DIAG] render.texture create begin frame=%dx%d format=%s pitch=%d\n",
                frame->w, frame->h,
                SDL_GetPixelFormatName(frame->format->format), frame->pitch);
        fflush(stderr);
        g_frameTexture = SDL_CreateTexture(renderer_.get(), frame->format->format,
                                           SDL_TEXTUREACCESS_STREAMING,
                                           frame->w, frame->h);
        BB_DiagPrintf("[BB-DIAG] render.texture create result=%p error='%s'\n",
                (void*)g_frameTexture, SDL_GetError());
        fflush(stderr);
    }
    if (!g_frameTexture) return;

    if (SDL_UpdateTexture(g_frameTexture, NULL, frame->pixels, frame->pitch) != 0) {
        static bool warnedUpdate = false;
        if (!warnedUpdate) {
            BB_DiagPrintf("[BB-DIAG] render.update failed: %s\n", SDL_GetError());
            fflush(stderr);
            warnedUpdate = true;
        }
        return;
    }
    SDL_RenderClear(renderer_.get());
    if (SDL_RenderCopy(renderer_.get(), g_frameTexture, NULL, NULL) != 0) {
        static bool warnedCopy = false;
        if (!warnedCopy) {
            BB_DiagPrintf("[BB-DIAG] render.copy failed: %s\n", SDL_GetError());
            fflush(stderr);
            warnedCopy = true;
        }
        return;
    }
    SDL_RenderPresent(renderer_.get());
#endif
}

void Graphics::FlipV() {
    Flip();
    // SDL_RenderPresent(renderer);
}

void Graphics::Clear(int r, int g, int b) {
#if defined(__PSP__)
    PspGuClear(static_cast<unsigned int>(r), static_cast<unsigned int>(g),
               static_cast<unsigned int>(b));
#else
    SDL_SetRenderDrawColor(renderer_.get(), r, g, b, 255);
    SDL_RenderClear(renderer_.get());
    SDL_RenderPresent(renderer_.get());
#endif
}

void Graphics::Clear(int c) {
    int r = (c >> 16) & 0xFF;
    int g = (c >> 8) & 0xFF;
    int b = (c >> 0) & 0xFF;
#if defined(__PSP__)
    PspGuClear(static_cast<unsigned int>(r), static_cast<unsigned int>(g),
               static_cast<unsigned int>(b));
#else
    SDL_SetRenderDrawColor(renderer_.get(), r, g, b, 255);
    SDL_RenderClear(renderer_.get());
    SDL_RenderPresent(renderer_.get());
#endif
}

void Graphics::Clear(RenderRect r2) {
    int r = (r2.dwFillColor >> 16) & 0xFF;
    int g = (r2.dwFillColor >> 8) & 0xFF;
    int b = (r2.dwFillColor >> 0) & 0xFF;

    SDL_Rect rect;
#if defined(__PSP__)
    // Keep the legacy physical-screen coordinates for this diagnostic outline.
    rect.x = (g_pspStageViewEnabled ? 0 : kPspUiViewportX) +
             PSPScaleCoord(r2.left);
    rect.y = (g_pspStageViewEnabled ? 0 : kPspUiViewportY) +
             PSPScaleCoord(r2.top);
    rect.w = PSPScaleCoord(r2.right) - PSPScaleCoord(r2.left);
    rect.h = PSPScaleCoord(r2.bottom) - PSPScaleCoord(r2.top);
    if (!g_guReady || rect.w <= 0 || rect.h <= 0) return;

    struct GuColorVertex {
        unsigned int color;
        float x, y, z;
    };
    const unsigned int color = 0xff000000u |
                               (static_cast<unsigned int>(b) << 16) |
                               (static_cast<unsigned int>(g) << 8) |
                               static_cast<unsigned int>(r);
    const float left = static_cast<float>(rect.x);
    const float top = static_cast<float>(rect.y);
    const float right = static_cast<float>(rect.x + rect.w);
    const float bottom = static_cast<float>(rect.y + rect.h);
    const GuColorVertex vertices[8] = {
        {color, left, top, 0.0f}, {color, right, top, 0.0f},
        {color, right, top, 0.0f}, {color, right, bottom, 0.0f},
        {color, right, bottom, 0.0f}, {color, left, bottom, 0.0f},
        {color, left, bottom, 0.0f}, {color, left, top, 0.0f}
    };
    sceGuStart(GU_DIRECT, g_guList);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF,
                   8, 0, vertices);
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
#else
    rect.x = r2.left;
    rect.y = r2.top;
    rect.w = r2.right - r2.left;
    rect.h = r2.bottom - r2.top;
    SDL_SetRenderDrawColor(renderer_.get(), r, g, b, 255);
    SDL_RenderDrawRect(renderer_.get(), &rect);
#endif
}
