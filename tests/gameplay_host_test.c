/* gameplay_host_test.c - fase 19F: state machine, anti-atalho
 * curva U, PRB off-road, respawn JGPT/KTPJ, camera anti-chicote.
 * Sintetico, sem assets/ROM.
 * gcc -Wall -Wextra -Itests/shim -Iinclude \
 *   tests/gameplay_host_test.c src/race.c src/items.c \
 *   src/fase6.c -lm -o /tmp/gameplay_host_test */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "race.h"

static int checks, fails;
#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FALHOU %s:%d: ", __FILE__, __LINE__); \
                   printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static RaceTri tris[3];
static RaceCheckpoint cpoi[6];
static RaceCheckpointX cpoi_x[6];
static RacePoint ktpj[3];
static RaceKtpjX ktpj_x[3];
static RaceData rd;

static void tri_set(int i, float x0, float y0, float z0,
                    float x1, float y1, float z1,
                    float x2, float y2, float z2, int surface)
{
    RaceTri *t = &tris[i];
    memset(t, 0, sizeof(*t));
    t->v[0] = FX(x0); t->v[1] = FX(y0); t->v[2] = FX(z0);
    t->v[3] = FX(x1); t->v[4] = FX(y1); t->v[5] = FX(z1);
    t->v[6] = FX(x2); t->v[7] = FX(y2); t->v[8] = FX(z2);
    t->normal[1] = 4096;
    t->surface = (u8)surface;
    t->group = 0;
    t->minx = FX(x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2));
    t->maxx = FX(x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2));
    t->minz = FX(z0 < z1 ? (z0 < z2 ? z0 : z2) : (z1 < z2 ? z1 : z2));
    t->maxz = FX(z0 > z1 ? (z0 > z2 ? z0 : z2) : (z1 > z2 ? z1 : z2));
    t->prism_idx = -1;
}

static void setup_rd(void)
{
    memset(&rd, 0, sizeof(rd));
    /* chao plano y=0 cobrindo a pista U + parede z=5 (camera) */
    tri_set(0, -60, 0, -60, 160, 0, -60, 160, 0, 100, 0);
    tri_set(1, -60, 0, -60, 160, 0, 100, -60, 0, 100, 0);
    tri_set(2, -10, 0, 5, 10, 0, 5, 10, 10, 5, 2);
    rd.tris = tris; rd.tri_count = 3;
    /* U: ida z=0 p/ +X, volta z=40 p/ -X */
    float cp[6][4] = {
        {0,-10, 0,10}, {50,-10, 50,10}, {97,13, 83,27},
        {50,50, 50,30}, {10,50, 10,30}, {-14.5,11.7, -25.5,28.3}
    };
    for (int i = 0; i < 6; i++) {
        cpoi[i].x1 = FX(cp[i][0]); cpoi[i].z1 = FX(cp[i][1]);
        cpoi[i].x2 = FX(cp[i][2]); cpoi[i].z2 = FX(cp[i][3]);
        memset(&cpoi_x[i], 0, sizeof(cpoi_x[i]));
        cpoi_x[i].number = -1;
        cpoi_x[i].respawn_slot = 7;
        cpoi_x[i].fwd_link = -1;
    }
    rd.cpoi = cpoi; rd.cpoi_count = 6; rd.cpoi_x = cpoi_x;
    ktpj[0].pos[0] = FX(20); ktpj[0].pos[1] = 0; ktpj[0].pos[2] = 0;
    ktpj[0].radius = FX(90.0f); /* yaw_deg */
    memset(&ktpj_x[0], 0, sizeof(ktpj_x[0]));
    ktpj_x[0].slot = 7;
    rd.ktpj = ktpj; rd.ktpj_count = 1; rd.ktpj_x = ktpj_x;
    rd.spawn[0] = 0; rd.spawn[1] = 0; rd.spawn[2] = 0;
    rd.spawn_yaw_deg = FX(90.0f);
    rd.char_surf_factor = FX_ONE;
    rd.valid = 1;
}

static void place(RaceKart *k, float x, float z, float yaw)
{
    k->pos[0] = FX(x); k->pos[1] = 0; k->pos[2] = FX(z);
    k->yaw = k->move_yaw = FX(yaw);
    k->speed = FX(0.5f); k->vel_len = FX(0.5f);
    k->eased_fwd[0] = FX(-sinf(yaw)); k->eased_fwd[1] = 0;
    k->eased_fwd[2] = FX(-cosf(yaw));
    k->ground_y = 0; k->airborne = 0; k->air_frames = 0;
    k->ds_init = 0;
}

