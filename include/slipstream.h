/* slipstream.h - vacuo/drafting ("ahead effect") do original
 * (frente 7, 2026-12-22). Nucleo puro (sem Race/RaceKart) p/
 * teste host deterministico; src/race.c monta os SlipKart a
 * partir dos RaceKart, chama 1x/frame apos a fisica de todos
 * (original: UpdateKartAheadEffect no fim do
 * AdvanceKartByVelocity, depois da colisao kart-kart) e o fator
 * entra no goal do limite em kart_physics do frame seguinte.
 *
 * Constantes da decompilacao (fontes/mkds-main):
 *  - Checagem escalonada: kart i so checa quando
 *    i == frames % 8 (kart_drift.c UpdateKartAheadEffect), ou
 *    seja 1 checagem a cada 8 frames por kart.
 *  - So acumula sem killer (bullet) e sem ahead-boost ativo,
 *    estado normal, velocidade propria > 0x4000 e do outro
 *    >= 0x2000 (fx12 mundo; modelo = mundo>>4, entao 0,25 e
 *    0,125 unid. de modelo/frame).
 *  - Cone: dot(frente_do_outro, outro - eu) > dist * 0xe7f/0x1000
 *    (0,905 => ~25 graus). E a frente DO OUTRO, literal do
 *    original: vale estar atras de quem vai na mesma direcao.
 *  - Alcance da acumulacao: no original nao ha distancia
 *    explicita; quem limita e o broadphase de slots (slot
 *    principal raio mRadius+0xd000 mundo = ~3,75 modelo; slot
 *    secundario do outro, centro 4*mRadius atras dele, raio
 *    8*mRadius = ~4 modelo; AABB em XZ). Aqui aproxima por
 *    circulo de 7,75 modelo centro-a-centro (desvio anotado:
 *    caixa vira circulo, sem o deslocamento do centro).
 *  - Boost: contagem > 15 checagens (16a checagem; ~128 frames
 *    = ~2,1 s no minimo, nao ~4 s) E distancia < 0x3c000 mundo
 *    = 3,75 modelo. Se estiver longe, a contagem continua
 *    subindo e o boost dispara assim que entrar nos 3,75.
 *  - Acumulando: mAheadSpeedLimitFactor += 7/frame ate 6/5
 *    (1,20) -- o limite sobe aos poucos enquanto segue atras.
 *  - Boost (StartKartAheadBoost): fator = 0x14cd (1,30) fixo
 *    ate mAheadBoostFrames > 180 (~3 s), depois volta a 1.
 *    Nao e boost_timer: nao da aceleracao extra, so teto de
 *    velocidade maior (goal = base x superficie x chao x fator).
 *  - Sair do cone (checagem sem ninguem a frente): contagem
 *    zera, acumulacao para e o fator volta a 1 (se nao estiver
 *    em boost). Vale p/ jogador e bots (original so exclui
 *    peer Wi-Fi; aqui o staff ghost fica fora p/ nao quebrar a
 *    reproducao gravada, e quem esta de boo/respawn nao serve
 *    de "wind wall", como o teresa/parked do original).
 *  - Visual original: efeito 0x80 so no kart selecionado
 *    (jogador) enquanto acumula; 0x7f durante o boost se perto
 *    do rank do jogador. Som: 0xa4 nos outros karts ao
 *    disparar e pedido 0xa3/frame no jogador durante o boost --
 *    nenhuma das duas amostras existe nos assets atuais, entao
 *    esta frente nao toca som (ver relatorio).
 */
#ifndef MKDS_SLIPSTREAM_H
#define MKDS_SLIPSTREAM_H

#include <math.h>

#define SLIP_MAX_KARTS 8
#define SLIP_CHECK_PERIOD 8       /* frames between checagens/kart */
#define SLIP_BOOST_MIN_COUNT 15   /* dispara with countdown > 15 */
#define SLIP_BOOST_FRAMES 180     /* ends with frames > 180 */
#define SLIP_FACTOR_ONE 4096      /* fx12 */
#define SLIP_FACTOR_BUILD_MAX 4915 /* 6/5 in fx12 (1,20) */
#define SLIP_FACTOR_BUILD_STEP 7  /* +7 fx12/frame acumulando */
#define SLIP_FACTOR_BOOST 0x14cd  /* 1,30 */
#define SLIP_MIN_SPEED_X 0x4000   /* own > this (fx12 world) */
#define SLIP_OTHER_MIN_SPEED_X 0x2000 /* other >= this */
#define SLIP_CONE_COS 0.9050f     /* 0xe7f/0x1000 */
#define SLIP_BUILD_RANGE 7.75f    /* model (broadphase aprox.) */
#define SLIP_BOOST_RANGE 3.75f    /* model (0x3c000 world) */

