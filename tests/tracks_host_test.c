/* tracks_host_test.c - fase 16 frente D: TODAS as pistas/arenas
 * com assets reais, do jeito que o runtime carrega (main.c
 * load_race_assets): track.mk2m (buffer 1280 KiB) + race.mk2r
 * (256 KiB) + 8 karts (128 KiB) + piloto (256 KiB) + countdown
 * (64 KiB) + itembox (64 KiB) + audio da pista pelo manifest
 * (2200 KiB, amostras <= up_buf 1150000 do audio.c, SPU2 2 MiB
 * a partir de 0x5010 com as vozes dos 8 corredores).
 * Por pista: scene_load, upload de texturas com VRAM simulada
 * (640x448 CT32 + Z16 = 2.867.200 B ocupados, sobram 1.327.104),
 * race_data_load, spawn com chao, EPOI/CPOI/OBJI/itembox,
 * minimapa (bounds finitos), draw da cena do spawn, e corrida
 * simulada com o jogador dirigido pela IA real dos bots
 * (race_ai_input, frente F; sem teleporte de recuperacao) + 7
 * bots: voltas/checkpoints avancam, bots andam, item pega/usa,
 * ninguem atravessa o mundo nem vira NaN (cair e respawnar e'
 * comportamento do jogo, nao falha).
 * Uso: ./tracks_host_test <pasta-assets> [segundos] [ids-extras]
 * MKDS_TRACE=t05 imprime o jogador a cada 2 s.
 * gcc -Wall -Wextra -Itests/shim -Iinclude tests/tracks_host_test.c \
 *     src/scene.c src/mesh.c src/race.c src/items.c src/fase6.c \
 *     -lm -o /tmp/tracks_host_test
 * Saida: 1 linha por pista (OK/FALHA + numeros) + resumo.
 * Retorno != 0 se alguma pista de corrida/arena falhar. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>
#include "scene.h"
#include "race.h"

/* ---- stubs gsKit: VRAM bump igual ao gsKit (sem free), teto
 * 4 MiB; textura que nao cabe devolve 0 como no real (scene.c
 * troca pela branca e conta overflow). gsKit_texture_size do
 * shim = bytes crus (w*h*bpp); o real arredonda p/ blocos GS
 * de 256 B, entao o numero aqui e' piso, nao teto. ---- */
static int rec_verts, fora;
u32 gsKit_vram_alloc(GSGLOBAL *gs, u32 size, u8 type)
{
    (void)type;
    u32 aligned = (size + 255u) & ~255u;
    if (gs->CurrentPointer + aligned > 4u * 1024u * 1024u)
        return 0;
    u32 r = gs->CurrentPointer;
    gs->CurrentPointer += aligned;
    return r;
}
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
    (void)gs; (void)tex; rec_verts += count;
    for (int i = 0; i < count; i++) {
        float sx = verts[i].xyz2.sx, sy = verts[i].xyz2.sy;
        if (!(sx > -4096.0f && sx < 4736.0f &&
              sy > -4096.0f && sy < 4544.0f &&
              verts[i].rgbaq.q > 0)) fora++;
    }
}

/* buffers do main.c (fase 15/16) */
#define TRACK_BUF_SIZE (1280 * 1024)
#define RACE_BUF_SIZE  (256 * 1024)
#define KART_BUF_SIZE  (128 * 1024)
#define AUDIO_BUF_SIZE (2200 * 1024)
#define DRIVER_BUF_SIZE (256 * 1024)
#define COUNTDOWN_BUF_SIZE (64 * 1024)
#define ITEMBOX_BUF_SIZE (64 * 1024)
#define VOICE_BUF_SIZE (96 * 1024)
#define UP_BUF_SIZE 1150000         /* audio.c up_buf (fase 16) */
#define VRAM_FB_BYTES 2867200u      /* 2x CT32 + Z16 640x448 */
#define VRAM_FREE_BYTES 1327104u
#define SPU2_BYTES (2u * 1024u * 1024u)
#define SPU2_BASE 0x5010u

