/* Shim de host: registra primitivas em vez de falar com o GS. */
#ifndef SHIM_GSKIT_H
#define SHIM_GSKIT_H
#include <tamtypes.h>

#define GS_PSM_CT32 0x00
#define GS_PSM_CT16 0x02 /* frente 28 */
#define GS_PSM_T8   0x13
#define GS_PSM_T4   0x14
#define GS_FILTER_NEAREST 0
#define GS_FILTER_LINEAR  1
#define GSKIT_ALLOC_USERBUFFER 0x01
#define GS_ATEST_OFF 0x03
#define GS_ATEST_ON  0x04
#define GS_SETTING_OFF 0
#define GS_SETTING_ON  1

typedef struct { u8 ATE, ATST, AREF, AFAIL, DATE, DATM, ZTE, ZTST; } GSTEST;
typedef struct {
    int Width, Height;
    int PrimAlphaEnable;
    GSTEST *Test;
    u32 CurrentPointer; /* fase 15D: guarda de overflow de VRAM */
    u32 TexturePointer;
} GSGLOBAL;
typedef struct {
    u32 Width, Height;
    u8 PSM, ClutPSM;
    u32 TBW;
    u32 *Mem, *Clut;
    u32 Vram, VramClut;
    u32 Filter;
    u8 ClutStorageMode, Delayed;
} GSTEXTURE;

typedef struct { u8 r, g, b, a; float q; } gs_rgbaq;
typedef struct { float s, t; } gs_stq;
typedef struct { float sx, sy; int iz; } gs_xyz2;
typedef struct { gs_rgbaq rgbaq; gs_stq stq; gs_xyz2 xyz2; } GSPRIMSTQPOINT;

u32 gsKit_vram_alloc(GSGLOBAL *gs, u32 size, u8 type);
u32 gsKit_texture_size(int w, int h, int psm);
void gsKit_texture_upload(GSGLOBAL *gs, GSTEXTURE *tex);
void gsKit_set_test(GSGLOBAL *gs, u8 preset);
#endif

/* Extensao p/ menu.c/hud.c no host: primitivas e cor RGBAQ. */
#define GS_SETREG_RGBAQ(r,g,b,a,q) \
    (((u64)(r)) | ((u64)(g) << 8) | ((u64)(b) << 16) | ((u64)(a) << 24))
void gsKit_prim_sprite(GSGLOBAL *gs, float x1, float y1, float x2,
                       float y2, int z, u64 color);
void gsKit_prim_triangle_3d(GSGLOBAL *gs, float x1, float y1, int z1,
                            float x2, float y2, int z2,
                            float x3, float y3, int z3, u64 color);
void gsKit_prim_line_3d(GSGLOBAL *gs, float x1, float y1, int z1,
                        float x2, float y2, int z2, u64 color);
