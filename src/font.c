/* font.c - ver font.h. Atlas PSMT8 256x512 por fonte (128 KB VRAM,
 * upload lazy, 1 fonte por vez no uso normal: mario no menu, lc no
 * HUD). CLUT branca alpha 0..128 na ordem CSM1 do GS. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mkds_font.h"

static const u8 *g_data;
static u32 g_size;
#ifndef MKDS_HOST_TEST
static void *g_owned;
#endif
static int g_tried, g_valid;
static int g_n_fonts, g_n_strings, g_n_labels;
static u32 g_ofs_fonts, g_ofs_strings, g_ofs_labels;
#ifndef MKDS_HOST_TEST
static GSTEXTURE g_tex[FONT_COUNT];
static int g_uploaded[FONT_COUNT];
static u32 g_clut[256];
static int g_clut_ready;
#endif

static u16 rd16(const u8 *p) { u16 v; memcpy(&v, p, 2); return v; }
static u32 rd32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }

int font_load_mem(const void *buf, u32 size)
{
    const u8 *b = (const u8 *)buf;
    g_valid = 0;
    if (!b || size < 64 || memcmp(b, "MK2F", 4) != 0) return -1;
    if (rd16(b + 4) != 1) return -1;
    g_n_fonts = rd16(b + 6);
    g_n_strings = (int)rd32(b + 8);
    g_n_labels = (int)rd32(b + 12);
    g_ofs_fonts = rd32(b + 16);
    g_ofs_strings = rd32(b + 20);
    g_ofs_labels = rd32(b + 24);
    if (g_n_fonts < 1 || g_n_fonts > FONT_COUNT) return -1;
    if (g_ofs_fonts + (u32)g_n_fonts * 64 > size ||
        g_ofs_strings + (u32)g_n_strings * 32 > size ||
        g_ofs_labels + (u32)g_n_labels * 48 > size)
        return -1;
    g_data = b;
    g_size = size;
    g_valid = 1;
    return 0;
}

int font_available(void)
{
    if (!g_tried) {
        g_tried = 1;
#ifndef MKDS_HOST_TEST
        g_owned = malloc(640 * 1024);
        if (g_owned) {
            int n = assets_load_file("font.mk2f", g_owned, 640 * 1024);
            if (n > 0) font_load_mem(g_owned, (u32)n);
        }
#endif
    }
    return g_valid;
}

void font_invalidate(void)
{
#ifndef MKDS_HOST_TEST
    memset(g_uploaded, 0, sizeof(g_uploaded));
#endif
}

static const u8 *font_entry(int font)
{
    if (!font_available() || font < 0 || font >= g_n_fonts) return NULL;
    return g_data + g_ofs_fonts + (u32)font * 64;
}

int font_cell_h(int font)
{
    const u8 *e = font_entry(font);
    return e ? e[17] : 0;
}

int font_glyph(int font, int code, int *left, int *width, int *advance)
{
    const u8 *e = font_entry(font);
    if (!e) return -1;
    int cmap_count = rd16(e + 16 + 6 + 6);
    u32 ofs_cmap = rd32(e + 16 + 6 + 8 + 12);
    u32 ofs_metrics = rd32(e + 16 + 6 + 8 + 8);
    int lo = 0, hi = cmap_count - 1, idx = -1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        int c = rd16(g_data + ofs_cmap + (u32)mid * 4);
        if (c == code) { idx = rd16(g_data + ofs_cmap + (u32)mid * 4 + 2); break; }
        if (c < code) lo = mid + 1; else hi = mid - 1;
    }
    if (idx < 0) return -1;
    const u8 *m = g_data + ofs_metrics + (u32)idx * 4;
    if (left) *left = (signed char)m[0];
    if (width) *width = m[1];
    if (advance) *advance = m[2];
    return idx;
}

float font_text_width(int font, const char *s)
{
    if (!s || !font_entry(font)) return 0;
    float w = 0;
    for (const u8 *p = (const u8 *)s; *p; p++) {
        int adv = 0;
        if (*p == 1) { if (p[1]) p++; continue; }  /* escape BMG */
        if (font_glyph(font, *p, NULL, NULL, &adv) < 0)
            font_glyph(font, '?', NULL, NULL, &adv);
        w += adv;
    }
    return w;
}