static char assets_dir[512];
static void *read_rel(const char *rel, long *size_out)
{
    char path[768];
    snprintf(path, sizeof(path), "%s/%s", assets_dir, rel);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *size_out = ftell(f); fseek(f, 0, SEEK_SET);
    void *buf = malloc(*size_out ? *size_out : 1);
    if (*size_out && fread(buf, 1, *size_out, f) != (size_t)*size_out) {
        fclose(f); free(buf); return NULL;
    }
    fclose(f);
    return buf;
}
static u16 rd16(const u8 *p) { u16 v; memcpy(&v, p, 2); return v; }
static u32 rd32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }

/* acompanhantes da corrida (iguais p/ toda pista): 8 karts dos
 * personagens 0..7 slot padrao (kart_file_index do main), piloto
 * d00, countdown, itembox. VRAM crua somada 1x. */
static long companion_vram;
static int companion_ok;
static void load_companions(void)
{
    static const int char_kart_base[12] =
        { 0, 15, 9, 13, 5, 3, 11, 7, 19, 17, 21, 23 };
    companion_ok = 1;
    for (int i = 0; i < 8; i++) {
        int ki = i == 0 ? 1 : char_kart_base[i]; /* jogador slot1 */
        char rel[64]; long sz;
        snprintf(rel, sizeof(rel), "karts/k%02d.mk2m", ki);
        void *buf = read_rel(rel, &sz);
        if (!buf || sz > KART_BUF_SIZE) {
            printf("ACOMPANHANTE FALHA %s sz=%ld\n", rel, buf ? sz : -1L);
            companion_ok = 0; free(buf); continue;
        }
        Scene sc;
        if (scene_load(&sc, buf, (u32)sz) != 0) {
            printf("ACOMPANHANTE FALHA scene_load %s\n", rel);
            companion_ok = 0;
        } else {
            GSTEST test; memset(&test, 0, sizeof(test));
            GSGLOBAL gs; memset(&gs, 0, sizeof(gs));
            gs.Test = &test; gs.CurrentPointer = VRAM_FB_BYTES;
            int v = scene_upload_textures(&sc, &gs, buf);
            companion_vram += v > 0 ? v : 0;
            scene_free(&sc);
        }
        free(buf);
    }
    static const struct { const char *rel; long lim; } extra[] = {
        { "drivers/d00.mk2m", DRIVER_BUF_SIZE },
        { "countdown.mk2m", COUNTDOWN_BUF_SIZE },
        { "missions/model_itembox.mk2m", ITEMBOX_BUF_SIZE },
    };
    for (unsigned i = 0; i < sizeof(extra) / sizeof(extra[0]); i++) {
        long sz; void *buf = read_rel(extra[i].rel, &sz);
        if (!buf || sz > extra[i].lim) {
            printf("ACOMPANHANTE FALHA %s sz=%ld lim=%ld\n",
                   extra[i].rel, buf ? sz : -1L, extra[i].lim);
            companion_ok = 0; free(buf); continue;
        }
        Scene sc;
        if (scene_load(&sc, buf, (u32)sz) != 0) {
            printf("ACOMPANHANTE FALHA scene_load %s\n", extra[i].rel);
            companion_ok = 0;
        } else {
            GSTEST test; memset(&test, 0, sizeof(test));
            GSGLOBAL gs; memset(&gs, 0, sizeof(gs));
            gs.Test = &test; gs.CurrentPointer = VRAM_FB_BYTES;
            int v = scene_upload_textures(&sc, &gs, buf);
            companion_vram += v > 0 ? v : 0;
            if (i == 2 && sc.model_count < 2) {
                printf("ACOMPANHANTE FALHA itembox modelos=%d\n",
                       sc.model_count);
                companion_ok = 0;
            }
            scene_free(&sc);
        }
        free(buf);
    }
    printf("acompanhantes: ok=%d vram_crua=%ld B (8 karts+piloto+"
           "countdown+itembox, sem fonte/HUD)\n",
           companion_ok, companion_vram);
}

