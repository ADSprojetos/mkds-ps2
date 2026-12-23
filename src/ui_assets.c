/* ui_assets.c - runtime MK2U (ver ui_assets.h e docs/FIDELIDADE-UI.md).
 * Upload lazy p/ VRAM no mesmo padrao do scene.c (PSMT8/PSMT4/CT32,
 * CLUT CSM1 ja swizzlada no arquivo). Sem asset = retorno 0/<0, nunca
 * crash: o chamador desenha o fallback da fase 4. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gsTexture.h>
#include "ui_assets.h"

/* Shim of host (tests/shim) not declara o sprite texturizado. */
#ifndef gsKit_prim_sprite_texture
void gsKit_prim_sprite_texture_3d(GSGLOBAL *gs, const GSTEXTURE *tex,
                                  float x1, float y1, int iz1,
                                  float u1, float v1,
                                  float x2, float y2, int iz2,
                                  float u2, float v2, u64 color);
#define gsKit_prim_sprite_texture(gs, tex, x1, y1, u1, v1, x2, y2, u2, v2, z, color) \
    gsKit_prim_sprite_texture_3d(gs, tex, x1, y1, z, u1, v1, x2, y2, z, u2, v2, color)
#endif

#define IMG_SIZE 64
#define LAY_SIZE 32

static u16 rd16(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }
static s16 rds16(const u8 *p) { return (s16)rd16(p); }
static u32 rd32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) |
           ((u32)p[3] << 24);
}

static const u8 *image_entry(const UiBundle *b, int idx)
{
    return b->data + rd32(b->data + 20) + idx * IMG_SIZE;
}
/* Frente 32: u32 reserved (offset 60) da imagem:
 *   0 = normal (NEAREST, 1x)
 *   1 = upscale limpo 2x (w/h/ox/oy FISICOS dobrados; geometria
 *       devolvida/desenhada e' logica DS, layout/PAR nao mudam)
 *   2 = filtro LINEAR nesta imagem (arte de titulo/fundo: render
 *       com gradiente desenhado em escala nao-inteira 2,5x2,33 -
 *       NEAREST faz quadrado do xadrez com 2 ou 3 px alternando e
 *       diagonal do logo em degrau grosso; LINEAR regulariza sem
 *       custo de RAM/VRAM. Icone/botao/pixel-font segue NEAREST.)
 * O 2x limpo (mesmo acabamento dos modelos) esta pronto no
 * script, mas exige arena maior e isso adianta o crash latente
 * da selecao no PCSX2 - ver mem_blocks.h. */
static int img_factor(const u8 *e) { return rd32(e + 60) == 1 ? 2 : 1; }
static int img_linear(const u8 *e) { return rd32(e + 60) == 2; }

static const u8 *layout_entry(const UiBundle *b, int idx)
{
    return b->data + rd32(b->data + 24) + idx * LAY_SIZE;
}

/* Fase 19 (auditoria): recarregar num bundle ja carregado vazava
 * textures/uploaded/owned (memset perdia os ponteiros; LeakSanitizer
 * no ui_host_test). Contrato: bundle zerado (static/memset) ou ja
 * carregado -- nunca lixo de pilha. */
static void bundle_reset(UiBundle *b)
{
    free(b->textures);
    free(b->uploaded);
    free(b->owned);
    memset(b, 0, sizeof(*b));
}

