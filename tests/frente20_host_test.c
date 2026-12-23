/* frente20_host_test.c - classificacao de alpha de textura (scene.c).
 * MK2M sintetico com 4 texturas PSMT8/PSMT4:
 *   tex0 opaca (paleta 20 cores, indice usado 12): a CLUT CSM1 do
 *        arquivo tem zero na posicao 12 (padding) -- ler a CLUT
 *        como linear marcava cutout (falso positivo, culling fora);
 *   tex1 cutout (alpha 0 + opaco) -> MESH_RANGE_CUTOUT;
 *   tex2 semi PSMT8 (alpha 37) -> MESH_RANGE_ALPHA (blend);
 *   tex3 semi PSMT4 (alpha 37) -> MESH_RANGE_ALPHA.
 * Compilar: gcc -Wall -Wextra -Itests/shim -Iinclude \
 *   tests/frente20_host_test.c src/scene.c src/mesh.c -lm -o /tmp/f20
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scene.h"

static u32 vram_next = 0x100000;
u32 gsKit_vram_alloc(GSGLOBAL *gs, u32 size, u8 type)
{ (void)gs; (void)type; u32 r = vram_next; vram_next += (size + 8191) & ~8191u; return r; }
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
void gsKit_prim_list_triangle_goraud_texture_stq_3d(GSGLOBAL *gs, GSTEXTURE *tex,
                                                    int count,
                                                    const GSPRIMSTQPOINT *verts)
{ (void)gs; (void)tex; (void)count; (void)verts; }

static int fails;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FALHA: %s\n", msg); fails++; } \
    else printf("ok: %s\n", msg); } while (0)

static void put16(u8 *p, int v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void put32(u8 *p, u32 v) { memcpy(p, &v, 4); }
static void putf(u8 *p, float v) { memcpy(p, &v, 4); }
static int perm(int i) { return (i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1); }

int main(void)
{
    /* layout: hdr64 modelo80 mats4*40 batches4*16 tex4*48 verts12*24
     * depois blobs (alinhados a 16) */
    enum { OFS_M = 64, OFS_MAT = 144, OFS_B = 304, OFS_T = 368,
           OFS_V = 560, OFS_D = 848 };
    static u8 buf[16384];
    memset(buf, 0, sizeof(buf));
    memcpy(buf, "MK2M", 4);
    put16(buf + 4, 1); put16(buf + 6, 64);
    put32(buf + 12, 1);            /* modelos */
    put32(buf + 16, 4);            /* materiais */
    put32(buf + 20, 4);            /* batches */
    put32(buf + 24, 4);            /* texturas */
    put32(buf + 28, 12);           /* vertices */
    put32(buf + 32, 4);            /* tris */
    put32(buf + 36, OFS_M); put32(buf + 40, OFS_MAT);
    put32(buf + 44, OFS_B); put32(buf + 48, OFS_T);
    put32(buf + 52, OFS_V); put32(buf + 56, OFS_D);
    /* modelo */
    u8 *m = buf + OFS_M;
    memcpy(m, "teste", 6);
    put32(m + 16, 0); put32(m + 20, 12); put32(m + 24, 4); put32(m + 28, 0);
    putf(m + 44, 0.001f);          /* pos_scale */
    putf(m + 60, 1); putf(m + 64, 1); putf(m + 68, 1); /* bounds max */
    put32(m + 72, 0); put32(m + 76, 4);
    /* materiais/batches/vertices: 1 tri por textura */
    for (int i = 0; i < 4; i++) {
        u8 *mat = buf + OFS_MAT + i * 40;
        snprintf((char *)mat, 16, "mat%d", i);
        put16(mat + 16, i);        /* tex_index */
        mat[18] = 128;             /* alpha opaco */
        mat[19] = 1;               /* cull back */
        mat[21] = 3;               /* wrap repeat */
        u8 *b = buf + OFS_B + i * 16;
        put16(b, 0); put16(b + 2, i);
        put32(b + 4, (u32)i * 3); put32(b + 8, 3); put32(b + 12, 0);
        for (int v = 0; v < 3; v++) {
            u8 *vt = buf + OFS_V + (i * 3 + v) * 24;
            put16(vt, v * 1000); put16(vt + 2, v * 500);
            put16(vt + 14, i); put16(vt + 16, i);
            vt[18] = vt[19] = vt[20] = vt[21] = 255;
        }
    }
    /* texturas 8x8; blobs em OFS_D, cada um alinhado a 16 */
    int cursor = OFS_D;
    for (int i = 0; i < 4; i++) {
        int gs_fmt = i == 3 ? 1 : 0;              /* PSMT4 so a tex3 */
        int dsize = gs_fmt ? 32 : 64;
        int csize = gs_fmt ? 64 : 1024;
        cursor = (cursor + 15) & ~15;
        int doff = cursor; cursor += dsize;
        cursor = (cursor + 15) & ~15;
        int coff = cursor; cursor += csize;
        u8 *t = buf + OFS_T + i * 48;
        snprintf((char *)t, 16, "tex%d", i);
        put16(t + 16, 8); put16(t + 18, 8);
        t[20] = (u8)gs_fmt; t[21] = 4;
        put16(t + 22, i == 0 ? 20 : 2);
        put32(t + 24, (u32)doff); put32(t + 28, (u32)dsize);
        put32(t + 32, (u32)coff); put32(t + 36, (u32)csize);
        put32(t + 40, (u32)(dsize + csize));
        /* paleta linear -> arquivo (PSMT8 em ordem CSM1) */
        u32 pal[256]; memset(pal, 0, sizeof(pal));
        if (i == 0) {
            for (int j = 0; j < 20; j++) pal[j] = 0x80FFFFFFu;
            memset(buf + doff, 12, dsize); /* so indice 12 */
        } else if (i == 1) {
            pal[0] = 0; pal[1] = 0x80FFFFFFu;
            for (int j = 0; j < dsize; j++) buf[doff + j] = (u8)(j & 1);
        } else {
            pal[0] = 0; pal[1] = 0x25FFFFFFu; /* alpha 37 semi */
            if (gs_fmt) memset(buf + doff, 0x11, dsize);
            else for (int j = 0; j < dsize; j++) buf[doff + j] = (u8)(j & 1);
        }
        int nclut = gs_fmt ? 16 : 256;
        for (int j = 0; j < nclut; j++) {
            int pos = gs_fmt ? j : perm(j);
            put32(buf + coff + pos * 4, pal[j]);
        }
    }
    put32(buf + 60, (u32)cursor);  /* total_size */

    Scene sc;
    int rc = scene_load(&sc, buf, (u32)cursor);
    CHECK(rc == 0, "scene_load MK2M sintetico");
    if (rc == 0) {
        /* ranges reordenados por classe: acha pelo material */
        int flags[4] = { -1, -1, -1, -1 };
        SceneModel *sm = &sc.models[0];
        for (u32 ri = 0; ri < sm->mesh.range_count; ri++)
            flags[sm->range_mat[ri]] = (int)sm->ranges[ri].flags;
        CHECK(flags[0] >= 0 && !(flags[0] & MESH_RANGE_CUTOUT) &&
              !(flags[0] & MESH_RANGE_ALPHA),
              "tex0 opaca PSMT8 nao vira cutout (CSM1 permutado)");
        CHECK(flags[1] & MESH_RANGE_CUTOUT,
              "tex1 alpha0+opaco vira cutout");
        CHECK(flags[2] & MESH_RANGE_ALPHA,
              "tex2 semi PSMT8 vira blend (nao cutout)");
        CHECK(flags[3] & MESH_RANGE_ALPHA,
              "tex3 semi PSMT4 vira blend (nao cutout)");
    }
    printf(fails ? "FALHAS: %d\n" : "TODOS OK\n", fails);
    return fails != 0;
}