static void test_lap_shortcut(void)
{
    Race race; race_start(&race, &rd);
    race.active_karts = 1; race.items_enabled = 0;
    CHECK(race.phase == RACE_PHASE_PRERACE, "fase PRERACE");
    race.countdown = 1;
    RaceInput2 in; memset(&in, 0, sizeof(in)); in.accel = 1;
    race_step(&race, &in);
    CHECK(race.phase == RACE_PHASE_RACING &&
          race.karts[0].state == RACE_KART_RACING, "GO -> RACING");
    RaceKart *k = &race.karts[0];
    /* volta legitima: cruza cp0..cp5 em ordem, volta fecha */
    float before[6][3] = { /* x,z,yaw antes de cada cp */
        {-3,0,-1.5708f}, {47,0,-1.5708f}, {87,17,-2.356f},
        {53,40,1.5708f}, {13,40,1.5708f}, {-17.5,21.7,0.985f}
    };
    for (int c = 0; c < 6; c++) {
        k->checkpoint = c;
        place(k, before[c][0], before[c][1], before[c][2]);
        int total0 = k->cp_total;
        for (int f = 0; f < 30 && k->cp_total == total0; f++)
            race_step(&race, &in);
        CHECK(k->cp_total == total0 + 1,
              "cp%d legitimo avanca (total %d->%d)", c, total0,
              k->cp_total);
    }
    CHECK(k->lap == 1, "volta legitima conta (lap=%d)", k->lap);
    /* atalho: esperado cp1 (ida), kart na perna da volta perto
     * do cp3: nao avanca nem ganha progresso */
    k->checkpoint = 1; k->lap = 1;
    int total0 = k->cp_total;
    place(k, 53, 40, 1.5708f); /* cruzando a linha do cp3 */
    for (int f = 0; f < 20; f++) race_step(&race, &in);
    CHECK(k->checkpoint == 1 && k->cp_total == total0,
          "atalho curva U nao avanca (cp=%d total=%d)",
          k->checkpoint, k->cp_total);
    /* rank: quem cruzou mais cps fica a frente mesmo longe */
    Race r2; race_start(&r2, &rd);
    r2.active_karts = 2; r2.items_enabled = 0; r2.countdown = 0;
    r2.karts[0].lap = 1; r2.karts[0].cp_total = 5;
    r2.karts[0].checkpoint = 5;
    place(&r2.karts[0], -17.5, 21.7, 0.985f);
    r2.karts[1].lap = 1; r2.karts[1].cp_total = 2;
    r2.karts[1].checkpoint = 2;
    place(&r2.karts[1], 89, 19, -2.356f); /* perto do cp2 */
    race_step(&r2, &in);
    CHECK(r2.karts[0].position == 1 && r2.karts[1].position == 2,
          "rank lap/cp_total/-dist (%d/%d)",
          r2.karts[0].position, r2.karts[1].position);
    printf("Volta/atalho/rank ok\n");
}

static void test_prb(void)
{
    Race race; race_start(&race, &rd);
    race.active_karts = 1; race.items_enabled = 0;
    race.countdown = 0;
    RaceKart *k = &race.karts[0];
    /* timer=max, nunca soma; MT nao desliga a flag de item */
    CHECK(race_boost_start(&race, 0, 10, 1) &&
          k->boost_timer == 10 && k->boost_is_item, "boost item 10");
    race_boost_start(&race, 0, 45, 0); /* mini-turbo */
    CHECK(k->boost_timer == 45 && k->boost_is_item,
          "PRB: MT prolonga mantendo flag item (%d/%d)",
          k->boost_timer, k->boost_is_item);
    race_boost_start(&race, 0, 10, 0);
    CHECK(k->boost_timer == 45, "turbo_frames=max, nao soma/encurta");
    /* off-road com PRB: limite parte da base cheia x1,3 */
    place(k, 20, 0, -1.5708f);
    k->surface_group = 2; /* offroad */
    k->surf_factor_state = FX(0.30f);
    RaceInput2 in; memset(&in, 0, sizeof(in)); in.accel = 1;
    race_step(&race, &in);
    CHECK(k->speed_limit >= FX(0.4688f * 1.25f),
          "PRB offroad limite ~base x1,3 (%.3f)",
          FXF(k->speed_limit));
    printf("PRB ok\n");
}

