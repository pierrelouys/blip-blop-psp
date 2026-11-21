#include "bb_diag.h"
#include "bb_perf.h"
#include "graphics.h"
#include "lgx_packer.h"

#include "errors.h"
#include "psp_render_scale.h"
#include "psp_system.h"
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
const int kPspViewportX = 60;
const int kPspViewportY = 1;
const int kPspViewportWidth = 360;
const int kPspViewportHeight = 270;
const int kPspGuBufferWidth = 512;
const int kPspTextureWidth = 512;
// The PSP has 2 MiB of embedded RAM. Split the 360x270 CPU-rendered frame
// into 256-row and 14-row textures so both textures and the double display
// buffers fit in VRAM; a single 512x512x32-bit texture would not.
const int kPspTopTextureHeight = 256;
const int kPspBottomTextureHeight = 16;
const unsigned int kPspListBytes = 256 * 1024;
const unsigned int kPspFramebufferBytes =
    kPspGuBufferWidth * kPspScreenHeight * sizeof(unsigned int);
// The CPU-rendered frame is 16-bit GU_PSM_5650 (see CreateSurface), so the VRAM
// texture pages are 2 bytes per pixel.
const unsigned int kPspTopTextureBytes =
    kPspTextureWidth * kPspTopTextureHeight * sizeof(unsigned short);
const unsigned int kPspDepthBytes =
    kPspGuBufferWidth * kPspScreenHeight * sizeof(unsigned short);

