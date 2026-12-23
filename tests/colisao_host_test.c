/* colisao_host_test.c - colisao-fix: loop Rainbow (adesao
 * ingreme), armadilha da toupeira 409/423, re-colisao de parede
 * pos-push, deck acima, lift de plataforma e ancora do Bullet.
 * Sintetico, sem ROM/assets.
 * gcc -Wall -Wextra -Itests/shim -Iinclude \
 *   tests/colisao_host_test.c src/race.c src/items.c \
 *   src/fase6.c -lm -o /tmp/colisao_host_test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "race.h"

static int checks, fails;
#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FALHA %s:%d: ", __FILE__, __LINE__); \
                   printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static fx32 F(float v) { return (fx32)(v * 4096.0f); }

static RaceTri tris[256];
static int tri_n;
static void add_tri(float a[3], float b[3], float c[3],
                    float n[3], int kind, int group, int surface)
{
    RaceTri *t = &tris[tri_n++];
    memset(t, 0, sizeof *t);
    float *v[3] = {a, b, c};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) t->v[i * 3 + j] = F(v[i][j]);
    for (int j = 0; j < 3; j++) t->normal[j] = (s16)(n[j] * 4096.0f);
    t->attr = (u16)(kind << 8);
    t->group = (u8)group;
    t->surface = (u8)surface;
    t->minx = t->maxx = t->v[0];
    t->minz = t->maxz = t->v[2];
    for (int i = 1; i < 3; i++) {
        if (t->v[i * 3] < t->minx) t->minx = t->v[i * 3];
        if (t->v[i * 3] > t->maxx) t->maxx = t->v[i * 3];
        if (t->v[i * 3 + 2] < t->minz) t->minz = t->v[i * 3 + 2];
        if (t->v[i * 3 + 2] > t->maxz) t->maxz = t->v[i * 3 + 2];
    }
    t->prism_idx = -1;
}
/* quad a-b-c-d (a->b = largura, a->d = comprimento) */
static void add_quad(float a[3], float b[3], float c[3], float d[3],
                     float n[3], int kind, int group, int surface)
{
    add_tri(a, b, c, n, kind, group, surface);
    add_tri(a, c, d, n, kind, group, surface);
}
static void flat(float x0, float x1, float z0, float z1, float y,
                 int kind, int group)
{
    float a[3] = {x0, y, z0}, b[3] = {x1, y, z0};
    float c[3] = {x1, y, z1}, d[3] = {x0, y, z1};
    float n[3] = {0, 1, 0};
    add_quad(a, b, c, d, n, kind, group, 0);
}

static RaceData rd;
static Race race;
static void setup(float spawn_x, float spawn_y, float spawn_z)
{
    memset(&rd, 0, sizeof rd);
    rd.tris = tris; rd.tri_count = tri_n;
    rd.spawn[0] = F(spawn_x); rd.spawn[1] = F(spawn_y);
    rd.spawn[2] = F(spawn_z);
    rd.spawn_yaw_deg = F(-180.0f); /* kart yaw 0, frente -Z */
    rd.char_surf_factor = 4096;
    rd.valid = 1;
    memset(&race, 0, sizeof race);
    race_start(&race, &rd);
    race.countdown = 0;
    race.phase = RACE_PHASE_RACING;
    race.active_karts = 1;
    race.items_enabled = 0;
}
static void step(int accel)
{
    RaceInput2 in;
    memset(&in, 0, sizeof in);
    in.accel = accel;
    race_step(&race, &in);
}
static void place(int i, float x, float y, float z)
{
    RaceKart *k = &race.karts[i];
    k->pos[0] = F(x); k->pos[1] = F(y); k->pos[2] = F(z);
    k->draw_pos[0] = k->pos[0]; k->draw_pos[1] = k->pos[1];
    k->draw_pos[2] = k->pos[2];
    k->prev_pos[0] = k->pos[0]; k->prev_pos[1] = k->pos[1];
    k->prev_pos[2] = k->pos[2];
    k->ground_y = k->pos[1];
}