int ui_assets_load_mem(UiBundle *b, const void *buf, u32 size)
{
    if (!b) return -1;
    bundle_reset(b);
    b->filter_linear = 0; /* DS: nearest (sprites/UI pixel art) */
    const u8 *d = (const u8 *)buf;
    if (!d || size < 64 || memcmp(d, "MK2U", 4) != 0) return -2;
    if (rd16(d + 4) != 1 || rd16(d + 6) != 64) return -3;
    u32 total = rd32(d + 32);
    if (total > size || total < 64) return -4;
    int ni = (int)rd32(d + 12), nl = (int)rd32(d + 16);
    u32 ofs_img = rd32(d + 20), ofs_lay = rd32(d + 24);
    if (ni < 0 || ni > 4096 || nl < 0 || nl > 4096) return -5;
    /* Correcao 2026-12-22: checagens sem overflow de u32 (somar
     * offset+tamanho podia dar a volta e passar), tamanhos exatos
     * por formato e nome/grupo com NUL garantido antes de qualquer
     * strcmp. Bundle fora do padrao = erro e fallback, nunca crash. */
    if (ofs_img > total || (u32)ni * IMG_SIZE > total - ofs_img ||
        ofs_lay > total || (u32)nl * LAY_SIZE > total - ofs_lay)
        return -6;
    /* valid each image (offsets/dimensoes) p/ never ler outside */
    for (int i = 0; i < ni; i++) {
        const u8 *e = d + ofs_img + i * IMG_SIZE;
        int w = rd16(e + 28), h = rd16(e + 30);
        int tw = rd16(e + 32), th = rd16(e + 34);
        u32 doff = rd32(e + 40), dsize = rd32(e + 44);
        u32 coff = rd32(e + 48), csize = rd32(e + 52);
        if (!memchr(e, 0, UI_MAX_NAME)) return -8;
        if (w <= 0 || h <= 0 || tw < w || th < h || tw > 1024 || th > 1024)
            return -7;
        if ((tw & (tw - 1)) || (th & (th - 1))) return -7;
        if (e[36] > 2 || rd32(e + 60) > 2) return -8;
        /* 0=PSMT8: tw*th + CLUT 1024; 1=PSMT4: tw*th/2 + CLUT 64;
         * 2=CT32: tw*th*4, sem CLUT (mesma conta do upload). */
        u32 exp_d = e[36] == 0 ? (u32)tw * th
                  : e[36] == 1 ? (u32)tw * th / 2
                               : (u32)tw * th * 4;
        u32 exp_c = e[36] == 0 ? 1024 : e[36] == 1 ? 64 : 0;
        if (dsize != exp_d || csize != exp_c) return -8;
        if (doff > total || dsize > total - doff) return -8;
        if (csize && (coff > total || csize > total - coff)) return -8;
    }
    for (int i = 0; i < nl; i++) {
        const u8 *l = d + ofs_lay + i * LAY_SIZE;
        if (!memchr(l, 0, 16)) return -8; /* group: 16 B, img in +16 */
        if (rd16(l + 16) >= ni) return -8;
    }
    b->textures = calloc(ni > 0 ? ni : 1, sizeof(GSTEXTURE));
    b->uploaded = calloc(ni > 0 ? ni : 1, 1);
    if (!b->textures || !b->uploaded) {
        free(b->textures); free(b->uploaded);
        memset(b, 0, sizeof(*b));
        return -9;
    }
    b->data = d;
    b->size = total;
    b->num_images = ni;
    b->num_layouts = nl;
    memcpy(b->bundle_name, d + 36, sizeof(b->bundle_name) - 1);
    b->bundle_name[sizeof(b->bundle_name) - 1] = 0;
    return 0;
}

int ui_assets_load(UiBundle *b, const char *name, void *buf, u32 buf_size)
{
    if (!b || !name || !buf) return -1;
    bundle_reset(b);
    int n = assets_load_file(name, buf, buf_size);
    if (n <= 0) return -10;
    return ui_assets_load_mem(b, buf, (u32)n);
}

int ui_assets_load_alloc(UiBundle *b, const char *name, u32 max_bytes)
{
    if (!b || !name || max_bytes == 0) return -1;
    bundle_reset(b);
    void *buf = malloc(max_bytes);
    if (!buf) return -11;
    int n = assets_load_file(name, buf, max_bytes);
    if (n <= 0) { free(buf); return -10; }
    /* Correcao 2026-12-22 (travamento da tela principal): o preload
     * do boot carrega os 11 bundles de menu de uma vez e cada um
     * ficava com o malloc de max_bytes (1 MB) preso p/ sempre --
     * 11-12 MB dos 32 MB do EE, embora os arquivos somem ~4,45 MB.
     * Encolhe p/ o tamanho real ANTES do load_mem (b->data aponta
     * p/ buf; realloc depois poderia mover o bloco). Se o realloc
     * falhar, segue com o buffer original: nunca pior que antes. */
    void *shrunk = realloc(buf, (size_t)n);
    if (shrunk) buf = shrunk;
    int rc = ui_assets_load_mem(b, buf, (u32)n);
    if (rc != 0) { free(buf); return rc; }
    b->owned = buf;
    return 0;
}

