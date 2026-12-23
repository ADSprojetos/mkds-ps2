/* checklist_host_test.c - fase 19 frente E: checklist tecnico
 * (sincronia/secoes NKM, flags KCL, drift/MT, parede, key
 * checkpoints, posicao, CPU/EPOI, casco/IPOI, diagnosticos).
 * Sintetico, sem ROM/assets: pista reta construida a mao +
 * loader MK2R sintetico. Com argv[1] = race.mk2r real, tambem
 * mede sincronia/bounds e contagens NKM do asset.
 * gcc -Wall -Wextra -Itests/shim -Iinclude \
 *     tests/checklist_host_test.c src/race.c src/items.c \
 *     src/fase6.c -lm -o /tmp/checklist_host_test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "race.h"

static int checks, fails;
#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FALHOU %s:%d: ", __FILE__, __LINE__); \
                   printf(__VA_ARGS__); printf("\n"); } \
} while (0)

/* pista sintetica: chao y=0 x[-80,80] z[-40,40] (grupo 0),
 * faixa off-road grupo 2 em x[20,80] z[10,40], parede x=10
 * z[-10,10] kind 8, boost grupo 8 em x[-40,-20] z[-40,-10].
 * CPOI retos x=0,20,40,60 (numerados 0,1,2 nos cp1..3,
 * fwd_link do cp3 = 0), EPOI/IPOI ao longo de +x. */
static RaceTri tris[16];
static RacePoint epoi[8], ipoi[8], ktpj[4];
static RaceCheckpoint cpoi[8];
static RaceCheckpointX cpoi_x[8];
static RaceData rd;
static Race race;