/* 1) loop completo kind19: entra, sobe, inverte, sai */
static void test_loop(void)
{
    /* loop com clearance real: fundo elevado y=4, rampa de
     * entrada/saida kind19 cruzando sob a tira descendente */
    const float Rc = 12.0f, yb = 4.0f;
    tri_n = 0;
    flat(-6, 6, 60, 30, 0, 0, 0);            /* aproximacao */
    flat(-6, 6, -30, -60, 0, 0, 0);          /* saida */
    {
        float n[3] = {0, 0.99f, 0.14f};
        float a[3] = {-6, 0, 30}, b[3] = {6, 0, 30};
        float c[3] = {6, yb, 0}, d[3] = {-6, yb, 0};
        add_quad(a, b, c, d, n, 19, 11, 0);   /* rampa entrada */
        float n2[3] = {0, 0.99f, -0.14f};
        float a2[3] = {-6, yb, 0}, b2[3] = {6, yb, 0};
        float c2[3] = {6, 0, -30}, d2[3] = {-6, 0, -30};
        add_quad(a2, b2, c2, d2, n2, 19, 11, 0); /* rampa saida */
    }
    for (int i = 0; i < 36; i++) {
        float t0 = i * 10.0f * 3.14159265f / 180.0f;
        float t1 = (i + 1) * 10.0f * 3.14159265f / 180.0f;
        float y0 = yb + Rc * (1 - cosf(t0)), zz0 = -Rc * sinf(t0);
        float y1 = yb + Rc * (1 - cosf(t1)), zz1 = -Rc * sinf(t1);
        float tm = (t0 + t1) * 0.5f;
        float n[3] = {0, cosf(tm), sinf(tm)};
        float a[3] = {-6, y0, zz0}, b[3] = {6, y0, zz0};
        float c[3] = {6, y1, zz1}, d[3] = {-6, y1, zz1};
        add_quad(a, b, c, d, n, 19, 11, 0);
    }
    setup(-2.6f, 0, 38); /* kart0 em (0,0,49,6) */
    RaceKart *k = &race.karts[0];
    float max_y = 0, min_gny = 1;
    int air_on_loop = 0, visual_inverted = 0;
    for (int f = 0; f < 1200; f++) {
        step(1);
        float y = FXF(k->pos[1]);
        if (y > max_y) max_y = y;
        float gny = FXF(k->ground_normal[1]);
        if (gny < min_gny) min_gny = gny;
        if (y > yb + 6.0f && k->airborne) air_on_loop++;
        if (gny < -0.8f) {
            float row[3][3];
            if (race_kart_visual_rows(k, row) && row[1][1] < -0.5f)
                visual_inverted = 1;
        }
        if (FXF(k->pos[2]) < -40.0f) break;
    }
    printf("loop: max_y=%.1f min_gny=%.2f air_on_loop=%d "
           "end=(%.1f,%.1f,%.1f) quat_blend=%d\n",
           max_y, min_gny, air_on_loop, FXF(k->pos[0]),
           FXF(k->pos[1]), FXF(k->pos[2]), (int)k->quat_blend);
    CHECK(max_y > yb + 1.8f * Rc, "loop: nao chegou ao topo (y=%.1f)",
          max_y);
    CHECK(min_gny < -0.8f, "loop: normal nao inverteu (%.2f)", min_gny);
    CHECK(air_on_loop <= 3, "loop: airborne no loop %d frames",
          air_on_loop);
    CHECK(visual_inverted, "loop: visual_rows rejeitou invertido");
    CHECK(FXF(k->pos[2]) < -35.0f && FXF(k->pos[1]) < 1.0f,
          "loop: nao saiu do outro lado (z=%.1f y=%.1f)",
          FXF(k->pos[2]), FXF(k->pos[1]));
    CHECK(fabsf(FXF(k->pos[0])) < 2.0f, "loop: x derivou %.1f",
          FXF(k->pos[0]));
}

/* 2) mole 409/423: launch cap + sem relancamento no ar */
static void test_mole(int kind, int shape)
{
    tri_n = 0;
    flat(-20, 20, 20, -20, 0, 0, 0);
    setup(-2.6f, 0, 0);
    RaceKart *k = &race.karts[0];
    place(0, 0, 0, 0);
    race.mapobj_count = 1;
    RaceMapObj *mo = &race.mapobj[0];
    memset(mo, 0, sizeof *mo);
    mo->kind = kind; mo->shape = shape;
    mo->active = 1; mo->collidable = 1; mo->visible = 1;
    mo->extent[0] = 0x8000; /* 0,5 modelo */
    mo->extent[1] = 0x8000;
    mo->scale[0] = mo->scale[1] = mo->scale[2] = 1.0f;
    mo->state = 2; mo->timer = 10000; mo->aux[0] = 0x7800;
    step(0);
    printf("mole %d: vel_y=%d spin=%d airborne=%d\n", kind,
           (int)k->vel[1], k->spin_timer, k->airborne);
    CHECK(k->vel[1] > 0 && k->vel[1] <= 0x200,
          "mole %d: launch fora do cap 0x180-0x200 (%d)",
          kind, (int)k->vel[1]);
    CHECK(k->spin_timer > 0 && k->airborne,
          "mole %d: primeiro hit nao girou/lancou", kind);
    /* sobe e volta a cair no mole ainda no ar, sem spin:
     * nao pode relancar nem girar de novo */
    for (int f = 0; f < 10; f++) step(0);
    k->spin_timer = 0;
    place(0, 0, 0.3f, 0);
    k->airborne = 1; k->vel[1] = -100; k->speed = 0;
    step(0);
    printf("mole %d reentry: vel_y=%d spin=%d\n", kind,
           (int)k->vel[1], k->spin_timer);
    CHECK(k->vel[1] < 0x180,
          "mole %d: relancou no ar (vel_y=%d)", kind, (int)k->vel[1]);
    CHECK(k->spin_timer == 0,
          "mole %d: spin novo no ar (%d)", kind, k->spin_timer);
}

