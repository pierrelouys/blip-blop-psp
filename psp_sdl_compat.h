#pragma once

// Project-owned software-surface compatibility layer for the PSP build.
// This header intentionally includes no SDL headers and links no SDL objects.
// The SDL-shaped names let the legacy renderer be migrated incrementally while
// all pixel storage, blitting, BMP IO and timing are implemented locally.

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef int64_t Sint64;
typedef int32_t SDL_Keycode;

#define SDL_TRUE 1
#define SDL_FALSE 0
#define SDL_BIG_ENDIAN 4321
#define SDL_LIL_ENDIAN 1234
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define SDL_BYTEORDER SDL_BIG_ENDIAN
#else
#define SDL_BYTEORDER SDL_LIL_ENDIAN
#endif
#define SDL_BLENDMODE_NONE 0
#define SDL_BLENDMODE_BLEND 1
#define SDL_SCANCODE_MASK (1u << 30)

// SDL2 key symbols retain their key/scancode values so legacy key bindings and
// config files keep working on PSP. ASCII keys are their lowercase byte values.
#define SDLK_ESCAPE ((SDL_Keycode)(SDL_SCANCODE_MASK | 41))
#define SDLK_RETURN ((SDL_Keycode)13)
#define SDLK_PAUSE ((SDL_Keycode)(SDL_SCANCODE_MASK | 72))
#define SDLK_UP ((SDL_Keycode)(SDL_SCANCODE_MASK | 82))
#define SDLK_DOWN ((SDL_Keycode)(SDL_SCANCODE_MASK | 81))
#define SDLK_LEFT ((SDL_Keycode)(SDL_SCANCODE_MASK | 80))
#define SDLK_RIGHT ((SDL_Keycode)(SDL_SCANCODE_MASK | 79))
#define SDLK_LCTRL ((SDL_Keycode)(SDL_SCANCODE_MASK | 224))
#define SDLK_MENU ((SDL_Keycode)(SDL_SCANCODE_MASK | 118))
#define SDLK_SPACE ((SDL_Keycode)32)
#define SDLK_TAB ((SDL_Keycode)9)
#define SDLK_BACKSPACE ((SDL_Keycode)8)
#define SDLK_LSHIFT ((SDL_Keycode)(SDL_SCANCODE_MASK | 225))
#define SDLK_RSHIFT ((SDL_Keycode)(SDL_SCANCODE_MASK | 229))
#define SDLK_LALT ((SDL_Keycode)(SDL_SCANCODE_MASK | 226))
#define SDLK_RALT ((SDL_Keycode)(SDL_SCANCODE_MASK | 230))
#define SDLK_RCTRL ((SDL_Keycode)(SDL_SCANCODE_MASK | 228))
#define SDLK_CAPSLOCK ((SDL_Keycode)(SDL_SCANCODE_MASK | 57))
#define SDLK_NUMLOCKCLEAR ((SDL_Keycode)(SDL_SCANCODE_MASK | 83))
#define SDLK_SCROLLLOCK ((SDL_Keycode)(SDL_SCANCODE_MASK | 71))
#define SDLK_PAGEUP ((SDL_Keycode)(SDL_SCANCODE_MASK | 75))
#define SDLK_PAGEDOWN ((SDL_Keycode)(SDL_SCANCODE_MASK | 78))
#define SDLK_DELETE ((SDL_Keycode)(SDL_SCANCODE_MASK | 76))
#define SDLK_INSERT ((SDL_Keycode)(SDL_SCANCODE_MASK | 73))
#define SDLK_HOME ((SDL_Keycode)(SDL_SCANCODE_MASK | 74))
#define SDLK_END ((SDL_Keycode)(SDL_SCANCODE_MASK | 77))
#define SDLK_MINUS ((SDL_Keycode)'-')
#define SDLK_EQUALS ((SDL_Keycode)'=')
#define SDLK_COMMA ((SDL_Keycode)',')
#define SDLK_PERIOD ((SDL_Keycode)'.')
#define SDLK_SLASH ((SDL_Keycode)'/')
#define SDLK_SEMICOLON ((SDL_Keycode)';')
#define SDLK_QUOTE ((SDL_Keycode)'\'')
#define SDLK_BACKSLASH ((SDL_Keycode)'\\')
#define SDLK_LEFTBRACKET ((SDL_Keycode)'[')
#define SDLK_RIGHTBRACKET ((SDL_Keycode)']')
#define SDLK_EXCLAIM ((SDL_Keycode)'!')
#define SDLK_KP_ENTER ((SDL_Keycode)(SDL_SCANCODE_MASK | 88))
#define SDLK_KP_0 ((SDL_Keycode)(SDL_SCANCODE_MASK | 98))
#define SDLK_KP_1 ((SDL_Keycode)(SDL_SCANCODE_MASK | 89))
#define SDLK_KP_2 ((SDL_Keycode)(SDL_SCANCODE_MASK | 90))
#define SDLK_KP_3 ((SDL_Keycode)(SDL_SCANCODE_MASK | 91))
#define SDLK_KP_4 ((SDL_Keycode)(SDL_SCANCODE_MASK | 92))
#define SDLK_KP_5 ((SDL_Keycode)(SDL_SCANCODE_MASK | 93))
#define SDLK_KP_6 ((SDL_Keycode)(SDL_SCANCODE_MASK | 94))
#define SDLK_KP_7 ((SDL_Keycode)(SDL_SCANCODE_MASK | 95))
#define SDLK_KP_8 ((SDL_Keycode)(SDL_SCANCODE_MASK | 96))
#define SDLK_KP_9 ((SDL_Keycode)(SDL_SCANCODE_MASK | 97))
#define SDLK_KP_MULTIPLY ((SDL_Keycode)(SDL_SCANCODE_MASK | 85))
#define SDLK_KP_PLUS ((SDL_Keycode)(SDL_SCANCODE_MASK | 87))
#define SDLK_KP_DIVIDE ((SDL_Keycode)(SDL_SCANCODE_MASK | 84))
#define SDLK_KP_DECIMAL ((SDL_Keycode)(SDL_SCANCODE_MASK | 99))
#define SDLK_F1 ((SDL_Keycode)(SDL_SCANCODE_MASK | 58))
#define SDLK_F2 ((SDL_Keycode)(SDL_SCANCODE_MASK | 59))
#define SDLK_F3 ((SDL_Keycode)(SDL_SCANCODE_MASK | 60))
#define SDLK_F4 ((SDL_Keycode)(SDL_SCANCODE_MASK | 61))
#define SDLK_F5 ((SDL_Keycode)(SDL_SCANCODE_MASK | 62))
#define SDLK_F6 ((SDL_Keycode)(SDL_SCANCODE_MASK | 63))
#define SDLK_F7 ((SDL_Keycode)(SDL_SCANCODE_MASK | 64))
#define SDLK_F8 ((SDL_Keycode)(SDL_SCANCODE_MASK | 65))
#define SDLK_F9 ((SDL_Keycode)(SDL_SCANCODE_MASK | 66))
#define SDLK_F10 ((SDL_Keycode)(SDL_SCANCODE_MASK | 67))
#define SDLK_F11 ((SDL_Keycode)(SDL_SCANCODE_MASK | 68))
#define SDLK_F12 ((SDL_Keycode)(SDL_SCANCODE_MASK | 69))
#define SDLK_F13 ((SDL_Keycode)(SDL_SCANCODE_MASK | 104))
#define SDLK_F14 ((SDL_Keycode)(SDL_SCANCODE_MASK | 105))
#define SDLK_F15 ((SDL_Keycode)(SDL_SCANCODE_MASK | 106))
#define SDLK_0 ((SDL_Keycode)'0')
#define SDLK_1 ((SDL_Keycode)'1')
#define SDLK_2 ((SDL_Keycode)'2')
#define SDLK_3 ((SDL_Keycode)'3')
#define SDLK_4 ((SDL_Keycode)'4')
#define SDLK_5 ((SDL_Keycode)'5')
#define SDLK_6 ((SDL_Keycode)'6')
#define SDLK_7 ((SDL_Keycode)'7')
#define SDLK_8 ((SDL_Keycode)'8')
#define SDLK_9 ((SDL_Keycode)'9')
#define SDLK_a ((SDL_Keycode)'a')
#define SDLK_b ((SDL_Keycode)'b')
#define SDLK_c ((SDL_Keycode)'c')
#define SDLK_d ((SDL_Keycode)'d')
#define SDLK_e ((SDL_Keycode)'e')
#define SDLK_f ((SDL_Keycode)'f')
#define SDLK_g ((SDL_Keycode)'g')
#define SDLK_h ((SDL_Keycode)'h')
#define SDLK_i ((SDL_Keycode)'i')
#define SDLK_j ((SDL_Keycode)'j')
#define SDLK_k ((SDL_Keycode)'k')
#define SDLK_l ((SDL_Keycode)'l')
#define SDLK_m ((SDL_Keycode)'m')
#define SDLK_n ((SDL_Keycode)'n')
#define SDLK_o ((SDL_Keycode)'o')
#define SDLK_p ((SDL_Keycode)'p')
#define SDLK_q ((SDL_Keycode)'q')
#define SDLK_r ((SDL_Keycode)'r')
#define SDLK_s ((SDL_Keycode)'s')
#define SDLK_t ((SDL_Keycode)'t')
#define SDLK_u ((SDL_Keycode)'u')
#define SDLK_v ((SDL_Keycode)'v')
#define SDLK_w ((SDL_Keycode)'w')
#define SDLK_x ((SDL_Keycode)'x')
#define SDLK_y ((SDL_Keycode)'y')
#define SDLK_z ((SDL_Keycode)'z')