void ui_assets_unload(UiBundle *b)
{
    if (!b) return;
    bundle_reset(b);
}

int ui_assets_valid(const UiBundle *b)
{
    return b && b->data && b->num_images > 0;
}

void ui_assets_invalidate(UiBundle *b)
{
    if (!b || !b->uploaded) return;
    memset(b->uploaded, 0, b->num_images);
    b->vram_uploaded = 0;
}

void ui_assets_set_filter(UiBundle *b, int linear)
{
    if (b) b->filter_linear = linear ? 1 : 0;
}

/* Comparacao limitada ao campo fixo do arquivo (nome 24 B, grupo
 * de layout 16 B): nunca le alem do campo, mesmo se um bundle
 * futuro vier sem o NUL que a validacao do load_mem exige. */
static int field_eq(const u8 *field, int field_size, const char *s)
{
    const u8 *nul = memchr(field, 0, field_size);
    if (!nul) return 0;
    size_t len = (size_t)(nul - field);
    return strlen(s) == len && memcmp(field, s, len) == 0;
}

int ui_assets_find(const UiBundle *b, const char *name)
{
    if (!ui_assets_valid(b) || !name) return -1;
    /* Cache direto (fps30): menu/HUD buscam os mesmos nomes todo
     * frame e a varredura linear custava ate 173 strcmp/desenho
     * na selecao. Hit so vale apos validar o nome na entrada
     * cacheada (bundle trocado no mesmo endereco nao engana). */
    static struct {
        const u8 *data; int num; int idx; char name[UI_MAX_NAME];
    } cache[64];
    unsigned h = 2166136261u;
    for (const char *p = name; *p; p++)
        h = (h ^ (u8)*p) * 16777619u;
    h ^= (unsigned)(size_t)b->data >> 4;
    int slot = (int)(h & 63u);
    if (cache[slot].data == b->data &&
        cache[slot].num == b->num_images &&
        cache[slot].idx >= 0 && cache[slot].idx < b->num_images &&
        strcmp(cache[slot].name, name) == 0 &&
        field_eq(image_entry(b, cache[slot].idx), UI_MAX_NAME,
                 name))
        return cache[slot].idx;
    for (int i = 0; i < b->num_images; i++)
        if (field_eq(image_entry(b, i), UI_MAX_NAME, name)) {
            if (strlen(name) < UI_MAX_NAME) {
                cache[slot].data = b->data;
                cache[slot].num = b->num_images;
                cache[slot].idx = i;
                snprintf(cache[slot].name, UI_MAX_NAME, "%s", name);
            }
            return i;
        }
    return -1;
}

int ui_assets_image_info(const UiBundle *b, const char *name,
                         int *w, int *h, int *origin_x, int *origin_y)
{
    int i = ui_assets_find(b, name);
    if (i < 0) return -1;
    const u8 *e = image_entry(b, i);
    int f = img_factor(e); /* front 32: geometria logic DS */
    if (w) *w = rd16(e + 28) / f;
    if (h) *h = rd16(e + 30) / f;
    if (origin_x) *origin_x = rds16(e + 24) / f;
    if (origin_y) *origin_y = rds16(e + 26) / f;
    return 0;
}

static int g_upload_budget = -1; /* <0 without cap */
static int g_uploads_frame = 0;
void ui_assets_upload_budget_reset(int bytes)
{
    g_upload_budget = bytes;
    g_uploads_frame = 0;
}