static void test_respawn(void)
{
    Race race; race_start(&race, &rd);
    race.active_karts = 1; race.countdown = 0;
    RaceKart *k = &race.karts[0];
    k->checkpoint = 1; /* slot do cp0 = 7 -> KTPJ (20,0,0) */
    race.items.karts[0].held = ITEM_BANANA;
    race.items.karts[0].held_count = 1;
    place(k, 50, 0, -1.5708f);
    k->pos[1] = FX(-20.0f); k->ground_y = 0; k->air_frames = 200;
    RaceInput2 in; memset(&in, 0, sizeof(in));
    race_step(&race, &in);
    CHECK(FXF(k->pos[0]) == 20.0f && FXF(k->pos[2]) == 0.0f &&
          FXF(k->pos[1]) > 2.0f,
          "drop JGPT slot7 +2,5 (%.1f,%.1f,%.1f)",
          FXF(k->pos[0]), FXF(k->pos[1]), FXF(k->pos[2]));
    CHECK(k->state == RACE_KART_RESPAWNING, "estado RESPAWNING");
    CHECK(race.items.karts[0].held == ITEM_BANANA,
          "inventario preservado no respawn");
    for (int f = 0; f < 90 && k->state != RACE_KART_RACING; f++)
        race_step(&race, &in);
    CHECK(k->state == RACE_KART_RACING && !k->airborne &&
          FXF(k->pos[1]) == 0.0f,
          "pousa em piso solido -> RACING (y=%.2f)", FXF(k->pos[1]));
    /* slot do checkpoint ausente: KTPJ solido mais perto do
     * centro do cp (5,0), nao o primeiro da lista (20,0)/(90,0) */
    ktpj[1].pos[0] = FX(90); ktpj[1].pos[1] = 0; ktpj[1].pos[2] = 0;
    ktpj[1].radius = FX(90.0f); ktpj_x[1].slot = 9;
    ktpj[2].pos[0] = FX(5); ktpj[2].pos[1] = 0; ktpj[2].pos[2] = 0;
    ktpj[2].radius = FX(90.0f); ktpj_x[2].slot = 8;
    rd.ktpj_count = 3;
    cpoi_x[0].respawn_slot = 99;
    k->checkpoint = 1;
    place(k, 50, 0, -1.5708f);
    k->pos[1] = FX(-20.0f); k->ground_y = 0; k->air_frames = 200;
    k->state = RACE_KART_RACING;
    race_step(&race, &in);
    CHECK(FXF(k->pos[0]) == 5.0f && FXF(k->pos[2]) == 0.0f,
          "fallback respawn KTPJ solido mais perto (%.1f,%.1f)",
          FXF(k->pos[0]), FXF(k->pos[2]));
    rd.ktpj_count = 1; cpoi_x[0].respawn_slot = 7;
    printf("Respawn JGPT ok\n");
}

