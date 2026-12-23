/* bullet_thunder_host_test.c - frente 3: Bullet Bill + Raio.
 * Sintetico, sem ROM/assets.
 * gcc -Wall -Wextra -Itests/shim -Iinclude \
 *   tests/bullet_thunder_host_test.c src/race.c src/items.c \
 *   src/fase6.c -lm -o /tmp/bullet_thunder_host_test */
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

static ItemWorldView world8(void)
{
    ItemWorldView w;
    memset(&w, 0, sizeof(w));
    w.active_karts = 8;
    for (int i = 0; i < 8; i++) {
        w.pos[i][0] = i * 20 * 4096;
        w.position[i] = i + 1;
    }
    return w;
}
static void give(ItemsState *st, int kart, ItemId id)
{
    st->karts[kart].held = id;
    st->karts[kart].held_count = 1;
}

static void test_bullet_timers(void)
{
    ItemsState st;
    ItemWorldView w = world8();
    int frames, ev = 0;
    /* teto: rank 8 (end_rank 5) sem ganhar posicao: 480+ending */
    items_init(&st, 7, 0);
    give(&st, 7, ITEM_BULLET_BILL);
    st.karts[7].star_timer = 100;
    st.karts[7].shrink_timer = 100;
    st.karts[7].shrink_scale = 2048;
    items_use(&st, 7, 1, &w);
    CHECK(st.karts[7].bullet_end_rank == 5,
          "end_rank 8o/8 = 5 (%d)", st.karts[7].bullet_end_rank);
    CHECK(st.karts[7].star_timer == 0 &&
          st.karts[7].shrink_timer == 0 &&
          st.karts[7].shrink_scale == 4096,
          "bullet cancela estrela/shrink");
    CHECK(items_invincible(&st, 7), "bullet invencivel");
    frames = 0;
    while (st.karts[7].bullet_timer > 0 && frames < 700) {
        ev = items_step(&st, &w);
        frames++;
        if (frames == 100)
            CHECK(st.karts[7].bullet_radius == 5734,
                  "raio sobe p/ 1,4 (%d)",
                  (int)st.karts[7].bullet_radius);
    }
    printf("bullet teto: %d frames\n", frames);
    CHECK(frames >= 495 && frames <= 505,
          "duracao teto ~500f (480+ending), foi %d", frames);
    CHECK(ev & ITEM_EV_BULLET_END, "evento de fim do bullet");

    /* fim por rank: chega no end_rank, so encerra apos 180f */
    items_init(&st, 7, 0);
    give(&st, 7, ITEM_BULLET_BILL);
    items_use(&st, 7, 1, &w);
    w.position[7] = 5; /* ja no alvo desde o inicio */
    frames = 0;
    while (st.karts[7].bullet_timer > 0 && frames < 700) {
        items_step(&st, &w);
        frames++;
        if (frames == 180)
            CHECK(!st.karts[7].bullet_ending,
                  "sem fim por rank antes de 180f");
    }
    printf("bullet rank: %d frames\n", frames);
    CHECK(frames >= 195 && frames <= 210,
          "fim por rank ~200f, foi %d", frames);

    /* contato sustentado 120f encerra (anti-trava na parede) */
    items_init(&st, 7, 0);
    give(&st, 7, ITEM_BULLET_BILL);
    items_use(&st, 7, 1, &w);
    w.position[7] = 8;
    w.contact[7] = 1;
    frames = 0;
    while (st.karts[7].bullet_timer > 0 && frames < 700) {
        items_step(&st, &w);
        frames++;
    }
    printf("bullet contato: %d frames\n", frames);
    CHECK(frames >= 135 && frames <= 150,
          "fim por contato ~140f, foi %d", frames);

    /* encostar derruba o outro (flip) */
    items_init(&st, 7, 0);
    w = world8();
    give(&st, 7, ITEM_BULLET_BILL);
    items_use(&st, 7, 1, &w);
    w.pos[6][0] = w.pos[7][0] + FX(1.2f);
    items_step(&st, &w);
    CHECK(st.karts[6].spin_timer > 0,
          "bullet derruba quem encosta (spin %d)",
          st.karts[6].spin_timer);
}

static void test_thunder(void)
{
    ItemsState st;
    ItemWorldView w = world8();
    s32 ss[3];
    int ev;
    items_init(&st, 7, 0);
    give(&st, 7, ITEM_LIGHTNING);
    give(&st, 0, ITEM_MUSHROOM);
    st.karts[1].star_timer = 100;      /* imune */
    st.karts[2].bullet_timer = 100;    /* imune */
    ev = items_use(&st, 7, 1, &w);
    CHECK(ev & ITEM_EV_LIGHTNING, "raio usado");
    CHECK(st.karts[0].shrink_timer == 510 &&
          st.karts[5].shrink_timer == 210,
          "shrink por rank 510..90 (%d/%d)",
          st.karts[0].shrink_timer, st.karts[5].shrink_timer);
    CHECK(st.karts[0].spin_timer == 80, "spin 80 do raio");
    CHECK(st.karts[0].held == ITEM_NONE, "raio derruba item");
    CHECK(st.karts[1].shrink_timer == 0 &&
          st.karts[2].shrink_timer == 0, "estrela/bullet imunes");
    CHECK(items_speed_factor(&st, 0) > 2800 &&
          items_speed_factor(&st, 0) < 2950,
          "velocidade x0,7 (%d)", (int)items_speed_factor(&st, 0));
    /* escala desce 0x29/f ate 0,5 */
    for (int f = 0; f < 60; f++) items_step(&st, &w);
    items_shrink_scale_xyz(&st, 0, ss);
    CHECK(ss[0] == 2048 && ss[1] == 2048 && ss[2] == 2048,
          "escala 0,5 apos ~50f (%d)", (int)ss[0]);
    /* 8o colocado (90f) recupera antes: tabela com bounce */
    items_init(&st, 7, 0);
    w = world8();
    give(&st, 0, ITEM_LIGHTNING);
    items_use(&st, 0, 1, &w); /* kart7 rank8: shrink 90 */
    CHECK(st.karts[7].shrink_timer == 90, "8o shrink 90f");
    ev = 0;
    for (int f = 0; f < 90; f++) ev = items_step(&st, &w);
    CHECK(st.karts[7].shrink_recover > 0 &&
          (ev & ITEM_EV_SHRINK_END), "comeca a crescer aos 90f");
    CHECK(items_speed_factor(&st, 7) < 3000,
          "0,7 continua na recuperacao");
    {
        int bounce = 0;
        for (int f = 0; f < 30; f++) {
            items_step(&st, &w);
            items_shrink_scale_xyz(&st, 7, ss);
            if (ss[1] > 4096) bounce = 1;
        }
        CHECK(bounce, "tabela de volta passa de 1,0 (bounce)");
    }
    items_shrink_scale_xyz(&st, 7, ss);
    CHECK(ss[0] == 4096 && ss[1] == 4096 && ss[2] == 4096 &&
          items_speed_factor(&st, 7) == 4096,
          "recuperado: escala e velocidade normais");
}

