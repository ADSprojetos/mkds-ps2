/* frente41_host_test.c - inclinacao do kart no terreno.
 * Plano = matriz antiga (yaw so) exata; rampa conhecida =
 * pitch/roll esperados; normal degenerada nao tomba; integracao
 * jogador+bots numa pista real inclinada (visual_rows segue o
 * tilt da fisica, ortonormal, sem virar).
 * Uso: ./frente41_host_test assets/tracks/t03.mk2r
 * gcc -Wall -Wextra -Itests/shim -Iinclude \
 *   tests/frente41_host_test.c src/race.c src/items.c \
 *   src/fase6.c src/mesh.c -lm -o /tmp/frente41_host_test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "race.h"
#include "mesh.h"

/* stubs gsKit (mesh.c so e linkado pela matriz) */
u32 gsKit_vram_alloc(GSGLOBAL *gs, u32 size, u8 type)
{ (void)gs; (void)size; (void)type; return 0x100000; }
u32 gsKit_texture_size(int w, int h, int psm)
{ (void)w; (void)h; (void)psm; return 256; }
void gsKit_texture_upload(GSGLOBAL *gs, GSTEXTURE *tex)
{ (void)gs; (void)tex; }
void gsKit_set_test(GSGLOBAL *gs, u8 preset) { (void)gs; (void)preset; }
void gsKit_prim_list_triangle_goraud_texture_stq_3d(
    GSGLOBAL *gs, GSTEXTURE *tex, int count,
    const GSPRIMSTQPOINT *verts)
{ (void)gs; (void)tex; (void)count; (void)verts; }

