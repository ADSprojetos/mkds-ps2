/* lakitu.c - see include/lakitu.h (front 18). */
#include <string.h>
#include "lakitu.h"

int lakitu_lap_hold_frames(int cc)
{
    return cc <= 50 ? 0x50 : cc <= 100 ? 0x3c : 0x2d;
}

void lakitu_reset(Lakitu *lk)
{
    memset(lk, 0, sizeof *lk);
    lk->state = LAKITU_OFF;
    lk->highest_lap = 1;
}

static void enter(Lakitu *lk, int state, int kind)
{
    lk->state = state;
    lk->kind = kind;
    lk->frame = 0;
    lk->face = kind == LAKITU_KIND_FOLLOW ? 1 : 0;
    if (state == LAKITU_FOLLOW) lk->alpha = 31; /* EnterJgFollowKart */
}

int lakitu_tick(Lakitu *lk, const LakituInput *in)
{
    /* Resgate interrompe qualquer estado (SetJgFollowKart no
     * frame 85 da espera); fica ate pousar + 20f e sai subindo. */
    if (in->respawn_wait >= LAKITU_RESPAWN_FOLLOW_FRAME &&
        lk->state != LAKITU_FOLLOW)
        enter(lk, LAKITU_FOLLOW, LAKITU_KIND_FOLLOW);
    if (lk->state == LAKITU_FOLLOW) {
        lk->frame++;
        if (in->respawn_wait > 0 || in->respawn_landing)
            lk->linger = LAKITU_FOLLOW_LINGER;
        else if (lk->linger > 0)
            lk->linger--;
        else
            enter(lk, LAKITU_LEAVE, LAKITU_KIND_NONE);
        lk->height = 0.0f;
        return lk->state != LAKITU_OFF;
    }

    /* Contagem: Lakitu ao lado da plaquinha (pedido do usuario;
     * no original ele nao esta na largada). Sai no GO+30f. */
    if (in->countdown > 0 && lk->state == LAKITU_OFF)
        enter(lk, LAKITU_START, LAKITU_KIND_START);
    if (lk->state == LAKITU_START) {
        lk->frame++;
        lk->height = 0.0f;
        if (in->countdown == 0) {
            if (++lk->linger > LAKITU_GO_LINGER)
                enter(lk, LAKITU_LEAVE, LAKITU_KIND_NONE);
        }
        if (lk->alpha < 31) lk->alpha++;
        return 1;
    }

    /* Lap new: goes down with a sign (UpdateJg: lap goes up). */
    if (lk->state == LAKITU_OFF && !in->finished &&
        in->laps_total > 1 && in->lap > lk->highest_lap &&
        in->lap <= in->laps_total) {
        lk->highest_lap = in->lap;
        lk->sign_lap = in->lap;
        enter(lk, LAKITU_ARRIVE,
              in->lap == in->laps_total ? LAKITU_KIND_LAP_FINAL
                                        : LAKITU_KIND_LAP_COUNT);
    }
    if (in->lap > lk->highest_lap && lk->state != LAKITU_OFF)
        lk->highest_lap = in->lap; /* not anuncia atrasado */

    switch (lk->state) {
    case LAKITU_ARRIVE: {
        lk->frame++;
        /* descida com ease-out (EnterJgArrive: passo ate -0x3000
         * fx12/frame desacelerando 0x19a; aqui curva equivalente
         * em 30f de +6 unid. ate a ancora) */
        float t = lk->frame / (float)LAKITU_ARRIVE_FRAMES;
        if (t > 1.0f) t = 1.0f;
        lk->height = 6.0f * (1.0f - t) * (1.0f - t);
        if (lk->frame >= LAKITU_ARRIVE_FRAMES) {
            int kind = lk->kind;
            enter(lk, LAKITU_LAP, kind);
            lk->height = 0.0f;
        }
        break;
    }
    case LAKITU_LAP:
        lk->frame++;
        lk->height = 0.0f;
        if (lk->frame > lakitu_lap_hold_frames(in->cc) ||
            in->respawn_wait > 0)
            enter(lk, LAKITU_LEAVE, LAKITU_KIND_NONE);
        break;
    case LAKITU_LEAVE:
        lk->frame++;
        /* goes up acelerando (UpdateJgLeave: +0x800 fx12/frame^2)
         * until exit of vista */
        lk->height += 0.06f + lk->frame * 0.012f;
        if (lk->height > 9.0f) {
            enter(lk, LAKITU_OFF, LAKITU_KIND_NONE);
            lk->alpha = 0;
            lk->height = 0.0f;
            return 0;
        }
        break;
    default:
        lk->alpha = 0;
        return 0;
    }
    if (lk->alpha < 31) lk->alpha++;
    return 1;
}
