/* lakitu.h - Lakitu (Jugem, "jg" na decompilacao) + rev/rocket
 * start da largada (frente 18, 2026-12-22).
 *
 * Modulo puro (sem gsKit/malloc/asset): maquina de estados do
 * Lakitu espelhando src/Main/MapObjects/jg.c + attractor.c da
 * decompilacao (mkds-main) e a aritmetica do rev de largada de
 * AdvanceKartRaceStartBoost (kart_contact.c), que antes vivia
 * estatica no race.c. O main.c so posiciona/desenha o modelo
 * (assets/lakitu.mk2m: jg_main+jg_cloud+lap_final+lap_count do
 * Race.carc/Race_us.carc, ver tools/extractor/converter.py
 * convert_lakitu); a fisica nao muda.
 *
 * Original (evidencia na decompilacao):
 *  - Lakitu so acompanha o kart do jogador (gJgKart = entry).
 *  - Resgate: AdvanceKartRespawnWait chama SetJgFollowKart no
 *    frame 85 da espera (KART_RESPAWN_FOLLOW_KART_FRAME), o drop
 *    no slot acontece apos o frame 120 (KART_RESPAWN_END_FRAME)
 *    e, ao fim do sink do pouso, SetJgFollowKartCountdown arma
 *    0x14=20 frames antes de ele sair (JG_STATE_LEAVE, subindo).
 *    Rosto 1 do jg_main.nsbtp = pescando (mFrameIndex=1 no
 *    EnterJgFollowKart); rosto 2 = bandeira de chegada.
 *  - Volta: ao cruzar p/ uma volta nova (gJgHighestLap sobe),
 *    JG_STATE_ARRIVE desce de cima (~30f), JG_STATE_LAP segura a
 *    plaquinha gJgLapFrameCount frames (50cc=0x50, 100cc=0x3c,
 *    150cc=0x2d) e JG_STATE_LEAVE sobe e some. Ultima volta usa
 *    lap_final.nsbmd; as outras, lap_count.nsbmd (rosto
 *    volta-2 no NSBTP). Alpha sobe 0..31 enquanto visivel.
 *  - Largada: no original NAO ha Lakitu na contagem (so as
 *    plaquinhas count/start flutuando). Ele aparece aqui a
 *    pedido do usuario (2026-12-22), ao lado da plaquinha, e
 *    sai subindo nos 30f do GO (mesma duracao do start.nsbmd).
 *  - Rocket start: decisao no frame 175 da sequencia (3/2/1 em
 *    0/60/120, GO em 180; race_start_sequence.c). rev fx12 sobe
 *    segurando A (passo 0x52 caindo p/ 8) e decai x0xf5c sem A.
 *    No frame 175, com A segurado: rev>0xf34 = heading swing de
 *    120f (segurou cedo demais, kart balanca sem boost);
 *    rev>0xd9a = boost por faixa (<0xe14:8f, <0xe7b:15f,
 *    <0xecd:30f, <0xf0a:50f, senao 100f --
 *    gKartRaceStartBoostFrameCounts). Sem A no 175 ou rev baixo
 *    = largada normal. Janela (simulada no teste de host):
 *    segurar a partir do frame 72-74 = perfeito (100f), 75-78
 *    50f, 79-84 30f, 85-90 15f, 91-97 8f; <=71 swing, >=98
 *    normal. Ou seja ~0,2-0,6 s depois que o 2 APARECE (frame
 *    60) -- segurar quando o 2 some (frame 120) ja e' tarde. */
#ifndef LAKITU_H
#define LAKITU_H

/* ---- rev/rocket start (fx12, 0..0x1000) ---- */
#define LAKITU_REV_SWING_MIN 0xf34  /* above: swing (early other) */
#define LAKITU_REV_BOOST_MIN 0xd9a  /* above: boost */
#define LAKITU_SWING_FRAMES 120     /* KART_RACE_START_HEADING_SWING_FRAMES */
#define LAKITU_DECIDE_FRAME 175     /* frame of the sequence of the decisao */
#define LAKITU_GO_FRAME 180

enum {
    LAKITU_START_NONE = 0,  /* start normal */
    LAKITU_START_BOOST,     /* rocket start (tier 1..5) */
    LAKITU_START_SWING      /* segurou early other: balanca 120f */
};