const char *font_bmg_string(const char *src, int idx)
{
    if (!font_available() || !src) return NULL;
    for (int i = 0; i < g_n_strings; i++) {
        const u8 *e = g_data + g_ofs_strings + (u32)i * 32;
        if (strncmp((const char *)e, src, 16) == 0 &&
            rd16(e + 16) == idx) {
            u32 ofs = rd32(e + 20);
            u32 len = rd16(e + 18);
            return (ofs < g_size && ofs + len < g_size)
                ? (const char *)(g_data + ofs) : NULL;
        }
    }
    return NULL;
}

int font_bmg_count(const char *src)
{
    if (!font_available() || !src) return 0;
    int n = 0;
    for (int i = 0; i < g_n_strings; i++) {
        const u8 *e = g_data + g_ofs_strings + (u32)i * 32;
        if (strncmp((const char *)e, src, 16) == 0) n++;
    }
    return n;
}

/* Entrada BNLL no MK2F (48 B, ver font_assets.py): file[24],
 * x i16, y i16, xflags/yflags u8, f3/f4 u16, idx u16, len u16,
 * ofs u32 do texto UTF-16LE. */
int font_label_ex(const char *file, int idx, FontLabelInfo *out)
{
    if (!font_available() || !file || !out) return -1;
    for (int i = 0; i < g_n_labels; i++) {
        const u8 *e = g_data + g_ofs_labels + (u32)i * 48;
        if (strncmp((const char *)e, file, 24) == 0 &&
            rd16(e + 34) == idx) {
            u32 ofs = rd32(e + 38);
            u32 len = rd16(e + 36);
            out->x = (short)rd16(e + 24);
            out->y = (short)rd16(e + 26);
            out->xflags = e[28];
            out->yflags = e[29];
            out->f3 = rd16(e + 30);
            out->f4 = rd16(e + 32);
            out->text_utf16 = (ofs < g_size &&
                               ofs + (len + 1) * 2 <= g_size)
                ? (const char *)(g_data + ofs) : NULL;
            return 0;
        }
    }
    return -1;
}

int font_label(const char *file, int idx, int *x, int *y,
               const char **text_utf16)
{
    FontLabelInfo info;
    if (font_label_ex(file, idx, &info) != 0) return -1;
    if (x) *x = info.x;
    if (y) *y = info.y;
    if (text_utf16) *text_utf16 = info.text_utf16;
    return 0;
}

int font_label_count(const char *file)
{
    if (!font_available() || !file) return 0;
    int n = 0;
    for (int i = 0; i < g_n_labels; i++) {
        const u8 *e = g_data + g_ofs_labels + (u32)i * 48;
        if (strncmp((const char *)e, file, 24) == 0) n++;
    }
    return n;
}

int font_clut_alpha(int index)
{
    if (index <= 0) return 0;
    if (index >= 15) return 128;
    return index * 128 / 15;
}

#ifndef MKDS_HOST_TEST
static void build_clut(void)
{
    if (g_clut_ready) return;
    for (int i = 0; i < 256; i++) {
        int j = (i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1);
        int a = font_clut_alpha(i); /* atlas 0..15, nao 0..255 */
        g_clut[j] = 0xFFu | (0xFFu << 8) | (0xFFu << 16) |
                    ((u32)a << 24);
    }
    g_clut_ready = 1;
}

