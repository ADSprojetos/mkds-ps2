/* anim_host_test.c - fase 6 etapa A: piloto NSBCA, contagem original,
 * iluminacao por normais, fog STAG, Mirror geometrico, NSBTA de pista.
 * Uso: ./anim_host_test <pasta_assets>   (assets gerados da ROM do usuario)
 * gcc -Wall -Wextra -Itests/shim -Iinclude tests/anim_host_test.c \
 *     src/scene.c src/mesh.c src/race.c src/items.c src/fase6.c -lm \
 *     -o /tmp/anim_host_test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "scene.h"
#include "race.h"

static int rec_verts;
static double sum_sx, sum_r, sum_g, sum_b, sum_a;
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
{
    (void)gs; (void)tex;
    for (int i = 0; i < count; i++) {
        sum_sx += verts[i].xyz2.sx;
        sum_r += verts[i].rgbaq.r;
        sum_g += verts[i].rgbaq.g;
        sum_b += verts[i].rgbaq.b;
        sum_a += verts[i].rgbaq.a;
    }
    rec_verts += count;
}

static void *read_file(const char *path, long *size_out)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *buf = malloc(size);
    if (fread(buf, 1, size, f) != (size_t)size) { fclose(f); free(buf); return NULL; }
    fclose(f);
    *size_out = size;
    return buf;
}

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; \
    printf("FALHOU: "); printf(__VA_ARGS__); printf("\n"); } \
    else { printf("ok: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static char path_buf[512];
static void *load_asset(const char *dir, const char *name, long *size)
{
    snprintf(path_buf, sizeof(path_buf), "%s/%s", dir, name);
    return read_file(path_buf, size);
}

int main(int argc, char **argv)
{
    if (argc < 2) { printf("uso: %s <assets>\n", argv[0]); return 2; }
    const char *dir = argv[1];
    GSTEST test; memset(&test, 0, sizeof(test));
    GSGLOBAL gs; memset(&gs, 0, sizeof(gs));
    gs.Width = 640; gs.Height = 448; gs.Test = &test;
    long size;
    void *buf;

    /* ---- piloto animado P_MR (drivers/d00) ---- */
    Scene driver;
    buf = load_asset(dir, "drivers/d00.mk2m", &size);
    CHECK(buf != NULL, "drivers/d00.mk2m existe");
    if (!buf) return 1;
    int rc = scene_load(&driver, buf, (u32)size);
    CHECK(rc == 0, "driver scene_load rc=%d", rc);
    scene_upload_textures(&driver, &gs, buf);
    int drive = scene_find_node_anim(&driver, "drive");
    int spin = scene_find_node_anim(&driver, "spin");
    int win = scene_find_node_anim(&driver, "win");
    int lose = scene_find_node_anim(&driver, "lose");
    CHECK(drive >= 0 && spin >= 0 && win >= 0 && lose >= 0,
          "anims drive/spin/win/lose presentes");
    CHECK(driver.node_anims[drive].frames == 29 &&
          driver.node_anims[drive].nodes == 7,
          "drive 29 frames x 7 nos (NSBCA original)");
    /* inclinacao da cabeca: delta do no head (6) muda de sinal */
    float *d0 = driver.node_anims[drive].deltas;
    int nodes = driver.node_anims[drive].nodes;
    float head_x0 = d0[(0 * nodes + 6) * 12 + 3];
    float head_x1 = d0[(28 * nodes + 6) * 12 + 3];
    float head_xm = d0[(14 * nodes + 6) * 12 + 3];
    printf("drive head delta x: f0=%.3f f14=%.3f f28=%.3f\n",
           head_x0, head_xm, head_x1);
    CHECK(head_x0 > 0.01f && head_x1 < -0.01f && fabsf(head_xm) < 0.01f,
          "drive inclina p/ os dois lados, meio neutro");
    /* vertices tem no dono */
    int with_node = 0;
    for (u32 i = 0; i < driver.models[0].mesh.vertex_count; i++)
        if (driver.models[0].vert_nodes[i]) with_node++;
    CHECK(with_node == (int)driver.models[0].mesh.vertex_count,
          "todos os vertices do piloto tem no (%d)", with_node);
    /* face NSBTP troca a textura */
    int face = scene_find_mat_anim(&driver, "face");
    CHECK(face >= 0 && driver.mat_anims[face].frames == 2,
          "face NSBTP 2 frames");
    scene_set_mat_anim(&driver, face, 0);
    int tex0 = -1, tex1 = -1;
    for (u32 ri = 0; ri < driver.models[0].mesh.range_count; ri++)
        if (driver.models[0].range_mat[ri] ==
            driver.mat_anims[face].mat_idx[0])
            tex0 = driver.models[0].ranges[ri].texture_id;
    scene_set_mat_anim(&driver, face, 1);
    for (u32 ri = 0; ri < driver.models[0].mesh.range_count; ri++)
        if (driver.models[0].range_mat[ri] ==
            driver.mat_anims[face].mat_idx[0])
            tex1 = driver.models[0].ranges[ri].texture_id;
    CHECK(tex0 >= 0 && tex1 >= 0 && tex0 != tex1,
          "face troca textura %d -> %d", tex0, tex1);
    /* desenho em frames extremos desloca o centroide */
    MeshCamera cam; memset(&cam, 0, sizeof(cam));
    cam.fov_y_deg = 50.0f; cam.near_z = 0.5f; cam.far_z = 100.0f;
    cam.width = 640; cam.height = 448;
    float eye[3] = {0, 0.5f, 3.0f}, tgt[3] = {0, 0.3f, 0};
    float up[3] = {0, 1, 0};
    mesh_camera_look_at(&cam, eye, tgt, up);
    MeshMat34 ident; mesh_mat_identity(&ident);
    MeshStats st;
    double centroid[2];
    for (int k = 0; k < 2; k++) {
        rec_verts = 0; sum_sx = 0;
        memset(&st, 0, sizeof(st));
        scene_draw_node_anim(&driver, &gs, 0, drive, k ? 28 : 0,
                             &ident, &cam, &st);
        centroid[k] = rec_verts ? sum_sx / rec_verts : 0;
        CHECK(st.tris_out > 50, "piloto frame %d desenha %u tris",
              k ? 28 : 0, st.tris_out);
    }
    printf("centroide sx drive f0=%.1f f28=%.1f\n", centroid[0], centroid[1]);
    CHECK(fabs(centroid[1] - centroid[0]) > 1.0,
          "pose drive muda na tela entre extremos");

    /* ---- contagem original ---- */
    Scene count;
    buf = load_asset(dir, "countdown.mk2m", &size);
    CHECK(buf != NULL, "countdown.mk2m existe");
    if (!buf) return 1;
    rc = scene_load(&count, buf, (u32)size);
    CHECK(rc == 0 && count.model_count == 2,
          "countdown 2 modelos (count+start) rc=%d", rc);
    scene_upload_textures(&count, &gs, buf);
    int pat = scene_find_mat_anim(&count, "count_pat");
    int ccol = scene_find_mat_anim(&count, "count_col");
    CHECK(pat >= 0 && count.mat_anims[pat].frames == 180,
          "count_pat NSBTP 180 frames");
    int pat_tex[3];
    for (int k = 0; k < 3; k++) {
        scene_set_mat_anim(&count, pat, k * 60);
        pat_tex[k] = count.models[0].ranges[0].texture_id;
    }
    printf("count_pat texturas f0=%d f60=%d f120=%d\n",
           pat_tex[0], pat_tex[1], pat_tex[2]);
    CHECK(pat_tex[0] != pat_tex[1] && pat_tex[1] != pat_tex[2],
          "padrao 3-2-1 troca de textura a cada 60 frames");
    scene_set_mat_anim(&count, ccol, 0);
    int alpha0 = count.models[0].range_ex[0].diffuse[3];
    scene_set_mat_anim(&count, ccol, 59);
    int alpha1 = count.models[0].range_ex[0].diffuse[3];
    CHECK(alpha0 == 128 && alpha1 == 0,
          "count_col NSBMA alpha %d -> %d (fade out)", alpha0, alpha1);
    /* desenho orto emulado como no main */
    MeshCamera ccam; memset(&ccam, 0, sizeof(ccam));
    ccam.fov_y_deg = 87.6f; ccam.near_z = 90.0f; ccam.far_z = 110.0f;
    ccam.width = 640; ccam.height = 448;
    float eye2[3] = {0, 0, 0}, tgt2[3] = {0, 0, -1};
    mesh_camera_look_at(&ccam, eye2, tgt2, up);
    MeshMat34 cm; mesh_mat_identity(&cm);
    cm.m[1][3] = 10.0f; cm.m[2][3] = -100.0f;
    rec_verts = 0; memset(&st, 0, sizeof(st));
    scene_set_mat_anim(&count, ccol, 30);
    scene_set_mat_anim(&count, pat, 0);
    scene_draw_node_anim(&count, &gs, 0,
                         scene_find_node_anim(&count, "count"), 30,
                         &cm, &ccam, &st);
    CHECK(st.tris_out == 2, "count desenha o quad original (%u tris)",
          st.tris_out);

    /* ---- iluminacao por normais (kart) ---- */
    Scene kart;
    buf = load_asset(dir, "karts/k00.mk2m", &size);
    CHECK(buf != NULL, "karts/k00.mk2m existe");
    if (!buf) return 1;
    rc = scene_load(&kart, buf, (u32)size);
    CHECK(rc == 0, "kart scene_load rc=%d", rc);
    scene_upload_textures(&kart, &gs, buf);
    int lit_ranges = 0;
    for (int mi = 0; mi < kart.model_count; mi++)
        for (u32 ri = 0; ri < kart.models[mi].mesh.range_count; ri++)
            if (kart.models[mi].range_ex[ri].lights) lit_ranges++;
    CHECK(lit_ranges > 0, "kart tem ranges com luz DS (%d)", lit_ranges);
    MeshMat34 km; mesh_mat_yaw_pos(&km, 0.0f, (float[]){0, 0, 0});
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) km.m[r][c] *= 3.2f;
    double bright[2];
    for (int k = 0; k < 2; k++) {
        if (k) {
            MeshEnv env; memset(&env, 0, sizeof(env));
            env.lights_on = 1;
            env.light_dir[0][1] = -1.0f;
            env.light_color[0][0] = env.light_color[0][1] =
                env.light_color[0][2] = 128;
            mesh_set_env(&env);
        } else mesh_set_env(NULL);
        rec_verts = 0; sum_r = sum_g = sum_b = 0;
        memset(&st, 0, sizeof(st));
        scene_draw(&kart, &gs, &km, &cam, &st);
        bright[k] = rec_verts ? (sum_r + sum_g + sum_b) / rec_verts : 0;
    }
    mesh_set_env(NULL);
    printf("brilho medio kart sem luz=%.1f com luz DS=%.1f\n",
           bright[0], bright[1]);
    CHECK(bright[1] < bright[0] - 1.0,
          "iluminacao por normais sombreia (nao e branco chapado)");

    /* ---- NSBTA de pista (beach t02) ---- */
    Scene beach;
    buf = load_asset(dir, "tracks/t02.mk2m", &size);
    CHECK(buf != NULL, "tracks/t02.mk2m existe");
    if (buf && scene_load(&beach, buf, (u32)size) == 0) {
        scene_upload_textures(&beach, &gs, buf);
        int srt = scene_find_mat_anim(&beach, "course_srt");
        CHECK(srt >= 0, "beach tem anim SRT (NSBTA) frames=%d",
              srt >= 0 ? beach.mat_anims[srt].frames : -1);
        if (srt >= 0) {
            float ty[2] = {0, 0};
            for (int k = 0; k < 2; k++) {
                scene_set_mat_anim(&beach, srt,
                                   k ? beach.mat_anims[srt].frames - 1 : 0);
                for (int mi = 0; mi < beach.model_count; mi++)
                    for (u32 ri = 0; ri < beach.models[mi].mesh.range_count; ri++)
                        if (beach.models[mi].range_ex[ri].has_uv_anim &&
                            fabsf(beach.models[mi].range_ex[ri].uv_mat[5]) >
                            fabsf(ty[k]))
                            ty[k] = beach.models[mi].range_ex[ri].uv_mat[5];
            }
            printf("NSBTA uv ty f0=%.2f fN=%.2f\n", ty[0], ty[1]);
            CHECK(fabsf(ty[1] - ty[0]) > 1.0f,
                  "UV animado rola entre frames (agua/ceu)");
        }
    }

    /* ---- fog STAG + Mirror geometrico (desert t04) ---- */
    RaceData rd;
    buf = load_asset(dir, "tracks/t04.mk2r", &size);
    CHECK(buf != NULL, "tracks/t04.mk2r existe");
    if (!buf) return 1;
    rc = race_data_load(&rd, buf, (u32)size);
    CHECK(rc == 0, "race_data_load desert rc=%d", rc);
    printf("fog desert: enabled=%d mode=%d slope=%d offset=%d cor=%08x\n",
           rd.fog_enabled, rd.fog_mode, rd.fog_slope, rd.fog_offset,
           rd.fog_color_alpha);
    CHECK(rd.fog_enabled == 1 && rd.fog_mode == 2 && rd.fog_slope == 2,
          "fog do STAG lido (desert mode2 slope2)");
    fx32 spawn_x = rd.spawn[0], spawn_yaw = rd.spawn_yaw_deg;
    fx32 epoi_x = rd.epoi_count ? rd.epoi[0].pos[0] : 0;
    fx32 bmin_x = rd.bounds_min[0], bmax_x = rd.bounds_max[0];
    fx32 ground_before = 0, ground_after = 0;
    int surf = -1;
    int g1 = race_ground(&rd, rd.spawn[0], rd.spawn[2],
                         rd.spawn[1] + FX(4.0f), &ground_before, &surf);
    race_data_mirror_x(&rd);
    CHECK(rd.mirrored && rd.spawn[0] == -spawn_x &&
          rd.spawn_yaw_deg == -spawn_yaw,
          "mirror: spawn/yaw espelhados");
    CHECK(rd.epoi[0].pos[0] == -epoi_x, "mirror: waypoint EPOI espelhado");
    CHECK(rd.bounds_min[0] == -bmax_x && rd.bounds_max[0] == -bmin_x,
          "mirror: bounds espelhados (minimapa sai espelhado)");
    int g2 = race_ground(&rd, rd.spawn[0], rd.spawn[2],
                         rd.spawn[1] + FX(4.0f), &ground_after, &surf);
    printf("chao no spawn antes=%.2f depois=%.2f (g=%d/%d)\n",
           FXF(ground_before), FXF(ground_after), g1, g2);
    CHECK(g1 && g2 && ground_before == ground_after,
          "mirror: colisao/chao identicos no ponto espelhado");
    /* fog muda a cor desenhada da pista */
    Scene desert;
    buf = load_asset(dir, "tracks/t04.mk2m", &size);
    if (buf && scene_load(&desert, buf, (u32)size) == 0) {
        scene_upload_textures(&desert, &gs, buf);
        float center[3] = {
            (desert.bounds_min[0] + desert.bounds_max[0]) * 0.5f,
            desert.bounds_min[1] + 2.0f,
            (desert.bounds_min[2] + desert.bounds_max[2]) * 0.5f };
        MeshCamera dcam; memset(&dcam, 0, sizeof(dcam));
        dcam.fov_y_deg = 58.0f; dcam.near_z = 1.0f; dcam.far_z = 1600.0f;
        dcam.width = 640; dcam.height = 448;
        mesh_camera_behind(&dcam, center, 0.0f, 26.0f, 11.0f, 18.0f, 3.0f);
        double col[2];
        u32 fog_tris[2] = {0, 0}, fog_sub[2] = {0, 0};
        for (int k = 0; k < 2; k++) {
            if (k) {
                MeshEnv env; memset(&env, 0, sizeof(env));
                env.fog_on = 1;
                env.fog_slope = rd.fog_slope;
                env.fog_offset = rd.fog_offset;
                env.fog_color[0] = env.fog_color[1] = 128;
                env.fog_color[2] = 90;
                env.fog_alpha = 31;
                for (int i = 0; i < 32; i++) {
                    int v = 128 - (32 - (i + 1)) * (32 - (i + 1)) / 8;
                    env.fog_table[i] = (u8)(v > 127 ? 127 : v < 0 ? 0 : v);
                }
                env.fog_table[0] = 0;
                mesh_set_env(&env);
            } else mesh_set_env(NULL);
            rec_verts = 0; sum_r = sum_g = sum_b = 0;
            memset(&st, 0, sizeof(st));
            scene_draw(&desert, &gs, &ident, &dcam, &st);
            col[k] = rec_verts ? (sum_r + sum_g + sum_b) / rec_verts : 0;
            fog_tris[k] = st.fog_tris;
            fog_sub[k] = st.fog_subdiv_tris;
        }
        mesh_set_env(NULL);
        printf("cor media desert sem fog=%.1f com fog=%.1f fog_tris=%u "
               "subdiv=%u\n", col[0], col[1], fog_tris[1], fog_sub[1]);
        /* Fase 8: cor do vertice NAO e mais pre-misturada (fog do GS
         * pos-textura); o que muda e o F por vertice, invisivel no
         * shim -- prova pelos stats. */
        CHECK(fog_tris[0] == 0 && fog_tris[1] > 50,
              "fog STAG vai p/ o GS (fog_tris=%u)", fog_tris[1]);
        CHECK(fabs(col[1] - col[0]) < 2.0,
              "cor do vertice sem pre-mistura de fog (%.1f vs %.1f)",
              col[0], col[1]);
        /* Mirror no desenho: determinante negativo nao come as faces */
        MeshMat34 mir; mesh_mat_identity(&mir); mir.m[0][0] = -1.0f;
        memset(&st, 0, sizeof(st));
        scene_draw(&desert, &gs, &mir, &dcam, &st);
        printf("mirror draw: out=%u backface=%u\n",
               st.tris_out, st.tris_backface_culled);
        CHECK(st.tris_out > 50,
              "desenho espelhado mantem faces (cull por determinante)");
    }

    /* ---- fase 7 frente C: fog/luz GX (sintetico, sem asset) ---- */
    {
        /* tabela STAG como o InitRaceFog gera (mode 0/1/2) */
        MeshEnv fe; memset(&fe, 0, sizeof(fe));
        fe.fog_on = 1; fe.fog_alpha = 31;
        for (int mode = 0; mode < 3; mode++) {
            for (int i = 0; i < 32; i++) {
                int v = mode == 0 ? i * 4 :
                        mode == 1 ? (i + 1) * (i + 1) / 8 :
                                    128 - (32 - (i + 1)) * (32 - (i + 1)) / 8;
                fe.fog_table[i] = (u8)(v > 127 ? 127 : v < 0 ? 0 : v);
            }
            if (mode) fe.fog_table[0] = 0;
            /* rainbow: slope6 offset800 mode2, far original 162 */
            if (mode == 2) {
                fe.fog_slope = 6; fe.fog_offset = 800;
                CHECK(mesh_fog_density(&fe, 100.0f) == 0.0f,
                      "fog rainbow comeca em 100 unid. (offset 800/8)");
                CHECK(fabsf(mesh_fog_density(&fe, 132.0f) - 100.0f) < 0.01f,
                      "fog rainbow z=132 densidade 100 (x=16)");
                CHECK(mesh_fog_density(&fe, 164.0f) == 127.0f,
                      "fog rainbow satura em 164 (~far 162)");
                /* desert: slope2 offset0 mode2 = haze distante */
                fe.fog_slope = 2; fe.fog_offset = 0;
                CHECK(fabsf(mesh_fog_density(&fe, 224.0f) - 56.0f) < 0.01f,
                      "fog desert z=224 densidade 56 (x=7)");
                CHECK(fabsf(mesh_fog_density(&fe, 16.0f) - 8.0f) < 0.01f,
                      "fog desert quase zero perto (nao whiteout)");
                /* old_choco_64: slope5 offset50, far 150 */
                fe.fog_slope = 5; fe.fog_offset = 50;
                CHECK(mesh_fog_density(&fe, 130.0f) == 127.0f,
                      "fog old_choco satura em 130 (<far 150)");
            }
            if (mode == 1) {
                /* mansion: slope5 offset25; mini_stage2: slope6 offset50 */
                fe.fog_slope = 5; fe.fog_offset = 25;
                CHECK(mesh_fog_density(&fe, 128.0f) == 127.0f,
                      "fog mansion satura em 128");
                fe.fog_slope = 6; fe.fog_offset = 50;
                CHECK(mesh_fog_density(&fe, 69.0f) == 127.0f,
                      "fog mini_stage2 satura em 69 (arena ~124)");
                /* interpolacao entre entradas */
                fe.fog_slope = 6; fe.fog_offset = 800;
                float d0 = mesh_fog_density(&fe, 132.0f);
                float d1 = mesh_fog_density(&fe, 133.0f);
                float d2 = mesh_fog_density(&fe, 134.0f);
                CHECK(d1 > d0 && d1 < d2, "fog interpola entre entradas");
            }
        }
        /* forcamento por pista/modelo (course_models.c/karts.c) */
        MeshFogForce ff;
        mesh_fog_force_init(&ff, 20); /* cross: forca course */
        CHECK(mesh_fog_force_course(&ff, 0) == MESH_FOG_FORCE_ON &&
              mesh_fog_force_course(&ff, 1) == MESH_FOG_MATERIAL &&
              mesh_fog_force_kart(&ff) == MESH_FOG_MATERIAL,
              "fog force init pista comum: course on, V/kart material");
        mesh_fog_force_init(&ff, 18); /* mansion: restore course */
        CHECK(mesh_fog_force_course(&ff, 0) == MESH_FOG_MATERIAL,
              "fog force mansion mantem flags originais do course");
        mesh_fog_force_init(&ff, 29); /* rainbow: restore V */
        CHECK(mesh_fog_force_course(&ff, 0) == MESH_FOG_FORCE_ON &&
              mesh_fog_force_course(&ff, 1) == MESH_FOG_MATERIAL,
              "fog force rainbow: course on, V material");
        mesh_fog_force_set_fade(&ff, 1);
        CHECK(mesh_fog_force_course(&ff, 0) == MESH_FOG_FORCE_ON &&
              mesh_fog_force_course(&ff, 1) == MESH_FOG_FORCE_ON &&
              mesh_fog_force_kart(&ff) == MESH_FOG_FORCE_OFF,
              "fog force fade: course+V on, kart off");
        mesh_fog_force_set_fade(&ff, 0);
        CHECK(mesh_fog_force_course(&ff, 1) == MESH_FOG_MATERIAL &&
              mesh_fog_force_kart(&ff) == MESH_FOG_FORCE_ON,
              "fog force pos-fade rainbow: V restaurado, kart on");
        mesh_fog_force_init(&ff, 27); /* desert */
        mesh_fog_force_set_fade(&ff, 1);
        mesh_fog_force_set_fade(&ff, 0);
        CHECK(mesh_fog_force_course(&ff, 0) == MESH_FOG_MATERIAL &&
              mesh_fog_force_course(&ff, 1) == MESH_FOG_FORCE_OFF,
              "fog force pos-fade desert: course material, V off");

        /* triangulo sintetico p/ luz/fog por vertice */
        static MeshVertex sv[3];
        static u16 si[3] = {0, 1, 2};
        static MeshRange sr;
        static MeshRangeEx sex;
        static s8 sn[9];
        static GSTEXTURE stex;
        Mesh sm; memset(&sm, 0, sizeof(sm));
        memset(sv, 0, sizeof(sv)); memset(&sr, 0, sizeof(sr));
        memset(&sex, 0, sizeof(sex)); memset(&stex, 0, sizeof(stex));
        sv[0].x = -10; sv[1].x = 10; sv[1].y = 10; sv[2].y = 10;
        for (int i = 0; i < 3; i++) {
            sv[i].z = -100; sv[i].r = sv[i].g = sv[i].b = sv[i].a = 128;
            sn[i * 3 + 1] = 127; /* normal +Y */
        }
        sr.index_count = 3;
        stex.Width = stex.Height = 8;
        sm.vertices = sv; sm.indices = si; sm.ranges = &sr;
        sm.range_ex = &sex; sm.normals = sn;
        sm.vertex_count = 3; sm.index_count = 3; sm.range_count = 1;
        sm.scale = 1.0f; sm.soup = 1;
        sm.bbox_min[0] = sm.bbox_min[1] = -20; sm.bbox_min[2] = -110;
        sm.bbox_max[0] = sm.bbox_max[1] = 20; sm.bbox_max[2] = -90;
        MeshCamera scam; memset(&scam, 0, sizeof(scam));
        scam.fov_y_deg = 58.0f; scam.near_z = 1.0f; scam.far_z = 1600.0f;
        scam.width = 640; scam.height = 448;
        float seye[3] = {0, 0, 0}, stgt[3] = {0, 0, -1};
        mesh_camera_look_at(&scam, seye, stgt, up);
        MeshEnv le; memset(&le, 0, sizeof(le));
        le.lights_on = 1; le.light_dir[0][1] = -1.0f;
        le.light_dir[1][1] = -1.0f;
        for (int li = 0; li < 2; li++)
            le.light_color[li][0] = le.light_color[li][1] =
                le.light_color[li][2] = 128;
        /* ambiente POR LUZ: emissao10 + 2 luzes*ambient64 = teto 128;
         * 1 luz = 74 */
        sex.lights = 3; sex.emission[0] = sex.emission[1] =
            sex.emission[2] = 10;
        sex.ambient[0] = sex.ambient[1] = sex.ambient[2] = 64;
        mesh_set_env(&le);
        rec_verts = 0; sum_r = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(rec_verts == 3 && fabs(sum_r / rec_verts - 128.0) < 1.0,
              "luz GX ambiente por luz (2 luzes) satura 128 (%.1f)",
              rec_verts ? sum_r / rec_verts : -1);
        sex.lights = 1;
        rec_verts = 0; sum_r = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(fabs(sum_r / rec_verts - 74.0) < 1.0,
              "luz GX emissao+ambiente 1 luz = 74 (%.1f)",
              sum_r / rec_verts);
        /* diffuse substitui cor do vertice (nao multiplica) */
        memset(&sex, 0, sizeof(sex));
        sex.lights = 1;
        sex.diffuse[0] = sex.diffuse[1] = sex.diffuse[2] = 128;
        for (int i = 0; i < 3; i++) sv[i].r = sv[i].g = sv[i].b = 64;
        rec_verts = 0; sum_r = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(fabs(sum_r / rec_verts - 128.0) < 1.0,
              "luz GX diffuse nao multiplica cor do vertice (%.1f)",
              sum_r / rec_verts);
        /* COLOR depois do NORMAL: cor do vertice vence */
        for (int i = 0; i < 3; i++) sv[i].flags = MESH_VERT_COLOR_CMD;
        rec_verts = 0; sum_r = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(fabs(sum_r / rec_verts - 64.0) < 1.0,
              "COLOR_CMD mantem cor do vertice (%.1f)", sum_r / rec_verts);
        for (int i = 0; i < 3; i++) {
            sv[i].flags = 0; sv[i].r = sv[i].g = sv[i].b = 128;
        }
        /* specular GX ^2: normal +Y, luz de cima, olho +Z ->
         * dot(half,n)=0,707 -> nivel 0,5 -> 64 (antes ^4 = 32) */
        memset(&sex, 0, sizeof(sex));
        sex.lights = 1;
        sex.specular[0] = sex.specular[1] = sex.specular[2] = 128;
        rec_verts = 0; sum_r = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(fabs(sum_r / rec_verts - 64.0) < 2.0,
              "specular GX nivel ^2 = 64 (%.1f)", sum_r / rec_verts);
        /* shininess ligada + tabela zerada (MKDS) = sem specular */
        sex.shininess = 1;
        rec_verts = 0; sum_r = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(sum_r / rec_verts < 1.0,
              "shininess tabela zerada apaga specular (%.1f)",
              sum_r / rec_verts);
        /* seed DIF_AMB sem COLOR / NSBMA sem luz */
        memset(&sex, 0, sizeof(sex));
        sex.diffuse[0] = 32; sex.diffuse[1] = 64; sex.diffuse[2] = 96;
        for (int i = 0; i < 3; i++) sv[i].flags = MESH_VERT_NO_COLOR;
        mesh_set_env(NULL);
        rec_verts = 0; sum_r = sum_g = sum_b = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(fabs(sum_r / rec_verts - 32.0) < 1.0 &&
              fabs(sum_b / rec_verts - 96.0) < 1.0,
              "seed diffuse sem COLOR (%.1f,%.1f)",
              sum_r / rec_verts, sum_b / rec_verts);
        for (int i = 0; i < 3; i++) sv[i].flags = 0;
        /* fog forcado on/off independente da flag do material */
        memset(&sex, 0, sizeof(sex));
        sex.fog = 0;
        MeshEnv ge; memset(&ge, 0, sizeof(ge));
        ge.fog_on = 1; ge.fog_slope = 6; ge.fog_offset = 50;
        ge.fog_alpha = 31;
        for (int i = 0; i < 32; i++) {
            int v = 128 - (32 - (i + 1)) * (32 - (i + 1)) / 8;
            ge.fog_table[i] = (u8)(v > 127 ? 127 : v);
        }
        ge.fog_table[0] = 0;
        ge.fog_force = MESH_FOG_FORCE_ON; /* z=100: x=46 -> satura */
        mesh_set_env(&ge);
        rec_verts = 0; sum_r = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(st.fog_tris == 1 && fabs(sum_r / rec_verts - 128.0) < 1.0,
              "fog FORCE_ON ignora flag 0, cor intacta p/ o GS (%.1f)",
              sum_r / rec_verts);
        sex.fog = 1; ge.fog_force = MESH_FOG_FORCE_OFF;
        mesh_set_env(&ge);
        rec_verts = 0; sum_r = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(st.fog_tris == 0 && fabs(sum_r / rec_verts - 128.0) < 1.0,
              "fog FORCE_OFF ignora flag 1 do material (%.1f)",
              sum_r / rec_verts);

        /* ---- fase 8: fog nativo GS + fade + V/kart ---- */
        CHECK(mesh_fog_gs_f(0.0f) == 255 && mesh_fog_gs_f(127.0f) == 0 &&
              mesh_fog_gs_f(72.0f) == 110,
              "F do GS: 0->255, 72->110, 127->0");
        ge.fog_color[0] = 128; ge.fog_color[1] = 64; ge.fog_color[2] = 0;
        CHECK(mesh_fogcol_value(&ge) == 0x0080ffu,
              "FOGCOL 128/64/0 -> 255/128/0 (%06x)",
              mesh_fogcol_value(&ge));
        /* subdivisao: tri grande com densidade 0..127 */
        sv[0].x = -60; sv[0].y = -30; sv[0].z = -12;
        sv[1].x = 60; sv[1].y = -30; sv[1].z = -12;
        sv[2].x = 0; sv[2].y = 60; sv[2].z = -220;
        sm.bbox_min[0] = -80; sm.bbox_min[1] = -50; sm.bbox_min[2] = -240;
        sm.bbox_max[0] = 80; sm.bbox_max[1] = 80; sm.bbox_max[2] = -5;
        sex.fog = 1; ge.fog_force = MESH_FOG_MATERIAL;
        ge.fog_slope = 6; ge.fog_offset = 50;
        mesh_set_env(&ge);
        rec_verts = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        printf("subdiv: out=%u fog=%u extras=%u\n", st.tris_out,
               st.fog_tris, st.fog_subdiv_tris);
        CHECK(st.fog_subdiv_tris >= 3 && st.tris_out > 1 &&
              st.fog_tris == st.tris_out,
              "tri grande subdivide p/ aproximar fog por pixel");
        /* volta o tri pequeno saturado p/ o fade */
        sv[0].x = -10; sv[0].y = 0; sv[1].x = 10; sv[1].y = 10;
        sv[2].x = 0; sv[2].y = 10;
        for (int i = 0; i < 3; i++) sv[i].z = -100;
        sm.bbox_min[0] = sm.bbox_min[1] = -20; sm.bbox_min[2] = -110;
        sm.bbox_max[0] = sm.bbox_max[1] = 20; sm.bbox_max[2] = -90;
        /* fade do trovao em pista COM fog (rainbow): hold 72 +
         * stepping 19 ticks; vertice OPACO mantem alpha 128
         * (passe opaco do DS; misturar p/ o FullAlpha=0 deixava
         * a pista translucida sobre o clear azul) */
        mesh_fog_force_init(&ff, 29);
        CHECK(mesh_fog_force_current_course(1) == MESH_FOG_MATERIAL &&
              mesh_fog_force_current_kart() == MESH_FOG_MATERIAL,
              "estado espelhado rainbow init: V/kart material");
        mesh_fade_fog_start();
        CHECK(mesh_fade_fog_active() &&
              mesh_fog_force_current_course(0) == MESH_FOG_FORCE_ON &&
              mesh_fog_force_current_course(1) == MESH_FOG_FORCE_ON &&
              mesh_fog_force_current_kart() == MESH_FOG_FORCE_OFF,
              "fade ativo: course+V on, kart off");
        ge.fog_force = MESH_FOG_FORCE_ON;
        mesh_set_env(&ge);
        rec_verts = 0; sum_a = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(st.fog_tris == 1 && fabs(sum_a / rec_verts - 128.0) < 2.0,
              "fade hold: densidade 72, alpha opaco 128 (%.1f)",
              sum_a / rec_verts);
        CHECK(mesh_fade_fog_level() == 72, "nivel do fade = 72");
        for (int t = 0; t < 90; t++) mesh_fade_fog_tick();
        CHECK(mesh_fade_fog_active(), "fade ainda ativo apos 90 ticks");
        mesh_set_env(&ge); /* nivel 4: quase fog da pista de volta */
        rec_verts = 0; sum_a = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(sum_a / rec_verts > 110.0,
              "fade nivel 4: alpha quase restaurado (%.1f)",
              sum_a / rec_verts);
        mesh_fade_fog_tick(); /* 91o: encerra */
        CHECK(!mesh_fade_fog_active() &&
              mesh_fog_force_current_course(1) == MESH_FOG_MATERIAL &&
              mesh_fog_force_current_kart() == MESH_FOG_FORCE_ON,
              "pos-fade rainbow: V restaurado, kart on permanente");
        /* fade em pista SEM fog: env override liga o fog achatado */
        mesh_fog_force_init(&ff, 27); /* desert */
        MeshEnv ne; memset(&ne, 0, sizeof(ne));
        ne.fog_force = MESH_FOG_FORCE_ON;
        mesh_fade_fog_start();
        mesh_set_env(&ne);
        rec_verts = 0; sum_a = 0; memset(&st, 0, sizeof(st));
        mesh_draw(&gs, &sm, &ident, &scam, &stex, &st);
        CHECK(st.fog_tris == 1 && fabs(sum_a / rec_verts - 128.0) < 2.0,
              "fade sem fog: fog preto achatado, alpha opaco (%.1f)",
              sum_a / rec_verts);
        for (int t = 0; t < 91; t++) mesh_fade_fog_tick();
        CHECK(!mesh_fade_fog_active() &&
              mesh_fog_force_current_course(0) == MESH_FOG_MATERIAL &&
              mesh_fog_force_current_course(1) == MESH_FOG_FORCE_OFF,
              "pos-fade desert: course material, V off");
        mesh_set_env(NULL);
        /* course_V separado na cena real (rainbow t15): com force ON
         * do curso, o V fica MATERIAL (so fog_bg); no fade o V liga
         * inteiro e fog_tris sobe */
        Scene rain;
        buf = load_asset(dir, "tracks/t15.mk2m", &size);
        if (buf && scene_load(&rain, buf, (u32)size) == 0) {
            scene_upload_textures(&rain, &gs, buf);
            float center[3] = {
                (rain.bounds_min[0] + rain.bounds_max[0]) * 0.5f,
                rain.bounds_min[1] + 2.0f,
                (rain.bounds_min[2] + rain.bounds_max[2]) * 0.5f };
            MeshCamera rcam; memset(&rcam, 0, sizeof(rcam));
            rcam.fov_y_deg = 58.0f; rcam.near_z = 1.0f;
            rcam.far_z = 1600.0f; rcam.width = 640; rcam.height = 448;
            mesh_camera_behind(&rcam, center, 0.0f, 26.0f, 11.0f,
                               18.0f, 3.0f);
            MeshEnv re; memset(&re, 0, sizeof(re));
            re.fog_on = 1; re.fog_slope = 6; re.fog_offset = 800;
            re.fog_color[2] = 29; re.fog_alpha = 31;
            for (int i = 0; i < 32; i++) {
                int v = 128 - (32 - (i + 1)) * (32 - (i + 1)) / 8;
                re.fog_table[i] = (u8)(v > 127 ? 127 : v);
            }
            re.fog_table[0] = 0;
            re.fog_force = MESH_FOG_FORCE_ON; /* como o main faz */
            mesh_fog_force_init(&ff, 29);
            mesh_set_env(&re);
            memset(&st, 0, sizeof(st));
            scene_draw(&rain, &gs, &ident, &rcam, &st);
            /* desconta a subdivisao: tris-base fogados vs desenhados */
            u32 fog_base = st.fog_tris - st.fog_subdiv_tris;
            u32 out_base = st.tris_out - st.fog_subdiv_tris;
            mesh_fade_fog_start();
            mesh_set_env(&re);
            memset(&st, 0, sizeof(st));
            scene_draw(&rain, &gs, &ident, &rcam, &st);
            printf("rainbow base fogados=%u/%u fade fog=%u out=%u\n",
                   fog_base, out_base, st.fog_tris, st.tris_out);
            CHECK(fog_base < out_base && st.fog_tris == st.tris_out,
                  "course_V rainbow: material no init, on no fade");
            for (int t = 0; t < 91; t++) mesh_fade_fog_tick();
            mesh_set_env(NULL);
            scene_free(&rain);
        } else CHECK(0, "tracks/t15.mk2m carrega p/ teste do V");
        /* kart: fade desliga o fog dele mesmo com env ligado */
        Scene kart;
        buf = load_asset(dir, "karts/k00.mk2m", &size);
        if (buf && scene_load(&kart, buf, (u32)size) == 0) {
            scene_upload_textures(&kart, &gs, buf);
            MeshCamera kcam; memset(&kcam, 0, sizeof(kcam));
            kcam.fov_y_deg = 58.0f; kcam.near_z = 0.1f;
            kcam.far_z = 100.0f; kcam.width = 640; kcam.height = 448;
            float keye[3] = {0, 0.4f, 3.0f}, ktgt[3] = {0, 0.3f, 0};
            mesh_camera_look_at(&kcam, keye, ktgt, up);
            MeshEnv ke; memset(&ke, 0, sizeof(ke));
            ke.fog_on = 1; ke.fog_alpha = 31;
            for (int i = 0; i < 32; i++) ke.fog_table[i] = 127;
            ke.fog_force = MESH_FOG_MATERIAL;
            mesh_fog_force_init(&ff, 29);
            mesh_set_env(&ke);
            memset(&st, 0, sizeof(st));
            scene_draw_kart(&kart, &gs, &ident, &kcam, &st, 3.0f);
            u32 kart_fog = st.fog_tris;
            mesh_fade_fog_start();
            mesh_set_env(&ke);
            memset(&st, 0, sizeof(st));
            scene_draw_kart(&kart, &gs, &ident, &kcam, &st, 3.0f);
            printf("kart fog_tris normal=%u fade=%u\n", kart_fog,
                   st.fog_tris);
            CHECK(kart_fog > 0 && st.fog_tris == 0,
                  "kart sem fog durante o fade do trovao");
            for (int t = 0; t < 91; t++) mesh_fade_fog_tick();
            mesh_set_env(NULL);
            scene_free(&kart);
        } else CHECK(0, "karts/k00.mk2m carrega p/ teste do kart");
    }

    printf(fails ? "RESULTADO: %d FALHAS\n" : "RESULTADO: TUDO OK\n", fails);
    return fails ? 1 : 0;
}