/* Um frame de rev (AdvanceKartRaceStartBoost, parte do nivel).
 * Inline no header: race.c nao ganha dependencia de link nova
 * (os testes de host que linkam race.c seguem iguais). */
static inline int lakitu_rev_step(int rev, int accel)
{
    if (accel) {
        int step = rev < 0 ? 0x52
                 : rev > 0x1000 ? 8
                 : 0x52 - (int)(((long long)74 * rev) >> 12);
        rev += step;
        if (rev > 0x1000) rev = 0x1000;
    } else {
        rev = (int)(((long long)rev * 0xf5c) >> 12);
    }
    return rev;
}

/* Decisao do frame 175. Retorna LAKITU_START_*; em BOOST preenche
 * tier (1..5) e boost_frames (8/15/30/50/100) se nao-NULL. */
static inline int lakitu_rev_decide(int rev, int accel, int *tier,
                                    int *boost_frames)
{
    static const int frames[5] = {8, 15, 30, 50, 100};
    if (tier) *tier = 0;
    if (boost_frames) *boost_frames = 0;
    if (!accel) return LAKITU_START_NONE;
    if (rev > LAKITU_REV_SWING_MIN) return LAKITU_START_SWING;
    if (rev > LAKITU_REV_BOOST_MIN) {
        int t = rev < 0xe14 ? 1 : rev < 0xe7b ? 2
              : rev < 0xecd ? 3 : rev < 0xf0a ? 4 : 5;
        if (tier) *tier = t;
        if (boost_frames) *boost_frames = frames[t - 1];
        return LAKITU_START_BOOST;
    }
    return LAKITU_START_NONE;
}

/* ---- maquina of states do Lakitu ---- */
enum {
    LAKITU_OFF = 0,
    LAKITU_START,   /* countdown 3-2-1-GO (request do user) */
    LAKITU_ARRIVE,  /* descendo with a sign of lap */
    LAKITU_LAP,     /* segurando a sign */
    LAKITU_FOLLOW,  /* resgate: pescando about o kart */
    LAKITU_LEAVE    /* uploading e sumindo */
};
enum {
    LAKITU_KIND_NONE = 0,
    LAKITU_KIND_LAP_COUNT,  /* sign lap_count (lap 2/3/4) */
    LAKITU_KIND_LAP_FINAL,  /* sign lap_final (last lap) */
    LAKITU_KIND_FOLLOW,     /* vara of pescar (rosto 1) */
    LAKITU_KIND_START       /* countdown (rosto 0, without sign) */
};

#define LAKITU_RESPAWN_FOLLOW_FRAME 85  /* KART_RESPAWN_FOLLOW_KART_FRAME */
#define LAKITU_FOLLOW_LINGER 20         /* SetJgFollowKartCountdown 0x14 */
#define LAKITU_ARRIVE_FRAMES 30         /* falling do EnterJgArrive */
#define LAKITU_GO_LINGER 30             /* duracao do start.nsbmd */

typedef struct {
    int countdown;       /* frames until o GO (>0) or 0 */
    int lap;             /* lap current do player (1..) */
    int laps_total;      /* total of laps of the race */
    int finished;        /* player finished (without sign) */
    int respawn_wait;    /* frames in the wait of respawn, 0 = not */
    int respawn_landing; /* drop do respawn until pousar */
    int cc;              /* 50/100/150 (time of the sign) */
} LakituInput;

typedef struct {
    int state;      /* LAKITU_* */
    int kind;       /* LAKITU_KIND_* */
    int frame;      /* frames no state current */
    int alpha;      /* 0..31 (DrawJg: goes up until 0x1f) */
    int face;       /* rosto do jg_main.nsbtp: 0 normal, 1 pesca */
    int sign_lap;   /* lap of the sign (LAP_COUNT: rosto lap-2) */
    float height;   /* height extra above of the ancora (unid. world) */
    int highest_lap;/* larger lap already anunciada (gJgHighestLap) */
    int linger;     /* frames remaining after pouso/GO */
} Lakitu;

void lakitu_reset(Lakitu *lk);
/* 1 tick of logic (60 Hz). Returns 1 if visible p/ desenhar. */
int lakitu_tick(Lakitu *lk, const LakituInput *in);
/* Frames segurando a sign by cilindrada (gJgLapFrameCount). */
int lakitu_lap_hold_frames(int cc);

#endif