static int upload_image(GSGLOBAL *gs, UiBundle *b, int idx)
{
    /* uploaded: 0=nao, 1=residente, 2=nao coube na VRAM (fase
     * 15D: nao tenta de novo a cada frame nem desenha com
     * Vram=0, que e' o framebuffer -- visual bugado). */
    if (b->uploaded[idx]) return 0;
    const u8 *e = image_entry(b, idx);
    int tw = rd16(e + 32), th = rd16(e + 34);
    u8 fmt = e[36]; /* 0=PSMT8 1=PSMT4 2=CT32 */
    GSTEXTURE *gt = &b->textures[idx];
    memset(gt, 0, sizeof(*gt));
    gt->Width = tw;
    gt->Height = th;
    gt->PSM = (fmt == 1) ? GS_PSM_T4 : (fmt == 2) ? GS_PSM_CT32 : GS_PSM_T8;
    gt->ClutPSM = GS_PSM_CT32;
    gt->ClutStorageMode = 0; /* CSM1: CLUT PSMT8 already comes swizzlada */
    gt->Filter = (b->filter_linear || img_linear(e))
        ? GS_FILTER_LINEAR : GS_FILTER_NEAREST; /* front 32 */
    gt->Mem = (u32 *)(b->data + rd32(e + 40));
    gt->Clut = (u32 *)(b->data + rd32(e + 48));
    u32 data_bytes = gsKit_texture_size(tw, th, gt->PSM);
    u32 clut_bytes = (fmt == 2) ? 0
                     : (fmt == 0) ? gsKit_texture_size(16, 16, GS_PSM_CT32)
                                  : gsKit_texture_size(8, 2, GS_PSM_CT32);
    u32 need = ((data_bytes + clut_bytes) + 255u) & ~255u;
    if (g_upload_budget >= 0 && g_uploads_frame > 0 &&
        (int)need > g_upload_budget)
        return 0; /* pending: goes up no next frame */
    /* Teto de contagem (fps30): muitas texturas pequenas num
     * frame = muitas transferencias DMA seguidas; espalha. */
    if (g_upload_budget >= 0 && g_uploads_frame >= 8)
        return 0;
    if (gs->CurrentPointer != 0 &&
        gs->CurrentPointer + need > 4u * 1024u * 1024u) {
        b->uploaded[idx] = 2;
        return 0;
    }
    gt->Vram = gsKit_vram_alloc(gs, data_bytes, GSKIT_ALLOC_USERBUFFER);
    gt->VramClut = clut_bytes
        ? gsKit_vram_alloc(gs, clut_bytes, GSKIT_ALLOC_USERBUFFER) : 0;
    if (!gt->Vram || (clut_bytes && !gt->VramClut)) {
        b->uploaded[idx] = 2;
        return 0;
    }
    gsKit_texture_upload(gs, gt);
    b->uploaded[idx] = 1;
    if (g_upload_budget >= 0) {
        g_upload_budget -= (int)need;
        if (g_upload_budget < 0) g_upload_budget = 0;
        g_uploads_frame++;
    }
    b->vram_uploaded += data_bytes + clut_bytes;
    return (int)(data_bytes + clut_bytes);
}

int ui_assets_preupload(GSGLOBAL *gs, UiBundle *b, const char *prefix)
{
    if (!gs || !ui_assets_valid(b)) return -1;
    int saved_budget = g_upload_budget;
    g_upload_budget = -1; /* preupload e' in screen of load */
    int total = 0;
    size_t plen = prefix ? strlen(prefix) : 0;
    for (int i = 0; i < b->num_images; i++) {
        const char *n = (const char *)image_entry(b, i);
        if (plen && strncmp(n, prefix, plen) != 0) continue;
        total += upload_image(gs, b, i);
    }
    g_upload_budget = saved_budget;
    return total;
}