/* pista oval sintetica: chao grande, EPOI em circulo r=40 */
static RaceTri tris[2];
static RacePoint epoi[16];
static RaceData rd;
static Race race;
static void test_bullet_track(void)
{
    memset(&rd, 0, sizeof(rd));
    memset(tris, 0, sizeof(tris));
    for (int t = 0; t < 2; t++) {
        tris[t].normal[1] = 4096;
        tris[t].prism_idx = -1;
        tris[t].minx = FX(-90.0f); tris[t].maxx = FX(90.0f);
        tris[t].minz = FX(-90.0f); tris[t].maxz = FX(90.0f);
    }
    tris[0].v[0]=FX(-90.0f); tris[0].v[2]=FX(-90.0f);
    tris[0].v[3]=FX(90.0f);  tris[0].v[5]=FX(-90.0f);
    tris[0].v[6]=FX(-90.0f); tris[0].v[8]=FX(90.0f);
    tris[1].v[0]=FX(90.0f);  tris[1].v[2]=FX(-90.0f);
    tris[1].v[3]=FX(90.0f);  tris[1].v[5]=FX(90.0f);
    tris[1].v[6]=FX(-90.0f); tris[1].v[8]=FX(90.0f);
    rd.tris = tris; rd.tri_count = 2;
    for (int i = 0; i < 16; i++) {
        float a = i * 6.2831853f / 16.0f;
        epoi[i].pos[0] = FX(40.0f * cosf(a));
        epoi[i].pos[1] = 0;
        epoi[i].pos[2] = FX(40.0f * sinf(a));
        epoi[i].radius = FX(6.0f);
    }
    rd.epoi = epoi; rd.epoi_count = 16;
    rd.spawn[0] = FX(40.0f); rd.spawn[2] = 0;
    rd.spawn_yaw_deg = FX(0.0f);
    rd.valid = 1;
    rd.char_surf_factor = FX_ONE;
    memset(&race, 0, sizeof(race));
    race_start(&race, &rd);
    race.countdown = 0;
    race.active_karts = 1;
    race.items_enabled = 0;
    race.cc = 50; /* velocidade fixa nao pode escalar com cc */
    {
        RaceKart *k = &race.karts[0];
        RaceInput2 in;
        float max_lat = 0.0f, ang0, ang1;
        memset(&in, 0, sizeof(in));
        /* meio da pista, cursor EPOI velho no 0 (bug original) */
        k->pos[0] = FX(-40.0f); k->pos[1] = 0; k->pos[2] = 0;
        k->yaw = FX(0.0f); /* frente (0,-1): tangente no -x */
        k->move_yaw = k->yaw;
        k->speed = FX(0.4f);
        k->epoi_idx = 0;
        race.items.karts[0].bullet_timer = 500;
        race.items.karts[0].bullet_end_rank = 1;
        ang0 = atan2f(FXF(k->pos[2]), FXF(k->pos[0]));
        for (int f = 0; f < 170; f++) {
            float r, lat;
            race_step(&race, &in);
            r = sqrtf(FXF(k->pos[0]) * FXF(k->pos[0]) +
                      FXF(k->pos[2]) * FXF(k->pos[2]));
            lat = fabsf(r - 40.0f);
            if (f > 30 && lat > max_lat) max_lat = lat;
        }
        ang1 = atan2f(FXF(k->pos[2]), FXF(k->pos[0]));
        printf("bullet oval: lat_max=%.2f speed=%d pos=(%.1f,%.1f) "
               "ang %.2f->%.2f epoi=%d\n", max_lat, (int)k->speed,
               FXF(k->pos[0]), FXF(k->pos[2]), ang0, ang1,
               k->epoi_idx);
        CHECK(max_lat < 8.0f,
              "bullet fica na rota (lat %.2f)", max_lat);
        CHECK(k->speed > ITEM_BULLET_SPEED_MODEL - 200 &&
              k->speed < ITEM_BULLET_SPEED_MODEL + 50,
              "velocidade fixa 0xa800 mesmo em 50cc (%d)",
              (int)k->speed);
        CHECK(ang1 != ang0, "bullet avancou na pista");
    }
}

int main(void)
{
    test_bullet_timers();
    test_thunder();
    test_bullet_track();
    if (fails) printf("RESULTADO: %d FALHAS (%d checks)\n", fails, checks);
    else printf("RESULTADO: TUDO OK (%d checks)\n", checks);
    return fails ? 1 : 0;
}
