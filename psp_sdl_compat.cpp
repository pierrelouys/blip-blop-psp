#include "psp_sdl_compat.h"

#include <pspkernel.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

namespace {
char g_lastError[160] = "no error";

void SetError(const char *s) {
    std::snprintf(g_lastError, sizeof(g_lastError), "%s", s ? s : "error");
}

Uint8 ShiftForMask(Uint32 mask) {
    if (!mask) return 0;
    Uint8 n = 0;
    while ((mask & 1u) == 0u) { mask >>= 1; ++n; }
    return n;
}
Uint8 LossForMask(Uint32 mask) {
    if (!mask) return 8;
    unsigned bits = 0;
    while (mask) { bits += mask & 1u; mask >>= 1; }
    return static_cast<Uint8>(bits >= 8 ? 0 : 8 - bits);
}
Uint8 ExpandComponent(Uint32 value, Uint32 mask, Uint8 shift, Uint8 loss) {
    if (!mask) return 0;
    value = (value & mask) >> shift;
    if (loss) value <<= loss;
    if (loss) value |= value >> (8 - loss);
    return static_cast<Uint8>(value & 0xffu);
}
Uint32 PackComponent(Uint8 v, Uint32 mask, Uint8 shift, Uint8 loss) {
    if (!mask) return 0;
    return ((static_cast<Uint32>(v) >> loss) << shift) & mask;
}

bool ValidSurface(const SDL_Surface *s) {
    return s && s->format && s->pixels && s->w > 0 && s->h > 0 && s->pitch > 0;
}

Uint32 ReadPixel(const SDL_Surface *s, int x, int y) {
    const Uint8 *p = static_cast<const Uint8 *>(s->pixels) + y * s->pitch + x * s->format->BytesPerPixel;
    switch (s->format->BytesPerPixel) {
        case 1: return p[0];
        case 2: { Uint16 v; std::memcpy(&v, p, sizeof(v)); return v; }
        case 3:
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
            return (static_cast<Uint32>(p[0]) << 16) | (static_cast<Uint32>(p[1]) << 8) | p[2];
#else
            return p[0] | (static_cast<Uint32>(p[1]) << 8) | (static_cast<Uint32>(p[2]) << 16);
#endif
        case 4: { Uint32 v; std::memcpy(&v, p, sizeof(v)); return v; }
        default: return 0;
    }
}
void WritePixel(SDL_Surface *s, int x, int y, Uint32 value) {
    Uint8 *p = static_cast<Uint8 *>(s->pixels) + y * s->pitch + x * s->format->BytesPerPixel;
    switch (s->format->BytesPerPixel) {
        case 1: p[0] = static_cast<Uint8>(value); break;
        case 2: { const Uint16 v = static_cast<Uint16>(value); std::memcpy(p, &v, sizeof(v)); break; }
        case 3:
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
            p[0] = static_cast<Uint8>(value >> 16); p[1] = static_cast<Uint8>(value >> 8); p[2] = static_cast<Uint8>(value);
#else
            p[0] = static_cast<Uint8>(value); p[1] = static_cast<Uint8>(value >> 8); p[2] = static_cast<Uint8>(value >> 16);
#endif
            break;
        case 4: std::memcpy(p, &value, sizeof(value)); break;
    }
}

void BlendPixel(SDL_Surface *dst, int x, int y, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    if (a == 255 || dst->blend_mode == SDL_BLENDMODE_NONE) {
        WritePixel(dst, x, y, PSP_MapRGBA(dst->format, r, g, b, 255));
        return;
    }
    if (a == 0) return;
    Uint8 dr=0,dg=0,db=0,da=255;
    PSP_GetRGBA(ReadPixel(dst,x,y),dst->format,&dr,&dg,&db,&da);
    const unsigned inv = 255u - a;
    r = static_cast<Uint8>((r * a + dr * inv + 127u) / 255u);
    g = static_cast<Uint8>((g * a + dg * inv + 127u) / 255u);
    b = static_cast<Uint8>((b * a + db * inv + 127u) / 255u);
    WritePixel(dst,x,y,PSP_MapRGBA(dst->format,r,g,b,255));
}

Uint16 Read16LE(FILE *f, bool *ok) {
    Uint8 b[2]; if (std::fread(b,1,2,f)!=2) { *ok=false; return 0; }
    return static_cast<Uint16>(b[0] | (static_cast<Uint16>(b[1]) << 8));
}
Uint32 Read32LE(FILE *f, bool *ok) {
    Uint8 b[4]; if (std::fread(b,1,4,f)!=4) { *ok=false; return 0; }
    return static_cast<Uint32>(b[0] | (static_cast<Uint32>(b[1]) << 8) |
        (static_cast<Uint32>(b[2]) << 16) | (static_cast<Uint32>(b[3]) << 24));
}
void Write16LE(FILE *f, Uint16 v) {
    const Uint8 b[2] = {static_cast<Uint8>(v),static_cast<Uint8>(v>>8)}; std::fwrite(b,1,2,f);
}
void Write32LE(FILE *f, Uint32 v) {
    const Uint8 b[4] = {static_cast<Uint8>(v),static_cast<Uint8>(v>>8),static_cast<Uint8>(v>>16),static_cast<Uint8>(v>>24)}; std::fwrite(b,1,4,f);
}
}