/* Draws sub-retangulo (texels u0,v0..u1,v1) in (dx,dy,dw,dh) tela. */
static int draw_rect(GSGLOBAL *gs, UiBundle *b, int idx,
                     float dx, float dy, float dw, float dh,
                     float u0, float v0, float u1, float v1, int z)
{
    if (dw <= 0 || dh <= 0 || u1 <= u0 || v1 <= v0) return 0;
    upload_image(gs, b, idx);
    if (b->uploaded[idx] != 1) return 0; /* VRAM full: not draws lixo */
    gsKit_prim_sprite_texture(gs, &b->textures[idx],
                              dx, dy, u0, v0, dx + dw, dy + dh, u1, v1,
                              z, GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0));
    return 1;
}

int ui_draw_image(GSGLOBAL *gs, UiBundle *b, const char *name,
                  float x, float y, float scale, int z)
{
    if (!gs || !ui_assets_valid(b) || scale <= 0) return 0;
    int idx = ui_assets_find(b, name);
    if (idx < 0) return 0;
    const u8 *e = image_entry(b, idx);
    float sc = scale / (float)img_factor(e); /* front 32 */
    float dx = x + rds16(e + 24) * sc;
    float dy = y + rds16(e + 26) * sc;
    return draw_rect(gs, b, idx, dx, dy,
                     rd16(e + 28) * sc, rd16(e + 30) * sc,
                     0, 0, rd16(e + 28), rd16(e + 30), z);
}

/* Frente 23 (PAR): a tela DS 256x192 mapeada p/ a tela unica
 * 640x448 exibida em 4:3. Escala uniforme (2,104) deixava toda
 * arte deste caminho (titulos, paineis, picture) 6,7% espremida
 * na horizontal ao lado dos botoes ui_img e do fundo ui_full, que
 * ja tem PAR. Agora sx/sy = 1,0714 (sem distorcao na exibicao),
 * com a tela DS centrada em x=320 (mesmo centro dos botoes e do
 * rodape) e dentro da area segura: x=40..600, y=28..420.
 * menu_bnll_map() (menu.c) usa EXATAMENTE este mapa p/ o texto
 * BNLL cair sobre os paineis desenhados aqui. */
static void ui_ds_scales(float *sx, float *sy)
{
    /* width limitada by the margem right safe (600-320=280) */
    float w = 2.0f * (MKDS_SAFE_RIGHT - MKDS_SCREEN_W * 0.5f);
    *sx = w / 256.0f;                 /* 560/256 = 2,1875 */
    *sy = *sx / 1.0714286f;           /* 2,0417; h = 392 */
}
float ui_ds_scale(void)
{
    float sx, sy;
    ui_ds_scales(&sx, &sy);
    return sy; /* scale vertical (compatibilidade) */
}

void ui_ds_origin(float *x, float *y)
{
    float sx, sy;
    ui_ds_scales(&sx, &sy);
    if (x) *x = (MKDS_SCREEN_W - 256.0f * sx) * 0.5f;
    if (y) *y = (MKDS_SCREEN_H - 192.0f * sy) * 0.5f;
}

int ui_draw_image_ds(GSGLOBAL *gs, UiBundle *b, const char *name,
                     float ds_x, float ds_y, int z)
{
    float ox, oy, sx, sy;
    ui_ds_scales(&sx, &sy);
    ui_ds_origin(&ox, &oy);
    return ui_draw_image_xy(gs, b, name, ox + ds_x * sx,
                            oy + ds_y * sy, sx, sy, z);
}

/* Fase 15 frente E: ver ui_assets.h (PAR do framebuffer 640x448
 * exibido em 4:3; sx/sy = 1,0714 p/ arte DS sem distorcao). */
int ui_draw_image_xy(GSGLOBAL *gs, UiBundle *b, const char *name,
                     float x, float y, float sx, float sy, int z)
{
    if (!gs || !ui_assets_valid(b) || sx <= 0 || sy <= 0) return 0;
    int idx = ui_assets_find(b, name);
    if (idx < 0) return 0;
    const u8 *e = image_entry(b, idx);
    float f = (float)img_factor(e); /* front 32 */
    float dx = x + rds16(e + 24) * (sx / f);
    float dy = y + rds16(e + 26) * (sy / f);
    return draw_rect(gs, b, idx, dx, dy,
                     rd16(e + 28) * (sx / f), rd16(e + 30) * (sy / f),
                     0, 0, rd16(e + 28), rd16(e + 30), z);
}

