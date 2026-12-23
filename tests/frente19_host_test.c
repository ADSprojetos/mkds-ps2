/* frente19_host_test.c - voltas dos bots / fim de corrida.
 * Uso: ./frente19_host_test assets/tracks/t00.mk2r
 * gcc -Wall -Wextra -Itests/shim -Iinclude \
 *     tests/frente19_host_test.c src/race.c src/items.c \
 *     src/fase6.c src/lakitu.c -lm -o frente19_host_test
 * A: jogador parado, bots reais completam 3 voltas: corrida
 *    encerra/classifica sem o jogador (DNF 8o, bots 1..7 por
 *    finish_frame). B: timeout apos o 1o. C: teto absoluto sem
 *    ninguem terminar. D: VS Win Count (1o encerra). E: regra
 *    NONE (TT/Battle/missao) nao encerra nem DNF. F: jogador
 *    terminando nao vira DNF nem encerra cedo (volta da
 *    vitoria do main intocada). G: rank usa progresso de todos. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "race.h"

static int fails;
#define CHECK(cond, ...) do { \
    if (!(cond)) { printf("FALHA %s:%d: ", __FILE__, __LINE__); \
        printf(__VA_ARGS__); printf("\n"); fails++; } \
} while (0)

static void *read_file(const char *path, long *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *size = ftell(f); fseek(f, 0, SEEK_SET);
    void *buf = malloc(*size);
    if (fread(buf, 1, *size, f) != (size_t)*size) { fclose(f); return NULL; }
    fclose(f);
    return buf;
}

static void step_n(Race *race, int n)
{
    RaceInput2 in;
    memset(&in, 0, sizeof(in)); /* jogador parado */
    for (int i = 0; i < n; i++) race_step(race, &in);
}