typedef struct PSP_Color { Uint8 r, g, b, a; } SDL_Color;
typedef struct PSP_Rect { int x, y, w, h; } SDL_Rect;
typedef struct PSP_Palette { int ncolors; SDL_Color *colors; } PSP_Palette;
typedef struct PSP_PixelFormat {
    Uint32 format;
    Uint32 Rmask, Gmask, Bmask, Amask;
    Uint8 Rshift, Gshift, Bshift, Ashift;
    Uint8 Rloss, Gloss, Bloss, Aloss;
    Uint8 BitsPerPixel;
    Uint8 BytesPerPixel;
    PSP_Palette *palette;
} SDL_PixelFormat;
typedef struct PSP_Surface {
    Uint32 flags;
    SDL_PixelFormat *format;
    int w, h, pitch;
    void *pixels;
    Uint32 colorkey;
    int has_colorkey;
    Uint8 alpha_mod;
    int blend_mode;
    int locked;
    int owns_pixels;
} SDL_Surface;
typedef struct PSP_Joystick { int unused; } SDL_Joystick;
typedef struct PSP_Texture { int unused; } SDL_Texture;

SDL_Surface *PSP_CreateRGBSurface(Uint32 flags, int w, int h, int depth,
                                  Uint32 rmask, Uint32 gmask,
                                  Uint32 bmask, Uint32 amask);