int ui_draw_image_full(GSGLOBAL *gs, UiBundle *b, const char *name,
                       int z)
{
    int w, h;
    if (!gs || ui_assets_image_info(b, name, &w, &h, NULL, NULL) != 0)
        return 0;
    /* Origem dos fundos e' (0,0); ancora em (0,0) com sx/sy que
     * cobrem o framebuffer inteiro (sem moldura de clear). */
    return ui_draw_image_xy(gs, b, name, 0, 0,
                            (float)MKDS_SCREEN_W / (float)w,
                            (float)MKDS_SCREEN_H / (float)h, z);
}


int ui_layout_count(const UiBundle *b, const char *group)
{
    if (!ui_assets_valid(b) || !group) return 0;
    int n = 0;
    for (int i = 0; i < b->num_layouts; i++)
        if (field_eq(layout_entry(b, i), 16, group)) n++;
    return n;
}

int ui_layout_entry(const UiBundle *b, const char *group, int index,
                    char *image_name, int name_cap,
                    int *x, int *y, int *flags)
{
    if (!ui_assets_valid(b) || !group || index < 0) return -1;
    int seen = 0;
    for (int i = 0; i < b->num_layouts; i++) {
        const u8 *l = layout_entry(b, i);
        if (!field_eq(l, 16, group)) continue;
        if (seen++ != index) continue;
        int img = rd16(l + 16);
        if (img >= b->num_images) return -2;
        if (image_name && name_cap > 0)
            snprintf(image_name, name_cap, "%s",
                     (const char *)image_entry(b, img));
        if (x) *x = rds16(l + 18);
        if (y) *y = rds16(l + 20);
        if (flags) *flags = rd16(l + 22);
        return 0;
    }
    return -1;
}

int ui_draw_layout(GSGLOBAL *gs, UiBundle *b, const char *group,
                   int first, int count, int z)
{
    if (!gs || !ui_assets_valid(b) || !group) return 0;
    int total = ui_layout_count(b, group);
    if (first < 0) first = 0;
    if (count < 0 || first + count > total) count = total - first;
    int drawn = 0;
    for (int i = first; i < first + count; i++) {
        char name[UI_MAX_NAME];
        int x, y;
        if (ui_layout_entry(b, group, i, name, sizeof(name), &x, &y,
                            NULL) != 0)
            continue;
        drawn += ui_draw_image_ds(gs, b, name, (float)x, (float)y, z);
    }
    return drawn;
}

/* ---- box of item: names in the order ITEM_* of items.h (0..17) ---- */
static const char *const item_icon_names[18] = {
    "item_green_shell",  /* 0 ITEM_GREEN_SHELL */
    "item_red_shell",    /* 1 ITEM_RED_SHELL */
    "item_banana",       /* 2 ITEM_BANANA */
    "item_fake_box",     /* 3 ITEM_FAKE_BOX */
    "item_mushroom",     /* 4 ITEM_MUSHROOM */
    "item_mushroom3",    /* 5 ITEM_MUSHROOM3 */
    "item_bobomb",       /* 6 ITEM_BOBOMB */
    "item_blue_shell",   /* 7 ITEM_SPINY_SHELL */
    "item_lightning",    /* 8 ITEM_LIGHTNING */
    "item_green_shell3", /* 9 ITEM_GREEN_SHELL3 */
    "item_banana3",      /* 10 ITEM_BANANA3 */
    "item_red_shell3",   /* 11 ITEM_RED_SHELL3 */
    "item_star",         /* 12 ITEM_STAR */
    "item_golden_mush",  /* 13 ITEM_GOLD_MUSHROOM */
    "item_bullet",       /* 14 ITEM_BULLET_BILL */
    "item_blooper",      /* 15 ITEM_BLOOPER */
    "item_boo",          /* 16 ITEM_BOO */
    "item_fake_box",     /* 17 ITEM_BOUNCING_BOX: sem icone proprio
                            no race_m; fake box e' o mais proximo */
};