/* State by kart (vive no RaceKart; memset 0 = fator 1). */
typedef struct {
    int count;        /* mAheadCount: checagens seguidas no cone */
    int building;     /* KART_EFFECT_AHEAD_BUILD_UP */
    int boost_frames; /* mAheadBoostFrames; >0 = boost active */
    int factor;       /* mAheadSpeedLimitFactor fx12; 0 = 1,0 */
} SlipState;

/* Entry by kart, montada by the race.c (model, float). */
typedef struct {
    float x, y, z;
    float fwd_x, fwd_z; /* front unitaria XZ (turned forward) */
    int vel_len_x;      /* mVelocityLength fx12 world */
    int active;         /* participa of the race */
    int no_build;       /* killer/ghost: nem checa (original) */
    int bad_state;      /* spin/respawn/cannon/fim: reseta */
    int bad_other;      /* boo/respawn/fim: not serve of target */
} SlipKart;

static inline int slip_factor(const SlipState *s)
{
    return s->factor > 0 ? s->factor : SLIP_FACTOR_ONE;
}

static inline void slip_reset(SlipState *s)
{
    s->count = 0;
    s->building = 0;
    s->boost_frames = 0;
    s->factor = SLIP_FACTOR_ONE;
}

/* Um frame de logica p/ todos os karts. frame = race.frame
 * (1..; a checagem do kart i cai em frame % 8 == i % 8). */
static inline void slipstream_step(SlipState *states, const SlipKart *karts,
                            int n, unsigned frame)
{
    if (n > SLIP_MAX_KARTS) n = SLIP_MAX_KARTS;
    for (int i = 0; i < n; i++) {
        SlipState *s = &states[i];
        const SlipKart *k = &karts[i];
        if (s->factor <= 0) s->factor = SLIP_FACTOR_ONE;
        if (!k->active || k->bad_state) {
            /* Respawn/spin/cannon/fim: original limpa o efeito
             * no reset do kart; aqui limpa na hora (seguro). */
            if (s->count || s->building || s->boost_frames)
                slip_reset(s);
            continue;
        }
        /* Boost in andamento: account frames e expira (>180). */
        if (s->boost_frames > 0) {
            s->boost_frames++;
            if (s->boost_frames > SLIP_BOOST_FRAMES + 1) {
                s->boost_frames = 0;
                s->factor = SLIP_FACTOR_ONE;
            }
            continue; /* without check durante o boost */
        }
        /* Acumulando: limit goes up +7/frame until 1,20. */
        if (s->building) {
            s->factor += SLIP_FACTOR_BUILD_STEP;
            if (s->factor > SLIP_FACTOR_BUILD_MAX)
                s->factor = SLIP_FACTOR_BUILD_MAX;
        }
        if (k->no_build) continue; /* killer/ghost: nem checa */
        if ((int)(frame % SLIP_CHECK_PERIOD) != i % SLIP_CHECK_PERIOD)
            continue;
        int found = 0;
        float found_dist = 0.0f;
        if (k->vel_len_x > SLIP_MIN_SPEED_X) {
            for (int j = 0; j < n; j++) {
                if (j == i) continue;
                const SlipKart *o = &karts[j];
                if (!o->active || o->bad_other) continue;
                if (o->vel_len_x < SLIP_OTHER_MIN_SPEED_X) continue;
                float dx = o->x - k->x;
                float dy = o->y - k->y;
                float dz = o->z - k->z;
                if (dy > 3.0f || dy < -3.0f) continue;
                float dist2 = dx * dx + dz * dz;
                if (dist2 >= SLIP_BUILD_RANGE * SLIP_BUILD_RANGE ||
                    dist2 < 0.0001f)
                    continue;
                float dist = sqrtf(dist2);
                float fl = sqrtf(o->fwd_x * o->fwd_x +
                                 o->fwd_z * o->fwd_z);
                if (fl < 0.001f) continue;
                float dot = (o->fwd_x * dx + o->fwd_z * dz) / fl;
                if (dot > dist * SLIP_CONE_COS) {
                    found = 1;
                    found_dist = dist;
                    break;
                }
            }
        }
        if (found) {
            s->building = 1;
            s->count++;
            if (s->count > SLIP_BOOST_MIN_COUNT &&
                found_dist < SLIP_BOOST_RANGE) {
                /* StartKartAheadBoost */
                s->count = 0;
                s->building = 0;
                s->boost_frames = 1;
                s->factor = SLIP_FACTOR_BOOST;
            }
        } else {
            s->count = 0;
            s->building = 0;
            s->factor = SLIP_FACTOR_ONE;
        }
    }
}

#endif