static void tri(int i, float x0, float y0, float z0, float x1,
                float y1, float z1, float x2, float y2, float z2,
                int surf, int group, int kind)
{
    RaceTri *t = &tris[i];
    memset(t, 0, sizeof(*t));
    t->v[0] = FX(x0); t->v[1] = FX(y0); t->v[2] = FX(z0);
    t->v[3] = FX(x1); t->v[4] = FX(y1); t->v[5] = FX(z1);
    t->v[6] = FX(x2); t->v[7] = FX(y2); t->v[8] = FX(z2);
    t->normal[1] = 4096;
    t->attr = (u16)(kind << 8);
    t->surface = (u8)surf; t->group = (u8)group;
    t->prism_idx = -1;
    t->minx = t->maxx = t->v[0]; t->minz = t->maxz = t->v[2];
    for (int k = 1; k < 3; k++) {
        if (t->v[k*3] < t->minx) t->minx = t->v[k*3];
        if (t->v[k*3] > t->maxx) t->maxx = t->v[k*3];
        if (t->v[k*3+2] < t->minz) t->minz = t->v[k*3+2];
        if (t->v[k*3+2] > t->maxz) t->maxz = t->v[k*3+2];
    }
}
static void quad(int i, float x0, float z0, float x1, float z1,
                 int surf, int group, int kind)
{
    float y = i ? 0.02f : 0.0f; /* faixa acima do asfalto */
    tri(i, x0,y,z0, x1,y,z0, x0,y,z1, surf, group, kind);
    tri(i+1, x1,y,z0, x1,y,z1, x0,y,z1, surf, group, kind);
}
static void build_data(void)
{
    memset(&rd, 0, sizeof(rd));
    quad(0, -80,-40, 80,40, 0, 0, 0);          /* asfalto */
    quad(2, 20,10, 80,40, 1, 2, 2);            /* off-road g2 */
    quad(4, -40,-40, -20,-10, 0, 8, 7);        /* boost */
    /* parede vertical x=10 (normal -x) */
    tri(6, 10,0,-10, 10,0,10, 10,5,-10, 2, 0, 8);
    tri(7, 10,0,10, 10,5,10, 10,5,-10, 2, 0, 8);
    tris[6].normal[0] = -4096; tris[6].normal[1] = 0;
    tris[7].normal[0] = -4096; tris[7].normal[1] = 0;
    rd.tris = tris; rd.tri_count = 8;
    for (int i = 0; i < 8; i++) {
        epoi[i].pos[0] = FX(-10.0f + i * 10.0f);
        epoi[i].pos[1] = 0; epoi[i].pos[2] = 0;
        epoi[i].radius = FX(5.0f);
        ipoi[i] = epoi[i]; ipoi[i].radius = FX(3.0f);
    }
    rd.epoi = epoi; rd.epoi_count = 8;
    rd.ipoi = ipoi; rd.ipoi_count = 8;
    /* loop retangular: reta leste z=0 (cp0..3), volta z=30 */
    static const float cp_seg[8][4] = {
        {0,-5, 0,5}, {20,-5, 20,5}, {40,-5, 40,5}, {60,-5, 60,5},
        {55,30, 65,30}, {0,25, 0,35}, {-20,25, -20,35},
        {-25,0, -15,0}};
    for (int i = 0; i < 8; i++) {
        cpoi[i].x1 = FX(cp_seg[i][0]); cpoi[i].z1 = FX(cp_seg[i][1]);
        cpoi[i].x2 = FX(cp_seg[i][2]); cpoi[i].z2 = FX(cp_seg[i][3]);
        cpoi_x[i].number = (s16)(i >= 1 && i <= 3 ? i - 1 : -1);
        cpoi_x[i].respawn_slot = (u8)(i < 4 ? i : 0);
        cpoi_x[i].fwd_link = (s16)(i == 7 ? 0 : i + 1);
        cpoi_x[i].back_link = (s16)(i > 0 ? i - 1 : 7);
    }
    for (int i = 0; i < 4; i++) {
        ktpj[i].pos[0] = FX(i * 20.0f - 2.0f);
        ktpj[i].pos[1] = 0; ktpj[i].pos[2] = 0;
        ktpj[i].radius = 0;
    }
    rd.cpoi = cpoi; rd.cpoi_count = 8; rd.cpoi_x = cpoi_x;
    rd.ktpj = ktpj; rd.ktpj_count = 4;
    rd.spawn[0] = FX(-10.0f); rd.spawn[1] = 0; rd.spawn[2] = 0;
    rd.spawn_yaw_deg = FX(90.0f);
    rd.valid = 1;
    rd.char_surf_factor = FX_ONE;
}
static void fresh(void)
{
    build_data();
    memset(&race, 0, sizeof(race));
    race_start(&race, &rd);
    race.countdown = 0;
    race.active_karts = 1;
    race.items_enabled = 0;
}
static void place(int ki, float x, float z, float speed)
{
    RaceKart *k = &race.karts[ki];
    k->pos[0] = FX(x); k->pos[1] = 0; k->pos[2] = FX(z);
    k->yaw = FX(-1.5707963f); k->move_yaw = k->yaw; /* frente +x */
    k->speed = FX(speed); k->vel_len = FX(speed);
    k->ground_y = 0; k->airborne = 0; k->air_frames = 0;
}
static void step(int n, int accel, int drift, float steer)
{
    RaceInput2 in; memset(&in, 0, sizeof(in));
    in.accel = accel; in.drift = drift; in.steer = FX(steer);
    for (int i = 0; i < n; i++) race_step(&race, &in);
}
/* cruza o checkpoint x=cx andando p/ +x */
static void cross(float cx)
{
    place(0, cx - 1.0f, 0, 0.45f);
    step(8, 1, 0, 0);
}
static void cross_dir(float x, float z, float yaw)
{
    place(0, x, z, 0.45f);
    race.karts[0].yaw = FX(yaw);
    race.karts[0].move_yaw = race.karts[0].yaw;
    step(8, 1, 0, 0);
}