const char *ui_item_icon_name(int item_id)
{
    if (item_id < 0 || item_id >= 18) return NULL;
    return item_icon_names[item_id];
}

/* Geometria DS: moldura 38x38 (origem -19,-19), icone 32x32 centrado
 * com margem de 3 px. Icone desenhado recortado na janela interna. */
static int draw_icon_clipped(GSGLOBAL *gs, UiBundle *b, int item_id,
                             float win_x, float win_y, float scale,
                             float y_off_ds, int z)
{
    const char *name = ui_item_icon_name(item_id);
    if (!name) return 0;
    int idx = ui_assets_find(b, name);
    if (idx < 0) return 0;
    const u8 *e = image_entry(b, idx);
    int f = img_factor(e); /* front 32: geometria logic, UV fisico */
    int w = rd16(e + 28) / f, h = rd16(e + 30) / f;
    /* icon ancorado no center of the window (source of the celula = center) */
    float dx = win_x + (16.0f + rds16(e + 24) / f) * scale;
    float dy = win_y + (16.0f + rds16(e + 26) / f + y_off_ds) * scale;
    float dw = w * scale, dh = h * scale;
    float u0 = 0, v0 = 0, u1 = rd16(e + 28), v1 = rd16(e + 30);
    float win_w = 32.0f * scale, win_h = 32.0f * scale;
    if (dx < win_x) { u0 += (win_x - dx) / scale * f; dw -= win_x - dx; dx = win_x; }
    if (dy < win_y) { v0 += (win_y - dy) / scale * f; dh -= win_y - dy; dy = win_y; }
    if (dx + dw > win_x + win_w) { u1 -= (dx + dw - win_x - win_w) / scale * f; dw = win_x + win_w - dx; }
    if (dy + dh > win_y + win_h) { v1 -= (dy + dh - win_y - win_h) / scale * f; dh = win_y + win_h - dy; }
    return draw_rect(gs, b, idx, dx, dy, dw, dh, u0, v0, u1, v1, z);
}

int ui_draw_item_box(GSGLOBAL *gs, UiBundle *b, float x, float y,
                     float scale, int z, int item_id)
{
    if (!gs || !ui_assets_valid(b) || scale <= 0) return 0;
    int drawn = ui_draw_image(gs, b, "itembox_frame",
                              x + 19.0f * scale, y + 19.0f * scale,
                              scale, z);
    if (item_id >= 0 && item_id < 18)
        drawn |= draw_icon_clipped(gs, b, item_id,
                                   x + 3.0f * scale, y + 3.0f * scale,
                                   scale, 0, z + 1);
    return drawn;
}

int ui_draw_item_roulette(GSGLOBAL *gs, UiBundle *b, float x, float y,
                          float scale, int z, int upper_item,
                          int lower_item, int scroll_y_px, int running)
{
    if (!gs || !ui_assets_valid(b) || scale <= 0) return 0;
    int drawn = ui_draw_image(gs, b, "itembox_frame",
                              x + 19.0f * scale, y + 19.0f * scale,
                              scale, z);
    float win_x = x + 3.0f * scale, win_y = y + 3.0f * scale;
    if (!running || scroll_y_px <= 0) {
        drawn |= draw_icon_clipped(gs, b, lower_item, win_x, win_y,
                                   scale, 0, z + 1);
        return drawn;
    }
    if (scroll_y_px > 32) scroll_y_px = 32;
    /* tira rolando p/ down: lower exits by down, upper enters by up */
    drawn |= draw_icon_clipped(gs, b, lower_item, win_x, win_y, scale,
                               (float)scroll_y_px, z + 1);
    drawn |= draw_icon_clipped(gs, b, upper_item, win_x, win_y, scale,
                               (float)scroll_y_px - 32.0f, z + 1);
    return drawn;
}