void PSP_FreeSurface(SDL_Surface *surface);
int PSP_SetPaletteColors(PSP_Palette *palette, const SDL_Color *colors,
                         int firstcolor, int ncolors);
int PSP_SetSurfaceAlphaMod(SDL_Surface *surface, Uint8 alpha);
int PSP_SetSurfaceBlendMode(SDL_Surface *surface, int mode);
int PSP_SetColorKey(SDL_Surface *surface, int flag, Uint32 key);
int PSP_BlitSurface(SDL_Surface *src, const SDL_Rect *srcrect,
                    SDL_Surface *dst, SDL_Rect *dstrect);
int PSP_BlitScaled(SDL_Surface *src, const SDL_Rect *srcrect,
                   SDL_Surface *dst, SDL_Rect *dstrect);
int PSP_FillRect(SDL_Surface *dst, const SDL_Rect *rect, Uint32 color);
int PSP_LockSurface(SDL_Surface *surface);
void PSP_UnlockSurface(SDL_Surface *surface);
Uint32 PSP_MapRGB(const SDL_PixelFormat *format, Uint8 r, Uint8 g, Uint8 b);
Uint32 PSP_MapRGBA(const SDL_PixelFormat *format, Uint8 r, Uint8 g, Uint8 b, Uint8 a);
void PSP_GetRGB(Uint32 pixel, const SDL_PixelFormat *format, Uint8 *r, Uint8 *g, Uint8 *b);
void PSP_GetRGBA(Uint32 pixel, const SDL_PixelFormat *format, Uint8 *r, Uint8 *g, Uint8 *b, Uint8 *a);
SDL_Surface *PSP_LoadBMP(const char *filename);
int PSP_SaveBMP(SDL_Surface *surface, const char *filename);
const char *PSP_GetError(void);
const char *PSP_GetPixelFormatName(Uint32 format);
Uint32 PSP_GetTicks(void);
void PSP_Delay(Uint32 ms);

#ifdef __cplusplus
}
#endif

// Keep legacy call sites source-compatible but route each call to the project
// implementation above. No symbol from SDL2 is referenced by the PSP target.
#define SDL_CreateRGBSurface PSP_CreateRGBSurface
#define SDL_FreeSurface PSP_FreeSurface
#define SDL_SetPaletteColors PSP_SetPaletteColors
#define SDL_SetSurfaceAlphaMod PSP_SetSurfaceAlphaMod
#define SDL_SetSurfaceBlendMode PSP_SetSurfaceBlendMode
#define SDL_SetColorKey PSP_SetColorKey
#define SDL_BlitSurface PSP_BlitSurface
#define SDL_BlitScaled PSP_BlitScaled
#define SDL_FillRect PSP_FillRect
#define SDL_LockSurface PSP_LockSurface
#define SDL_UnlockSurface PSP_UnlockSurface
#define SDL_MapRGB PSP_MapRGB
#define SDL_MapRGBA PSP_MapRGBA
#define SDL_GetRGB PSP_GetRGB
#define SDL_GetRGBA PSP_GetRGBA
#define SDL_LoadBMP PSP_LoadBMP
#define SDL_SaveBMP PSP_SaveBMP
#define SDL_GetError PSP_GetError
#define SDL_GetPixelFormatName PSP_GetPixelFormatName
#define SDL_GetTicks PSP_GetTicks
#define SDL_Delay PSP_Delay