/* vozes dos personagens 0..7 (menu_char_voice_set do audio.c) */
static long voices_spu_bytes(void)
{
    static const signed char set_of[12] =
        { 4, 3, 5, 7, 1, 0, 6, 2, 8, 10, 9, 11 };
    long total = 0;
    for (int i = 0; i < 8; i++) {
        char rel[64]; long sz;
        snprintf(rel, sizeof(rel), "audio/voice%02d.mk2a", set_of[i]);
        void *buf = read_rel(rel, &sz);
        if (!buf || sz > VOICE_BUF_SIZE) {
            printf("VOZ FALHA %s sz=%ld\n", rel, buf ? sz : -1L);
            free(buf); continue;
        }
        const u8 *b = buf;
        int n = rd16(b + 6); u32 ofs = rd32(b + 8);
        for (int s = 0; s < n; s++)
            total += (long)rd32(b + ofs + s * 32 + 20);
        free(buf);
    }
    return total;
}

static char *manifest_txt;
static int manifest_audio(int idx, char *out, int cap)
{
    char key[40];
    snprintf(key, sizeof(key), "track.%03d.audio=", idx);
    const char *p = manifest_txt ? strstr(manifest_txt, key) : NULL;
    if (!p) return 0;
    p += strlen(key);
    int n = 0;
    while (p[n] && p[n] != '\n' && p[n] != '\r' && n < cap - 1) n++;
    memcpy(out, p, n); out[n] = 0;
    return n > 0;
}

/* kinds MapObj estaticos do main.c + caixa de item: o resto e'
 * especial/animado (nao desenhado estatico, mas nao pode travar) */
static const int static_kinds[] = {
    301,302,304,305,306,307,309,310,312,314,318,319,321,322,323,
    325,326,327,328,329,331,332,333,334,335,336,339,341,342,101,201
};

typedef struct {
    char id[16];
    int manifest_idx;
    int is_race;      /* 1 corrida, 0 arena/extra/missao/cerimonia */
    int fail;
    char why[256];
} Result;

static void failf(Result *r, const char *fmt, ...)
{
    if (r->fail) return; /* 1a causa basta p/ a linha */
    r->fail = 1;
    va_list ap; va_start(ap, fmt);
    vsnprintf(r->why, sizeof(r->why), fmt, ap);
    va_end(ap);
}

static const char *trace_id; /* MKDS_TRACE=t05: jogador a cada 2 s
                                (frente F, material Claude) */
