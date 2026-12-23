/* ui_host_test.c - runtime MK2U no host (shim gsKit, sem ROM).
 * gcc -Wall -Wextra -Itests/shim -Iinclude tests/ui_host_test.c \
 *     src/ui_assets.c -o /tmp/ui_host_test
 * Monta um MK2U sintetico em memoria (2 imagens PSMT4 + 1 layout),
 * valida parse/find/info/layout, desenho (conta sprites), caixa de
 * item/roleta com icones sinteticos e fallback sem asset. A
 * validacao dos bundles reais gerados da ROM e' tools/extractor/
 * validar_ui.py. */
#include <stdio.h>
#include <string.h>
#include "ui_assets.h"

static int checks, fails, sprite_count, upload_count;
static float last_x1, last_y1, last_x2, last_y2;
#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FALHOU %s:%d: ", __FILE__, __LINE__); \
                   printf(__VA_ARGS__); printf("\n"); } \
} while (0)

/* stubs gsKit (shim) */
static u32 vram_next = 0x100000;
u32 gsKit_vram_alloc(GSGLOBAL *gs, u32 size, u8 type)
{ (void)gs; (void)type; u32 r = vram_next; vram_next += size; return r; }
u32 gsKit_texture_size(int w, int h, int psm)
{ /* frente 28: footprint VRAM real do gsKit (blocos 256 B,
   * minimo de pagina), nao bytes crus - ver scene.c */
  int bw, bh, grp;
  if (psm == GS_PSM_CT32) { bw = (w + 7) / 8; bh = (h + 7) / 8; grp = 0; }
  else if (psm == GS_PSM_T8) { bw = (w + 15) / 16; bh = (h + 15) / 16; grp = 0; }
  else if (psm == GS_PSM_CT16) { bw = (w + 15) / 16; bh = (h + 7) / 8; grp = 1; }
  else { bw = (w + 31) / 32; bh = (h + 15) / 16; grp = 1; }
#define AL28(x, n) (((x) + (n) - 1) / (n) * (n))
  if (!grp) {
    if (bw < 3) {
      if (bh < 2) return (u32)(bw * bh * 256);
      if (bh >= 3) return (u32)(AL28(bw,2) * AL28(bh,2) * 256);
    } else if (bw < 5) {
      if (bh >= 3) return (u32)(AL28(bw,2) * AL28(bh,2) * 256);
    } else if (bw >= 9) return (u32)(AL28(bw,8) * AL28(bh,4) * 256);
    if (bh < 5) return (u32)(AL28(bw,8) * AL28(bh,4) * 256);
    return (u32)(AL28(bw,4) * AL28(bh,4) * 256);
  }
  if (bw < 2) {
    if (bh < 3) return (u32)(bw * bh * 256);
  } else if (bw == 2) {
    if (bh < 5) return (u32)(AL28(bw,2) * AL28(bh,2) * 256);
  } else if (bw >= 5) return (u32)(AL28(bw,4) * AL28(bh,8) * 256);
  if (bh >= 9) return (u32)(AL28(bw,4) * AL28(bh,8) * 256);
  return (u32)(AL28(bw,4) * AL28(bh,4) * 256);
#undef AL28
}
void gsKit_texture_upload(GSGLOBAL *gs, GSTEXTURE *tex)
{ (void)gs; (void)tex; upload_count++; }
void gsKit_set_test(GSGLOBAL *gs, u8 preset) { (void)gs; (void)preset; }
void gsKit_prim_sprite_texture_3d(GSGLOBAL *gs, const GSTEXTURE *tex,
                                  float x1, float y1, int iz1,
                                  float u1, float v1,
                                  float x2, float y2, int iz2,
                                  float u2, float v2, u64 color)
{ (void)gs; (void)tex; (void)iz1; (void)u1; (void)v1;
  (void)iz2; (void)u2; (void)v2; (void)color;
  last_x1 = x1; last_y1 = y1; last_x2 = x2; last_y2 = y2;
  sprite_count++; }
