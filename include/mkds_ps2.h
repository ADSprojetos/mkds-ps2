/* MKDS-PS2 - base de runtime nativo offline (sem assets Nintendo).
 * Port em construcao: este cabecalho define o contrato entre os modulos.
 * O jogo completo NAO esta portado ainda; ver docs/ROADMAP.md. */
#ifndef MKDS_PS2_H
#define MKDS_PS2_H

#include <tamtypes.h>
#include <gsKit.h>
#include <gsFontM.h>

/* ---- Tela unica 4:3 CRT (TV de tubo da epoca do PS2) ----
 * Saida NTSC interlaced 640x448i (GS_MODE_NTSC + GS_INTERLACED +
 * GS_FIELD, aspecto 4:3, sem widescreen). Plano B documentado:
 * 512x448i (compilar com -DMKDS_SCREEN_W=512) libera ~573 KB de VRAM
 * p/ texturas se uma pista estourar; o HUD acompanha a largura. */
#ifndef MKDS_SCREEN_W
#define MKDS_SCREEN_W   640
#endif
#define MKDS_SCREEN_H   448
#define MKDS_FPS        60    /* logica fixa 60 Hz, igual ao DS */
/* Area segura de CRT (overscan ~5%): HUD/minimapa so dentro daqui. */
#define MKDS_SAFE_LEFT  32.0f
#define MKDS_SAFE_RIGHT ((float)MKDS_SCREEN_W - 40.0f) /* margem extra: LAP/START cortavam */
#define MKDS_SAFE_TOP   22.0f
#define MKDS_SAFE_BOT   426.0f

/* ---- Entrada DualShock 2 (libpad) ---- */
typedef struct {
    u16 buttons;        /* mascara PAD_* (0 = pressionado, convencao libpad ja invertida aqui) */
    u16 pressed;        /* borda de subida neste frame */
    float lx, ly;       /* analogico esquerdo  -1..1 (direcao / cursor do emblema) */
    float rx, ry;       /* analogico direito   -1..1 (camera, futuro) */
    int connected;
} MkdsPad;

int  pad_input_init(void);
void pad_input_poll(MkdsPad *out);

/* ---- Estado de corrida p/ HUD (fase 2: valores reais da fisica) ---- */
typedef struct {
    int   frame;            /* frames de corrida (60 Hz) */
    int   lap;              /* 1..3 */
    int   position;         /* 1..8 */
    int   item;             /* legado: 0=nenhum 1=cogumelo 2=casco */
    int   item_id;          /* ITEM_* de items.h (19=nenhum) */
    int   roulette_running, roulette_upper, roulette_lower;
    int   roulette_scroll;  /* 0..32 px DS (roleta original) */
    int   countdown;        /* frames ate o GO (0 = correndo) */
    int   finished;         /* jogador cruzou a chegada */
    int   drifting, boosting;
    float kart_x[8], kart_y[8]; /* minimapa normalizado 0..1, [0]=jogador */
    const float *map_pts;   /* tracado real (EPOI) normalizado x,y... */
    int   map_pt_count;
    int   minimap_mode;     /* 0=normal 1=zoom 2=oculto (SELECT alterna) */
    int   laps_total;       /* voltas da corrida (3; Battle=0 sem LAP) */
    float map_aspect;       /* largura/altura do tracado (0=vertical) */
    char  extra[64];        /* linha de modo (Battle/Mission/TT) */
    char  status[48];
} MkdsRaceState;

/* ---- HUD unificado 4:3 (engine/hud.c) ---- */
void hud_draw(GSGLOBAL *gs, GSFONTM *font, const MkdsRaceState *st);
/* Caixa de item/HUD originais (ui/hud.mk2u): pre-carrega icones no
 * load da corrida (roleta sem lag) e invalida apos vram_clear. */
void hud_ui_preupload(GSGLOBAL *gs);
void hud_ui_invalidate(void);
void scene_draw_placeholder(GSGLOBAL *gs, const MkdsRaceState *st);
/* Tela sem assets: instrucoes + diagnostico de caminhos tentados. */
/* Menu inicial simples (fase 3; menus completos = fase 4). */
void hud_draw_menu(GSGLOBAL *gs, GSFONTM *font, int cc, int audio_state,
                   const char *audio_diag);
/* Tela de boot com a etapa atual (nunca tela preta sem diagnostico). */
void hud_draw_boot(GSGLOBAL *gs, GSFONTM *font, const char *etapa);
void hud_draw_no_assets(GSGLOBAL *gs, GSFONTM *font, const char *report,
                        int have_track, int have_kart, int have_race);

/* ---- Save Memory Card mc0:/mc1: (src/save_mc.c) ----
 * Formato proprio versionado (NAO e o save do DS), serializado em
 * bytes little-endian campo a campo (sem depender de padding da
 * struct): v1 = layout original; v2 = atual (desbloqueios,
 * trofeus/estrelas por cilindrada x copa, recordes TT com
 * personagem/kart, ranking de missoes, emblema, opcoes).
 * save_deserialize aceita v1 (migra p/ v2) e v2, sempre com
 * checksum. As funcoes puras (sem libmc) rodam no host test. */
#define MKDS_SAVE_MAGIC   0x4D4B4453u /* 'MKDS' */
#define MKDS_SAVE_VERSION 2u
#define MKDS_SAVE_V1_SIZE 816u  /* bytes do arquivo v1 (layout EE) */
#define MKDS_SAVE_V2_SIZE 1024u /* bytes do arquivo v2 (com folga) */

