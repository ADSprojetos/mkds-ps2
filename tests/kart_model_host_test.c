/* kart_model_host_test.c - frente 10: modelos de kart/piloto
 * bonitos e inteiros. Trava: pneu redondo kart_tire_* presente nos
 * 39 bundles (3 rodas no Zipper/ROB-LGS, 4 nos demais), centros de
 * roda calculados, LOD do pneu longe (dist>110 nao desenha, igual
 * ao piloto E_*), giro/esterco mudam os vertices emitidos, cores
 * de material kartcrsmat/menu com piso de ambient+emission (a
 * lateral nao sai preta) e filtro linear opt-in.
 *
 * Compilar: gcc -Wall -Wextra -Itests/shim -Iinclude \
 *   tests/kart_model_host_test.c src/scene.c src/mesh.c \
 *   -lm -o /tmp/kart_model_host_test
 * Rodar da raiz do projeto (assets/karts/k00..k38 novos).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "scene.h"

static int rec_verts, rec_rmin, rec_rmax;
static float rec_xsum;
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
        rec_xsum += verts[i].xyz2.sx * verts[i].xyz2.sx +
                    verts[i].xyz2.sy * verts[i].xyz2.sy;
        if (verts[i].rgbaq.r < rec_rmin) rec_rmin = verts[i].rgbaq.r;
        if (verts[i].rgbaq.r > rec_rmax) rec_rmax = verts[i].rgbaq.r;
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

    for (int ki = 0; ki < 39; ki++) {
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
        int tire = -1;
        for (int mi = 0; mi < sc.model_count; mi++)
            if (sc.models[mi].tire_wheels > 0) tire = mi;
        CHECK(tire >= 0, "%s tem modelo kart_tire_*", path);
        if (tire >= 0) {
            int want = (ki == 22 || ki == 24) ? 3 : 4;
            int got = 0;
            for (int w = 0; w < 4; w++) {
                float *c = sc.models[tire].tire_center[w];
                if (c[0] != 0.0f || c[1] != 0.0f || c[2] != 0.0f)
                    got++;
            }
            CHECK(got == want, "%s rodas=%d esperado=%d", path, got,
                  want);
            CHECK(sc.models[tire].mesh.index_count ==
                  (u32)(want * 32 * 3) ||
                  sc.models[tire].mesh.index_count ==
                  (u32)(want * 20 * 3),
                  "%s tris pneu=%u", path,
                  sc.models[tire].mesh.index_count / 3);
        }
        scene_free(&sc);
        free(buf);
    }

    /* k00: desenho perto/longe, giro, esterco, cores, filtro */
    long size;
    void *buf = read_file("assets/karts/k00.mk2m", &size);
    CHECK(buf != NULL, "k00 legivel");
    if (buf) {
        Scene sc;
        CHECK(scene_load(&sc, buf, size) == 0, "k00 scene_load");
        scene_upload_textures(&sc, &gs, buf);
        MeshCamera cam; memset(&cam, 0, sizeof(cam));
        cam.fov_y_deg = 55.0f; cam.near_z = 0.5f; cam.far_z = 500.0f;
        cam.width = 640; cam.height = 448;
        float eye[3] = { 6.0f, 4.0f, 9.0f };
        float tgt[3] = { 0.0f, 1.0f, 0.0f };
        float up[3] = { 0.0f, 1.0f, 0.0f };
        mesh_camera_look_at(&cam, eye, tgt, up);
        MeshMat34 model; mesh_mat_identity(&model);
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) model.m[r][c] *= 3.2f;

        MeshStats st; memset(&st, 0, sizeof(st));
        rec_verts = 0; rec_xsum = 0.0f;
        scene_draw_kart_ex2(&sc, &gs, &model, &cam, &st, 10.0f, 0,
                            0.0f, 0.0f);
        int near_verts = rec_verts;
        float x0 = rec_xsum;
        CHECK(near_verts > 0, "k00 perto verts=%d", near_verts);

        memset(&st, 0, sizeof(st));
        rec_verts = 0;
        scene_draw_kart_ex2(&sc, &gs, &model, &cam, &st, 150.0f, 0,
                            0.0f, 0.0f);
        CHECK(rec_verts < near_verts,
              "k00 longe (LOD pneu+piloto) verts=%d < perto=%d",
              rec_verts, near_verts);

        memset(&st, 0, sizeof(st));
        rec_verts = 0; rec_xsum = 0.0f;
        scene_draw_kart_ex2(&sc, &gs, &model, &cam, &st, 10.0f, 0,
                            1.2f, 0.0f);
        CHECK(fabsf(rec_xsum - x0) > 1.0f,
              "giro do pneu muda vertices (dx=%.1f)", rec_xsum - x0);

        memset(&st, 0, sizeof(st));
        rec_verts = 0; rec_xsum = 0.0f;
        scene_draw_kart_ex2(&sc, &gs, &model, &cam, &st, 10.0f, 0,
                            0.0f, 0.3f);
        CHECK(fabsf(rec_xsum - x0) > 1.0f,
              "esterco muda vertices (dx=%.1f)", rec_xsum - x0);

        /* cores: sem cores do curso, lateral (normal horizontal,
         * luz 0 de cima) sai ~0; com kartcrsmat, piso >= 40/128 */
        MeshEnv env; memset(&env, 0, sizeof(env));
        env.lights_on = 1;
        env.light_dir[0][1] = -1.0f;
        env.light_color[0][0] = env.light_color[0][1] =
            env.light_color[0][2] = 128;
        mesh_set_env(&env);
        memset(&st, 0, sizeof(st));
        rec_verts = 0; rec_rmin = 255; rec_rmax = 0;
        scene_draw_kart_ex2(&sc, &gs, &model, &cam, &st, 10.0f, 0,
                            0.0f, 0.0f);
        int rmin_sem = rec_rmin;
        scene_set_kart_course_colors(&sc, 1);
        memset(&st, 0, sizeof(st));
        rec_verts = 0; rec_rmin = 255; rec_rmax = 0;
        scene_draw_kart_ex2(&sc, &gs, &model, &cam, &st, 10.0f, 0,
                            0.0f, 0.0f);
        CHECK(rec_rmin >= 40,
              "piso de cor com kartcrsmat rmin=%d (sem=%d)",
              rec_rmin, rmin_sem);
        CHECK(rec_rmax >= 120, "topo continua claro rmax=%d",
              rec_rmax);
        mesh_set_env(NULL);

        scene_set_texture_filter(&sc, 1);
        int linear = 1;
        for (int t = 0; t < sc.texture_count; t++)
            if (sc.textures[t].Filter != GS_FILTER_LINEAR)
                linear = 0;
        CHECK(linear, "filtro linear aplicado");
        scene_free(&sc);
        free(buf);
    }

    printf("kart_model: %d checks, %d falhas\n", checks, fails);
    return fails ? 1 : 0;
}