extern "C" {
SDL_Surface *PSP_CreateRGBSurface(Uint32, int w, int h, int depth,
                                  Uint32 rmask, Uint32 gmask,
                                  Uint32 bmask, Uint32 amask) {
    if (w <= 0 || h <= 0 || (depth != 8 && depth != 16 && depth != 24 && depth != 32)) {
        SetError("invalid surface dimensions or depth"); return nullptr;
    }
    SDL_Surface *s = new (std::nothrow) SDL_Surface{};
    SDL_PixelFormat *fmt = new (std::nothrow) SDL_PixelFormat{};
    if (!s || !fmt) { delete s; delete fmt; SetError("out of memory creating surface"); return nullptr; }
    const int bpp = depth / 8;
    const size_t pitch = (static_cast<size_t>(w) * bpp + 3u) & ~size_t(3u);
    if (pitch > static_cast<size_t>(std::numeric_limits<int>::max()) ||
        pitch * static_cast<size_t>(h) > 32u * 1024u * 1024u) {
        delete s; delete fmt; SetError("surface size exceeds PSP limit"); return nullptr;
    }
    s->pixels = std::calloc(static_cast<size_t>(h), pitch);
    if (!s->pixels) { delete s; delete fmt; SetError("out of memory allocating pixels"); return nullptr; }
    s->format = fmt; s->w = w; s->h = h; s->pitch = static_cast<int>(pitch);
    s->owns_pixels = 1; s->alpha_mod = 255; s->blend_mode = amask ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE;
    fmt->format = depth == 8 ? 1u : depth == 16 ? 2u : depth == 24 ? 3u : 4u;
    fmt->Rmask = rmask; fmt->Gmask = gmask; fmt->Bmask = bmask; fmt->Amask = amask;
    fmt->BitsPerPixel = static_cast<Uint8>(depth);
    fmt->BytesPerPixel = static_cast<Uint8>(bpp);
    fmt->Rshift = ShiftForMask(rmask); fmt->Gshift = ShiftForMask(gmask); fmt->Bshift = ShiftForMask(bmask); fmt->Ashift = ShiftForMask(amask);
    fmt->Rloss = LossForMask(rmask); fmt->Gloss = LossForMask(gmask); fmt->Bloss = LossForMask(bmask); fmt->Aloss = LossForMask(amask);
    if (depth == 8) {
        fmt->palette = new (std::nothrow) PSP_Palette{};
        if (!fmt->palette) { PSP_FreeSurface(s); SetError("out of memory creating palette"); return nullptr; }
        fmt->palette->ncolors = 256;
        fmt->palette->colors = new (std::nothrow) SDL_Color[256]{};
        if (!fmt->palette->colors) { PSP_FreeSurface(s); SetError("out of memory creating palette colors"); return nullptr; }
        for (int i=0;i<256;++i) fmt->palette->colors[i] = SDL_Color{static_cast<Uint8>(i),static_cast<Uint8>(i),static_cast<Uint8>(i),255};
    }
    return s;
}

void PSP_FreeSurface(SDL_Surface *s) {
    if (!s) return;
    if (s->owns_pixels) std::free(s->pixels);
    if (s->format) {
        if (s->format->palette) { delete[] s->format->palette->colors; delete s->format->palette; }
        delete s->format;
    }
    delete s;
}
int PSP_SetPaletteColors(PSP_Palette *p, const SDL_Color *c, int first, int count) {
    if (!p || !p->colors || !c || first < 0 || count < 0 || first + count > p->ncolors) { SetError("invalid palette range"); return -1; }
    std::memcpy(p->colors + first, c, sizeof(SDL_Color) * static_cast<size_t>(count)); return 0;
}
int PSP_SetSurfaceAlphaMod(SDL_Surface *s, Uint8 a) { if (!s) { SetError("null surface"); return -1; } s->alpha_mod = a; return 0; }
int PSP_SetSurfaceBlendMode(SDL_Surface *s, int mode) { if (!s) return -1; s->blend_mode = mode; return 0; }
int PSP_SetColorKey(SDL_Surface *s, int flag, Uint32 key) { if (!s) return -1; s->has_colorkey = flag != 0; s->colorkey = key; return 0; }

Uint32 PSP_MapRGB(const SDL_PixelFormat *f, Uint8 r, Uint8 g, Uint8 b) {
    if (!f) return 0;
    if (f->BytesPerPixel == 1 && f->palette && f->palette->colors) {
        int best=0; unsigned bestDist=std::numeric_limits<unsigned>::max();
        for (int i=0;i<f->palette->ncolors;++i) { const SDL_Color &c=f->palette->colors[i]; const int dr=int(c.r)-r,dg=int(c.g)-g,db=int(c.b)-b; const unsigned d=unsigned(dr*dr+dg*dg+db*db); if (d<bestDist) { bestDist=d; best=i; if (!d) break; } }
        return static_cast<Uint32>(best);
    }
    return PackComponent(r,f->Rmask,f->Rshift,f->Rloss) | PackComponent(g,f->Gmask,f->Gshift,f->Gloss) | PackComponent(b,f->Bmask,f->Bshift,f->Bloss) | PackComponent(255,f->Amask,f->Ashift,f->Aloss);
}
Uint32 PSP_MapRGBA(const SDL_PixelFormat *f, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    if (!f) return 0;
    if (f->BytesPerPixel == 1 && f->palette) return PSP_MapRGB(f,r,g,b);
    return PackComponent(r,f->Rmask,f->Rshift,f->Rloss) | PackComponent(g,f->Gmask,f->Gshift,f->Gloss) | PackComponent(b,f->Bmask,f->Bshift,f->Bloss) | PackComponent(a,f->Amask,f->Ashift,f->Aloss);
}
void PSP_GetRGBA(Uint32 px, const SDL_PixelFormat *f, Uint8 *r, Uint8 *g, Uint8 *b, Uint8 *a) {
    if (!f) { if(r)*r=0;if(g)*g=0;if(b)*b=0;if(a)*a=255;return; }
    if (f->BytesPerPixel == 1 && f->palette && f->palette->colors) {
        const SDL_Color c = f->palette->colors[px & 0xffu]; if(r)*r=c.r;if(g)*g=c.g;if(b)*b=c.b;if(a)*a=c.a;return;
    }
    if(r)*r=ExpandComponent(px,f->Rmask,f->Rshift,f->Rloss); if(g)*g=ExpandComponent(px,f->Gmask,f->Gshift,f->Gloss); if(b)*b=ExpandComponent(px,f->Bmask,f->Bshift,f->Bloss); if(a)*a=f->Amask?ExpandComponent(px,f->Amask,f->Ashift,f->Aloss):255;
}
void PSP_GetRGB(Uint32 p, const SDL_PixelFormat *f, Uint8 *r, Uint8 *g, Uint8 *b) { PSP_GetRGBA(p,f,r,g,b,nullptr); }

int PSP_FillRect(SDL_Surface *dst, const SDL_Rect *rect, Uint32 color) {
    if (!ValidSurface(dst)) { SetError("invalid fill destination"); return -1; }
    int x0=0,y0=0,x1=dst->w,y1=dst->h;
    if (rect) { x0=rect->x;y0=rect->y;x1=rect->x+rect->w;y1=rect->y+rect->h; }
    x0=std::max(0,x0); y0=std::max(0,y0); x1=std::min(dst->w,x1); y1=std::min(dst->h,y1);
    if (x0>=x1 || y0>=y1) return 0;
    for (int y=y0;y<y1;++y) for(int x=x0;x<x1;++x) WritePixel(dst,x,y,color);
    return 0;
}

static int BlitImpl(SDL_Surface *src,const SDL_Rect *srcrect,SDL_Surface *dst,SDL_Rect *dstrect,bool scaled) {
    if (!ValidSurface(src)||!ValidSurface(dst)) { SetError("invalid blit surface"); return -1; }
    int sx=srcrect?srcrect->x:0, sy=srcrect?srcrect->y:0;
    int sw=srcrect?srcrect->w:src->w, sh=srcrect?srcrect->h:src->h;
    int dx=dstrect?dstrect->x:0, dy=dstrect?dstrect->y:0;
    int dw=scaled && dstrect && dstrect->w>0 ? dstrect->w : sw;
    int dh=scaled && dstrect && dstrect->h>0 ? dstrect->h : sh;
    if (sw<=0||sh<=0||dw<=0||dh<=0) return 0;
    // Clip destination and adjust source rectangle in destination-space before sampling.
    int cx0=std::max(0,-dx), cy0=std::max(0,-dy);
    int cx1=std::min(dw,dst->w-dx), cy1=std::min(dh,dst->h-dy);
    if (cx0>=cx1||cy0>=cy1) return 0;

    const bool sameFormat =
        dst->format->BytesPerPixel == src->format->BytesPerPixel &&
        dst->format->Rmask == src->format->Rmask &&
        dst->format->Gmask == src->format->Gmask &&
        dst->format->Bmask == src->format->Bmask &&
        dst->format->Amask == src->format->Amask &&
        ((!dst->format->palette && !src->format->palette) ||
         dst->format->palette == src->format->palette);
    const bool srcRectInBounds = sx + cx0 >= 0 && sy + cy0 >= 0 &&
        sx + cx1 <= src->w && sy + cy1 <= src->h;

    // Opaque background/tile blits dominate this game. Copy whole rows instead
    // of decoding and re-encoding each pixel; this is materially cheaper on the
    // PSP Allegrex CPU than the old per-pixel fallback.
    if (!scaled && !src->has_colorkey && src->blend_mode == SDL_BLENDMODE_NONE &&
        sameFormat && srcRectInBounds) {
        const int rowBytes = (cx1 - cx0) * src->format->BytesPerPixel;
        const int firstRow = (src->pixels == dst->pixels && dy > sy) ? cy1 - 1 : cy0;
        const int endRow = (src->pixels == dst->pixels && dy > sy) ? cy0 - 1 : cy1;
        const int step = (src->pixels == dst->pixels && dy > sy) ? -1 : 1;
        for (int oy = firstRow; oy != endRow; oy += step) {
            const Uint8 *sp = static_cast<const Uint8 *>(src->pixels) +
                (sy + oy) * src->pitch + (sx + cx0) * src->format->BytesPerPixel;
            Uint8 *dp = static_cast<Uint8 *>(dst->pixels) +
                (dy + oy) * dst->pitch + (dx + cx0) * dst->format->BytesPerPixel;
            std::memmove(dp, sp, static_cast<size_t>(rowBytes));
        }
        if (dstrect) { dstrect->w = dw; dstrect->h = dh; }
        return 0;
    }

    for(int oy=cy0;oy<cy1;++oy) {
        int ysrc=sy + (scaled ? (static_cast<long long>(oy)*sh/dh) : oy);
        if(ysrc<0||ysrc>=src->h) continue;
        for(int ox=cx0;ox<cx1;++ox) {
            int xsrc=sx + (scaled ? (static_cast<long long>(ox)*sw/dw) : ox);
            if(xsrc<0||xsrc>=src->w) continue;
            Uint32 sp=ReadPixel(src,xsrc,ysrc);
            if(src->has_colorkey && sp==src->colorkey) continue;
            Uint8 r=0,g=0,b=0,a=255; PSP_GetRGBA(sp,src->format,&r,&g,&b,&a);
            if (src->blend_mode == SDL_BLENDMODE_NONE) a = 255;
            else a=static_cast<Uint8>((static_cast<unsigned>(a)*src->alpha_mod)/255u);
            if(src->blend_mode==SDL_BLENDMODE_NONE && dst->format->BytesPerPixel==src->format->BytesPerPixel &&
               dst->format->Rmask==src->format->Rmask && dst->format->Gmask==src->format->Gmask &&
               dst->format->Bmask==src->format->Bmask && dst->format->Amask==src->format->Amask &&
               ((!dst->format->palette && !src->format->palette) ||
                dst->format->palette == src->format->palette)) {
                WritePixel(dst,dx+ox,dy+oy,sp);
            } else {
                BlendPixel(dst,dx+ox,dy+oy,r,g,b,a);
            }
        }
    }
    if(dstrect) { dstrect->w=dw; dstrect->h=dh; }
    return 0;
}
int PSP_BlitSurface(SDL_Surface *src,const SDL_Rect *srcrect,SDL_Surface *dst,SDL_Rect *dstrect) { return BlitImpl(src,srcrect,dst,dstrect,false); }
int PSP_BlitScaled(SDL_Surface *src,const SDL_Rect *srcrect,SDL_Surface *dst,SDL_Rect *dstrect) { return BlitImpl(src,srcrect,dst,dstrect,true); }
int PSP_LockSurface(SDL_Surface *s) { if(!ValidSurface(s)) { SetError("invalid lock surface"); return -1; } s->locked++; return 0; }
void PSP_UnlockSurface(SDL_Surface *s) { if(s && s->locked>0) --s->locked; }

SDL_Surface *PSP_LoadBMP(const char *filename) {
    if(!filename) { SetError("null BMP path"); return nullptr; }
    FILE *f=std::fopen(filename,"rb"); if(!f) { SetError("cannot open BMP file"); return nullptr; }
    bool ok=true; const Uint16 sig=Read16LE(f,&ok); const Uint32 fileSize=Read32LE(f,&ok); (void)fileSize; Read16LE(f,&ok); Read16LE(f,&ok); const Uint32 pixelOffset=Read32LE(f,&ok);
    const Uint32 dibSize=Read32LE(f,&ok); if(!ok||sig!=0x4d42||dibSize<40) { std::fclose(f); SetError("unsupported BMP header"); return nullptr; }
    const int32_t width=static_cast<int32_t>(Read32LE(f,&ok)); const int32_t signedHeight=static_cast<int32_t>(Read32LE(f,&ok));
    const Uint16 planes=Read16LE(f,&ok), bpp=Read16LE(f,&ok); const Uint32 compression=Read32LE(f,&ok); const Uint32 imageSize=Read32LE(f,&ok); (void)imageSize;
    Read32LE(f,&ok); Read32LE(f,&ok); const Uint32 usedColors=Read32LE(f,&ok); Read32LE(f,&ok);
    if(!ok||width<=0||signedHeight==0||signedHeight==std::numeric_limits<int32_t>::min()||planes!=1||compression!=0||(bpp!=8&&bpp!=16&&bpp!=24&&bpp!=32)) { std::fclose(f); SetError("unsupported BMP format (only uncompressed 8/16/24/32-bit)"); return nullptr; }
    const int height=signedHeight<0?-signedHeight:signedHeight; if(width>4096||height>4096) { std::fclose(f); SetError("BMP dimensions exceed PSP limit"); return nullptr; }
    // Skip any extended DIB data before the palette.
    const long afterBasic=14L+40L; if(dibSize>40) std::fseek(f, afterBasic + static_cast<long>(dibSize-40), SEEK_SET);
    SDL_Surface *out=nullptr;
    if(bpp==8) out=PSP_CreateRGBSurface(0,width,height,8,0,0,0,0);
    else out=PSP_CreateRGBSurface(0,width,height,32,0x000000ffu,0x0000ff00u,0x00ff0000u,0xff000000u);
    if(!out) { std::fclose(f); return nullptr; }
    if(bpp==8) {
        int n=usedColors?static_cast<int>(std::min<Uint32>(usedColors,256u)):256;
        SDL_Color palette[256]{};
        for(int i=0;i<n;++i) { Uint8 bgr[4]={}; if(std::fread(bgr,1,4,f)!=4) { PSP_FreeSurface(out);std::fclose(f);SetError("truncated BMP palette");return nullptr; } palette[i]=SDL_Color{bgr[2],bgr[1],bgr[0],255}; }
        if(PSP_SetPaletteColors(out->format->palette,palette,0,n)!=0) { PSP_FreeSurface(out);std::fclose(f);return nullptr; }
    }
    std::fseek(f,static_cast<long>(pixelOffset),SEEK_SET);
    const size_t rowBytes=((static_cast<size_t>(width)*bpp+31u)/32u)*4u;
    Uint8 *row=new(std::nothrow) Uint8[rowBytes];
    if(!row) { PSP_FreeSurface(out);std::fclose(f);SetError("out of memory reading BMP");return nullptr; }
    for(int sy=0;sy<height;++sy) {
        if(std::fread(row,1,rowBytes,f)!=rowBytes) { delete[] row;PSP_FreeSurface(out);std::fclose(f);SetError("truncated BMP pixels");return nullptr; }
        const int dy=signedHeight<0?sy:height-1-sy;
        if(bpp==8) std::memcpy(static_cast<Uint8*>(out->pixels)+dy*out->pitch,row,width);
        else for(int x=0;x<width;++x) {
            Uint8 r=0,g=0,b=0,a=255;
            if(bpp==16) {
                Uint16 p=static_cast<Uint16>(row[x*2] | (static_cast<Uint16>(row[x*2+1])<<8));
                // BI_RGB 16-bit bitmaps are conventionally RGB555.
                r=static_cast<Uint8>(((p>>10)&31)*255/31); g=static_cast<Uint8>(((p>>5)&31)*255/31); b=static_cast<Uint8>((p&31)*255/31);
            } else if(bpp==24) { b=row[x*3];g=row[x*3+1];r=row[x*3+2]; }
            else { b=row[x*4];g=row[x*4+1];r=row[x*4+2]; a=255; }
            WritePixel(out,x,dy,PSP_MapRGBA(out->format,r,g,b,a));
        }
    }
    delete[] row; std::fclose(f); return out;
}

int PSP_SaveBMP(SDL_Surface *s,const char *filename) {
    if(!ValidSurface(s)||!filename) { SetError("invalid BMP save arguments"); return -1; }
    FILE *f=std::fopen(filename,"wb"); if(!f) { SetError("cannot create BMP file"); return -1; }
    const Uint32 rowBytes=static_cast<Uint32>(s->w)*3u, padded=(rowBytes+3u)&~3u;
    Write16LE(f,0x4d42); Write32LE(f,54u+padded*static_cast<Uint32>(s->h)); Write16LE(f,0);Write16LE(f,0);Write32LE(f,54);
    Write32LE(f,40);Write32LE(f,static_cast<Uint32>(s->w));Write32LE(f,static_cast<Uint32>(s->h));Write16LE(f,1);Write16LE(f,24);Write32LE(f,0);Write32LE(f,padded*static_cast<Uint32>(s->h));Write32LE(f,2835);Write32LE(f,2835);Write32LE(f,0);Write32LE(f,0);
    Uint8 *row=new(std::nothrow) Uint8[padded]{}; if(!row){std::fclose(f);SetError("out of memory saving BMP");return -1;}
    for(int y=s->h-1;y>=0;--y) { std::memset(row,0,padded); for(int x=0;x<s->w;++x){Uint8 r,g,b;PSP_GetRGB(ReadPixel(s,x,y),s->format,&r,&g,&b);row[x*3]=b;row[x*3+1]=g;row[x*3+2]=r;} if(std::fwrite(row,1,padded,f)!=padded){delete[] row;std::fclose(f);SetError("failed to write BMP pixels");return -1;} }
    delete[] row;const int result=std::fclose(f);return result==0?0:-1;
}
const char *PSP_GetError(void) { return g_lastError; }
const char *PSP_GetPixelFormatName(Uint32 f) { switch(f){case 1:return "INDEX8";case 2:return "RGB565/555";case 3:return "RGB24";case 4:return "RGBA8888";default:return "unknown";} }
Uint32 PSP_GetTicks(void) { return static_cast<Uint32>(sceKernelGetSystemTimeWide()/1000ULL); }
void PSP_Delay(Uint32 ms) { sceKernelDelayThread(ms*1000u); }
}
