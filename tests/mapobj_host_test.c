/* mapobj_host_test.c - fase 17 frente MapObj: movimento por
 * path/IA, colisao kart x MapObj e excecao EPAT Killer/award,
 * com assets reais. Uso: ./mapobj_host_test <pasta-assets>
 * [pasta-assets-com-GRP1]
 * gcc -Wall -Wextra -Itests/shim -Iinclude tests/mapobj_host_test.c \
 *     src/scene.c src/mesh.c src/race.c src/items.c src/fase6.c \
 *     -lm -o /tmp/mapobj_host_test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "scene.h"
#include "race.h"

/* stubs gsKit (scene/mesh no host) */
u32 gsKit_vram_alloc(GSGLOBAL *gs, u32 size, u8 type)
{
    (void)type;
    u32 aligned = (size + 255u) & ~255u;
    if (gs->CurrentPointer + aligned > 4u * 1024u * 1024u) return 0;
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
{ (void)gs; (void)tex; (void)count; (void)verts; }

static int failures;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; \
        printf("FALHA %s:%d: ", __FILE__, __LINE__); \
        printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static void *read_file(const char *path, long *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *size = ftell(f); fseek(f, 0, SEEK_SET);
    void *buf = malloc(*size);
    if (fread(buf, 1, *size, f) != (size_t)*size) {
        fclose(f); free(buf); return NULL;
    }
    fclose(f);
    return buf;
}
static int load_track(const char *dir, const char *id, RaceData *rd,
                      void **buf_out)
{
    char path[512];
    snprintf(path, sizeof path, "%s/tracks/%s.mk2r", dir, id);
    long size;
    void *buf = read_file(path, &size);
    if (!buf) return -1;
    *buf_out = buf;
    memset(rd, 0, sizeof *rd);
    return race_data_load(rd, buf, (u32)size);
}
static float dist_model(const RaceMapObj *a, const s32 b[3])
{
    float dx = (a->pos[0] - b[0]) / 65536.0f;
    float dy = (a->pos[1] - b[1]) / 65536.0f;
    float dz = (a->pos[2] - b[2]) / 65536.0f;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

/* Pistas com kinds moveis conhecidos (inventario fase 17). */
static const struct { const char *id; int kind; } move_cases[] = {
    {"t07", 410}, {"t07", 412}, {"t07", 405}, /* veiculos */
    {"t07", 201},                             /* group item box */
    {"t13", 421},                             /* wanwan path */
    {"t14", 202}, {"t14", 403},               /* koopa/dossun */
    {"t03", 419},                             /* move_tree */
    {"t02", 428},                             /* crab */
    {"t08", 402},                             /* rock */
    {"t06", 424},                             /* bound em grupo */
    {"t10", 401},                             /* kuribo */
    {"t04", 434},                             /* sanbo */
    {"t11", 420},                             /* burner */
};

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("uso: %s <pasta-assets> [assets-com-GRP1]\n", argv[0]);
        return 2;
    }
    const char *dir = argv[1];
    /* ---- movimento real por pista ---- */
    for (unsigned c = 0; c < sizeof(move_cases) /
             sizeof(move_cases[0]); c++) {
        static RaceData rd;
        static Race race;
        void *buf = NULL;
        if (load_track(dir, move_cases[c].id, &rd, &buf) != 0) {
            CHECK(0, "%s nao carregou", move_cases[c].id);
            continue;
        }
        race_start(&race, &rd);
        /* posicoes iniciais do kind */
        s32 start_pos[RACE_MAX_OBJI][3];
        int idx[RACE_MAX_OBJI], n = 0;
        for (int i = 0; i < race.mapobj_count; i++) {
            if (race.mapobj[i].kind != move_cases[c].kind) continue;
            idx[n] = i;
            for (int a = 0; a < 3; a++)
                start_pos[n][a] = race.mapobj[i].pos[a];
            n++;
        }
        CHECK(n > 0, "%s sem kind %d", move_cases[c].id,
              move_cases[c].kind);
        RaceInput2 in;
        memset(&in, 0, sizeof in);
        in.accel = 1;
        float max_disp = 0.0f;
        for (int f = 0; f < 3600; f++) {
            RaceInput2 ain;
            race_ai_input(&race, 0, &ain);
            if (race.countdown > 0) ain.accel = 1;
            race_step(&race, &ain);
            if (f % 60 == 0)
                for (int j = 0; j < n; j++) {
                    float d = dist_model(&race.mapobj[idx[j]],
                                         start_pos[j]);
                    if (d > max_disp) max_disp = d;
                }
        }
        printf("%s kind=%d instancias=%d desloc_max=%.1f modelo "
               "grpconf=%d\n", move_cases[c].id, move_cases[c].kind,
               n, max_disp, rd.grpconf_count);
        CHECK(max_disp > 1.0f, "%s kind %d nao se moveu (%.2f)",
              move_cases[c].id, move_cases[c].kind, max_disp);
        /* sanidade: nenhuma posicao absurda/NaN */
        for (int i = 0; i < race.mapobj_count; i++) {
            const RaceMapObj *mo = &race.mapobj[i];
            for (int a = 0; a < 3; a++)
                CHECK(mo->pos[a] > -200000000 &&
                      mo->pos[a] < 200000000,
                      "%s kind %d pos absurda", move_cases[c].id,
                      mo->kind);
        }
        race_data_free(&rd);
        free(buf);
    }
    /* ---- colisao sintetica: kart em cima de kuribo/veiculo ---- */
    {
        static RaceData rd;
        static Race race;
        void *buf = NULL;
        CHECK(load_track(dir, "t10", &rd, &buf) == 0, "t10 load");
        race_start(&race, &rd);
        RaceInput2 in;
        memset(&in, 0, sizeof in);
        in.accel = 1;
        for (int f = 0; f < 200; f++) race_step(&race, &in);
        int ki = -1;
        for (int i = 0; i < race.mapobj_count; i++)
            if (race.mapobj[i].kind == 401) { ki = i; break; }
        CHECK(ki >= 0, "t10 sem kuribo");
        if (ki >= 0) {
            RaceKart *k = &race.karts[0];
            k->pos[0] = race.mapobj[ki].pos[0] >> 4;
            k->pos[1] = race.mapobj[ki].pos[1] >> 4;
            k->pos[2] = race.mapobj[ki].pos[2] >> 4;
            k->speed = FX(0.5f);
            k->spin_timer = 0;
            int score0 = race.score_mapobj;
            race_step(&race, &in);
            printf("colisao kuribo: spin=%d score %d->%d\n",
                   k->spin_timer, score0, race.score_mapobj);
            CHECK(k->spin_timer > 0, "kuribo nao girou o kart");
            CHECK(race.score_mapobj > score0,
                  "score_mapobj nao contou");
        }
        race_data_free(&rd);
        free(buf);
    }
    /* ---- EPAT: ramo existe; award hardcoded x EPA1 do c00 ---- */
    {
        static RaceData rd;
        void *buf = NULL;
        CHECK(load_track(dir, "c00", &rd, &buf) == 0, "c00 load");
        printf("c00 epat=%d epoi=%d\n", rd.epat_count,
               rd.epoi_count);
        CHECK(rd.epat_count == 5, "c00 epat_count=%d", rd.epat_count);
        CHECK(rd.epoi_count == 120, "c00 epoi=%d", rd.epoi_count);
        for (int link = 0; link < rd.epoi_count; link++) {
            for (int rank = 0; rank < 3; rank++) {
                int expect;
                /* esperado pelo EPA1 exportado */
                int r = -1;
                for (int i = 0; i < rd.epat_count; i++)
                    if (link >= rd.epat[i].first_entry &&
                        link < rd.epat[i].first_entry +
                               rd.epat[i].entry_count)
                        r = i;
                CHECK(r >= 0, "link %d fora das rotas", link);
                if (r < 0) continue;
                if (link < rd.epat[r].first_entry +
                           rd.epat[r].entry_count - 1) {
                    expect = link + 1;
                } else {
                    int cnt = 0;
                    for (int j = 0; j < 3; j++)
                        if (rd.epat[r].next_routes[j] != 255) cnt++;
                    int nr = cnt > 1
                        ? rd.epat[r].next_routes[rank]
                        : rd.epat[r].next_routes[0];
                    expect = rd.epat[nr].first_entry;
                }
                int got = scene_award_next_link(link, rank);
                CHECK(got == expect,
                      "award link=%d rank=%d got=%d expect=%d",
                      link, rank, got, expect);
            }
        }
        race_data_free(&rd);
        free(buf);
    }
    /* ---- EPAT Killer: bot sob bullet forca 1a opcao ---- */
    {
        static RaceData rd;
        static Race race;
        void *buf = NULL;
        /* t00 tem ramos? procura em algumas pistas */
        const char *ids[] = {"t00", "t01", "t02", "t03", "t04",
                             "t05", "t06", "t07"};
        int branch = -1;
        const char *used = NULL;
        for (unsigned t = 0; t < sizeof(ids) / sizeof(ids[0]) &&
             branch < 0; t++) {
            if (load_track(dir, ids[t], &rd, &buf) != 0) continue;
            if (rd.epoi_next_cnt)
                for (int i = 0; i < rd.epoi_count; i++)
                    if (rd.epoi_next_cnt[i] > 1) {
                        branch = i;
                        used = ids[t];
                        break;
                    }
            if (branch < 0) { race_data_free(&rd); free(buf); }
        }
        CHECK(branch >= 0, "nenhum ramo EPAT nas pistas testadas");
        if (branch >= 0) {
            printf("ramo EPAT %s epoi=%d opcoes=%d primeira=%d\n",
                   used, branch, rd.epoi_next_cnt[branch],
                   rd.epoi_next[branch]);
            race_start(&race, &rd);
            RaceInput2 in;
            memset(&in, 0, sizeof in);
            in.accel = 1;
            for (int f = 0; f < 200; f++) race_step(&race, &in);
            /* bot 1 no ponto do ramo, sob Killer: ao avancar o
             * cursor tem que ir p/ a 1a opcao, sem consumir RNG
             * no sorteio (ai_rng pode mudar por outros motivos
             * do frame; o destino e a prova observavel). */
            RaceKart *k = &race.karts[1];
            k->epoi_idx = branch;
            k->pos[0] = rd.epoi[branch].pos[0];
            k->pos[1] = rd.epoi[branch].pos[1];
            k->pos[2] = rd.epoi[branch].pos[2];
            race.items.karts[1].bullet_timer = 600;
            int first = rd.epoi_next[branch];
            int advanced = 0;
            for (int f = 0; f < 120 && !advanced; f++) {
                race_step(&race, &in);
                if (k->epoi_idx != branch) advanced = 1;
            }
            printf("killer: epoi %d -> %d (primeira=%d)\n", branch,
                   k->epoi_idx, first);
            CHECK(advanced, "bot killer nao avancou o cursor");
            CHECK(k->epoi_idx == first,
                  "killer nao forcou 1a opcao (%d != %d)",
                  k->epoi_idx, first);
            race_data_free(&rd);
            free(buf);
        }
    }
    /* ---- fase 19B: item x smashavel (tabelas originais) ---- */
    {
        /* atira um item no centro do 1o MapObj do kind dado,
         * com todos os outros invisiveis p/ nao interceptar */
        static const struct {
            const char *track; int kind; int item;
            int mo_state;   /* estado esperado do MapObj */
            int item_dead;  /* 1 = fade-out, 0 = sobrevive */
        } cases[] = {
            /* woodbox: casco quebra e morre; banana ricocheteia
             * sem quebrar; espinhoso quebra e atravessa */
            {"t05", 103, OBJ_GREEN_SHELL, 1, 1},
            {"t05", 103, OBJ_RED_SHELL, 1, 1},
            {"t05", 103, OBJ_BANANA, 0, 0},
            {"t05", 103, OBJ_FAKE_BOX, 0, 0},
            {"t05", 103, OBJ_SPINY_SHELL, 1, 0},
            /* kuribo: casco achata e morre; banana nao achata */
            {"t10", 401, OBJ_GREEN_SHELL, 1, 1},
            {"t10", 401, OBJ_BANANA, 0, 0},
            {"t10", 401, OBJ_SPINY_SHELL, 1, 0},
            /* bound: first=2 wobble (timer>0), casco ricocheteia */
            {"t06", 424, OBJ_GREEN_SHELL, -1, 0},
        };
        for (unsigned c = 0; c < sizeof(cases) / sizeof(cases[0]);
             c++) {
            static RaceData rd;
            static Race race;
            void *buf = NULL;
            CHECK(load_track(dir, cases[c].track, &rd, &buf) == 0,
                  "%s load (item smash)", cases[c].track);
            race_start(&race, &rd);
            RaceInput2 in;
            memset(&in, 0, sizeof in);
            in.accel = 1;
            for (int f = 0; f < 200; f++) race_step(&race, &in);
            int mi = -1;
            for (int i = 0; i < race.mapobj_count; i++) {
                if (race.mapobj[i].kind == cases[c].kind &&
                    mi < 0)
                    mi = i;
                else
                    race.mapobj[i].visible = 0;
            }
            CHECK(mi >= 0, "%s sem kind %d", cases[c].track,
                  cases[c].kind);
            if (mi < 0) { race_data_free(&rd); free(buf); continue; }
            RaceMapObj *mo = &race.mapobj[mi];
            mo->visible = 1; mo->disabled = 0; mo->state = 0;
            mo->timer = 0;
            ItemObject *o = &race.items.objects[0];
            memset(o, 0, sizeof *o);
            o->kind = (ItemObjectKind)cases[c].item;
            o->owner = 0;
            o->pos[0] = mo->pos[0] >> 4;
            o->pos[1] = mo->pos[1] >> 4;
            o->pos[2] = mo->pos[2] >> 4;
            o->vel[0] = FX(0.5f);
            o->life = 600;
            race_step(&race, &in);
            printf("item smash %s kind=%d item=%d: mo_state=%d "
                   "mo_timer=%d item_kind=%d\n",
                   cases[c].track, cases[c].kind, cases[c].item,
                   mo->state, mo->timer, (int)o->kind);
            if (cases[c].mo_state >= 0)
                CHECK(mo->state == cases[c].mo_state,
                      "%s kind %d item %d: mo_state=%d esperado %d",
                      cases[c].track, cases[c].kind, cases[c].item,
                      mo->state, cases[c].mo_state);
            else
                CHECK(mo->timer > 0,
                      "bound sem wobble (timer=%d)", mo->timer);
            CHECK((o->kind == OBJ_NONE) == cases[c].item_dead,
                  "%s kind %d item %d: item_dead=%d esperado %d",
                  cases[c].track, cases[c].kind, cases[c].item,
                  o->kind == OBJ_NONE, cases[c].item_dead);
            race_data_free(&rd);
            free(buf);
        }
        /* bob-omb na woodbox: quebra + detona (life<=1) */
        {
            static RaceData rd;
            static Race race;
            void *buf = NULL;
            CHECK(load_track(dir, "t05", &rd, &buf) == 0, "t05 load");
            race_start(&race, &rd);
            RaceInput2 in;
            memset(&in, 0, sizeof in);
            in.accel = 1;
            for (int f = 0; f < 200; f++) race_step(&race, &in);
            int mi = -1;
            for (int i = 0; i < race.mapobj_count; i++) {
                if (race.mapobj[i].kind == 103 && mi < 0) mi = i;
                else race.mapobj[i].visible = 0;
            }
            CHECK(mi >= 0, "t05 sem woodbox");
            if (mi >= 0) {
                RaceMapObj *mo = &race.mapobj[mi];
                mo->visible = 1; mo->disabled = 0; mo->state = 0;
                ItemObject *o = &race.items.objects[0];
                memset(o, 0, sizeof *o);
                o->kind = OBJ_BOBOMB; o->owner = 0;
                o->pos[0] = mo->pos[0] >> 4;
                o->pos[1] = mo->pos[1] >> 4;
                o->pos[2] = mo->pos[2] >> 4;
                o->vel[0] = FX(0.5f);
                o->life = 600;
                race_step(&race, &in);
                printf("bob-omb x woodbox: mo_state=%d life=%d\n",
                       mo->state, o->life);
                CHECK(mo->state == 1, "bob-omb nao quebrou woodbox");
                CHECK(o->life <= 1, "bob-omb nao detonou (life=%d)",
                      o->life);
                /* respawn: WOODBOX1_BROKEN_MIN_FRAMES=900, nao 30 */
                for (int f = 0; f < 100; f++) race_step(&race, &in);
                CHECK(mo->state == 1,
                      "woodbox respawnou cedo demais (state=%d)",
                      mo->state);
            }
            race_data_free(&rd);
            free(buf);
        }
    }
    /* ---- frente 21: obstaculos (cano/chama/Pokey/sol) ---- */
    {
        /* cano t16: toque normal bloqueia (nao lanca);
         * estrela lanca (HitPushedObjectByKart first=1) */
        static RaceData rd; static Race race; void *buf = NULL;
        CHECK(load_track(dir, "t16", &rd, &buf) == 0, "t16 load");
        race_start(&race, &rd);
        RaceInput2 in; memset(&in, 0, sizeof in); in.accel = 1;
        for (int f = 0; f < 200; f++) race_step(&race, &in);
        int mi = -1;
        for (int i = 0; i < race.mapobj_count; i++)
            if (race.mapobj[i].kind == 303 && mi < 0) mi = i;
            else race.mapobj[i].visible = 0;
        CHECK(mi >= 0, "t16 sem cano");
        if (mi >= 0) {
            RaceMapObj *mo = &race.mapobj[mi];
            RaceKart *k = &race.karts[0];
            k->pos[0] = mo->pos[0] >> 4; k->pos[2] = mo->pos[2] >> 4;
            k->pos[1] = mo->pos[1] >> 4;
            race_step(&race, &in);
            printf("cano toque normal: state=%d\n", mo->state);
            CHECK(mo->state == 0, "cano lancou sem estrela");
            race.items.karts[0].star_timer = 600;
            mo->hit_mask = 0;
            k->pos[0] = mo->pos[0] >> 4; k->pos[2] = mo->pos[2] >> 4;
            k->pos[1] = mo->pos[1] >> 4;
            race_step(&race, &in);
            printf("cano estrela: state=%d\n", mo->state);
            CHECK(mo->state == 1, "cano nao lancou com estrela");
        }
        race_data_free(&rd); free(buf);
    }
    {
        /* chama t14 (burner): colide e gira o kart; antes
         * collidable=0 pulava o hit-test (sem dano) */
        static RaceData rd; static Race race; void *buf = NULL;
        CHECK(load_track(dir, "t14", &rd, &buf) == 0, "t14 load");
        race_start(&race, &rd);
        RaceInput2 in; memset(&in, 0, sizeof in); in.accel = 1;
        for (int f = 0; f < 400; f++) race_step(&race, &in);
        int mi = -1;
        for (int i = 0; i < race.mapobj_count; i++)
            if (race.mapobj[i].kind == 420 && mi < 0 &&
                !race.mapobj[i].disabled)
                mi = i;
            else if (race.mapobj[i].kind != 420)
                race.mapobj[i].visible = 0;
        CHECK(mi >= 0, "t14 sem burner ativo");
        if (mi >= 0) {
            RaceMapObj *mo = &race.mapobj[mi];
            RaceKart *k = &race.karts[0];
            k->spin_timer = 0;
            k->pos[0] = mo->pos[0] >> 4; k->pos[2] = mo->pos[2] >> 4;
            k->pos[1] = (mo->pos[1] + mo->extent[1]) >> 4;
            race_step(&race, &in);
            printf("burner: spin=%d escala=%.2f/%.2f\n",
                   k->spin_timer, mo->scale[0], mo->scale[1]);
            CHECK(k->spin_timer > 0, "burner nao girou o kart");
        }
        race_data_free(&rd); free(buf);
    }
    {
        /* Pokey t04: toque normal = fast wobble; estrela =
         * pecas espalham voando */
        static RaceData rd; static Race race; void *buf = NULL;
        CHECK(load_track(dir, "t04", &rd, &buf) == 0, "t04 load");
        race_start(&race, &rd);
        RaceInput2 in; memset(&in, 0, sizeof in); in.accel = 1;
        for (int f = 0; f < 200; f++) race_step(&race, &in);
        int mi = -1;
        for (int i = 0; i < race.mapobj_count; i++)
            if (race.mapobj[i].kind == 434 && mi < 0) mi = i;
            else race.mapobj[i].visible = 0;
        CHECK(mi >= 0, "t04 sem sanbo");
        if (mi >= 0) {
            RaceMapObj *mo = &race.mapobj[mi];
            RaceKart *k = &race.karts[0];
            k->pos[0] = mo->pos[0] >> 4; k->pos[2] = mo->pos[2] >> 4;
            k->pos[1] = mo->pos[1] >> 4;
            race_step(&race, &in);
            printf("sanbo toque: aux2=%d state=%d\n", mo->aux[2],
                   mo->state);
            CHECK(mo->aux[2] > 0, "sanbo sem fast wobble");
            CHECK(mo->state != 2, "sanbo espalhou sem estrela");
            race.items.karts[0].star_timer = 600;
            mo->hit_mask = 0;
            k->pos[0] = mo->pos[0] >> 4; k->pos[2] = mo->pos[2] >> 4;
            k->pos[1] = mo->pos[1] >> 4;
            race_step(&race, &in);
            s32 px = mo->piece_pos[3][0], py = mo->piece_pos[3][1];
            for (int f = 0; f < 10; f++) race_step(&race, &in);
            printf("sanbo estrela: state=%d peca3 moveu=%d\n",
                   mo->state,
                   mo->piece_pos[3][0] != px ||
                   mo->piece_pos[3][1] != py);
            CHECK(mo->state == 2, "sanbo nao espalhou c/ estrela");
            CHECK(mo->piece_pos[3][0] != px ||
                  mo->piece_pos[3][1] != py,
                  "pecas do sanbo nao voam");
        }
        race_data_free(&rd); free(buf);
    }
    {
        /* sol t04: 2 bolas por parada (antes ~22) */
        static RaceData rd; static Race race; void *buf = NULL;
        CHECK(load_track(dir, "t04", &rd, &buf) == 0, "t04 load sol");
        race_start(&race, &rd);
        RaceInput2 in; memset(&in, 0, sizeof in); in.accel = 1;
        for (int f = 0; f < 200; f++) race_step(&race, &in);
        int mi = -1;
        for (int i = 0; i < race.mapobj_count; i++)
            if (race.mapobj[i].kind == 429) mi = i;
        CHECK(mi >= 0, "t04 sem sol");
        if (mi >= 0) {
            RaceMapObj *mo = &race.mapobj[mi];
            mo->state = 2; /* WAIT_AT_PATH_POINT */
            RaceKart *k = &race.karts[0];
            k->pos[0] = mo->pos[0] >> 4; k->pos[2] = mo->pos[2] >> 4;
            int spawned = 0, prev_active = 0;
            for (int f = 0; f < 400; f++) {
                race_step(&race, &in);
                int active = 0;
                for (int i = 0; i < RACE_MAPOBJ_POOL_SUNFIRE; i++)
                    if (race.pool_sunfire[i].active) active++;
                if (active > prev_active) spawned += active - prev_active;
                prev_active = active;
                if (mo->state == 0 && f > 10) break;
            }
            printf("sol: bolas=%d state_final=%d\n", spawned,
                   mo->state);
            CHECK(spawned == 2, "sol atirou %d bolas (esperado 2)",
                  spawned);
        }
        race_data_free(&rd); free(buf);
    }
    {
        /* fireball2 t12: anel de fogo colide (antes sem dano) */
        static RaceData rd; static Race race; void *buf = NULL;
        CHECK(load_track(dir, "t12", &rd, &buf) == 0, "t12 load");
        race_start(&race, &rd);
        RaceInput2 in; memset(&in, 0, sizeof in); in.accel = 1;
        for (int f = 0; f < 200; f++) race_step(&race, &in);
        int mi = -1;
        for (int i = 0; i < race.mapobj_count; i++)
            if (race.mapobj[i].kind == 431 && mi < 0) mi = i;
            else race.mapobj[i].visible = 0;
        CHECK(mi >= 0, "t12 sem fireball2");
        if (mi >= 0) {
            RaceMapObj *mo = &race.mapobj[mi];
            RaceKart *k = &race.karts[0];
            int spun = 0;
            /* varre angulos do anel colocando o kart no elemento
             * externo (raio aux[1] mundo, plano do yaw) */
            for (int f = 0; f < 240 && !spun; f++) {
                float yaw = mo->rot_deg[1] * 0.01745329252f;
                int ang = mo->aux[4] + mo->aux[5];
                float lx = sinf(ang * 6.2831853f / 65536.0f) *
                           mo->aux[1];
                float ly = cosf(ang * 6.2831853f / 65536.0f) *
                           mo->aux[1];
                k->spin_timer = 0;
                k->pos[0] = (mo->pos[0] >> 4) +
                    (s32)(lx * cosf(yaw) * 256.0f);
                k->pos[2] = (mo->pos[2] >> 4) -
                    (s32)(lx * sinf(yaw) * 256.0f);
                k->pos[1] = (mo->pos[1] >> 4) + (s32)(ly * 256.0f);
                race_step(&race, &in);
                if (k->spin_timer > 0) spun = 1;
            }
            printf("fireball2: spin=%d\n", spun);
            CHECK(spun, "fireball2 nao girou o kart");
        }
        race_data_free(&rd); free(buf);
    }
    /* ---- GRP1 regenerado (opcional) ---- */
    if (argc > 2) {
        static RaceData rd;
        static Race race;
        void *buf = NULL;
        CHECK(load_track(argv[2], "t07", &rd, &buf) == 0,
              "GRP1 t07 load");
        printf("GRP1: grpconf=%d linhas\n", rd.grpconf_count);
        CHECK(rd.grpconf_count == 133, "grpconf=%d esperado 133",
              rd.grpconf_count);
        race_start(&race, &rd);
        int shaped = 0;
        for (int i = 0; i < race.mapobj_count; i++)
            if (race.mapobj[i].shape != 0) shaped++;
        printf("GRP1: objetos com shape=%d/%d\n", shaped,
               race.mapobj_count);
        CHECK(shaped > 0, "nenhum shape resolvido com GRP1");
        race_data_free(&rd);
        free(buf);
    }
    printf(failures ? "RESULTADO: %d FALHAS\n" : "RESULTADO: OK\n",
           failures);
    return failures ? 1 : 0;
}