int assets_load_file(const char *name, void *buf, u32 buf_size)
{ (void)name; (void)buf; (void)buf_size; return -1; }

static void put16(u8 *p, int v) { p[0] = v & 0xff; p[1] = (v >> 8) & 0xff; }
static void put32(u8 *p, u32 v)
{ p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

/* MK2U sintetico: itembox_frame 38x38 (tex 64x64 PSMT4),
 * item_mushroom 32x32, goal_mr03 95x32 origem (-120,56) e
 * new_record00 256x16 origem (-128,-8) (fase 13), 1 layout. */
static u8 mk2u[8192];
static u32 build_mk2u(void)
{
    memset(mk2u, 0, sizeof(mk2u));
    memcpy(mk2u, "MK2U", 4);
    put16(mk2u + 4, 1); put16(mk2u + 6, 64);
    put32(mk2u + 12, 4);            /* imagens */
    put32(mk2u + 16, 1);            /* layouts */
    put32(mk2u + 20, 64);           /* ofs imagens */
    put32(mk2u + 24, 64 + 256);     /* ofs layouts */
    put32(mk2u + 28, 352);          /* ofs dados */
    memcpy(mk2u + 36, "hud", 4);
    struct { const char *name; int ox, oy, w, h, tw, th; } imgs[4] = {
        { "itembox_frame", -19, -19, 38, 38, 64, 64 },
        { "item_mushroom", -16, -16, 32, 32, 32, 32 },
        { "goal_mr03", -120, 56, 95, 32, 128, 32 },
        { "new_record00", -128, -8, 256, 16, 256, 16 },
    };
    u32 cursor = 352;
    for (int i = 0; i < 4; i++) {
        u8 *e = mk2u + 64 + i * 64;
        memcpy(e, imgs[i].name, strlen(imgs[i].name));
        put16(e + 24, imgs[i].ox); put16(e + 26, imgs[i].oy);
        put16(e + 28, imgs[i].w);  put16(e + 30, imgs[i].h);
        put16(e + 32, imgs[i].tw); put16(e + 34, imgs[i].th);
        e[36] = 1; e[37] = 3; put16(e + 38, 2);
        u32 dsize = (u32)(imgs[i].tw * imgs[i].th / 2);
        put32(e + 40, cursor); put32(e + 44, dsize);
        memset(mk2u + cursor, 0x11, dsize);
        cursor += dsize;
        put32(e + 48, cursor); put32(e + 52, 64);
        cursor += 64;
        put32(e + 56, dsize + 64);
    }
    u8 *l = mk2u + 64 + 256;
    memcpy(l, "mode_s", 7);
    put16(l + 16, 0); put16(l + 18, 56); put16(l + 20, 22);
    put32(mk2u + 32, cursor);
    return cursor;
}

int main(void)
{
    GSGLOBAL gs; memset(&gs, 0, sizeof(gs));
    UiBundle b; memset(&b, 0, sizeof(b)); /* contrato load_*: zerado */
    u32 size = build_mk2u();
    CHECK(ui_assets_load_mem(&b, mk2u, size) == 0, "parse MK2U sintetico");
    CHECK(b.filter_linear == 0, "UI nearest igual ao DS (fase 14)");
    CHECK(ui_assets_valid(&b) && b.num_images == 4 && b.num_layouts == 1,
          "contagens %d/%d", b.num_images, b.num_layouts);
    CHECK(strcmp(b.bundle_name, "hud") == 0, "nome do bundle");
    int w, h, ox, oy;
    CHECK(ui_assets_image_info(&b, "itembox_frame", &w, &h, &ox, &oy) == 0 &&
          w == 38 && h == 38 && ox == -19 && oy == -19,
          "info moldura %dx%d orig %d,%d", w, h, ox, oy);
    CHECK(ui_assets_find(&b, "nao_existe") < 0, "find ausente");
    /* fase 13: nota de missao + cabecalho NEW RECORD */
    CHECK(ui_assets_image_info(&b, "goal_mr03", &w, &h, &ox, &oy) == 0 &&
          w == 95 && h == 32 && ox == -120 && oy == 56,
          "info goal_mr03 %dx%d orig %d,%d", w, h, ox, oy);
    CHECK(ui_assets_image_info(&b, "new_record00", &w, &h, &ox, &oy) == 0 &&
          w == 256 && h == 16 && ox == -128 && oy == -8,
          "info new_record00 %dx%d orig %d,%d", w, h, ox, oy);
    sprite_count = 0;
    CHECK(ui_draw_image_ds(&gs, &b, "goal_mr03", 128, 96, 100) == 1 &&
          sprite_count == 1, "desenha goal_mr na ancora DS original");
    CHECK(ui_draw_image_ds(&gs, &b, "goal_mr99", 128, 96, 100) == 0,
          "goal_mr ausente (asset antigo) retorna 0 p/ fallback");
    /* Frente 23 (PAR): ui_ds nao espreme mais 6,7% -- sx/sy =
     * 1,0714, tela DS x=40..600/y=28..420 centrada em 320.
     * goal_mr03 95x32 origem (-120,56) na ancora (128,96):
     * x=57,5..265,3, y=338,3..403,7. */
    sprite_count = 0;
    CHECK(ui_draw_image_ds(&gs, &b, "goal_mr03", 128, 96, 100) == 1 &&
          last_x1 > 57.0f && last_x1 < 58.0f &&
          last_y1 > 338.0f && last_y1 < 339.0f &&
          (last_x2 - last_x1) / 95.0f > 2.187f &&
          (last_x2 - last_x1) / 95.0f < 2.188f &&
          (last_y2 - last_y1) / 32.0f > 2.041f &&
          (last_y2 - last_y1) / 32.0f < 2.042f,
          "ui_ds PAR sx=%.4f sy=%.4f em %.1f,%.1f",
          (last_x2 - last_x1) / 95.0f, (last_y2 - last_y1) / 32.0f,
          last_x1, last_y1);
    CHECK(ui_ds_scale() > 2.041f && ui_ds_scale() < 2.042f,
          "ui_ds_scale = sy do PAR (%.4f)", ui_ds_scale());
    CHECK(ui_layout_count(&b, "mode_s") == 1, "layout count");
    char name[24]; int x, y, flags;
    CHECK(ui_layout_entry(&b, "mode_s", 0, name, sizeof(name),
                          &x, &y, &flags) == 0 &&
          strcmp(name, "itembox_frame") == 0 && x == 56 && y == 22,
          "layout entry %s %d,%d", name, x, y);
    /* desenho lazy: 1 upload na primeira vez, 0 na segunda */
    sprite_count = upload_count = 0;
    CHECK(ui_draw_image(&gs, &b, "itembox_frame", 100, 100, 2.0f, 100) == 1,
          "desenha moldura");
    CHECK(sprite_count == 1 && upload_count == 1,
          "sprites/uploads %d/%d", sprite_count, upload_count);
    ui_draw_image(&gs, &b, "itembox_frame", 100, 100, 2.0f, 100);
    CHECK(upload_count == 1, "segundo desenho nao re-sobe");
    ui_assets_invalidate(&b);
    ui_draw_image(&gs, &b, "itembox_frame", 100, 100, 2.0f, 100);
    CHECK(upload_count == 2, "invalidate forca re-upload");
    CHECK(ui_assets_preupload(&gs, &b, "item") > 0, "preupload item");
    /* caixa de item: moldura + icone (ITEM_MUSHROOM=4) */
    sprite_count = 0;
    CHECK(ui_draw_item_box(&gs, &b, 32, 22, 2.0f, 65200, 4) == 1 &&
          sprite_count == 2, "item box sprites=%d", sprite_count);
    sprite_count = 0;
    CHECK(ui_draw_item_box(&gs, &b, 32, 22, 2.0f, 65200, 19) == 1 &&
          sprite_count == 1, "item box vazia sprites=%d", sprite_count);
    /* roleta: moldura + 2 icones recortados */
    sprite_count = 0;
    CHECK(ui_draw_item_roulette(&gs, &b, 32, 22, 2.0f, 65200,
                                4, 4, 16, 1) == 1 && sprite_count == 3,
          "roleta sprites=%d", sprite_count);
    CHECK(ui_item_icon_name(4) &&
          strcmp(ui_item_icon_name(4), "item_mushroom") == 0,
          "nome icone cogumelo");
    CHECK(ui_item_icon_name(19) == NULL, "ITEM_NONE sem icone");
    /* fase 15E: fundo full-bleed cobre 640x448 inteiro (sem
     * moldura de clear) e xy escala por eixo (PAR 4:3) */
    sprite_count = 0;
    CHECK(ui_draw_image_full(&gs, &b, "new_record00", 100) == 1 &&
          last_x1 == -320.0f && last_y1 == -224.0f &&
          last_x2 == 320.0f && last_y2 == 224.0f,
          "full-bleed 256x16 origem(-128,-8) -> %.1f,%.1f..%.1f,%.1f",
          last_x1, last_y1, last_x2, last_y2);
    CHECK(ui_draw_image_xy(&gs, &b, "item_mushroom", 100, 50,
                           2.5f, 2.3333f, 100) == 1 &&
          last_x2 - last_x1 > 79.9f && last_x2 - last_x1 < 80.1f &&
          last_y2 - last_y1 > 74.6f && last_y2 - last_y1 < 74.8f,
          "xy 32x32 sx2,5 sy2,333 -> %.1fx%.1f",
          last_x2 - last_x1, last_y2 - last_y1);
    CHECK(ui_draw_image_full(&gs, &b, "nao_existe", 100) == 0,
          "full-bleed ausente retorna 0");
    /* fallback limpo sem asset */
    UiBundle empty; memset(&empty, 0, sizeof(empty));
    CHECK(ui_draw_image(&gs, &empty, "itembox_frame", 0, 0, 1, 0) == 0,
          "fallback bundle vazio");
    CHECK(ui_draw_item_box(&gs, &empty, 0, 0, 2.0f, 0, 4) == 0,
          "fallback item box");
    /* teto de uploads/frame (2026-12-22, selecao): 1o upload do
     * frame sempre acontece, o seguinte fica pendente ate o
     * proximo reset de orcamento */
    ui_assets_invalidate(&b);
    upload_count = 0;
    ui_assets_upload_budget_reset(1);
    CHECK(ui_draw_image(&gs, &b, "itembox_frame", 0, 0, 1, 0) == 1 &&
          upload_count == 1, "budget: 1o upload passa");
    CHECK(ui_draw_image(&gs, &b, "item_mushroom", 0, 0, 1, 0) == 0 &&
          upload_count == 1, "budget: 2o upload pendente");
    ui_assets_upload_budget_reset(96 * 1024);
    CHECK(ui_draw_image(&gs, &b, "item_mushroom", 0, 0, 1, 0) == 1 &&
          upload_count == 2, "budget: proximo frame sobe");
    ui_assets_upload_budget_reset(-1);
    /* fase 19: recarregar libera o bundle anterior (sem vazamento;
     * prova e' rodar com LeakSanitizer) e invalido nao deixa lixo */
    CHECK(ui_assets_load_mem(&b, mk2u, size) == 0 &&
          ui_assets_valid(&b), "reload no mesmo bundle");
    CHECK(ui_assets_load_mem(&b, "XXXX", 4) != 0, "magic invalido");
    CHECK(!ui_assets_valid(&b), "invalido apos reload ruim");
    ui_assets_unload(&b);
    printf("%s: %d checks, %d falhas\n", fails ? "FALHOU" : "OK",
           checks, fails);
    return fails ? 1 : 0;
}