int main(int argc, char **argv)
{
    if (argc < 2) { printf("uso: %s t00.mk2r\n", argv[0]); return 2; }
    long size; void *buf = read_file(argv[1], &size);
    if (!buf) { printf("sem arquivo %s\n", argv[1]); return 2; }
    RaceData rd;
    if (race_data_load(&rd, buf, (u32)size) != 0) {
        printf("race_data_load falhou\n"); return 1;
    }

    /* A: bots reais, jogador parado */
    {
        Race race; race_start(&race, &rd);
        race.ai_is_gp = 1;
        int frames = 0;
        while (!race.race_over && frames < 400 * 60) {
            step_n(&race, 1); frames++;
        }
        int bots_fin = 0;
        for (int i = 1; i < 8; i++) if (race.karts[i].finished) bots_fin++;
        printf("A: over=%d frame=%u (%.1fs) bots_fin=%d jogador "
               "dnf=%d pos=%d est=%u first=%u\n",
               race.race_over, race.race_over_frame,
               race.race_over_frame / 60.0, bots_fin,
               race.karts[0].dnf, race.karts[0].position,
               race.karts[0].dnf_est_frame, race.first_finish_frame);
        CHECK(race.race_over, "corrida nao encerrou sem jogador");
        CHECK(bots_fin == 7, "bots terminados=%d != 7", bots_fin);
        CHECK(!race.player_finished && race.karts[0].dnf,
              "jogador devia ser DNF");
        CHECK(race.karts[0].position == 8, "jogador pos=%d != 8",
              race.karts[0].position);
        /* posicoes 1..7 = ordem de finish_frame dos bots */
        for (int i = 1; i < 8; i++) {
            RaceKart *k = &race.karts[i];
            CHECK(k->lap > race.laps, "bot %d lap=%d", i, k->lap);
            CHECK(k->position >= 1 && k->position <= 7,
                  "bot %d pos=%d", i, k->position);
            for (int j = 1; j < 8; j++)
                if (race.karts[j].finish_frame < k->finish_frame)
                    CHECK(race.karts[j].position < k->position,
                          "ordem chegada x posicao %d/%d", i, j);
        }
        /* encerrou ao resolver (ultimo bot), nao por timeout */
        u32 last = 0;
        for (int i = 1; i < 8; i++)
            if (race.karts[i].finish_frame > last)
                last = race.karts[i].finish_frame;
        CHECK(race.race_over_frame == last,
              "over=%u ultimo bot=%u", race.race_over_frame, last);
        CHECK(race.karts[0].dnf_est_frame == RACE_DNF_CAP_FRAMES,
              "DNF sem progresso devia ser teto 100min: %u",
              race.karts[0].dnf_est_frame);
        /* classificacao congelada: mais passos nao mudam pos/DNF */
        int pos0 = race.karts[0].position;
        step_n(&race, 300);
        CHECK(race.karts[0].position == pos0 && race.karts[0].dnf &&
              !race.karts[0].finished, "classificacao nao congelou");
    }

    /* B: timeout 180 s apos o 1o (campo travado) */
    {
        Race race; race_start(&race, &rd);
        race.ai_is_gp = 1; race.countdown = 0;
        race.karts[1].finished = 1; race.karts[1].finish_frame = 6000;
        race.karts[1].finish_cp_total = 80; race.karts[1].lap = 4;
        race.karts[0].lap = 2; race.karts[0].cp_total = 40;
        race.frame = 6000 + RACE_END_AFTER_FIRST_FRAMES - 2;
        step_n(&race, 1);
        CHECK(!race.race_over, "encerrou antes da graca");
        step_n(&race, 2);
        printf("B: over=%d frame=%u jogador dnf=%d est=%u\n",
               race.race_over, race.race_over_frame,
               race.karts[0].dnf, race.karts[0].dnf_est_frame);
        CHECK(race.race_over && race.karts[0].dnf,
              "timeout pos-1o nao encerrou/DNF");
        /* GP: est = decorrido * 80/40 = 2x decorrido */
        CHECK(race.karts[0].dnf_est_frame >=
              2 * race.race_over_frame - 4 &&
              race.karts[0].dnf_est_frame <=
              2 * race.race_over_frame + 4,
              "est GP=%u over=%u", race.karts[0].dnf_est_frame,
              race.race_over_frame);
        CHECK(race_gp_score(&race, 2) < 1000,
              "score GP de DNF inflado: %d", race_gp_score(&race, 2));
    }

    /* C: teto absoluto, ninguem terminou (ex.: t15 travado) */
    {
        Race race; race_start(&race, &rd);
        race.countdown = 0;
        race.frame = RACE_END_ABSOLUTE_FRAMES - 1;
        step_n(&race, 2);
        printf("C: over=%d frame=%u dnf0=%d\n", race.race_over,
               race.race_over_frame, race.karts[0].dnf);
        CHECK(race.race_over && race.karts[0].dnf,
              "teto absoluto nao encerrou");
    }

    /* D: VS Win Count: 1o a terminar encerra, resto DNF */
    {
        Race race; race_start(&race, &rd);
        race.countdown = 0; race.end_rule = RACE_END_WINNER;
        race.ai_is_gp = 0; /* VS */
        race.karts[3].finished = 1; race.karts[3].finish_frame = 5000;
        race.karts[3].finish_cp_total = 80; race.karts[3].lap = 4;
        race.frame = 5000;
        step_n(&race, 1);
        printf("D: over=%d dnf0=%d est0=%u\n", race.race_over,
               race.karts[0].dnf, race.karts[0].dnf_est_frame);
        CHECK(race.race_over && race.karts[0].dnf,
              "Win Count nao encerrou no 1o");
        /* VS (ai_is_gp=0): est = decorrido, como o original */
        CHECK(race.karts[0].dnf_est_frame == race.race_over_frame,
              "est VS=%u over=%u", race.karts[0].dnf_est_frame,
              race.race_over_frame);
    }

    /* E: NONE (TT/Battle/missao) nunca encerra por aqui */
    {
        Race race; race_start(&race, &rd);
        race.countdown = 0; race.end_rule = RACE_END_NONE;
        for (int i = 1; i < 8; i++) {
            race.karts[i].finished = 1;
            race.karts[i].finish_frame = 1000 + i;
        }
        race.frame = RACE_END_ABSOLUTE_FRAMES + 6000;
        step_n(&race, 5);
        CHECK(!race.race_over && !race.karts[0].dnf,
              "NONE encerrou/DNF indevido");
    }

    /* F: jogador terminou: sem DNF, sem encerrar cedo */
    {
        Race race; race_start(&race, &rd);
        race.countdown = 0;
        race.karts[0].finished = 1; race.karts[0].finish_frame = 5000;
        race.karts[0].lap = 4; race.frame = 5000;
        step_n(&race, 1);
        CHECK(race.player_finished && !race.karts[0].dnf &&
              !race.race_over,
              "jogador terminado: pf=%d dnf=%d over=%d",
              race.player_finished, race.karts[0].dnf, race.race_over);
    }

    /* G: rank pelo progresso de todos (lap/cp_total) */
    {
        Race race; race_start(&race, &rd);
        race.countdown = 0;
        for (int i = 0; i < 8; i++) {
            race.karts[i].lap = 1 + (7 - i) / 4;
            race.karts[i].cp_total = (7 - i) * 10;
        }
        step_n(&race, 1);
        for (int i = 0; i < 8; i++)
            CHECK(race.karts[i].position == i + 1,
                  "rank kart %d pos=%d esperado %d", i,
                  race.karts[i].position, i + 1);
    }

    race_data_free(&rd); free(buf);
    printf(fails ? "frente19: %d FALHAS\n" : "frente19: TUDO OK\n",
           fails);
    return fails ? 1 : 0;
}