static void test_camera(void)
{
    RaceCamera cam;
    float pos[3] = {0, 0, 0};
    race_camera_init(&cam, pos, 0.0f, 11.0f, 5.0f);
    /* snaking: yaw_visual oscila, move_yaw reto -> camera parada */
    float max_yaw = 0;
    for (int f = 0; f < 240; f++) {
        pos[2] -= 0.5f;
        race_camera_step(&cam, NULL, pos,
                         0.20f * sinf(f * 0.35f), 0.0f, 0.5f,
                         0, 0, 11.0f, 5.0f, 1.0f);
        if (fabsf(cam.yaw_camera) > max_yaw)
            max_yaw = fabsf(cam.yaw_camera);
    }
    CHECK(max_yaw < 0.06f, "deadzone snaking (max %.3f rad)", max_yaw);
    /* curva U: yaw gira 180 em 120f, camera acompanha sem chicote */
    race_camera_init(&cam, pos, 0.0f, 11.0f, 5.0f);
    float prev_yaw = 0, max_step = 0;
    for (int f = 0; f <= 180; f++) {
        float yaw = f < 120 ? 3.14159f * f / 120.0f : 3.14159f;
        pos[0] += -sinf(yaw) * 0.5f;
        pos[2] += -cosf(yaw) * 0.5f;
        race_camera_step(&cam, NULL, pos, yaw, yaw, 0.5f,
                         0, 0, 11.0f, 5.0f, 1.0f);
        float d = fabsf(cam.yaw_camera - prev_yaw);
        if (d > max_step) max_step = d;
        prev_yaw = cam.yaw_camera;
    }
    CHECK(max_step <= 0.05f, "sem chicote na curva U (%.3f/frame)",
          max_step);
    CHECK(fabsf(cam.yaw_camera - 3.14159f) < 0.35f,
          "camera completa a curva U (%.2f)", cam.yaw_camera);
    /* dt independente: 60x dt1 ~ 30x dt2 */
    RaceCamera a, b;
    float pa[3] = {0,0,0}, pb[3] = {0,0,0};
    race_camera_init(&a, pa, 0.0f, 11.0f, 5.0f);
    race_camera_init(&b, pb, 0.0f, 11.0f, 5.0f);
    for (int f = 0; f < 60; f++) {
        pa[2] -= 0.5f;
        race_camera_step(&a, NULL, pa, 0.8f, 0.8f, 0.5f,
                         0, 0, 11.0f, 5.0f, 1.0f);
    }
    for (int f = 0; f < 30; f++) {
        pb[2] -= 1.0f;
        race_camera_step(&b, NULL, pb, 0.8f, 0.8f, 0.5f,
                         0, 0, 11.0f, 5.0f, 2.0f);
    }
    CHECK(fabsf(a.yaw_camera - b.yaw_camera) < 0.05f &&
          fabsf(a.eye[0] - b.eye[0]) < 1.5f,
          "lerp independente de dt (yaw %.3f/%.3f)",
          a.yaw_camera, b.yaw_camera);
    /* drift offset 5..12 graus + re sem flip */
    race_camera_init(&cam, pos, 0.0f, 11.0f, 5.0f);
    for (int f = 0; f < 180; f++) {
        pos[2] -= 0.5f;
        race_camera_step(&cam, NULL, pos, 0.0f, 0.0f, 0.5f,
                         1, 1, 11.0f, 5.0f, 1.0f);
    }
    CHECK(cam.drift_offset_deg > 5.0f && cam.drift_offset_deg < 12.0f,
          "offset drift %.1f graus", cam.drift_offset_deg);
    race_camera_init(&cam, pos, 0.0f, 11.0f, 5.0f);
    for (int f = 0; f < 120; f++) {
        pos[2] += 0.2f; /* re */
        race_camera_step(&cam, NULL, pos, 0.0f, 3.14159f, -0.2f,
                         0, 0, 11.0f, 5.0f, 1.0f);
    }
    CHECK(fabsf(cam.yaw_camera) < 0.1f && cam.dist_scale < 0.85f,
          "re suave sem flip (yaw %.2f escala %.2f)",
          cam.yaw_camera, cam.dist_scale);
    /* raycast KCL: parede atras encurta o olho */
    float kp[3] = {0, 0, 0}, eye[3];
    float used = race_camera_eye(&rd, kp, 0.0f, 11.0f, 5.0f, eye);
    CHECK(used < 11.0f && eye[2] < 5.0f,
          "olho encurta na parede (dist %.2f z %.2f)", used, eye[2]);
    printf("Camera ok\n");
}

/* 2026-12-22 (analise-itens linha 3/4): jogador segura
 * arremessavel atras e lanca na soltura com direcao do tilt;
 * demais itens na borda; hit de banana gira 45 no race.c. */