/* 3) deck acima nao rouba o snap do piso */
static void test_deck(void)
{
    tri_n = 0;
    flat(-20, 20, 20, -20, 0, 0, 0);
    flat(-20, 20, 20, -20, 1.5f, 0, 0); /* deck sobre a cabeca */
    setup(-2.6f, 0, 0);
    place(0, 0, 0.1f, 0);
    race.karts[0].airborne = 1;
    race.karts[0].vel[1] = -50;
    step(0);
    CHECK(!race.karts[0].airborne && FXF(race.karts[0].pos[1]) < 0.2f,
          "deck: caiu atraves do piso (air=%d y=%.2f)",
          race.karts[0].airborne, FXF(race.karts[0].pos[1]));
}

/* 4) plataforma: sem lift de baixo, com pouso no topo */
static void test_platform(void)
{
    tri_n = 0;
    flat(-20, 20, 20, -20, 0, 0, 0);
    setup(-2.6f, 0, 0);
    static RaceObj obji[1];
    memset(obji, 0, sizeof obji);
    rd.obji = obji; rd.obji_count = 1; race.data = &rd;
    race.mapobj_count = 1;
    RaceMapObj *mo = &race.mapobj[0];
    memset(mo, 0, sizeof *mo);
    mo->kind = 203; mo->active = 1; mo->collidable = 1;
    mo->visible = 1;
    mo->extent[0] = 5 * 65536;  /* raio 5 modelo */
    mo->extent[1] = 2 * 65536;  /* topo y=2 */
    mo->scale[0] = mo->scale[1] = mo->scale[2] = 1.0f;
    mo->timer = 10000;
    place(0, 0, 0.2f, 0);
    step(0);
    CHECK(FXF(race.karts[0].pos[1]) < 0.5f,
          "plataforma: lift de baixo p/ cima (y=%.2f)",
          FXF(race.karts[0].pos[1]));
    place(0, 0, 2.6f, 0);
    race.karts[0].airborne = 1;
    race.karts[0].vel[1] = -100;
    step(0);
    CHECK(!race.karts[0].airborne,
          "plataforma: nao pousou no topo");
}

/* 5) push kart-kart p/ dentro da parede e re-colidido */
static void test_wall_recollide(void)
{
    tri_n = 0;
    flat(-20, 20, 20, -20, 0, 0, 0);
    float a[3] = {2, 0, -10}, b[3] = {2, 0, 10};
    float c[3] = {2, 5, 10}, d[3] = {2, 5, -10};
    float n[3] = {-1, 0, 0};
    add_quad(a, b, c, d, n, 8, 0, 2); /* parede x=2 */
    setup(-2.6f, 0, 0);
    race.active_karts = 2;
    place(0, 1.8f, 0, 0);
    place(1, 1.0f, 0, 0);
    step(0);
    printf("wall: kart0 x=%.2f\n", FXF(race.karts[0].pos[0]));
    CHECK(FXF(race.karts[0].pos[0]) <= 1.6f,
          "parede: push kart-kart enfio na parede (x=%.2f)",
          FXF(race.karts[0].pos[0]));
}

/* 6) Bullet: ramo reverso colado nao vence o segmento certo */
static RacePoint epoi[4];
static int epoi_next[4] = {1, 1, 3, 3};
static void test_bullet(void)
{
    tri_n = 0;
    flat(-40, 40, 40, -40, 0, 0, 0);
    memset(epoi, 0, sizeof epoi);
    /* 0->1 frente longe (score ~571), 2->3 contramao colado
     * (score ~0 + 400 antigo vencia); degenerados longe */
    float pts[4][3] = {{-22, 0, 20}, {-22, 0, -40},
                       {2, 0, -40}, {2, 0, 20}};
    for (int i = 0; i < 4; i++) {
        epoi[i].pos[0] = F(pts[i][0]);
        epoi[i].pos[1] = F(pts[i][1]);
        epoi[i].pos[2] = F(pts[i][2]);
        epoi[i].radius = F(8);
    }
    setup(-2.6f, 0, 0);
    rd.epoi = epoi; rd.epoi_count = 4; rd.epoi_next = epoi_next;
    race.data = &rd;
    place(0, 1.9f, 0, -10);
    race.karts[0].yaw = 0; /* frente -Z */
    race.karts[0].bullet_prev = 0;
    race.items_enabled = 1;
    race.items.karts[0].bullet_timer = 300;
    step(0);
    printf("bullet: epoi_idx=%d\n", race.karts[0].epoi_idx);
    CHECK(race.karts[0].epoi_idx == 1,
          "bullet: ancorou na contramao (epoi=%d)",
          race.karts[0].epoi_idx);
}

int main(void)
{
    test_loop();
    test_mole(409, 1);
    test_mole(423, 5);
    test_deck();
    test_platform();
    test_wall_recollide();
    test_bullet();
    printf("%d checks, %d falhas\n", checks, fails);
    return fails ? 1 : 0;
}