static int fails;
static void check(int cond, const char *msg)
{
    printf("%s %s\n", cond ? "ok  " : "FALHA", msg);
    if (!cond) fails++;
}
static int near(float a, float b, float eps)
{ return fabsf(a - b) <= eps; }
static float dot3(const float a[3], const float b[3])
{ return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static int orthonormal(const float row[3][3])
{
    for (int i = 0; i < 3; i++) {
        if (!near(dot3(row[i], row[i]), 1.0f, 0.01f)) return 0;
        for (int j = i + 1; j < 3; j++)
            if (!near(dot3(row[i], row[j]), 0.0f, 0.01f)) return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    const float PI = 3.14159265f, D2R = PI / 180.0f;
    float row[3][3];

    /* 1) plano: linhas == heading e matriz == mesh_mat_yaw_pos
     * (pi-yaw) de antes, em varios rumos */
    {
        int ok = 1;
        const float up[3] = {0, 1, 0};
        const float pos[3] = {10.0f, 3.0f, -7.0f};
        for (int t = 0; t < 8; t++) {
            float yaw = t * PI / 4.0f + 0.3f;
            MeshMat34 a, b;
            if (!race_rows_from_yaw_normal(yaw, up, row)) ok = 0;
            mesh_mat_rows_pos(&a, row, pos);
            mesh_mat_yaw_pos(&b, PI - yaw, pos);
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 4; c++)
                    if (!near(a.m[r][c], b.m[r][c], 0.001f)) ok = 0;
        }
        check(ok, "plano: matriz identica a antiga (so yaw)");
    }

    /* 2) rampa de 30 graus subindo p/ -Z, kart rumo -Z (yaw 0):
     * pitch de 30 (nariz sobe), roll 0, up = normal */
    {
        float n[3] = {0, cosf(30 * D2R), sinf(30 * D2R)};
        int rc = race_rows_from_yaw_normal(0.0f, n, row);
        printf("     pitch30: up=(%.3f,%.3f,%.3f) fwd=(%.3f,%.3f,%.3f)"
               " lado=(%.3f,%.3f,%.3f)\n",
               row[1][0], row[1][1], row[1][2],
               row[2][0], row[2][1], row[2][2],
               row[0][0], row[0][1], row[0][2]);
        check(rc == 1 && orthonormal(row) &&
              near(row[1][1], cosf(30 * D2R), 0.001f) &&
              near(row[1][2], sinf(30 * D2R), 0.001f) &&
              near(row[2][1], sinf(30 * D2R), 0.001f) &&
              near(row[2][2], -cosf(30 * D2R), 0.001f) &&
              near(row[0][0], -1.0f, 0.001f) &&
              near(row[0][1], 0.0f, 0.001f),
              "rampa 30: pitch 30, roll 0, up=normal");
        /* descendo a mesma rampa (rumo +Z, yaw pi): nariz desce */
        rc = race_rows_from_yaw_normal(PI, n, row);
        check(rc == 1 && near(row[2][1], -sinf(30 * D2R), 0.001f) &&
              near(row[2][2], cosf(30 * D2R), 0.001f),
              "rampa 30 descendo: pitch -30");
    }

    /* 3) banking de 25 graus (normal tombada p/ +X), rumo -Z:
     * roll de 25 (meio de lado), pitch 0 */
    {
        float n[3] = {sinf(25 * D2R), cosf(25 * D2R), 0};
        int rc = race_rows_from_yaw_normal(0.0f, n, row);
        printf("     bank25: up=(%.3f,%.3f,%.3f) fwd=(%.3f,%.3f,%.3f)"
               " lado=(%.3f,%.3f,%.3f)\n",
               row[1][0], row[1][1], row[1][2],
               row[2][0], row[2][1], row[2][2],
               row[0][0], row[0][1], row[0][2]);
        check(rc == 1 && orthonormal(row) &&
              near(row[1][0], sinf(25 * D2R), 0.001f) &&
              near(row[2][1], 0.0f, 0.001f) &&
              near(row[2][2], -1.0f, 0.001f) &&
              near(row[0][0], -cosf(25 * D2R), 0.001f) &&
              near(row[0][1], sinf(25 * D2R), 0.001f),
              "banking 25: roll 25, pitch 0");
    }

    /* 4) pitch+roll combinados, rumo arbitrario: up=normal,
     * frente no plano do chao, base ortonormal direita */
    {
        float n[3] = {0.35f, 0.85f, 0.39f};
        float l = sqrtf(dot3(n, n));
        float det;
        n[0] /= l; n[1] /= l; n[2] /= l;
        int rc = race_rows_from_yaw_normal(1.1f, n, row);
        det = row[0][0] * (row[1][1] * row[2][2] -
                           row[1][2] * row[2][1]) -
              row[0][1] * (row[1][0] * row[2][2] -
                           row[1][2] * row[2][0]) +
              row[0][2] * (row[1][0] * row[2][1] -
                           row[1][1] * row[2][0]);
        check(rc == 1 && orthonormal(row) && near(det, 1.0f, 0.01f) &&
              near(row[1][0], n[0], 0.001f) &&
              near(row[1][1], n[1], 0.001f) &&
              near(row[1][2], n[2], 0.001f) &&
              near(dot3(row[2], n), 0.0f, 0.001f),
              "combinado: up=normal, frente no plano, det +1");
    }

    /* 5) normais degeneradas nao tombam: underside, vertical
     * (boca do canhao), zero -> reto pelo yaw */
    {
        const float under[3] = {0, -1, 0};
        const float vert[3] = {1, 0, 0};
        const float zero[3] = {0, 0, 0};
        int ok = race_rows_from_yaw_normal(0.7f, under, row) == 0 &&
                 near(row[1][1], 1.0f, 0.001f);
        ok = ok && race_rows_from_yaw_normal(0.7f, vert, row) == 0 &&
             near(row[1][1], 1.0f, 0.001f);
        ok = ok && race_rows_from_yaw_normal(0.7f, zero, row) == 0 &&
             near(row[1][1], 1.0f, 0.001f);
        check(ok, "degenerada/underside/vertical: fallback reto");
    }

    /* 6) race_kart_visual_rows: sem ds_init ou rot_row zerado =
     * reto; com rot_row da rampa = tilt da fisica */
    {
        RaceKart k;
        float n[3] = {0, cosf(30 * D2R), sinf(30 * D2R)};
        float want[3][3];
        int ok;
        memset(&k, 0, sizeof(k));
        k.yaw = FX(0.5f);
        ok = race_kart_visual_rows(&k, row) == 0 &&
             near(row[1][1], 1.0f, 0.001f);
        k.ds_init = 1; /* rot_row ainda zerado */
        ok = ok && race_kart_visual_rows(&k, row) == 0 &&
             near(row[1][1], 1.0f, 0.001f);
        race_rows_from_yaw_normal(0.0f, n, want);
        for (int i = 0; i < 3; i++)
            for (int a = 0; a < 3; a++)
                k.rot_row[i][a] = FX(want[i][a]);
        ok = ok && race_kart_visual_rows(&k, row) == 1 &&
             near(row[1][2], sinf(30 * D2R), 0.002f) &&
             near(row[2][1], sinf(30 * D2R), 0.002f);
        check(ok, "visual_rows: fallback reto / tilt do rot_row");
    }

    /* 7) integracao: pista real inclinada, jogador + 7 bots por
     * 90 s apos a contagem. Linhas sempre ortonormais e sem
     * virar; alguem (bot ou jogador) inclina de verdade. */
    if (argc >= 2) {
        FILE *f = fopen(argv[1], "rb");
        long size = 0;
        void *buf = NULL;
        RaceData rd;
        Race race;
        RaceInput2 in;
        float max_tilt[RACE_KARTS] = {0};
        int bad = 0, tilted_karts = 0;
        if (f) {
            fseek(f, 0, SEEK_END); size = ftell(f);
            fseek(f, 0, SEEK_SET);
            buf = malloc(size);
            if (fread(buf, 1, size, f) != (size_t)size) size = 0;
            fclose(f);
        }
        if (!buf || race_data_load(&rd, buf, (u32)size) != 0) {
            check(0, "integracao: carregar pista");
        } else {
            race_start(&race, &rd);
            memset(&in, 0, sizeof(in));
            in.accel = 1;
            for (int fr = 0; fr < 180 + 90 * 60; fr++) {
                race_step(&race, &in);
                if (fr < 180) continue;
                for (int i = 0; i < race.active_karts; i++) {
                    float tilt;
                    race_kart_visual_rows(&race.karts[i], row);
                    if (!orthonormal(row) || row[1][1] <= -0.20f)
                        bad++;
                    tilt = acosf(row[1][1] > 1.0f ? 1.0f
                                                  : row[1][1]) / D2R;
                    if (tilt > max_tilt[i]) max_tilt[i] = tilt;
                }
            }
            printf("     %s: tilt max por kart (graus):", argv[1]);
            for (int i = 0; i < race.active_karts; i++) {
                printf(" %.1f", max_tilt[i]);
                if (max_tilt[i] > 8.0f) tilted_karts++;
            }
            printf(" (0=jogador, resto=bots) frames ruins=%d\n", bad);
            check(bad == 0, "integracao: ortonormal, sem virar");
            check(tilted_karts >= 4,
                  "integracao: jogador/bots inclinam no terreno");
            race_data_free(&rd);
        }
        free(buf);
    }

    printf(fails ? "FRENTE41: %d FALHA(S)\n" : "FRENTE41: TUDO OK\n",
           fails);
    return fails ? 1 : 0;
}
