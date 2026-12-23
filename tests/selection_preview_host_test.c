/* selection_preview_host_test.c - regressao "bonecos nao aparecem
 * na selecao" (relato 2026-12-22, pacote blocos-memoria).
 *
 * Causa provada: o fundo xadrez da selecao era desenhado antes do
 * preview com z=65190; o preview emite iz~1348..3232 e, com
 * ZTST=GEQUAL (z maior vence), todo triangulo do boneco perdia o
 * depth test. Correcao: fundo com z=1 na selecao
 * (menu_draw_loading_bg_z). Este teste carrega os 27 karts reais,
 * desenha o preview de cada um e afirma: vertices > 0, izmin > 1
 * (acima do fundo novo) e izmax < 65190 (documenta que o fundo
 * antigo vencia). Tambem afirma que alpha_scale da corrida nao
 * vaza p/ o preview apos mesh_set_env(NULL).
 *
 * Compilar: gcc -Wall -Wextra -Itests/shim -Iinclude \
 *   tests/selection_preview_host_test.c src/scene.c src/mesh.c \
 *   -lm -o /tmp/selection_preview_host_test
 * Rodar da raiz do projeto: /tmp/selection_preview_host_test
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scene.h"
#include "menu.h"

static int rec_verts, alpha_max;
static int izmin, izmax;
static u32 vram_next = 0x100000;

u32 gsKit_vram_alloc(GSGLOBAL *gs, u32 size, u8 type)
{ (void)gs; (void)type; u32 r = vram_next;
  vram_next += (size + 8191) & ~8191u; return r; }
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
{ (void)gs; (void)tex; }
void gsKit_set_test(GSGLOBAL *gs, u8 preset) { (void)gs; (void)preset; }
void gsKit_prim_list_triangle_goraud_texture_stq_3d(
    GSGLOBAL *gs, GSTEXTURE *tex, int count,
    const GSPRIMSTQPOINT *verts)
{
    (void)gs; (void)tex;
    for (int i = 0; i < count; i++) {
        int iz = verts[i].xyz2.iz;
        if (iz < izmin) izmin = iz;
        if (iz > izmax) izmax = iz;
        if (verts[i].rgbaq.a > alpha_max)
            alpha_max = verts[i].rgbaq.a;
    }
    rec_verts += count;
}

static int checks, fails;
#define CHECK(cond, ...) do { checks++; \
    if (!(cond)) { fails++; printf("FALHOU: "); \
        printf(__VA_ARGS__); printf("\n"); } } while (0)

static void *read_file(const char *path, long *size_out)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *buf = malloc(size);
    if (!buf || fread(buf, 1, size, f) != (size_t)size) {
        fclose(f); free(buf); return NULL;
    }
    fclose(f);
    *size_out = size;
    return buf;
}

int main(void)
{
    GSTEST test; memset(&test, 0, sizeof(test));
    GSGLOBAL gs; memset(&gs, 0, sizeof(gs));
    gs.Width = 640; gs.Height = 448; gs.Test = &test;

    for (int ki = 0; ki < 27; ki++) {
        char path[64];
        snprintf(path, sizeof(path), "assets/karts/k%02d.mk2m", ki);
        long size;
        void *buf = read_file(path, &size);
        CHECK(buf != NULL, "%s legivel", path);
        if (!buf) continue;
        Scene sc;
        int rc = scene_load(&sc, buf, size);
        CHECK(rc == 0, "%s scene_load rc=%d", path, rc);
        if (rc != 0) { free(buf); continue; }
        scene_upload_textures(&sc, &gs, buf);
        rec_verts = 0; izmin = 1 << 30; izmax = 0; alpha_max = 0;
        MeshStats stats; memset(&stats, 0, sizeof(stats));
        scene_draw_preview(&sc, &gs, 0.6f, MENU_PREVIEW_X,
                           MENU_PREVIEW_Y, MENU_PREVIEW_W,
                           MENU_PREVIEW_H, 3.2f, &stats);
        CHECK(rec_verts > 0, "%s preview vertices=%d", path,
              rec_verts);
        CHECK(izmin > 1, "%s izmin=%d acima do fundo z=1", path,
              izmin);
        CHECK(izmax < 65190,
              "%s izmax=%d (fundo antigo 65190 vencia)", path,
              izmax);
        scene_free(&sc);
        free(buf);
    }

    /* Alpha vazado da corrida: env com alpha_scale baixo, depois
     * mesh_set_env(NULL) -- preview tem que voltar opaco. */
    {
        long size;
        void *buf = read_file("assets/karts/k00.mk2m", &size);
        CHECK(buf != NULL, "k00 p/ alpha");
        if (buf) {
            Scene sc;
            if (scene_load(&sc, buf, size) == 0) {
                scene_upload_textures(&sc, &gs, buf);
                MeshEnv env; memset(&env, 0, sizeof(env));
                env.alpha_scale = 0.05f;
                mesh_set_env(&env);
                mesh_set_env(NULL);
                rec_verts = 0; izmin = 1 << 30; izmax = 0;
                alpha_max = 0;
                MeshStats stats; memset(&stats, 0, sizeof(stats));
                scene_draw_preview(&sc, &gs, 0.6f, MENU_PREVIEW_X,
                                   MENU_PREVIEW_Y, MENU_PREVIEW_W,
                                   MENU_PREVIEW_H, 3.2f, &stats);
                CHECK(alpha_max >= 100,
                      "alpha apos env NULL = %d (opaco ~128)",
                      alpha_max);
                scene_free(&sc);
            }
            free(buf);
        }
    }

    printf("selection_preview: %d checks, %d falhas\n", checks,
           fails);
    return fails ? 1 : 0;
}
