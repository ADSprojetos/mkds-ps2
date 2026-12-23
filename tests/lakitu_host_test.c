/* lakitu_host_test.c - janela do rocket start + maquina do
 * Lakitu (modulo puro, frente 18).
 * gcc -Wall -Wextra -Iinclude tests/lakitu_host_test.c \
 *     src/lakitu.c -o /tmp/lakitu_host_test && /tmp/lakitu_host_test */
#include <stdio.h>
#include <string.h>
#include "lakitu.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FALHA %d: %s\n", __LINE__, #c); fails++; } } while (0)

/* Segura A do frame `from` da sequencia ate a decisao (175),
 * como race_step: rev_step em todo frame, decide apos o 175. */
static int hold_from(int from, int *tier, int *frames, int *rev_out)
{
    int rev = 0;
    for (int seq = 0; seq <= LAKITU_DECIDE_FRAME; seq++)
        rev = lakitu_rev_step(rev, seq >= from);
    if (rev_out) *rev_out = rev;
    return lakitu_rev_decide(rev, 1, tier, frames);
}

int main(void)
{
    int tier, frames, rev;

    /* Cedo demais (segurar desde o 3, frame 0): swing 120f. */
    CHECK(hold_from(0, &tier, &frames, &rev) == LAKITU_START_SWING);
    CHECK(rev > LAKITU_REV_SWING_MIN);
    /* Janela real (simulacao das constantes da decompilacao):
     * segurar a partir do frame 72-74 = perfeito (100f); o 2
     * aparece no 60 e some no 120 -- segurar so no 120 ja e'
     * tarde (rev 0xb68 < 0xd9a, sem boost). */
    CHECK(hold_from(72, &tier, &frames, &rev) == LAKITU_START_BOOST);
    CHECK(tier == 5 && frames == 100);
    CHECK(hold_from(85, &tier, &frames, &rev) == LAKITU_START_BOOST);
    CHECK(tier == 2 && frames == 15);
    CHECK(hold_from(120, &tier, &frames, &rev) == LAKITU_START_NONE);
    printf("segurar no 120 (tarde): rev=0x%x tier=%d boost=%df\n",
           rev, tier, frames);
    /* Tarde (so no 1, frame 150+): sem boost, largada normal. */
    CHECK(hold_from(160, &tier, &frames, &rev) == LAKITU_START_NONE);
    /* Soltar antes da decisao: sem A no 175 = normal, mesmo com
     * rev alto acumulado. */
    rev = 0;
    for (int seq = 0; seq <= LAKITU_DECIDE_FRAME; seq++)
        rev = lakitu_rev_step(rev, seq >= 90 && seq < 175);
    CHECK(lakitu_rev_decide(rev, 0, &tier, &frames) ==
          LAKITU_START_NONE);
    /* Janela completa: varre o frame inicial e confere a ordem
     * swing -> boost (tier sobe ate 5 e desce) -> normal, e que
     * o boost perfeito (100f) existe. */
    int first_boost = -1, last_boost = -1, first_perfect = -1;
    int prev = LAKITU_START_SWING;
    for (int from = 0; from <= LAKITU_DECIDE_FRAME; from++) {
        int r = hold_from(from, &tier, &frames, NULL);
        if (r == LAKITU_START_BOOST) {
            if (first_boost < 0) first_boost = from;
            last_boost = from;
            if (frames == 100 && first_perfect < 0)
                first_perfect = from;
            CHECK(tier >= 1 && tier <= 5);
            CHECK(frames == (tier == 1 ? 8 : tier == 2 ? 15 :
                             tier == 3 ? 30 : tier == 4 ? 50 : 100));
        }
        /* nunca volta de normal p/ boost/swing ao atrasar */
        CHECK(!(prev == LAKITU_START_NONE && r != LAKITU_START_NONE));
        CHECK(!(prev == LAKITU_START_BOOST && r == LAKITU_START_SWING));
        prev = r;
    }
    printf("janela: boost segurando de %d a %d, perfeito desde %d\n",
           first_boost, last_boost, first_perfect);
    CHECK(first_boost == 72 && last_boost == 97);
    CHECK(first_perfect == 72);

    /* ---- Lakitu: contagem, volta final, resgate ---- */
    Lakitu lk; LakituInput in;
    memset(&in, 0, sizeof in);
    in.lap = 1; in.laps_total = 3; in.cc = 150;
    lakitu_reset(&lk);
    in.countdown = 180;
    CHECK(lakitu_tick(&lk, &in) == 1 && lk.state == LAKITU_START);
    for (int i = 0; i < 179; i++) { in.countdown--; lakitu_tick(&lk, &in); }
    in.countdown = 0;
    for (int i = 0; i < 40; i++) lakitu_tick(&lk, &in);
    CHECK(lk.state == LAKITU_LEAVE || lk.state == LAKITU_OFF);
    for (int i = 0; i < 200 && lk.state != LAKITU_OFF; i++)
        lakitu_tick(&lk, &in);
    CHECK(lk.state == LAKITU_OFF);

    /* Volta 2: plaquinha lap_count; ultima volta: lap_final. */
    in.lap = 2;
    CHECK(lakitu_tick(&lk, &in) == 1 && lk.state == LAKITU_ARRIVE &&
          lk.kind == LAKITU_KIND_LAP_COUNT && lk.sign_lap == 2);
    float h0 = lk.height;
    for (int i = 0; i < LAKITU_ARRIVE_FRAMES; i++) lakitu_tick(&lk, &in);
    CHECK(lk.state == LAKITU_LAP && lk.height < h0);
    for (int i = 0; i < lakitu_lap_hold_frames(150) + 2; i++)
        lakitu_tick(&lk, &in);
    CHECK(lk.state == LAKITU_LEAVE);
    for (int i = 0; i < 300 && lk.state != LAKITU_OFF; i++)
        lakitu_tick(&lk, &in);
    CHECK(lk.state == LAKITU_OFF);
    in.lap = 3;
    CHECK(lakitu_tick(&lk, &in) == 1 &&
          lk.kind == LAKITU_KIND_LAP_FINAL);
    for (int i = 0; i < 400 && lk.state != LAKITU_OFF; i++)
        lakitu_tick(&lk, &in);
    CHECK(lk.state == LAKITU_OFF);
    /* mesma volta nao reanuncia */
    CHECK(lakitu_tick(&lk, &in) == 0);

    /* Resgate: aparece no frame 85 da espera, rosto de pesca,
     * fica no drop/pouso + 20f, depois sai e some (kart devolvido
     * a pista pelo respawn_drop do race.c no frame 121). */
    in.respawn_wait = 84;
    CHECK(lakitu_tick(&lk, &in) == 0);
    in.respawn_wait = 85;
    CHECK(lakitu_tick(&lk, &in) == 1 && lk.state == LAKITU_FOLLOW &&
          lk.face == 1 && lk.alpha == 31);
    for (int w = 86; w <= 121; w++) {
        in.respawn_wait = w;
        CHECK(lakitu_tick(&lk, &in) == 1 &&
              lk.state == LAKITU_FOLLOW);
    }
    in.respawn_wait = 0; in.respawn_landing = 1;
    for (int i = 0; i < 30; i++) lakitu_tick(&lk, &in);
    CHECK(lk.state == LAKITU_FOLLOW);
    in.respawn_landing = 0;
    for (int i = 0; i < LAKITU_FOLLOW_LINGER; i++)
        lakitu_tick(&lk, &in);
    CHECK(lk.state == LAKITU_FOLLOW);
    lakitu_tick(&lk, &in);
    CHECK(lk.state == LAKITU_LEAVE);
    for (int i = 0; i < 300 && lk.state != LAKITU_OFF; i++)
        lakitu_tick(&lk, &in);
    CHECK(lk.state == LAKITU_OFF);

    /* tempos de plaquinha por cilindrada (decompilacao) */
    CHECK(lakitu_lap_hold_frames(50) == 80);
    CHECK(lakitu_lap_hold_frames(100) == 60);
    CHECK(lakitu_lap_hold_frames(150) == 45);

    printf(fails ? "%d FALHAS\n" : "OK\n", fails);
    return fails != 0;
}