static int upload_font(GSGLOBAL *gs, int font)
{
    if (g_uploaded[font] == 1) return 1;
    if (g_uploaded[font] == 2) return 0; /* VRAM cheia (15D) */
    const u8 *e = font_entry(font);
    if (!e) return 0;
    build_clut();
    GSTEXTURE *gt = &g_tex[font];
    memset(gt, 0, sizeof(*gt));
    gt->Width = rd16(e + 16 + 6 + 2);
    gt->Height = rd16(e + 16 + 6 + 4);
    gt->PSM = GS_PSM_T8;
    gt->ClutPSM = GS_PSM_CT32;
    gt->ClutStorageMode = 0;   /* CSM1 */
    gt->Filter = GS_FILTER_NEAREST; /* DS: nearest (pixel art NFTR) */
    gt->Mem = (u32 *)(g_data + rd32(e + 16 + 6 + 8));
    gt->Clut = g_clut;
    u32 need = gsKit_texture_size(gt->Width, gt->Height, GS_PSM_T8) +
               gsKit_texture_size(16, 16, GS_PSM_CT32);
    /* Fase 15D: atlas ~128 KB; sem guarda, Vram=0 = framebuffer
     * amostrado como fonte (texto bugado). Nao coube = sem essa
     * fonte (fallback FontM dos chamadores), com printf. */
    if (gs->CurrentPointer != 0 &&
        gs->CurrentPointer + ((need + 255u) & ~255u) >
            4u * 1024u * 1024u) {
        printf("MKDS-PS2: VRAM cheia, fonte %d nao subiu "
               "(ponteiro %u, precisa %u)\n",
               font, gs->CurrentPointer, need);
        g_uploaded[font] = 2;
        return 0;
    }
    gt->Vram = gsKit_vram_alloc(gs, gsKit_texture_size(gt->Width,
                                gt->Height, GS_PSM_T8),
                                GSKIT_ALLOC_USERBUFFER);
    gt->VramClut = gsKit_vram_alloc(gs, gsKit_texture_size(16, 16,
                                    GS_PSM_CT32), GSKIT_ALLOC_USERBUFFER);
    if (!gt->Vram || !gt->VramClut) {
        printf("MKDS-PS2: VRAM cheia, fonte %d nao subiu\n", font);
        g_uploaded[font] = 2;
        return 0;
    }
    gsKit_texture_upload(gs, gt);
    g_uploaded[font] = 1;
    return 1;
}
#endif

u64 font_tint_gs(u64 color)
{
    u64 r = ((color & 0xFF) * 128 + 127) / 255;
    u64 g = (((color >> 8) & 0xFF) * 128 + 127) / 255;
    u64 b = (((color >> 16) & 0xFF) * 128 + 127) / 255;
    return r | (g << 8) | (b << 16) | (color & 0xFF000000ull);
}

float font_draw(GSGLOBAL *gs, int font, float x, float y, float scale,
                int z, u64 color, const char *s)
{
    color = font_tint_gs(color); /* CLUT branca 255: ver mkds_font.h */
#ifdef MKDS_HOST_TEST
    (void)gs; (void)x; (void)y; (void)z; (void)color;
    return font_text_width(font, s) * scale;
#else
    const u8 *e = font_entry(font);
    if (!gs || !e || !s || scale <= 0) return 0;
    if (!upload_font(gs, font)) return 0;
    int cell_w = e[16], cell_h = e[17], cols = e[21];
    float cx = x;
    for (const u8 *p = (const u8 *)s; *p; p++) {
        if (*p == 1) { if (p[1]) p++; continue; }
        int left = 0, adv = 0;
        int gi = font_glyph(font, *p, &left, NULL, &adv);
        if (gi < 0) gi = font_glyph(font, '?', &left, NULL, &adv);
        if (gi >= 0) {
            float u = (float)(gi % cols) * cell_w;
            float v = (float)(gi / cols) * cell_h;
            gsKit_prim_sprite_texture(gs, &g_tex[font],
                cx + left * scale, y, u, v,
                cx + (left + cell_w) * scale, y + cell_h * scale,
                u + cell_w, v + cell_h, z, color);
        }
        cx += adv * scale;
    }
    return cx - x;
#endif
}
