/* race_host_test.c - fisica/bots/checkpoints com race.mk2r real.
 * Jogador dirigido por piloto automatico de teste (segue EPOI, usa
 * drift em curva) so p/ exercitar a fisica; bots usam a IA do jogo.
 * Uso: ./race_host_test race.mk2r [segundos]
 * gcc -Wall -Wextra -Itests/shim -Iinclude tests/race_host_test.c \
 *     src/race.c src/items.c src/fase6.c -lm -o /tmp/race_host_test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "race.h"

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

int main(int argc, char **argv)
{
    if (argc < 2) { printf("uso: %s race.mk2r [segundos]\n", argv[0]); return 2; }
    int seconds = argc > 2 ? atoi(argv[2]) : 240;
    long size; void *buf = read_file(argv[1], &size);
    if (!buf) { printf("sem arquivo %s\n", argv[1]); return 2; }
    RaceData rd;
    int rc = race_data_load(&rd, buf, (u32)size);
    printf("race.mk2r: rc=%d kcl=%d epoi=%d cpoi=%d obji=%d ktpj=%d params=%d ipoi=%d\n",
           rc, rd.tri_count, rd.epoi_count, rd.cpoi_count, rd.obji_count,
           rd.ktpj_count, rd.param_count, rd.ipoi_count);
    if (rc != 0) return 1;
    /* trailer GHO1 (fase 10D): presente em asset novo, ausente no
     * antigo (fallback). Quando presente, o slot de respawn de
     * cada CPOI tem que existir num KTPJ e os params crus tem que
     * bater com os truncados (cru>>4 == params). */
    {
        int slot_bad = 0, param_bad = 0;
        if (rd.cpoi_x && rd.ktpj_x)
            for (int i = 0; i < rd.cpoi_count; i++) {
                int found = 0;
                for (int j = 0; j < rd.ktpj_count; j++)
                    if (rd.ktpj_x[j].slot == rd.cpoi_x[i].respawn_slot)
                        found = 1;
                if (!found) slot_bad++;
            }
        if (rd.params_x && rd.params)
            for (int i = 0; i < rd.param_x_count &&
                            i < rd.param_count; i++)
                if ((rd.params_x[i].accel >> 4) != rd.params[i].accel ||
                    (rd.params_x[i].base_speed >> 4) !=
                        rd.params[i].base_speed)
                    param_bad++;
        printf("gho1: params_x=%d cpoi_x=%d ktpj_x=%d ktpc=%d "
               "obji_x=%d path=%d poit=%d slot_bad=%d param_bad=%d\n",
               rd.param_x_count, rd.cpoi_x ? rd.cpoi_count : 0,
               rd.ktpj_x ? rd.ktpj_count : 0, rd.ktpc_count,
               rd.obji_x ? rd.obji_count : 0, rd.path_count,
               rd.poit_count, slot_bad, param_bad);
        if (slot_bad || param_bad) return 1;
    }
    fx32 gy; int surf;
    int g = race_ground(&rd, rd.spawn[0], rd.spawn[2], rd.spawn[1], &gy, &surf);
    printf("spawn=(%.2f,%.2f,%.2f) yaw=%.0f chao=%d y=%.2f surf=%d\n",
           FXF(rd.spawn[0]), FXF(rd.spawn[1]), FXF(rd.spawn[2]),
           FXF(rd.spawn_yaw_deg), g, FXF(gy), surf);

    Race race;
    race_start(&race, &rd);
    int epoi_idx = 0, grounded = 0, frames = 0, drifts = 0, boosts = 0;
    float max_speed = 0;
    clock_t t0 = clock();
    for (int f = 0; f < seconds * 60; f++) {
        RaceKart *p = &race.karts[0];
        /* piloto de teste: mira o proximo EPOI, drift em curva fechada */
        for (int t = 0; t < rd.epoi_count; t++) {
            const RacePoint *pt = &rd.epoi[epoi_idx];
            float dx = FXF(pt->pos[0] - p->pos[0]);
            float dz = FXF(pt->pos[2] - p->pos[2]);
            if (sqrtf(dx*dx + dz*dz) > FXF(pt->radius) * 0.75f) break;
            epoi_idx = (epoi_idx + 1) % rd.epoi_count;
        }
        const RacePoint *pt = &rd.epoi[epoi_idx];
        float dx = FXF(pt->pos[0] - p->pos[0]);
        float dz = FXF(pt->pos[2] - p->pos[2]);
        float desired = atan2f(-dx, -dz);
        float diff = desired - FXF(p->yaw);
        while (diff > 3.14159f) diff -= 6.28318f;
        while (diff < -3.14159f) diff += 6.28318f;
        RaceInput2 in;
        memset(&in, 0, sizeof(in));
        float steer = diff * 3.0f;
        if (steer > 1) steer = 1;
        if (steer < -1) steer = -1;
        in.steer = FX(steer);
        in.accel = 1;
        in.drift = (fabsf(diff) > 0.45f && FXF(p->speed) > 0.30f);
        /* mini-turbo original: toques alternados fora/dentro a cada
         * 12 frames enquanto drifta (borda steer_pressed) */
        if (p->drifting && (f % 12) == 0)
            in.steer_pressed = (s8)(((f / 12) % 2) ? p->drift_dir
                                                    : -p->drift_dir);
        if (p->item) in.item_use = 1;
        int was_drift = p->drifting, was_boost = p->boost_timer;
        race_step(&race, &in);
        if (p->drifting && !was_drift) drifts++;
        if (p->boost_timer > was_boost) boosts++;
        if (race.countdown == 0) {
            frames++;
            if (!p->airborne) grounded++;
            if (FXF(p->speed) > max_speed) max_speed = FXF(p->speed);
        }
        if (race.player_finished) break;
    }
    double elapsed = (double)(clock() - t0) / CLOCKS_PER_SEC;
    RaceKart *p = &race.karts[0];
    printf("simulados %d frames de corrida (%.1f s de jogo) em %.3f s CPU "
           "(%.1f us/passo c/ 8 karts)\n", frames, frames / 60.0, elapsed,
           elapsed * 1e6 / (frames + 180));
    printf("jogador: volta=%d checkpoint=%d/%d posicao=%d terminou=%d "
           "tempo=%.2f s max_speed=%.3f unid/frame chao=%.1f%% "
           "drifts=%d boosts=%d pos=(%.1f,%.1f,%.1f)\n",
           p->lap, p->checkpoint, rd.cpoi_count, p->position,
           race.player_finished, race.player_finish_frame / 60.0,
           max_speed, frames ? 100.0 * grounded / frames : 0,
           drifts, boosts, FXF(p->pos[0]), FXF(p->pos[1]), FXF(p->pos[2]));
    for (int i = 1; i < RACE_KARTS; i++) {
        RaceKart *k = &race.karts[i];
        printf("bot %d: volta=%d checkpoint=%d posicao=%d terminou=%d "
               "speed=%.3f pos=(%.1f,%.1f,%.1f)\n", i, k->lap,
               k->checkpoint, k->position, k->finished, FXF(k->speed),
               FXF(k->pos[0]), FXF(k->pos[1]), FXF(k->pos[2]));
    }
    /* Cenarios de parede/borda (fase 3.2, feedback do Rhuan: "o
     * Mario cai pra fora da pista"): reto e volante todo p/ cada
     * lado por 60 s encostando nas barreiras e cortando a grama.
     * Ninguem pode cair do mundo (miny), sair longe dos EPOI nem
     * ficar preso sem velocidade. */
    int wall_ok = 1;
    {
        const char *names[3] = {"reto", "esquerda total", "direita total"};
        float steers[3] = {0.0f, 1.0f, -1.0f};
        for (int sc = 0; sc < 3; sc++) {
            Race r2; race_start(&r2, &rd); r2.countdown = 0;
            float miny = 1e9f, maxd = 0.0f; int coll = 0;
            for (int f = 0; f < 3600; f++) {
                RaceInput2 in; memset(&in, 0, sizeof(in));
                in.accel = 1; in.steer = FX(steers[sc]);
                race_step(&r2, &in);
                RaceKart *pk = &r2.karts[0];
                float y = FXF(pk->pos[1]);
                if (y < miny) miny = y;
                float best = 1e9f;
                for (int i = 0; i < rd.epoi_count; i++) {
                    float dx = FXF(rd.epoi[i].pos[0] - pk->pos[0]);
                    float dz = FXF(rd.epoi[i].pos[2] - pk->pos[2]);
                    float d = sqrtf(dx*dx + dz*dz);
                    if (d < best) best = d;
                }
                if (best > maxd) maxd = best;
                if (pk->events & RACE_EV_COLLISION) coll++;
            }
            RaceKart *pk = &r2.karts[0];
            printf("parede %-15s miny=%.1f maxdist_epoi=%.1f "
                   "colisoes=%d speed_final=%.3f pos=(%.1f,%.1f,%.1f)\n",
                   names[sc], miny, maxd, coll, FXF(pk->speed),
                   FXF(pk->pos[0]), FXF(pk->pos[1]), FXF(pk->pos[2]));
            if (miny < FXF(rd.spawn[1]) - 12.0f || maxd > 45.0f)
                wall_ok = 0;
        }
    }
    /* Fase 5: checkpoint por plano (cortar por fora do segmento nao
     * trava o progresso), progresso continuo e olho da camera. */
    int cp_ok = 1, cam_ok = 1;
    {
        Race r3; race_start(&r3, &rd); r3.countdown = 0;
        RaceKart *k = &r3.karts[0];
        /* Fase 19F anti-atalho: teleportar p/ depois do cp1,
         * fora do segmento, NAO avanca (antes avancava pelo
         * plano: atalho em curva U). Avanco so cruzando. */
        k->lap = 1; k->checkpoint = 1; k->cp_total = 27;
        const RaceCheckpoint *c1 = &rd.cpoi[1];
        k->pos[0] = (c1->x1 + c1->x2) / 2 + FX(30.0f);
        k->pos[2] = (c1->z1 + c1->z2) / 2 + FX(24.0f);
        fx32 gy2; int sf2;
        if (race_ground(&rd, k->pos[0], k->pos[2],
                        rd.spawn[1] + FX(40.0f), &gy2, &sf2))
            k->pos[1] = gy2;
        RaceInput2 in; memset(&in, 0, sizeof(in)); in.accel = 1;
        race_step(&r3, &in);
        printf("checkpoint anti-atalho: cp=%d (esperado 1)\n",
               k->checkpoint);
        if (k->checkpoint != 1) cp_ok = 0;
        float prog = race_kart_progress(&r3, k);
        printf("progresso=%.2f posicao=%d\n", prog, k->position);
        if (!(prog > 25.0f && prog < 28.0f)) cp_ok = 0;
        /* camera encostada na parede: olho encurta */
        float kp[3] = { FXF(rd.spawn[0]), FXF(rd.spawn[1]),
                        FXF(rd.spawn[2]) };
        float eye[3];
        float used = race_camera_eye(&rd, kp, 4.7124f, 11.0f, 5.0f, eye);
        printf("camera olho: dist usada=%.2f eye=(%.1f,%.1f,%.1f)\n",
               used, eye[0], eye[1], eye[2]);
        if (used <= 0.0f || used > 11.0f) cam_ok = 0;
    }
    /* Fase 8 frente C: staff ghost deterministico - attach aplica
     * identidade fisica do header, spawn TT e 3 cogumelos; teclas
     * alinhadas ao countdown (frame 0 = inicio da contagem, GO no
     * frame 180) geram boost de largada pelo rev, sem rubber-band.
     * Jogador segurando A a contagem inteira gira (swing). */
    int ghost_ok = 1;
    {
        static u8 gb[0x234 + 8];
        memset(gb, 0, sizeof(gb));
        memcpy(gb, "NKDG", 4);
        u32 w1 = 2u | (7u << 4) | (20u << 10); /* char2 kart7 curso20 */
        memcpy(gb + 4, &w1, 4);
        u32 pb = 4; memcpy(gb + 0x230, &pb, 4);
        gb[0x234] = 0; gb[0x235] = 73;   /* sem teclas ate 73 */
        gb[0x236] = 1; gb[0x237] = 255;  /* A segurado */
        Race r4; race_start(&r4, &rd);
        r4.active_karts = 2; r4.items_enabled = 0; r4.cc = 150;
        if (race_staff_ghost_attach(&r4, gb, sizeof(gb), 1) != 0)
            ghost_ok = 0;
        RaceKart *gk = &r4.karts[1];
        if (gk->param_row != 7 || gk->char_row != 2) ghost_ok = 0;
        if (gk->mushrooms != 3) ghost_ok = 0;
        /* fase 12: spawn TT com offset lateral original 0x800
         * mundo = 0,03125 unid. modelo (DS12_SPAWN) */
        {
            double dx = FXF(gk->pos[0] - rd.spawn[0]);
            double dz = FXF(gk->pos[2] - rd.spawn[2]);
            double d = dx * dx + dz * dz;
            if (d < 0.0009 || d > 0.0011) ghost_ok = 0; /* (0,03125 unid. modelo)^2 */
        }
        RaceInput2 in; memset(&in, 0, sizeof(in));
        int boost_at_go = 0;
        for (int f = 0; f < 200; f++) {
            race_step(&r4, &in);
            if (r4.countdown == 0 && r4.frame == 1)
                boost_at_go = gk->boost_timer;
        }
        printf("ghost sintetico: boost_go=%d speed=%.3f ai_limit=%d "
               "pos=(%.1f,%.1f)\n", boost_at_go, FXF(gk->speed),
               (int)gk->ai_limit, FXF(gk->pos[0]), FXF(gk->pos[2]));
        if (boost_at_go <= 0) ghost_ok = 0;      /* rev na janela */
        if (gk->speed <= 0) ghost_ok = 0;
        if (gk->ai_limit != 0) ghost_ok = 0;     /* sem rubber-band */
        if (gk->pos[0] <= rd.spawn[0]) ghost_ok = 0; /* andou p/ leste */
        /* jogador: A a contagem inteira = swing, sem boost fixo */
        Race r5; race_start(&r5, &rd);
        RaceInput2 in2; memset(&in2, 0, sizeof(in2)); in2.accel = 1;
        for (int f = 0; f < 185; f++) race_step(&r5, &in2);
        printf("rev jogador: swing=%d boost=%d\n",
               r5.karts[0].swing_timer, r5.karts[0].boost_timer);
        if (r5.karts[0].swing_timer <= 0) ghost_ok = 0;
        /* cogumelo TT do jogador por edge do item */
        Race r6; race_start(&r6, &rd);
        r6.items_enabled = 0; r6.countdown = 0;
        race_place_kart_at_spawn(&r6, 0);
        race_set_time_trial_mushrooms(&r6, 0, 3);
        RaceInput2 in3; memset(&in3, 0, sizeof(in3));
        in3.accel = 1; in3.item_use = 1;
        race_step(&r6, &in3);
        printf("cogumelo TT: restam=%d boost=%d\n",
               r6.karts[0].mushrooms, r6.karts[0].boost_timer);
        if (r6.karts[0].mushrooms != 2 ||
            r6.karts[0].boost_timer < 80) ghost_ok = 0;
    }
    /* Fase 9 frente A: contato original (bounce/deflexao) e
     * turnAngle nascendo do pulinho. */
    int contact_ok = 1;
    {
        Race r7; race_start(&r7, &rd); r7.countdown = 0;
        int saw_contact = 0, saw_bounce = 0, saw_deflect = 0;
        for (int f = 0; f < 3600; f++) {
            RaceInput2 in; memset(&in, 0, sizeof(in));
            in.accel = 1; in.steer = FX_ONE; /* encosta na barreira */
            race_step(&r7, &in);
            RaceKart *pk = &r7.karts[0];
            if (pk->was_contact) saw_contact = 1;
            if (pk->hit_vel[0] != 0 || pk->hit_vel[2] != 0)
                saw_bounce = 1;
            if (pk->heading_rate != 0) saw_deflect = 1;
        }
        printf("contato fase9: touch=%d bounce=%d deflect=%d\n",
               saw_contact, saw_bounce, saw_deflect);
        if (!saw_contact || !saw_bounce) contact_ok = 0;
        /* pulinho + drift: turnAngle nasce da mudanca de heading */
        Race r8; race_start(&r8, &rd); r8.countdown = 0;
        race_place_kart_at_spawn(&r8, 0);
        r8.karts[0].speed = FX(0.45f);
        r8.karts[0].vel_len = FX(0.45f);
        fx32 max_turn_angle = 0;
        for (int f = 0; f < 120; f++) {
            RaceInput2 in; memset(&in, 0, sizeof(in));
            in.accel = 1; in.steer = FX_ONE; in.drift = 1;
            race_step(&r8, &in);
            if (r8.karts[0].drifting &&
                r8.karts[0].turn_angle > max_turn_angle)
                max_turn_angle = r8.karts[0].turn_angle;
        }
        printf("drift fase9: drifting=%d turn_angle_max=%.3f\n",
               r8.karts[0].drifting, FXF(max_turn_angle));
        if (max_turn_angle < FX(0.3f)) contact_ok = 0;
    }
    int ok = g && p->lap >= 2 && frames > 0 && wall_ok && cp_ok &&
             cam_ok && ghost_ok && contact_ok;
    printf("RESULTADO: %s\n", ok ? "OK (jogador avancou voltas)" : "FALHOU");
    return ok ? 0 : 1;
}