unsigned int* g_guList = 0;
unsigned short* g_guTextureTop = 0;
unsigned short* g_guTextureBottom = 0;
void* g_guFramebuffer0 = 0;
void* g_guFramebuffer1 = 0;
bool g_guInitialized = false;
bool g_guReady = false;
bool g_guDisplayEnabled = false;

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
                                         sizeof(unsigned short) +
                                     kPspDepthBytes;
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
    g_guTextureTop = reinterpret_cast<unsigned short*>(
        vram + 2 * kPspFramebufferBytes);
    g_guTextureBottom = reinterpret_cast<unsigned short*>(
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
    // 16-bit depth buffer after the texture pages. The game draws with depth
    // test off; only the Sony OSK dialog needs it.
    sceGuDepthBuffer(reinterpret_cast<void*>(2 * kPspFramebufferBytes +
                                             kPspTopTextureBytes +
                                             kPspTextureWidth * kPspBottomTextureHeight *
                                                 sizeof(unsigned short)),
                     kPspGuBufferWidth);
    sceGuDepthRange(0xc350, 0x2710);
    sceGuDepthFunc(GU_GEQUAL);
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

static void CopyTextureRows(unsigned short* texture, int textureHeight,
                            const SDL_Surface* frame, int firstSourceRow,
                            int rowCount) {
    // Write through the uncached alias of EDRAM (the same 0x40000000 trick the
    // SDK samples use for VRAM). Through the cached mapping every store first
    // fetched the line from slow VRAM; uncached sequential stores are combined
    // by the write buffer and need no cache write-back afterwards.
    unsigned short* const uncached = reinterpret_cast<unsigned short*>(
        reinterpret_cast<uintptr_t>(texture) | 0x40000000u);
    const unsigned char* sourceBase =
        static_cast<const unsigned char*>(frame->pixels);
    const std::size_t rowBytes =
        static_cast<std::size_t>(frame->w) * sizeof(unsigned short);
    const bool wordSized = (rowBytes & 3u) == 0;

    auto copyRow = [&](int destRow, const unsigned char* source) {
        unsigned short* destination = uncached + destRow * kPspTextureWidth;
        if (wordSized && (reinterpret_cast<uintptr_t>(source) & 3u) == 0) {
            const unsigned int* s = reinterpret_cast<const unsigned int*>(source);
            unsigned int* d = reinterpret_cast<unsigned int*>(destination);
            std::size_t words = rowBytes >> 2;
            for (; words >= 4; words -= 4) {
                d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
                d += 4; s += 4;
            }
            while (words--) *d++ = *s++;
        } else {
            std::memcpy(destination, source, rowBytes);
        }
        // Two texels of edge padding are enough: the quads sample with
        // GU_NEAREST at 1:1 and never read further right than the last column.
        const unsigned short edge = reinterpret_cast<const unsigned short*>(
            source)[frame->w - 1];
        destination[frame->w] = edge;
        if (frame->w + 1 < kPspTextureWidth) destination[frame->w + 1] = edge;
    };

    const unsigned char* lastSource = sourceBase;
    for (int row = 0; row < rowCount; ++row) {
        lastSource = sourceBase +
            static_cast<std::size_t>(firstSourceRow + row) * frame->pitch;
        copyRow(row, lastSource);
    }
    // One padding row below the copied rows (the bottom tile is 14 rows in a
    // 16-row texture), so nothing below the last row is ever stale.
    if (rowCount > 0 && rowCount < textureHeight)
        copyRow(rowCount, lastSource);
}

// The textured quads cover x 60..419, y 1..270 completely, so only the ring
// around them needs clearing each frame instead of the whole 512x272 buffer.
static void ClearScreenBorders() {
    struct Strip { int x, y, w, h; };
    const int viewportRight = kPspViewportX + kPspViewportWidth;
    const int viewportBottom = kPspViewportY + kPspViewportHeight;
    const Strip strips[4] = {
        {0, 0, kPspViewportX, kPspScreenHeight},
        {viewportRight, 0, kPspScreenWidth - viewportRight, kPspScreenHeight},
        {kPspViewportX, 0, kPspViewportWidth, kPspViewportY},
        {kPspViewportX, viewportBottom, kPspViewportWidth,
         kPspScreenHeight - viewportBottom},
    };
    for (int i = 0; i < 4; ++i) {
        if (strips[i].w <= 0 || strips[i].h <= 0) continue;
        sceGuScissor(strips[i].x, strips[i].y, strips[i].w, strips[i].h);
        sceGuClear(GU_COLOR_BUFFER_BIT);
    }
    sceGuScissor(0, 0, kPspScreenWidth, kPspScreenHeight);
}

static void DrawPspTexturedQuad(const void* texture, int textureHeight,
                                int sourceWidth, int sourceHeight,
                                float top, float bottom) {
    sceGuTexMode(GU_PSM_5650, 0, 0, 0);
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
        0.0f, 0.0f, static_cast<float>(kPspViewportX), top, 0.0f};
    vertices[1] = GuTextureVertex{
        static_cast<float>(sourceWidth), static_cast<float>(sourceHeight),
        static_cast<float>(kPspViewportX + kPspViewportWidth), bottom, 0.0f};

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
    PspOskPump();  // Sony OSK draws over the finished frame
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
    if (!g_guDisplayEnabled) {
        sceGuDisplay(GU_TRUE);
        g_guDisplayEnabled = true;
    }
}
} // namespace
#endif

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
    // Every PSP surface (back buffer, scroll cache, decoded images) is 16-bit in
    // the GE's native GU_PSM_5650 layout: red in the low 5 bits, blue in the
    // high 5. Using one format everywhere makes blits between them plain row
    // copies and lets the back buffer be uploaded as a 5650 texture unchanged.
    depth = 16;
    rmask = 0x001F;
    gmask = 0x07E0;
    bmask = 0xF800;
    amask = 0;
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
    // Zero is opaque black in every format.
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
    {
        // 16-bit LGX-decoded surfaces need the key built through the decoder's
        // own colour path, or the 5-5-5 images never match it.
        Uint32 key16 = 0;
        if (LGXpaker.keyPixel16(surf->Get()->format, rgb, &key16)) {
            SDL_SetColorKey(surf->Get(), SDL_TRUE, key16);
            return true;
        }
    }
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
        frame->format->BytesPerPixel != static_cast<int>(sizeof(unsigned short)) ||
        frame->pitch < frame->w * static_cast<int>(sizeof(unsigned short))) {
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

    // The CPU-side game renderer still composes the frame into an SDL surface.
    // GU presents that frame through VRAM textures in the existing centered
    // 360x270 PSP viewport, without SDL_Window/SDL_Renderer/SDL_Texture.
    const int topRows = frame->h < kPspTopTextureHeight
                            ? frame->h : kPspTopTextureHeight;
    const int bottomRows = frame->h - topRows;
    {
        BBPerfScope perfUpload(BBP_UPLOAD);
        CopyTextureRows(g_guTextureTop, kPspTopTextureHeight, frame, 0, topRows);
        if (bottomRows > 0) {
            if (bottomRows > kPspBottomTextureHeight) {
                BB_DiagPrintf("[BB-DIAG] GU flip frame too tall for VRAM texture split: h=%d\n",
                              frame->h);
                return;
            }
            CopyTextureRows(g_guTextureBottom, kPspBottomTextureHeight,
                            frame, topRows, bottomRows);
        }
        // The texture pages were written through the uncached alias; this call
        // also drains the write buffer before the GE samples them.
        sceKernelDcacheWritebackAll();
    }

    const float splitY = static_cast<float>(kPspViewportY) +
                         static_cast<float>(kPspViewportHeight) * topRows / frame->h;
    {
    BBPerfScope perfDraw(BBP_DRAW);
    sceGuStart(GU_DIRECT, g_guList);
    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuClearColor(0xff000000);
    sceGuDisable(GU_TEXTURE_2D);
    ClearScreenBorders();
    sceGuEnable(GU_TEXTURE_2D);
    DrawPspTexturedQuad(g_guTextureTop, kPspTopTextureHeight,
                        frame->w, topRows, static_cast<float>(kPspViewportY), splitY);
    if (bottomRows > 0) {
        DrawPspTexturedQuad(g_guTextureBottom, kPspBottomTextureHeight,
                            frame->w, bottomRows, splitY,
                            static_cast<float>(kPspViewportY + kPspViewportHeight));
    }
    if (PspOskActive()) {
        sceGuClearDepth(0);
        sceGuClear(GU_DEPTH_BUFFER_BIT);  // the OSK depth-tests against this buffer
    }
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    }
    PspOskPump();  // Sony OSK draws over the finished frame
    {
        BBPerfScope perfSleep(BBP_SLEEP);
        sceDisplayWaitVblankStart();
    }
    {
        BBPerfScope perfPresent(BBP_PRESENT);
        sceGuSwapBuffers();
        if (!g_guDisplayEnabled) {
            sceGuDisplay(GU_TRUE);
            g_guDisplayEnabled = true;
        }
    }
    BB_PerfFrame();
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

    int updateResult;
    {
        BBPerfScope perfUpload(BBP_UPLOAD);
        updateResult = SDL_UpdateTexture(g_frameTexture, NULL, frame->pixels, frame->pitch);
    }
    if (updateResult != 0) {
        static bool warnedUpdate = false;
        if (!warnedUpdate) {
            BB_DiagPrintf("[BB-DIAG] render.update failed: %s\n", SDL_GetError());
            fflush(stderr);
            warnedUpdate = true;
        }
        return;
    }
    int copyResult;
    {
        BBPerfScope perfDraw(BBP_DRAW);
        SDL_RenderClear(renderer_.get());
        copyResult = SDL_RenderCopy(renderer_.get(), g_frameTexture, NULL, NULL);
    }
    if (copyResult != 0) {
        static bool warnedCopy = false;
        if (!warnedCopy) {
            BB_DiagPrintf("[BB-DIAG] render.copy failed: %s\n", SDL_GetError());
            fflush(stderr);
            warnedCopy = true;
        }
        return;
    }
    {
        // Presentation is vsynced here, so the wait is part of the present call.
        BBPerfScope perfPresent(BBP_PRESENT);
        SDL_RenderPresent(renderer_.get());
    }
    BB_PerfFrame();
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
    rect.x = 60 + PSPScaleCoord(r2.left);
    rect.y = 1 + PSPScaleCoord(r2.top);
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
