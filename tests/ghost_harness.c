/* ghost_harness.c - medicao dos 32 staff ghosts (fase 9 frente A).
 * Roda cada ghost da ROM do usuario (assets gerados) na sua pista
 * (course_id do header -> tracks/tNN.mk2r) com a fisica do race.c
 * e reporta: terminou?, frame de chegada vs frames gravados,
 * distancia percorrida, checkpoints, drifts, boosts, colisoes,
 * respawns (teleporte >2 unid/frame), frames offroad/no ar.
 * Uso: ./ghost_harness <assets_dir>
 * gcc -O2 -Wall -Wextra -Itests/shim -Iinclude tests/ghost_harness.c \
 *     src/race.c src/items.c src/fase6.c -lm -o /tmp/ghost_harness */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "race.h"
#include "fase6.h"

static void *read_file(const char *path, long *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *size = ftell(f); fseek(f, 0, SEEK_SET);
    void *buf = malloc(*size ? *size : 1);
    if (fread(buf, 1, *size, f) != (size_t)*size) { fclose(f); return NULL; }
    fclose(f);
    return buf;
}

int main(int argc, char **argv)
{
    if (argc < 2) { printf("uso: %s <assets_dir>\n", argv[0]); return 2; }
    const char *assets = argv[1];
    /* carrega as 32 pistas e indexa por course_id */
    static RaceData tracks[32];
    static void *track_buf[32];
    static int track_of_course[64];
    for (int i = 0; i < 64; i++) track_of_course[i] = -1;
    for (int t = 0; t < 32; t++) {
        char path[512];
        snprintf(path, sizeof(path), "%s/tracks/t%02d.mk2r", assets, t);
        long sz; track_buf[t] = read_file(path, &sz);
        if (!track_buf[t] || race_data_load(&tracks[t], track_buf[t],
                                            (u32)sz) != 0) {
            printf("falha pista t%02d\n", t); return 1;
        }
        if (tracks[t].course_id >= 0 && tracks[t].course_id < 64)
            track_of_course[tracks[t].course_id] = t;
    }
    long tot_dist = 0, tot_cp = 0, tot_drift = 0, tot_boost = 0;
    /* fase 10: somas auxiliares p/ diagnosticar experimentos
     * (colisoes, respawns detectados, frames offroad/no ar). */
    long tot_coll = 0, tot_resp = 0, tot_off = 0, tot_air = 0;
    int finished = 0;
    printf("%-6s %-4s %-4s %6s %6s %7s %5s %5s %5s %5s %5s %5s %s\n",
           "ghost", "trk", "lap", "frames", "finish", "dist",
           "cp", "drift", "boost", "coll", "resp", "offr", "air");
    for (int gi = 0; gi < 32; gi++) {
        char path[512];
        snprintf(path, sizeof(path), "%s/ghosts/ghost_%03d.bin",
                 assets, gi);
        long gsz; void *gbuf = read_file(path, &gsz);
        F6StaffGhostInfo info;
        if (!gbuf || f6_staff_ghost_parse(gbuf, (u32)gsz, &info) != 0) {
            printf("ghost %d invalido\n", gi); continue;
        }
        int t = (info.course_id < 64) ? track_of_course[info.course_id]
                                      : -1;
        if (t < 0) { printf("ghost %d course %d sem pista\n", gi,
                            info.course_id); continue; }
        RaceData *rd = &tracks[t];
        Race race;
        race_start(&race, rd);
        race.active_karts = 2;
        race.items_enabled = 0;
        race.cc = 150;
        race.laps = (info.course_id == 9) ? 5 : 3; /* Baby Park */
        if (race_staff_ghost_attach(&race, gbuf, (u32)gsz, 1) != 0) {
            printf("ghost %d attach falhou\n", gi); continue;
        }
        RaceKart *k = &race.karts[1];
        RaceInput2 in; memset(&in, 0, sizeof(in));
        double dist = 0;
        int drifts = 0, boosts = 0, colls = 0, resp = 0;
        int offroad = 0, air = 0, was_drift = 0, was_boost = 0;
        float px = FXF(k->pos[0]), pz = FXF(k->pos[2]);
        int max_frames = (int)info.total_frames + 900;
        for (int f = 0; f < max_frames; f++) {
            race_step(&race, &in);
            float x = FXF(k->pos[0]), z = FXF(k->pos[2]);
            float dx = x - px, dz = z - pz;
            float d = sqrtf(dx * dx + dz * dz);
            if (race.countdown == 0) {
                if (d > 2.0f) resp++;
                else dist += d;
                if (k->drifting && !was_drift) drifts++;
                if (k->boost_timer > 0 && !was_boost) boosts++;
                if (k->events & RACE_EV_COLLISION) colls++;
                if (!k->airborne && k->surface_group >= 2 &&
                    k->surface_group <= 7) offroad++;
                if (k->airborne) air++;
            }
            was_drift = k->drifting;
            was_boost = k->boost_timer > 0;
            px = x; pz = z;
            if (argc > 2 && gi == atoi(argv[2]) &&
                f % (argc > 3 ? atoi(argv[3]) : 60) == 0 && f < 1200)
                printf("  f=%d pos=(%.1f,%.1f,%.1f) yaw=%.2f speed=%.3f "
                       "lap=%d cp=%d drift=%d boost=%d surf=%d air=%d "
                       "vlen=%.3f lim=%.3f gf=%.2f sf=%.2f hf=%.2f "
                       "contact=%d kind=%d ckind=%d cn=(%.2f,%.2f,%.2f) eased=(%.2f,%.2f,%.2f) "
                       "vel=(%.3f,%.3f,%.3f) hop=%d/%d airf=%d armed=%d\n",
                       f, FXF(k->pos[0]), FXF(k->pos[1]), FXF(k->pos[2]),
                       FXF(k->yaw), FXF(k->speed), k->lap, k->checkpoint,
                       k->drifting, k->boost_timer, k->surface_group,
                       k->airborne, FXF(k->vel_len),
                       FXF(k->speed_limit), FXF(k->ground_factor),
                       FXF(k->surf_factor_state), FXF(k->hit_factor),
                       k->was_contact, k->surface_kind, k->contact_kind,
                       FXF(k->contact_normal[0]), FXF(k->contact_normal[1]),
                       FXF(k->contact_normal[2]),
                       FXF(k->eased_fwd[0]), FXF(k->eased_fwd[1]),
                       FXF(k->eased_fwd[2]), FXF(k->vel[0]),
                       FXF(k->vel[1]), FXF(k->vel[2]), k->hopping, k->hop_dir,
                       k->air_frames, k->drift_armed);
            if (k->finished) break;
        }
        int cp = k->lap * rd->cpoi_count + k->checkpoint;
        printf("  lap_ms gravado: %d %d %d total %d\n", info.lap_ms[0], info.lap_ms[1], info.lap_ms[2], info.total_ms);
        if (k->finished) finished++;
        tot_dist += (long)dist; tot_cp += cp;
        tot_drift += drifts; tot_boost += boosts;
        tot_coll += colls; tot_resp += resp;
        tot_off += offroad; tot_air += air;
        printf("g%03d   t%02d  %d/%d %6u %6d %7.0f %5d %5d %5d %5d "
               "%5d %5d %d\n",
               gi, t, k->lap, race.laps, info.total_frames,
               k->finished ? (int)k->finish_frame : -1, dist, cp,
               drifts, boosts, colls, resp, offroad, air);
        free(gbuf);
    }
    printf("TOTAL: terminam %d/32 dist=%ld cp=%ld drifts=%ld "
           "boosts=%ld coll=%ld resp=%ld offroad=%ld air=%ld\n",
           finished, tot_dist, tot_cp, tot_drift, tot_boost,
           tot_coll, tot_resp, tot_off, tot_air);
    return 0;
}
