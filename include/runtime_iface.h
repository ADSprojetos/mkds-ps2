/* runtime_iface.h - contrato recompilacao <-> runtime MKDS-PS2
 *
 * Fase 1 (tarefa B). Isto e' INTERFACE, nao implementacao: nenhuma
 * funcao aqui finge fisica pronta. Quem implementa cada lado:
 *
 *   LADO JOGO (fase 2+): logica portada/recompilada do ARM9
 *     (fisica KCL, IA, itens, regras) - hoje NAO existe no PS2.
 *   LADO RUNTIME (existe/parcial): GS/gsKit, libpad, save MC,
 *     assets externos; falta SPU2 e o renderer 3D (mesh.h, prototipo).
 *
 * Regras do contrato:
 *   - Logica fixa 60 Hz: 1 physics_step por vsync, sem dt variavel.
 *     (O DS roda a logica a 60 Hz; drift/snaking dependem disso.)
 *   - Fisica em ponto fixo fx32 (s32, 12 bits fracionarios) como no
 *     original, NAO float: o EE tem float single sem denormais e o
 *     comportamento de drift/mini-turbo foi calibrado em fx32.
 *     Float so na fronteira de render (conversao p/ mesh_draw).
 *   - Runtime nao conhece regras do jogo; jogo nao conhece GS/SPU2.
 *   - Nenhum asset Nintendo embutido: tudo vem de arquivo externo
 *     (mass:/host:/mc0:) convertido no PC da ROM do usuario.
 */
#ifndef MKDS_RUNTIME_IFACE_H
#define MKDS_RUNTIME_IFACE_H

#include <tamtypes.h>
#include "mesh.h"

/* ================= types base ======================================== */
typedef s32 fx32;                 /* 20.12, equal to the DS              */
#define FX_ONE   4096
#define FX_FROM_FLOAT(f) ((fx32)((f) * 4096.0f))
#define FX_TO_FLOAT(x)   ((float)(x) * (1.0f / 4096.0f))

typedef struct { fx32 x, y, z; } FxVec3;

/* ================= entry (runtime -> game) ========================= */
/* Preenchido pelo runtime a partir do DualShock 2 (libpad) 1x/frame.
 * Mapeamento decidido (atualizado frente 26, ver pad_map.h):
 * X = acelerar, Quadrado = frear/re, R1/R2 = drift/hop,
 * L1/Circulo = item, D-Pad/analogico esq. = direcao,
 * L2 = encher balao (substitui SELECT/microfone do DS),
 * SELECT = minimapa, START = pausa, Triangulo/R3 = olhar
 * p/ tras (extra), L3+R3 = diagnostico. */
typedef struct {
    s16 steer;        /* -4096..4096 (fx12); D-Pad generates -4096/0/4096  */
    u8 accel, brake;  /* 0/1 (without analog of gatilho no DS2 util)   */
    u8 drift, item;   /* 0/1, level (game detecta edge)              */
    u8 balloon;       /* L2 segurado, substitui SELECT/mic DS   */
    u8 pause_pressed; /* edge of START in this frame                   */
    u8 map_pressed;   /* edge of SELECT in this frame                  */
} RaceInput;

/* ================= state exposed p/ render/HUD ===================== */
/* O game escreve; o runtime le. Nothing here e' calculado by the runtime. */
#define RACE_MAX_KARTS 8
typedef struct {
    FxVec3 pos;          /* position no world (units do game)      */
    fx32 yaw;            /* angulo fx32: 4096 = volta completa? NAO:
                            convencao a fixar na fase 2 com a fisica;
                            aqui: radianos * 4096 p/ nao perder precisao */
    fx32 speed;          /* unidades/frame in fx32                   */
    u8 lap, position;    /* 1..3, 1..8                               */
    u8 item;             /* enum of item do game, 0 = none         */
    u8 flags;            /* RACE_KART_* below                       */
} KartView;
#define RACE_KART_DRIFTING  0x01
#define RACE_KART_BOOST     0x02
#define RACE_KART_OFFROAD   0x04
#define RACE_KART_FINISHED  0x08

typedef struct {
    u32 frame;                    /* frames of race (60 Hz)       */
    KartView karts[RACE_MAX_KARTS];
    u8 player_index;
    u8 state;                     /* RACE_STATE_*                    */
} RaceView;
#define RACE_STATE_COUNTDOWN 0
#define RACE_STATE_RACING    1
#define RACE_STATE_FINISHED  2

/* ================= side game (phase 2: NOT implementado) ============= */
/* Carrega pista (KCL/NKM convertidos) + karts e zera o estado.
 * Retorna 0 ok. track_id 0..31. Os arquivos vem do runtime via
 * asset_open (abaixo); o jogo nao abre caminho direto. */
int  race_init(int track_id, int mode, int engine_class);
void race_shutdown(void);

/* Um passo de logica de 1/60 s: fisica dos 8 karts (colisao KCL,
 * drift, mini-turbo, off-road), IA dos bots (waypoints NKM), itens,
 * posicoes/tempos. E' AQUI que mora o trabalho da fase 2 - o
 * prototipo da fase 1 nao tem substituto honesto p/ isto. */
void physics_step(const RaceInput *in);

/* Snapshot p/ render/HUD (without effect colateral). */
const RaceView *race_view(void);

/* ================= side runtime (exists / prototipo) ================ */
/* Assets: procura em mass:/MKDSPS2/, host:, mc0: (nesta ordem).
 * Retorna tamanho ou <0; buf do chamador (alinhado a 64 p/ DMA). */
int asset_load(const char *name, void *buf, u32 buf_size);

/* Render de um frame de corrida: pista (chunks com cull de frustum),
 * karts (mesh + matriz yaw/pos), itens, depois HUD 2D por cima.
 * Implementacao fase 1: mesh_draw por chunk/kart (mesh.h).
 * HUD precisa de iz >= 65001 ou Z test desligado (ver mesh.h). */
void render_race_frame(GSGLOBAL *gs, const RaceView *view);

/* Audio: fila de eventos do jogo p/ o runtime (SPU2 via IOP/audsrv,
 * fase 3). O jogo nao toca registrador; so enfileira. Musica e'
 * sequencia SDAT convertida, nao PCM streamado da RAM principal. */
typedef struct {
    u16 sfx_id;       /* id no banco convertido (motor/drift/item/voz) */
    u8 volume;        /* 0..127                                        */
    s8 pan;           /* -64..63, calculado by the game (distance)      */
    u16 pitch;        /* 4096 = normal                                 */
} AudioEvent;
void audio_push(const AudioEvent *ev);
void audio_music_start(int track_id);   /* phase 3 */
void audio_music_stop(void);

/* Save: runtime grava/le o bloco opaco do jogo no Memory Card
 * (formato/versionamento e' do jogo; runtime so transporta).
 * Ghost de Time Trial vai em arquivo separado no MC/mass:. */
int save_store(const void *data, u32 size);
int save_load(void *data, u32 size);

#endif