static void test_player_item_hold(void)
{
    Race race; race_start(&race, &rd);
    race.active_karts = 1; race.countdown = 0;
    RaceKart *k = &race.karts[0];
    RaceInput2 in; memset(&in, 0, sizeof(in));
    place(k, 20, 0, -1.5708f); /* frente +X */
    k->speed = 0; k->vel_len = 0;

    /* banana: segurar 30f nao lanca, held_behind=1 (escudo) */
    race.items.karts[0].held = ITEM_BANANA;
    race.items.karts[0].held_count = 1;
    in.item_use = 1;
    for (int f = 0; f < 30; f++) race_step(&race, &in);
    CHECK(race.items.karts[0].held == ITEM_BANANA &&
          race.items.karts[0].held_behind == 1 &&
          race.items.objects[0].kind == OBJ_NONE,
          "segurar banana: atras, nada lancado");
    /* soltar sem cima: solta atras */
    in.item_use = 0; in.tilt = 0;
    race_step(&race, &in);
    CHECK(race.items.objects[0].kind == OBJ_BANANA &&
          race.items.objects[0].pos[0] < k->pos[0] &&
          race.items.karts[0].held == ITEM_NONE &&
          race.items.karts[0].held_behind == 0,
          "soltar sem cima: banana atras");
    /* banana com cima na soltura: joga p/ frente (arco) */
    memset(race.items.objects, 0, sizeof(race.items.objects));
    race.items.karts[0].held = ITEM_BANANA;
    race.items.karts[0].held_count = 1;
    in.item_use = 1; race_step(&race, &in);
    in.item_use = 0; in.tilt = 1; race_step(&race, &in);
    CHECK(race.items.objects[0].kind == OBJ_BANANA &&
          race.items.objects[0].pos[0] > k->pos[0] &&
          race.items.objects[0].vel[0] > 0,
          "soltar com cima: banana p/ frente");
    /* casco com baixo na soltura: p/ tras; sem tilt: frente */
    memset(race.items.objects, 0, sizeof(race.items.objects));
    race.items.karts[0].held = ITEM_GREEN_SHELL;
    race.items.karts[0].held_count = 1;
    in.item_use = 1; in.tilt = 0; race_step(&race, &in);
    CHECK(race.items.objects[0].kind == OBJ_NONE &&
          race.items.karts[0].held_behind == 1,
          "segurar casco: escudo, nada lancado");
    in.item_use = 0; in.tilt = -1; race_step(&race, &in);
    CHECK(race.items.objects[0].kind == OBJ_GREEN_SHELL &&
          race.items.objects[0].vel[0] < 0,
          "casco soltar com baixo: p/ tras");
    memset(race.items.objects, 0, sizeof(race.items.objects));
    race.items.karts[0].held = ITEM_GREEN_SHELL;
    race.items.karts[0].held_count = 1;
    in.item_use = 1; in.tilt = 0; race_step(&race, &in);
    in.item_use = 0; race_step(&race, &in);
    CHECK(race.items.objects[0].kind == OBJ_GREEN_SHELL &&
          race.items.objects[0].vel[0] > 0,
          "casco soltar sem tilt: p/ frente");
    /* cogumelo: usa na borda de subida, segurar nao repete */
    memset(race.items.objects, 0, sizeof(race.items.objects));
    race.items.karts[0].held = ITEM_MUSHROOM;
    race.items.karts[0].held_count = 1;
    in.item_use = 1; in.tilt = 0; race_step(&race, &in);
    CHECK(race.items.karts[0].held == ITEM_NONE &&
          race.items.karts[0].boost_timer > 0,
          "cogumelo usa no aperto (borda)");
    in.item_use = 0; race_step(&race, &in);
    /* roleta: borda de subida para mais cedo */
    {
        ItemPickCtx ctx; memset(&ctx, 0, sizeof(ctx));
        ctx.table = ITEM_TABLE_GP; ctx.rank = 4;
        CHECK(items_box_touched(&race.items, 0, &ctx, 0) != 0,
              "roleta comeca p/ teste de borda");
        in.item_use = 1; race_step(&race, &in);
        CHECK(race.items.karts[0].roulette.press_early == 1,
              "roleta para na borda de subida");
        in.item_use = 0; race_step(&race, &in);
        race.items.karts[0].roulette.state = ROULETTE_IDLE;
        race.items.karts[0].held = ITEM_NONE;
        race.items.karts[0].held_count = 0;
    }
    /* hit de banana no race.c: spin fisico 45 (nao 90 fixo) */
    memset(race.items.objects, 0, sizeof(race.items.objects));
    race.items.objects[0].kind = OBJ_BANANA;
    race.items.objects[0].owner = -1;
    race.items.objects[0].age = 100;
    race.items.objects[0].life = 100000;
    race.items.objects[0].pos[0] = k->pos[0];
    race.items.objects[0].pos[1] = k->pos[1];
    race.items.objects[0].pos[2] = k->pos[2];
    k->spin_timer = 0;
    race_step(&race, &in);
    CHECK(k->spin_timer == 45 && race.items.hit_spin[0] == 45,
          "hit banana: spin fisico 45 (foi %d)", k->spin_timer);
    printf("Jogador segurar/soltar item ok\n");
}

int main(void)
{
    setup_rd();
    test_lap_shortcut();
    test_prb();
    test_respawn();
    test_camera();
    test_player_item_hold();
    printf("%d checks, %d falhas\n", checks, fails);
    return fails ? 1 : 0;
}