/* Indices de cilindrada usados em trophy/stars/cc_unlocked. */
enum { MKDS_CC_50 = 0, MKDS_CC_100, MKDS_CC_150, MKDS_CC_MIRROR,
       MKDS_CC_COUNT };
/* Trofeu: 0=nenhum 1=bronze 2=prata 3=ouro. Estrelas: 0..3. */

typedef struct {
    u32 magic;
    u32 version;              /* sempre MKDS_SAVE_VERSION em memoria */
    u8  cups_unlocked;        /* bitmask 8 copas (bit=copa) */
    u8  cc_unlocked;          /* bitmask MKDS_CC_* */
    u16 chars_unlocked;       /* bitmask 12 personagens */
    u64 karts_unlocked;       /* bitmask 36 karts (char*3+slot) */
    u8  trophy[MKDS_CC_COUNT][8]; /* [cc][copa] 0..3 */
    u8  stars[MKDS_CC_COUNT][8];  /* [cc][copa] 0..3 estrelas */
    u8  mission_rank[63];     /* 7 fases x 9 (8 missoes + chefe):
                                 grade-1 (1..6 = C,B,A,1*,2*,3*),
                                 0 = sem nota (fase 6, inalterado) */
    u32 best_lap_ms[32];      /* Time Trials, 0 = sem recorde */
    u32 best_total_ms[32];
    u8  tt_char[32];          /* personagem do recorde, 0xFF = nenhum */
    u8  tt_kart[32];          /* kart (0..35) do recorde, 0xFF = nenhum */
    u8  emblem[32 * 32 / 2];  /* emblema 32x32, 4bpp (nibble alto=esq) */
    u8  options[8];           /* [0]musica 0..10 [1]efeitos 0..10
                                 [2]minimapa 0/1/2 [3]vibracao 0/1 */
    u8  last_mode, last_cc, last_char, last_kart; /* retomar selecao */
    u32 checksum;             /* so no arquivo; em memoria e ignorado */
} MkdsSave;

/* Funcoes puras de serializacao (sem libmc; host-testaveis). */
void save_defaults(MkdsSave *out); /* novo jogo: 8 chars, 4 copas... */
u32  save_serialized_size(void);   /* == MKDS_SAVE_V2_SIZE */
/* Serializa v2 em buf; retorna bytes escritos ou <0 se nao couber. */
int  save_serialize(const MkdsSave *in, u8 *buf, u32 cap);
/* Le v1 (migra) ou v2 de buf[0..size); 0=ok, <0=invalido/checksum. */
int  save_deserialize(MkdsSave *out, const u8 *buf, u32 size);

int save_mc_init(void);
int save_mc_load(MkdsSave *out);          /* 0=ok, <0=sem save/erro */
int save_mc_store(const MkdsSave *in);    /* 0=ok, <0=erro */
/* Ghost TT no Memory Card (MKDSPS2/GHOSTnn.GHO, formato modes.h). */
int ghost_mc_store_file(const char *filename, const u8 *buf, u32 len);
int ghost_mc_load_file(const char *filename, u8 *buf, u32 cap);

/* ---- Assets externos (assets.c): pasta do ELF, host:, mass:, mc0: ---- */
void assets_init(const char *argv0);
void assets_mass_init(void); /* pilha BDM embutida p/ mass: no PS2 real */
/* Fase 15D: familia do aparelho do ELF ("cdrom"/"mass"/"host"/
 * "mc"/""). Audio tenta o audsrv.irx desse aparelho primeiro. */
const char *assets_boot_family(void);
const char *assets_report(void); /* tentativas, p/ tela de diagnostico */
/* Fase 16: ultimo arquivo que falhou, nomeado ("falta tracks/t01.mk2m
 * (nao achado) - copie a pasta assets INTEIRA..."); "" se nenhum.
 * A tela de erro do start_race deve mostrar isto e ESPERAR o
 * jogador (antes a mensagem era sobrescrita no frame seguinte e
 * parecia que "so a Figure-8 funciona"). */
const char *assets_last_missing(void);
int assets_load_file(const char *name, void *buf, u32 buf_size);
/* Fase 14 (carregamento): existe sem ler (boot sem pre-carregar a
 * corrida), progresso real por arquivo p/ a tela "Carregando... N%"
 * e estatisticas de sondagem/cache p/ diagnostico. O callback roda
 * na thread principal, apos cada assets_load_file; file_bytes<=0 =
 * ausente/grande demais. assets_progress_reset() zera a sessao
 * (chamar no inicio de load_race_assets). */
int assets_exists(const char *name);
typedef void (*AssetsProgressCb)(const char *name, int file_bytes,
                                 u32 session_bytes, int session_files,
                                 void *ctx);
void assets_set_progress_cb(AssetsProgressCb cb, void *ctx);
void assets_progress_reset(void);
void assets_load_stats(int *probes, int *files, u32 *bytes,
                       int *cache_hits, int *neg_hits);

/* ---- Modos offline (modes/modes.c): stubs documentados ---- */
typedef enum {
    MODE_GRAND_PRIX = 0,  /* 50/100/150/Mirror, 8 copas, trofeus/estrelas */
    MODE_TIME_TRIAL,      /* recordes + ghost no Memory Card */
    MODE_VS_OFFLINE,      /* ate 7 bots, regras customizaveis */
    MODE_BATTLE,          /* Balloon (Circulo/L2 enche) + Shine Runners */
    MODE_MISSION,         /* 7 fases + chefes */
    MODE_EMBLEM_EDITOR    /* 32x32, cursor D-Pad/analogico */
} MkdsMode;

const char *mode_name(MkdsMode m);
int mode_is_implemented(MkdsMode m); /* hoje: tudo 0, exceto o loop/HUD demo */

#endif
