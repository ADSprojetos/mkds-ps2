/* scene_host_test.c - valida scene.c+mesh.c em PC com MK2M reais
 * gerados da ROM do usuario (nada disso vai no pacote).
 * Uso: ./scene_host_test track.mk2m kart.mk2m
 * Compilar: gcc -Wall -Wextra -Itests/shim -Iinclude \
 *   tests/scene_host_test.c src/scene.c src/mesh.c -lm -o /tmp/scene_host_test
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "scene.h"

/* stubs do shim: registram primitivas/texturas em vez do GS */
static int rec_verts, rec_calls, uploads;
static float sxmin, sxmax, symin, symax;
static int izmin, izmax, fora;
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
{ (void)gs; (void)tex; uploads++; }
void gsKit_set_test(GSGLOBAL *gs, u8 preset) { (void)gs; (void)preset; }
void gsKit_prim_list_triangle_goraud_texture_stq_3d(GSGLOBAL *gs, GSTEXTURE *tex,
                                                    int count,
                                                    const GSPRIMSTQPOINT *verts)
{
    (void)gs; (void)tex; rec_calls++;
    for (int i = 0; i < count; i++) {
        float sx = verts[i].xyz2.sx, sy = verts[i].xyz2.sy;
        int iz = verts[i].xyz2.iz;
        if (sx < sxmin) sxmin = sx;
        if (sx > sxmax) sxmax = sx;
        if (sy < symin) symin = sy;
        if (sy > symax) symax = sy;
        if (iz < izmin) izmin = iz;
        if (iz > izmax) izmax = iz;
        if (sx < -64 || sx > 704 || sy < -64 || sy > 512) fora++;
        if (!(verts[i].rgbaq.q > 0)) fora++;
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

int main(int argc, char **argv)
{
    if (argc < 3) { printf("uso: %s track.mk2m kart.mk2m\n", argv[0]); return 2; }
    long track_size, kart_size;
    void *track_buf = read_file(argv[1], &track_size);
    void *kart_buf = read_file(argv[2], &kart_size);
    if (!track_buf || !kart_buf) { printf("nao li os arquivos\n"); return 2; }

    /* Fase 19B: aspecto 640x448 exibido em 4:3. focal_x/focal_y
     * = (640/448)/(4/3) = 1,0714; FOV-X do DS: tan_x = tan_y*4/3;
     * um quadrado de mundo projeta com largura fisica = altura
     * (largura_px * PAR 0,9333 = altura_px). */
    {
        MeshCamera acam; memset(&acam, 0, sizeof(acam));
        acam.fov_y_deg = 60.4f; acam.width = 640; acam.height = 448;
        float fx = mesh_focal_x(&acam), fy = mesh_focal_y(&acam);
        float tan_y = 224.0f / fy, tan_x = 320.0f / fx;
        printf("aspecto: focal_x=%.2f focal_y=%.2f razao=%.4f "
               "tan_x/tan_y=%.4f\n", fx, fy, fx / fy, tan_x / tan_y);
        CHECK(fabsf(fx / fy - 1.0714286f) < 0.0001f,
              "focal_x/focal_y=%.4f esperado 1,0714", fx / fy);
        CHECK(fabsf(tan_x / tan_y - 4.0f / 3.0f) < 0.0001f,
              "tan_x/tan_y=%.4f esperado 1,3333 (FOV-X DS)",
              tan_x / tan_y);
        CHECK(fabsf(fx * (14.0f / 15.0f) - fy) < 0.01f,
              "quadrado projetado nao e' quadrado na exibicao");
    }

    GSTEST test; memset(&test, 0, sizeof(test));
    GSGLOBAL gs; memset(&gs, 0, sizeof(gs));
    gs.Width = 640; gs.Height = 448; gs.Test = &test;

    Scene track, kart;
    int rc = scene_load(&track, track_buf, track_size);
    CHECK(rc == 0, "track scene_load rc=%d modelos=%d texturas=%d tris=%u",
          rc, track.model_count, track.texture_count, track.total_tris);
    printf("track bounds X[%.1f..%.1f] Y[%.1f..%.1f] Z[%.1f..%.1f]\n",
           track.bounds_min[0], track.bounds_max[0],
           track.bounds_min[1], track.bounds_max[1],
           track.bounds_min[2], track.bounds_max[2]);
    for (int i = 0; i < track.model_count; i++)
        printf("  modelo %d '%s' flags=%u tris=%u ranges=%u\n", i,
               track.models[i].name, track.models[i].flags,
               track.models[i].mesh.index_count / 3,
               track.models[i].mesh.range_count);
    rc = scene_load(&kart, kart_buf, kart_size);
    CHECK(rc == 0, "kart scene_load rc=%d modelos=%d texturas=%d tris=%u",
          rc, kart.model_count, kart.texture_count, kart.total_tris);
    printf("kart bounds X[%.2f..%.2f] Y[%.2f..%.2f] Z[%.2f..%.2f]\n",
           kart.bounds_min[0], kart.bounds_max[0],
           kart.bounds_min[1], kart.bounds_max[1],
           kart.bounds_min[2], kart.bounds_max[2]);

    int vram_track = scene_upload_textures(&track, &gs, track_buf);
    int vram_kart = scene_upload_textures(&kart, &gs, kart_buf);
    printf("VRAM texturas: pista %d B, kart %d B, uploads=%d\n",
           vram_track, vram_kart, uploads);
    CHECK(vram_track > 0 && vram_track < 1327104, "texturas da pista cabem na sobra de VRAM");
    CHECK(uploads == track.texture_count + kart.texture_count + 2,
          "uploads = texturas + brancas");
    /* Fase 14 frente C: nearest (DS) + branca RGB 255/alpha 128. */
    CHECK(track.textures[0].Filter == GS_FILTER_NEAREST &&
          track.textures[track.texture_count].Filter == GS_FILTER_NEAREST,
          "texturas nearest igual ao DS");
    CHECK(track.white_data[0] == 0x80FFFFFFu,
          "textura branca 255/128 (nao metade do brilho)");

    /* Camera atras do kart no centro da pista, igual ao main.c. */
    float kart_pos[3] = {
        (track.bounds_min[0] + track.bounds_max[0]) * 0.5f,
        track.bounds_min[1] + 2.0f,
        (track.bounds_min[2] + track.bounds_max[2]) * 0.5f };
    MeshCamera cam; memset(&cam, 0, sizeof(cam));
    cam.fov_y_deg = 58.0f; cam.near_z = 1.0f; cam.far_z = 1600.0f;
    cam.width = 640; cam.height = 448;
    mesh_camera_behind(&cam, kart_pos, 0.0f, 26.0f, 11.0f, 18.0f, 3.0f);
    printf("kart_pos=(%.1f,%.1f,%.1f) cam=(%.1f,%.1f,%.1f)\n",
           kart_pos[0], kart_pos[1], kart_pos[2],
           cam.pos[0], cam.pos[1], cam.pos[2]);

    sxmin = symin = 1e9f; sxmax = symax = -1e9f;
    izmin = 1 << 30; izmax = 0; fora = 0; rec_verts = rec_calls = 0;
    MeshStats st; memset(&st, 0, sizeof(st));
    MeshMat34 ident; mesh_mat_identity(&ident);
    scene_draw(&track, &gs, &ident, &cam, &st);
    MeshMat34 km; mesh_mat_yaw_pos(&km, 0.0f, kart_pos);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) km.m[r][c] *= 3.2f;
    scene_draw(&kart, &gs, &km, &cam, &st);
    printf("draw: in=%u frustum=%u backface=%u clipped=%u out=%u dma=%uB calls=%d\n",
           st.tris_in, st.tris_frustum_culled, st.tris_backface_culled,
           st.tris_clipped, st.tris_out, st.dma_bytes, rec_calls);
    printf("tela sx[%.0f..%.0f] sy[%.0f..%.0f] iz[%d..%d] fora=%d\n",
           sxmin, sxmax, symin, symax, izmin, izmax, fora);
    CHECK(st.tris_out > 100, "triangulos visiveis > 100");
    CHECK(fora == 0, "nenhum vertice fora da tela+margem, q>0");
    CHECK(izmax <= 65000 && izmin >= 1, "iz em 1..65000 (HUD acima)");
    CHECK(st.dma_bytes < 2 * 1024 * 1024, "DMA cabe na fila de 2 MB");

    /* Quatro direcoes: nenhuma pode explodir o orcamento. */
    for (int d = 0; d < 4; d++) {
        float yaw = d * 1.5707963f;
        mesh_camera_behind(&cam, kart_pos, yaw, 26.0f, 11.0f, 18.0f, 3.0f);
        memset(&st, 0, sizeof(st));
        scene_draw(&track, &gs, &ident, &cam, &st);
        scene_draw(&kart, &gs, &km, &cam, &st);
        printf("yaw %.0f: out=%u dma=%uB\n", yaw * 57.29578f, st.tris_out, st.dma_bytes);
        CHECK(st.tris_out > 50, "yaw %d ve a pista", d);
    }

    /* Fase 5: MapObj so arvore, com culling; preview enquadrado e
     * clipado no retangulo; cutout com PrimAlphaEnable ligado
     * (TCC=1 no gsKit, senao placa preta). */
    {
        float trees[6] = { kart_pos[0] + 20, kart_pos[1], kart_pos[2] - 30,
                           kart_pos[0], kart_pos[1], kart_pos[2] + 500 };
        mesh_camera_behind(&cam, kart_pos, 0.0f, 11.0f, 5.0f, 8.0f, 1.5f);
        memset(&st, 0, sizeof(st));
        rec_verts = rec_calls = 0;
        scene_draw_mapobj(&track, &gs, &cam, &st, trees, 2, 1.0f);
        printf("mapobj: out=%u calls=%d (1 arvore visivel de 2)\n",
               st.tris_out, rec_calls);
        CHECK(st.tris_out == 2, "mapobj desenha so a arvore visivel");
        CHECK(gs.PrimAlphaEnable == 1, "PrimAlphaEnable restaurado p/ HUD");
    }
    {
        sxmin = symin = 1e9f; sxmax = symax = -1e9f;
        rec_verts = rec_calls = 0;
        memset(&st, 0, sizeof(st));
        scene_draw_preview(&kart, &gs, 0.7f, 372.0f, 96.0f, 228.0f,
                           216.0f, 3.2f, &st);
        printf("preview: out=%u sx[%.0f..%.0f] sy[%.0f..%.0f]\n",
               st.tris_out, sxmin, sxmax, symin, symax);
        CHECK(st.tris_out > 50, "preview desenha o kart");
        CHECK(sxmin >= 370.0f && sxmax <= 602.0f &&
              symin >= 94.0f && symax <= 314.0f,
              "preview dentro do retangulo do menu (sem vazar)");
        CHECK(sxmax - sxmin > 60.0f && sxmax - sxmin < 228.0f,
              "preview com tamanho razoavel (nao gigante)");
    }

    /* Fase 8: fog nativo do GS nao explode DMA nem vaza da tela;
     * course_V com forcamento proprio (rainbow) nao fogia o ceu. */
    {
        MeshFogForce ff;
        mesh_fog_force_init(&ff, 29);
        MeshEnv env; memset(&env, 0, sizeof(env));
        env.fog_on = 1; env.fog_slope = 6; env.fog_offset = 50;
        env.fog_alpha = 31; env.fog_color[2] = 128;
        for (int i = 0; i < 32; i++) {
            int v = 128 - (32 - (i + 1)) * (32 - (i + 1)) / 8;
            env.fog_table[i] = (u8)(v > 127 ? 127 : v);
        }
        env.fog_table[0] = 0;
        env.fog_force = MESH_FOG_FORCE_ON;
        mesh_set_env(&env);
        mesh_camera_behind(&cam, kart_pos, 0.0f, 26.0f, 11.0f,
                           18.0f, 3.0f);
        fora = 0;
        memset(&st, 0, sizeof(st));
        scene_draw(&track, &gs, &ident, &cam, &st);
        printf("fog: out=%u fog=%u subdiv=%u dma=%uB fora=%d "
               "erro_max=%.1f/127\n",
               st.tris_out, st.fog_tris, st.fog_subdiv_tris,
               st.dma_bytes, fora, st.fog_max_err_x10 / 10.0);
        /* Fase 9: subdivisao por erro estimado mantem o residuo
         * Gouraud pequeno (limiar 3/127; tris pequenos em tela
         * podem passar um pouco). */
        CHECK(st.fog_max_err_x10 <= 60,
              "fog erro residual <= 6/127 (veio %.1f)",
              st.fog_max_err_x10 / 10.0);
        CHECK(st.fog_tris > 50 && fora == 0 &&
              st.dma_bytes < 2 * 1024 * 1024,
              "fog GS desenha dentro do orcamento");
        /* Erro Gouraud: profundidades iguais = erro 0; tri de
         * z 10..200 na zona curva da tabela = erro grande. */
        {
            float zflat[3] = { 50, 50, 50 };
            float dflat[3];
            for (int k = 0; k < 3; k++)
                dflat[k] = mesh_fog_density(&env, zflat[k]);
            float zdeep[3] = { 10, 200, 200 };
            float ddeep[3];
            for (int k = 0; k < 3; k++)
                ddeep[k] = mesh_fog_density(&env, zdeep[k]);
            CHECK(mesh_fog_tri_error(&env, zflat, dflat) < 0.01f &&
                  mesh_fog_tri_error(&env, zdeep, ddeep) > 10.0f,
                  "mesh_fog_tri_error: plano=0, profundo=%.1f",
                  mesh_fog_tri_error(&env, zdeep, ddeep));
            /* Fase 17: vies minimax corta o residuo ~pela metade
             * sem subdivisao (erro uni-sinal); plano = vies 0. */
            {
                /* tri moderado (sem saturar em 127): o profundo
                 * 10..200 tem E bi-sinal e vies limitado pela
                 * saturacao -- residuo dele so cai com split. */
                float zmod[3] = { 15, 50, 50 };
                float dmod[3];
                for (int k = 0; k < 3; k++)
                    dmod[k] = mesh_fog_density(&env, zmod[k]);
                float res = -1.0f, res_flat = -1.0f;
                float delta = mesh_fog_tri_bias(&env, zmod, dmod,
                                                &res);
                float dflat_delta = mesh_fog_tri_bias(&env, zflat,
                                                      dflat,
                                                      &res_flat);
                float err = mesh_fog_tri_error(&env, zmod, dmod);
                CHECK(res >= 0.0f && res <= err * 0.55f &&
                      delta != 0.0f,
                      "fog vies minimax: erro %.1f -> residuo %.1f "
                      "(delta %.1f)", err, res, delta);
                CHECK(dflat_delta == 0.0f && res_flat < 0.01f,
                      "fog vies plano: delta 0, residuo %.2f",
                      res_flat);
                /* densidades emitidas com vies ficam em [0,127] */
                int in_range = 1;
                for (int k = 0; k < 3; k++)
                    if (dmod[k] + delta < 0.0f ||
                        dmod[k] + delta > 127.0f) in_range = 0;
                CHECK(in_range, "fog vies nao satura vertice");
            }
        }
        CHECK(mesh_env_fog_force() == MESH_FOG_FORCE_ON,
              "force do chamador restaurado apos course_V");
        mesh_set_env(NULL);
    }

    /* Fase 9 frente C: karts dirigindo na cerimonia Award.
     * Sintetico: 120 EPOI em 3 faixas paralelas (z=-4/0/+4 apos a
     * bifurcacao) provam grafo EPAT + escolha por rank; com o
     * c00.mk2r real (argv[3] opcional, asset do usuario) simula
     * os 1.381 frames e confere distancia/animacao/link final. */
    {
        static float pos[120 * 3], rad[120];
        static s16 vals[120 * 4];
        for (int i = 0; i < 120; i++) {
            float x = -80.0f + i * 2.0f, z = 0.0f;
            if (i >= 2 && i < 39) z = -4.0f;       /* faixa rank 0 */
            else if (i >= 39 && i < 76) { z = 0.0f; x = -80.0f + (i - 37) * 2.0f; }
            else if (i >= 76 && i < 113) { z = 4.0f; x = -80.0f + (i - 74) * 2.0f; }
            else if (i >= 113) { z = 0.0f; x = 20.0f + (i - 113) * 2.0f; }
            pos[i * 3] = x; pos[i * 3 + 1] = 50.0f; pos[i * 3 + 2] = z;
            rad[i] = 4.688f;
            vals[i * 4 + 1] = 100;
            vals[i * 4 + 2] = (i >= 30 && i < 39) ? 1 : 0;
        }
        SceneAwardPath path;
        CHECK(scene_award_path_init(&path, pos, rad, vals, 119) < 0,
              "award path recusa count != 120");
        CHECK(scene_award_path_init(&path, pos, rad, vals, 120) == 0,
              "award path aceita 120 EPOI");
        CHECK(scene_award_next_link(1, 0) == 2 &&
              scene_award_next_link(1, 1) == 39 &&
              scene_award_next_link(1, 2) == 76 &&
              scene_award_next_link(38, 0) == 113 &&
              scene_award_next_link(75, 1) == 113 &&
              scene_award_next_link(112, 2) == 113 &&
              scene_award_next_link(119, 0) == 0,
              "grafo EPAT: bifurca por rank, converge, loop");
        for (int rank = 0; rank < 3; rank++) {
            SceneAwardKart k;
            scene_award_kart_init(&k, rank, 0.4688f);
            int saw_anim2 = 0, lane_ok = 1, visited_lane = 0;
            for (int f = 0; f < 1381; f++) {
                scene_award_kart_step(&path, &k, (u32)f, 0.4688f,
                                      0.004f, 0.001f, 0.9f);
                if (rank == 0 && k.link >= 2 && k.link < 39)
                    visited_lane = 1;
                if (rank == 1 && k.link >= 39 && k.link < 76)
                    visited_lane = 1;
                if (rank == 2 && k.link >= 76 && k.link < 113)
                    visited_lane = 1;
                if (rank == 0 && k.link >= 39 && k.link < 113)
                    lane_ok = 0;
                if (rank == 2 && k.link >= 2 && k.link < 76)
                    lane_ok = 0;
                if (k.anim == 2) saw_anim2 = 1;
            }
            printf("award sintetico rank%d: pos=(%.1f,%.1f) link=%d "
                   "dist=%.0f anim2=%d\n", rank,
                   k.pos[0], k.pos[2], k.link, k.dist, saw_anim2);
            CHECK(k.dist > 400.0f && visited_lane && lane_ok,
                  "award rank%d dirigiu na faixa dele (dist=%.0f)",
                  rank, k.dist);
            if (rank == 0)
                CHECK(saw_anim2,
                      "vencedor celebra na faixa dele (anim 2)");
        }
    }
    if (argc >= 4) {
        long sz = 0;
        unsigned char *b = read_file(argv[3], &sz);
        CHECK(b && sz > 96 && !memcmp(b, "MK2R", 4),
              "c00.mk2r lido (%ld B)", sz);
        if (b && sz > 96) {
            unsigned n_epoi, ofs_epoi, ofs_f6;
            memcpy(&n_epoi, b + 12, 4);
            memcpy(&ofs_epoi, b + 32, 4);
            memcpy(&ofs_f6, b + 88, 4);
            static float pos[120 * 3], rad[120];
            static s16 vals[120 * 4];
            int ok = n_epoi == 120 &&
                     ofs_epoi + 120 * 16 <= (unsigned)sz &&
                     ofs_f6 + 4 + 120 * 8 <= (unsigned)sz;
            CHECK(ok, "c00.mk2r tem 120 EPOI + values (n=%u)",
                  n_epoi);
            if (ok) {
                for (int i = 0; i < 120; i++) {
                    int v[4];
                    memcpy(v, b + ofs_epoi + i * 16, 16);
                    pos[i * 3] = v[0] / 4096.0f;
                    pos[i * 3 + 1] = v[1] / 4096.0f;
                    pos[i * 3 + 2] = v[2] / 4096.0f;
                    rad[i] = v[3] / 4096.0f;
                    memcpy(&vals[i * 4], b + ofs_f6 + 4 + i * 8, 8);
                }
                SceneAwardPath path;
                scene_award_path_init(&path, pos, rad, vals, 120);
                for (int rank = 0; rank < 3; rank++) {
                    SceneAwardKart k;
                    scene_award_kart_init(&k, rank, 0.4688f);
                    int saw_anim2 = 0, lane_ok = 1;
                    for (int f = 0; f < 1381; f++) {
                        scene_award_kart_step(&path, &k, (u32)f,
                                              0.4688f, 0.004f,
                                              0.001f, 0.9f);
                        if (k.anim == 2) saw_anim2 = 1;
                        if (rank == 0 && k.link >= 39 && k.link < 113)
                            lane_ok = 0;
                        if (rank == 1 && k.link >= 2 && k.link < 39)
                            lane_ok = 0;
                        if (rank == 1 && k.link >= 76 && k.link < 113)
                            lane_ok = 0;
                        if (rank == 2 && k.link >= 2 && k.link < 76)
                            lane_ok = 0;
                    }
                    printf("award real rank%d: pos=(%.1f,%.1f,%.1f) "
                           "link=%d dist=%.0f speed=%.3f anim=%d\n",
                           rank, k.pos[0], k.pos[1], k.pos[2],
                           k.link, k.dist, k.speed, k.anim);
                    CHECK(lane_ok && k.dist > 550.0f &&
                          k.dist < 900.0f,
                          "award real rank%d na faixa, dist=%.0f "
                          "(loop ~982 nao fecha em 1381f)",
                          rank, k.dist);
                    if (rank == 0)
                        CHECK(saw_anim2,
                              "vencedor entra na animacao 2 "
                              "(values[2]=1 na faixa dele)");
                }
            }
            free(b);
        }
    }

    printf(fails ? "RESULTADO: %d FALHAS\n" : "RESULTADO: TUDO OK\n", fails);
    return fails ? 1 : 0;
}