static void test_track(const char *id, int manifest_idx, int is_race,
                       int seconds, long voices_spu, Result *r)
{
    memset(r, 0, sizeof(*r));
    snprintf(r->id, sizeof(r->id), "%s", id);
    r->manifest_idx = manifest_idx; r->is_race = is_race;
    char rel[64]; long msz = -1, rsz = -1;
    snprintf(rel, sizeof(rel), "tracks/%s.mk2m", id);
    void *mbuf = read_rel(rel, &msz);
    snprintf(rel, sizeof(rel), "tracks/%s.mk2r", id);
    void *rbuf = read_rel(rel, &rsz);
    if (!mbuf) failf(r, "sem tracks/%s.mk2m", id);
    if (!rbuf) failf(r, "sem tracks/%s.mk2r", id);
    if (mbuf && msz > TRACK_BUF_SIZE)
        failf(r, "mk2m %ld > buffer %d", msz, TRACK_BUF_SIZE);
    if (rbuf && rsz > RACE_BUF_SIZE)
        failf(r, "mk2r %ld > buffer %d", rsz, RACE_BUF_SIZE);
    if (r->fail) { free(mbuf); free(rbuf); return; }

    Scene sc;
    int src = scene_load(&sc, mbuf, (u32)msz);
    if (src != 0) failf(r, "scene_load rc=%d", src);
    long track_vram = 0; int vram_overflow = 0;
    if (src == 0) {
        /* upload como o runtime: vram_reset (fonte re-sobe, nao
         * contada) -> pista -> acompanhantes. Overflow = textura
         * branca (degrada, nao trava): reporta, nao falha sozinho
         * se couber pista+acompanhantes na sobra crua. */
        GSTEST test; memset(&test, 0, sizeof(test));
        GSGLOBAL gs; memset(&gs, 0, sizeof(gs));
        gs.Width = 640; gs.Height = 448; gs.Test = &test;
        gs.CurrentPointer = VRAM_FB_BYTES;
        int v = scene_upload_textures(&sc, &gs, mbuf);
        if (v < 0) vram_overflow = -v;
        track_vram = (long)(gs.CurrentPointer - VRAM_FB_BYTES);
        if (track_vram + companion_vram > (long)VRAM_FREE_BYTES)
            failf(r, "VRAM pista %ld + acomp %ld > sobra %u",
                  track_vram, companion_vram, VRAM_FREE_BYTES);
    }

    RaceData rd;
    int rrc = race_data_load(&rd, rbuf, (u32)rsz);
    if (rrc != 0) failf(r, "race_data_load rc=%d", rrc);
    int ground = 0, unknown_kinds = 0, distinct_unknown = 0;
    float spawn_y = 0;
    if (rrc == 0) {
        fx32 gy; int surf;
        ground = race_ground(&rd, rd.spawn[0], rd.spawn[2],
                             rd.spawn[1] + FX(4.0f), &gy, &surf);
        spawn_y = FXF(rd.spawn[1]);
        if (!ground) failf(r, "spawn sem chao");
        if (is_race && rd.cpoi_count <= 0)
            failf(r, "corrida sem CPOI");
        if (is_race && rd.epoi_count <= 0)
            failf(r, "corrida sem EPOI (IA/minimapa)");
        /* arena/extra/chefe: EPOI=0 no course_map original;
         * bots andam em circulo (race.c bot_input), minimapa
         * sem tracado (hud exige >2 pontos) */
        if (is_race && rd.itembox_count <= 0)
            failf(r, "corrida sem caixa de item");
        /* minimapa: bounds finitos e com area */
        float bw = FXF(rd.bounds_max[0] - rd.bounds_min[0]);
        float bh = FXF(rd.bounds_max[2] - rd.bounds_min[2]);
        if (!(bw > 1.0f && bh > 1.0f))
            failf(r, "bounds minimapa %.1fx%.1f", bw, bh);
        int seen[1024]; memset(seen, 0, sizeof(seen));
        for (int i = 0; i < rd.obji_count; i++) {
            int kind = rd.obji[i].id, known = 0;
            for (unsigned k = 0;
                 k < sizeof(static_kinds) / sizeof(static_kinds[0]); k++)
                if (static_kinds[k] == kind) known = 1;
            if (!known) {
                unknown_kinds++;
                if (kind >= 0 && kind < 1024 && !seen[kind]) {
                    seen[kind] = 1; distinct_unknown++;
                }
            }
        }
        /* draw da cena do spawn (camera atras do kart) */
        if (src == 0) {
            GSTEST test; memset(&test, 0, sizeof(test));
            GSGLOBAL gs; memset(&gs, 0, sizeof(gs));
            gs.Width = 640; gs.Height = 448; gs.Test = &test;
            float kp[3] = { FXF(rd.spawn[0]), FXF(rd.spawn[1]),
                            FXF(rd.spawn[2]) };
            MeshCamera cam; memset(&cam, 0, sizeof(cam));
            cam.fov_y_deg = 58.0f; cam.near_z = 1.0f;
            cam.far_z = 1600.0f; cam.width = 640; cam.height = 448;
            float yaw = FXF(rd.spawn_yaw_deg) * 3.14159265f / 180.0f;
            mesh_camera_behind(&cam, kp, yaw, 11.0f, 5.0f, 8.0f, 1.5f);
            MeshStats st; memset(&st, 0, sizeof(st));
            MeshMat34 ident; mesh_mat_identity(&ident);
            rec_verts = 0; fora = 0;
            scene_draw(&sc, &gs, &ident, &cam, &st);
            if (st.tris_out == 0)
                failf(r, "draw do spawn: 0 tris visiveis");
            if (fora) failf(r, "draw: %d verts fora/NaN", fora);
            if (st.dma_bytes >= 2u * 1024u * 1024u)
                failf(r, "draw DMA %u >= fila 2MiB", st.dma_bytes);
        }
    }

    /* audio da pista pelo manifest (como load_race_assets) */
    char aname[64] = "audio.mk2a";
    int have_manifest_audio = manifest_audio(manifest_idx, aname,
                                             sizeof(aname));
    long asz = -1; void *abuf = read_rel(aname, &asz);
    long spu = 0; int music = 0, music_too_big = 0, samples = 0;
    if (!abuf) failf(r, "sem audio %s (manifest=%d)", aname,
                     have_manifest_audio);
    else if (asz > AUDIO_BUF_SIZE)
        failf(r, "audio %s %ld > buffer %d", aname, asz,
              AUDIO_BUF_SIZE);
    else {
        const u8 *b = abuf;
        if (asz < 32 || memcmp(b, "MK2A", 4) != 0)
            failf(r, "audio %s nao e MK2A", aname);
        else {
            samples = rd16(b + 6);
            u32 ofs = rd32(b + 8);
            if (ofs + (u32)samples * 32 > (u32)asz)
                failf(r, "audio %s tabela fora", aname);
            for (int s = 0; s < samples; s++) {
                const u8 *e = b + ofs + s * 32;
                char name[17]; memcpy(name, e, 16); name[16] = 0;
                u32 off = rd32(e + 16), sz = rd32(e + 20);
                if (off + sz > (u32)asz)
                    failf(r, "audio %s amostra %s fora", aname, name);
                if (sz > UP_BUF_SIZE) {
                    /* audio.c pula a amostra: se for a musica,
                     * a pista fica SEM musica (music_bad) */
                    if (strcmp(name, "music_l") == 0 ||
                        strcmp(name, "music_r") == 0)
                        music_too_big = (int)sz;
                }
                if (strcmp(name, "music_l") == 0) music = 1;
                spu += (long)sz;
            }
            if (!music) failf(r, "audio %s sem music_l", aname);
            if (music_too_big)
                failf(r, "musica %s amostra %d B > up_buf %d "
                      "(audio.c pula = sem musica)",
                      aname, music_too_big, UP_BUF_SIZE);
            if (SPU2_BASE + spu + voices_spu > SPU2_BYTES)
                failf(r, "SPU2 base+musica %ld+vozes %ld > 2MiB",
                      spu, voices_spu);
        }
    }
    free(abuf);

    /* corrida simulada: jogador dirigido pela IA real dos bots
     * (race_ai_input, frente F/material Claude) + 7 bots. O
     * volante proporcional antigo prendia em curva fechada e
     * reprovava pista boa (jogador lap=1 c/ teleporte de teste em
     * 20/32 pistas); a IA do jogador nao teleporta na recuperacao
     * (race.c), entao volta fechada aqui e' dirigindo. tele= na
     * linha = saltos >2 unid./frame do jogador (drop de respawn);
     * saltos dos bots incluem anti-trava. */
    int player_lap = 0, player_cp = 0, bots_moved = 0, items_got = 0;
    int finished = 0; float min_y = 1e9f, bot_progress = 0;
    int bot_lap_max = 0, bot_lap_min = 99, bots_lap2 = 0;
    int bots_finished = 0, jumps[8] = {0};
    float dist[8] = {0};
    float bounds_min_y = rrc == 0 ? FXF(rd.bounds_min[1]) : 0.0f;
    int below_max = 0; /* maior sequencia abaixo de toda a geometria */
    if (rrc == 0) {
        Race race;
        race_start(&race, &rd);
        race.cc = 150;
        if (!is_race) race.laps = 99; /* arena: como o main */
        float prev_pos[8][2];
        int below_run[8] = {0};
        for (int i = 0; i < 8; i++) {
            prev_pos[i][0] = FXF(race.karts[i].pos[0]);
            prev_pos[i][1] = FXF(race.karts[i].pos[2]);
        }
        for (int f = 0; f < seconds * 60; f++) {
            RaceKart *p = &race.karts[0];
            RaceInput2 in; memset(&in, 0, sizeof(in));
            race_ai_input(&race, 0, &in);
            if (p->item) in.item_use = 1;
            race_step(&race, &in);
            if (trace_id && strcmp(trace_id, id) == 0 && (f % 120) == 0)
                printf("  [trace %s f=%d] pos=(%.1f,%.1f,%.1f) "
                       "vel=%.2f yaw=%.2f lap=%d cp=%d epoi=%d "
                       "air=%d surf=%d kind=%d\n", id, f,
                       FXF(p->pos[0]), FXF(p->pos[1]), FXF(p->pos[2]),
                       FXF(p->speed), FXF(p->yaw), p->lap,
                       p->checkpoint, p->epoi_idx, p->air_frames,
                       p->surface, p->surface_kind);
            if (p->events & RACE_EV_ITEM) items_got++;
            for (int i = 0; i < 8; i++) {
                float y = FXF(race.karts[i].pos[1]);
                if (!(y > -10000.0f && y < 10000.0f))
                    failf(r, "kart %d y invalido %.1f frame %d",
                          i, y, f);
                if (y < min_y) min_y = y;
                if (y < bounds_min_y - 2.0f) {
                    if (++below_run[i] > below_max)
                        below_max = below_run[i];
                } else below_run[i] = 0;
                float ddx = FXF(race.karts[i].pos[0]) - prev_pos[i][0];
                float ddz = FXF(race.karts[i].pos[2]) - prev_pos[i][1];
                float dd = sqrtf(ddx * ddx + ddz * ddz);
                if (dd < 2.0f) dist[i] += dd;
                else jumps[i]++;
                prev_pos[i][0] = FXF(race.karts[i].pos[0]);
                prev_pos[i][1] = FXF(race.karts[i].pos[2]);
            }
            if (race.player_finished) break;
        }
        RaceKart *p = &race.karts[0];
        player_lap = p->lap; player_cp = p->checkpoint;
        finished = race.player_finished;
        for (int i = 1; i < 8; i++) {
            float prog = race_kart_progress(&race, &race.karts[i]);
            if (prog > bot_progress && prog < 900000.0f)
                bot_progress = prog;
            if (dist[i] > 100.0f) bots_moved++;
            if (race.karts[i].lap > bot_lap_max)
                bot_lap_max = race.karts[i].lap;
            if (race.karts[i].lap < bot_lap_min)
                bot_lap_min = race.karts[i].lap;
            if (race.karts[i].lap >= 2) bots_lap2++;
            if (race.karts[i].finished) bots_finished++;
        }
        if (is_race) {
            /* volta provada pelo jogador-IA (sem teleporte) OU
             * pela maioria dos bots */
            if (!(player_lap >= 2 || finished || bots_lap2 >= 4))
                failf(r, "ninguem fechou volta em %ds (jogador "
                      "lap=%d cp=%d/%d saltos=%d, bots lap2=%d/7)",
                      seconds, player_lap, player_cp,
                      rd.cpoi_count, jumps[0], bots_lap2);
            if (bots_moved < 7)
                failf(r, "so %d/7 bots andaram >100 unid.",
                      bots_moved);
        } else {
            if (bots_moved < 4)
                failf(r, "arena: so %d/7 bots andaram >100 unid. "
                      "em %ds (IA de arena)", bots_moved, seconds);
        }
        /* Queda: cair da pista e respawnar e' comportamento do
         * jogo (Lakitu), nao falha -- o gate antigo min_y <
         * spawn_y-40 reprovava t09/t15, cuja geometria legitima
         * fica 30-40 unid. abaixo do spawn (bounds_min_y). Falha
         * de verdade = atravessar o mundo: min_y muito abaixo de
         * toda a geometria (respawn dispara a ground_y-8, entao
         * min_y >= bounds_min_y-8) ou ficar >5 s seguidos abaixo
         * dela sem respawnar. */
        if (min_y < bounds_min_y - 12.0f)
            failf(r, "kart atravessou o mundo min_y=%.1f "
                  "bounds_min_y=%.1f spawn_y=%.1f",
                  min_y, bounds_min_y, spawn_y);
        if (below_max > 300)
            failf(r, "kart %d frames seguidos abaixo da geometria "
                  "(bounds_min_y=%.1f) sem respawn",
                  below_max, bounds_min_y);
    }

    printf("%s %s mk2m=%ld mk2r=%ld modelos=%d tex=%d tris=%u "
           "vram=%ld(+acomp=%ld/%u ovf=%d) kcl=%d epoi=%d cpoi=%d "
           "obji=%d(esp %d/%d kinds) itembox=%d ipoi=%d audio=%s "
           "spu=%ld+vozes%ld lap=%d cp=%d fim=%d tele=%d "
           "bots=%d/7 botlap=%d..%d botslap2=%d botsfim=%d "
           "botprog=%.1f dist0=%.0f itens=%d min_y=%.1f "
           "bmin_y=%.1f abaixo=%df%s%s\n",
           r->fail ? "FALHA" : "OK   ", id, msz, rsz,
           src == 0 ? sc.model_count : -1,
           src == 0 ? sc.texture_count : -1,
           src == 0 ? sc.total_tris : 0,
           track_vram, companion_vram, VRAM_FREE_BYTES,
           vram_overflow,
           rrc == 0 ? rd.tri_count : -1,
           rrc == 0 ? rd.epoi_count : -1,
           rrc == 0 ? rd.cpoi_count : -1,
           rrc == 0 ? rd.obji_count : -1,
           unknown_kinds, distinct_unknown,
           rrc == 0 ? rd.itembox_count : -1,
           rrc == 0 ? rd.ipoi_count : -1,
           aname, spu, voices_spu,
           player_lap, player_cp, finished, jumps[0],
           bots_moved, bot_lap_min == 99 ? 0 : bot_lap_min,
           bot_lap_max, bots_lap2, bots_finished,
           bot_progress, dist[0], items_got, min_y,
           bounds_min_y, below_max,
           r->fail ? " CAUSA: " : "", r->fail ? r->why : "");
    fflush(stdout);
    if (src == 0) scene_free(&sc);
    if (rrc == 0) race_data_free(&rd);
    free(mbuf); free(rbuf);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("uso: %s <pasta-assets> [segundos]\n", argv[0]);
        return 2;
    }
    snprintf(assets_dir, sizeof(assets_dir), "%s", argv[1]);
    trace_id = getenv("MKDS_TRACE"); /* frente F (Claude) */
    int seconds = argc > 2 ? atoi(argv[2]) : 150;
    const char *only = argc > 3 ? argv[3] : NULL; /* ex.: t05,t06 */
    long msz; void *mbuf = read_rel("manifest.txt", &msz);
    if (mbuf) {
        manifest_txt = malloc(msz + 1);
        memcpy(manifest_txt, mbuf, msz); manifest_txt[msz] = 0;
        free(mbuf);
    } else printf("SEM manifest.txt (audio cai p/ audio.mk2a)\n");
    load_companions();
    long voices = voices_spu_bytes();
    printf("vozes 8 corredores SPU=%ld B; simulando %ds/pista\n",
           voices, seconds);

    int total = 0, fails = 0;
    /* 32 corrida + 6 arenas = criterio de aceite; extras/missao/
     * cerimonia entram como informacao (nao contam falha) */
    for (int i = 0; i < 32; i++) {
        char id[8]; snprintf(id, sizeof(id), "t%02d", i);
        Result r; test_track(id, i, 1, seconds, voices, &r);
        total++; fails += r.fail;
    }
    for (int i = 0; i < 6; i++) {
        char id[8]; snprintf(id, sizeof(id), "b%02d", i);
        Result r; test_track(id, 32 + i, 0, 60, voices, &r);
        total++; fails += r.fail;
    }
    static const struct { char p; int n, base; } extra[] = {
        { 'x', 7, 38 }, { 'm', 4, 45 }, { 'c', 3, 49 },
    };
    int extra_fails = 0, extra_total = 0;
    for (unsigned e = 0; e < sizeof(extra) / sizeof(extra[0]); e++)
        for (int i = 0; i < extra[e].n; i++) {
            char id[16];
            snprintf(id, sizeof(id), "%c%02d", extra[e].p, i);
            if (only && !strstr(only, id)) continue;
            Result r;
            test_track(id, extra[e].base + i, 0, 30, voices, &r);
            extra_total++; extra_fails += r.fail;
        }
    printf("RESUMO: corrida+arena %d/%d OK; extras/missao/"
           "cerimonia %d/%d OK; acompanhantes_ok=%d\n",
           total - fails, total, extra_total - extra_fails,
           extra_total, companion_ok);
    return (fails || !companion_ok) ? 1 : 0;
}