int main(int argc, char **argv)
{
    /* --- (3) flags KCL: grupo sob o kart --- */
    build_data();
    CHECK(race_ground_group(&rd, FX(0), FX(0), FX(4)) == 0,
          "asfalto grupo 0");
    CHECK(race_ground_group(&rd, FX(50), FX(25), FX(4)) == 2,
          "off-road grupo 2");
    CHECK(race_ground_group(&rd, FX(-30), FX(-25), FX(4)) == 8,
          "boost grupo 8");

    /* --- (3) off-road limita a ~70% (grupo 2, linha 0) --- */
    fresh(); place(0, -60, 0, 0.45f); step(240, 1, 0, 0);
    float v_asfalto = FXF(race.karts[0].speed);
    fresh(); place(0, 22, 25, 0.45f); step(120, 1, 0, 0);
    float v_off = FXF(race.karts[0].speed);
    printf("grupo=%d surf=%d vel asfalto=%.3f off-road=%.3f razao=%.2f\n", race.karts[0].surface_group, race.karts[0].surface,
           v_asfalto, v_off, v_off / v_asfalto);
    CHECK(v_asfalto > 0.40f, "asfalto atinge base");
    CHECK(v_off / v_asfalto > 0.55f && v_off / v_asfalto < 0.85f,
          "off-road reduz p/ ~70%%");

    /* --- (5) parede: nao atravessa, perde velocidade, cancela MT */
    fresh(); place(0, 5, 0, 0.45f);
    race.karts[0].drifting = 1; race.karts[0].drift_charge = 4;
    step(60, 1, 0, 0);
    printf("parede: x=%.2f vel=%.3f charge=%d\n",
           FXF(race.karts[0].pos[0]), FXF(race.karts[0].speed),
           race.karts[0].drift_charge);
    CHECK(FXF(race.karts[0].pos[0]) < 10.6f, "parede nao atravessa");
    CHECK(race.karts[0].drift_charge == 0, "parede cancela carga MT");

    /* --- (4) drift carregado solto = mini-turbo --- */
    fresh(); place(0, -60, 0, 0.45f);
    race.karts[0].drifting = 1; race.karts[0].drift_charge = 4;
    step(2, 1, 0, 0);
    CHECK(race.karts[0].boost_timer > 0, "MT ao soltar drift");

    /* --- (6) key checkpoints em ordem + volta --- */
    fresh();
    cross(0);  /* cp0: lap 0->1 */
    CHECK(race.karts[0].lap == 1 && race.karts[0].checkpoint == 1,
          "cp0 abre volta 1 (lap=%d cp=%d)",
          race.karts[0].lap, race.karts[0].checkpoint);
    cross(20); cross(40); cross(60);
    CHECK(race.karts[0].cp_inorder == 2,
          "numerados em ordem (inorder=%d)", race.karts[0].cp_inorder);
    cross_dir(60, 29, 3.14159265f);   /* cp4 p/ +z (frente -cos) */
    cross_dir(1, 30, 1.5707963f);    /* cp5 p/ -x */
    cross_dir(-19, 30, 1.5707963f);  /* cp6 p/ -x */
    cross_dir(-20, 1, 0.0f);         /* cp7 p/ -z */
    cross(0);
    CHECK(race.karts[0].lap == 2, "volta conta com keys em ordem");
    /* sem keys em ordem a volta NAO conta */
    race.karts[0].checkpoint = 0; race.karts[0].cp_inorder = 0;
    cross(0);
    CHECK(race.karts[0].lap == 2,
          "volta nao conta sem key checkpoints (lap=%d)",
          race.karts[0].lap);
    /* cruzando de costas nao avanca */
    fresh(); race.karts[0].lap = 1; race.karts[0].checkpoint = 1;
    place(0, 21, 0, 0.45f);
    race.karts[0].yaw = FX(1.5707963f); /* frente -x */
    race.karts[0].move_yaw = race.karts[0].yaw;
    step(8, 1, 0, 0);
    CHECK(race.karts[0].checkpoint == 1,
          "cruzar cp de costas nao avanca (cp=%d)",
          race.karts[0].checkpoint);

    /* --- (7) posicao: projecao monotona, lateral nao oscila --- */
    fresh();
    race.karts[0].checkpoint = 1; race.karts[0].cp_total = 5;
    place(0, 10, 0, 0);
    float p0 = race_kart_progress(&race, &race.karts[0]);
    place(0, 10, 4, 0);
    float p_lat = race_kart_progress(&race, &race.karts[0]);
    place(0, 15, 0, 0);
    float p1 = race_kart_progress(&race, &race.karts[0]);
    printf("progresso x10=%.3f x10z4=%.3f x15=%.3f\n", p0, p_lat, p1);
    CHECK(fabsf(p_lat - p0) < 0.01f, "lateral nao muda progresso");
    CHECK(p1 > p0 + 0.1f, "progresso cresce ao longo da pista");

    /* --- (8) CPU segue EPOI com raio de tolerancia --- */
    fresh(); race.active_karts = 2;
    place(1, 0, 0, 0.4f); /* sobre o epoi[1] (x=0) */
    race.karts[1].epoi_idx = 1;
    step(10, 1, 0, 0);
    printf("bot epoi_idx=%d x=%.2f\n", race.karts[1].epoi_idx,
           FXF(race.karts[1].pos[0]));
    CHECK(race.karts[1].epoi_idx > 1, "cursor EPOI avanca no raio");
    CHECK(FXF(race.karts[1].pos[0]) > 0.0f, "bot anda p/ +x");

    /* --- (10) respawn: caiu abaixo do chao volta p/ pista --- */
    fresh(); place(0, 30, 0, 0);
    race.karts[0].checkpoint = 2;
    race.karts[0].pos[1] = FX(-30.0f);
    step(30, 0, 0, 0);
    printf("respawn: pos=(%.1f,%.1f,%.1f)\n",
           FXF(race.karts[0].pos[0]), FXF(race.karts[0].pos[1]),
           FXF(race.karts[0].pos[2]));
    CHECK(FXF(race.karts[0].pos[1]) > -8.0f, "respawn sai do void");

    /* --- (9) casco vermelho segue rota ITPO; parede quebra/
     * ricocheteia (verde) --- */
    fresh(); race.items_enabled = 1; race.active_karts = 2;
    place(0, -10, 0, 0); place(1, 60, 0, 0);
    race.karts[0].position = 2; race.karts[1].position = 1;
    race.karts[0].cp_total = 1; race.karts[1].cp_total = 10;
    race.karts[1].checkpoint = 3;
    ItemObject *o = &race.items.objects[0];
    memset(o, 0, sizeof(*o));
    o->kind = OBJ_RED_SHELL; o->owner = 0; o->target = 1;
    o->pos[0] = FX(-10.0f); o->pos[2] = FX(8.0f);
    o->vel[0] = FX(0.75f); o->life = 600; o->route_idx = -1;
    step(30, 0, 0, 0);
    printf("vermelho: pos=(%.1f,%.1f) route_idx=%d kind=%d\n",
           FXF(o->pos[0]), FXF(o->pos[2]), o->route_idx, o->kind);
    CHECK(o->route_idx >= 0, "vermelho entra na rota ITPO");
    CHECK(FXF(o->pos[2]) < 8.0f, "vermelho converge p/ rota (z->0)");
    /* verde ricocheteia na parede x=10 */
    fresh(); race.items_enabled = 1;
    o = &race.items.objects[0];
    memset(o, 0, sizeof(*o));
    o->kind = OBJ_GREEN_SHELL; o->owner = 0; o->target = -1;
    o->pos[0] = FX(5.0f); o->vel[0] = FX(0.75f);
    o->life = 600; o->route_idx = -1;
    step(20, 0, 0, 0);
    printf("verde: x=%.2f y=%.2f vx=%.3f kind=%d\n", FXF(o->pos[0]), FXF(o->pos[1]),
           FXF(o->vel[0]), o->kind);
    CHECK(o->kind == OBJ_GREEN_SHELL && FXF(o->vel[0]) < 0,
          "verde ricocheteia na parede");
    CHECK(FXF(o->pos[0]) < 10.6f, "verde nao atravessa parede");
    /* vermelho quebra na parede */
    fresh(); race.items_enabled = 1; race.active_karts = 2;
    place(1, 60, 0, 0);
    race.karts[0].position = 2; race.karts[1].position = 1;
    race.karts[0].cp_total = 1; race.karts[1].cp_total = 10;
    race.karts[1].checkpoint = 3;
    o = &race.items.objects[0];
    memset(o, 0, sizeof(*o));
    o->kind = OBJ_RED_SHELL; o->owner = 0; o->target = 1;
    o->pos[0] = FX(5.0f); o->vel[0] = FX(0.75f);
    o->life = 600; o->route_idx = -1;
    step(20, 0, 0, 0);
    CHECK(o->kind == OBJ_NONE, "vermelho quebra na parede");

    /* --- (2) loader: IPOI > 64 nao some; raio real lido --- */
    {
        static u8 buf[96 + 48 + 128 * 16];
        memset(buf, 0, sizeof(buf));
        memcpy(buf, "MK2R", 4);
        buf[4] = 2; buf[6] = 96;
        u32 *h = (u32 *)(buf + 8);
        h[0] = 1;              /* n_kcl */
        h[5] = 96;             /* ofs_kcl */
        h[6] = h[7] = h[8] = h[9] = 96 + 48;
        u32 *h2 = (u32 *)(buf + 64);
        h2[0] = 0; h2[1] = 96 + 48;          /* kp */
        h2[2] = 128; h2[3] = 96 + 48;        /* ipoi */
        h2[4] = 0; h2[5] = 96 + 48;          /* char */
        s32 *tri_v = (s32 *)(buf + 96);
        tri_v[0] = FX(-10.0f); tri_v[2] = FX(-10.0f);
        tri_v[3] = FX(10.0f);  tri_v[5] = FX(-10.0f);
        tri_v[6] = FX(0.0f);   tri_v[8] = FX(10.0f);
        for (int i = 0; i < 128; i++) {
            s32 *p = (s32 *)(buf + 96 + 48 + i * 16);
            p[0] = FX((float)i); p[3] = FX(2.5f);
        }
        RaceData ld;
        int rc = race_data_load(&ld, buf, sizeof(buf));
        CHECK(rc == 0, "loader sintetico rc=%d", rc);
        CHECK(ld.ipoi_count == 128,
              "IPOI 128 carregado (n=%d)", ld.ipoi_count);
        CHECK(ld.ipoi && ld.ipoi[3].radius == FX(2.5f),
              "raio IPOI real (r=%.2f)",
              ld.ipoi ? FXF(ld.ipoi[3].radius) : -1.0f);
        CHECK(ld.ipoi_next && ld.ipoi_next[127] == 0,
              "links IPOI sequenciais com wrap");
        race_data_free(&ld);
    }

    /* --- (1)(2) asset real opcional: sincronia e secoes --- */
    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb");
        CHECK(f != NULL, "abre %s", argv[1]);
        if (f) {
            fseek(f, 0, SEEK_END); long sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            u8 *buf = malloc(sz);
            if (fread(buf, 1, sz, f) != (size_t)sz) sz = 0;
            fclose(f);
            RaceData ld;
            int rc = race_data_load(&ld, buf, (u32)sz);
            CHECK(rc == 0, "load asset rc=%d", rc);
            if (rc == 0) {
                fx32 gy; int surf;
                int ok = race_ground(&ld, ld.spawn[0], ld.spawn[2],
                                     ld.spawn[1] + FX(4.0f), &gy,
                                     &surf);
                printf("asset: tris=%d epoi=%d cpoi=%d ipoi=%d "
                       "ktpj=%d cpat=%d ipat=%d area=%d "
                       "spawn=(%.1f,%.1f,%.1f) chao=%.2f surf=%d\n",
                       ld.tri_count, ld.epoi_count, ld.cpoi_count,
                       ld.ipoi_count, ld.ktpj_count, ld.cpat_count,
                       ld.ipat_count, ld.area_count,
                       FXF(ld.spawn[0]), FXF(ld.spawn[1]),
                       FXF(ld.spawn[2]), FXF(gy), surf);
                CHECK(ok && fabsf(FXF(gy - ld.spawn[1])) < 3.0f,
                      "chao sob spawn bate com KTPS (sincronia)");
                CHECK(ld.epoi_count > 0 && ld.cpoi_count > 0,
                      "EPOI/CPOI presentes");
                race_data_free(&ld);
            }
            free(buf);
        }
    }
    printf("checklist_host_test: %d checks, %d falhas\n",
           checks, fails);
    return fails ? 1 : 0;
}
