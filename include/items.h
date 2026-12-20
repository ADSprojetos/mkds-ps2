/* items.h - itens MKDS-PS2 fase 5 (frente C): roleta fiel ao
 * original + efeitos como maquina de estados pura/host-testavel.
 *
 * O QUE E 1:1 (fonte: decompilacao mkds-main que o Rhuan mandou +
 * Item/ItemSlotList.dat da ROM europeia dele, lido na fase 5):
 *  - ids dos itens na ordem ITEM_INFO_* do original (0..17,
 *    ITEM_NONE=19 como la);
 *  - pesos da roleta por posicao: tabelas GP/VS (humano e CPU,
 *    8 posicoes) e Balloon/Shine (humano e CPU, 3 faixas), soma
 *    200 por linha, e as linhas forcadas (missao) 1..11;
 *  - modificador de variante do kart nos itens triplos/estrela+
 *    (indice >= 9): variante 1 divide o peso por 4, variante 2
 *    multiplica por 3 (PickItem);
 *  - bloqueio temporario apos raio/casco espinhoso/blooper sair:
 *    raio e espinhoso 1800 frames, blooper 900 (+300 no inicio da
 *    corrida), contando 1/frame (Start*BlockTimer);
 *  - rank de Battle p/ roleta: Balloon = clamp(4 - baloes,1,3);
 *    Shine = clamp((maior_contagem+1-minha)/2+1,1,3)
 *    (GetBattleItemRank);
 *  - tempos da roleta: giro normal termina no frame 213 (0xd5),
 *    giro curto comeca no frame 77 e termina no 101 (0x65), giro
 *    nao para antes do frame 60 (0x3c) mesmo apertando o botao;
 *    rolagem final de 16 frames (8 no curto) que pousa no item;
 *    frames em que o icone mostrado troca (lista exata de
 *    RACE_ITEM_SLOT_CHANGE_FRAME_CASES) e o scrollY em pixels por
 *    estagio (2/4/8/16 frames por linha de 32 px);
 *  - som da roleta: comeca no inicio, para e toca o som de "pegou"
 *    no fim, com variante p/ item triplo/especial (indice >= 9)
 *    (SEQ SSAR 0x3e/0x3f/0x40; Waluigi Pinball usa 0x1c4/0x1c5/
 *    0x1c6) - aqui viram eventos ITEM_EV_ROULETTE_*;
 *  - duracoes conferidas: cogumelo 90 frames, blooper 450 frames
 *    (tinta some aos 400), Boo ate 450, Bullet Bill ate 480,
 *    Bob-omb fuse 300 (curto 90), casco verde vida 600 frames.
 *
 * O QUE E APROXIMACAO (documentado, nao fingir 1:1):
 *  - fisica dos objetos (velocidade, homing do vermelho/espinhoso,
 *    explosao) em unidades de modelo do race.c (fx32, 4096=1.0),
 *    sem KCL: quem integra (frente B) resolve parede/chao;
 *  - fake box/banana parados sem prazo;
 *  - (fase 6) duracoes extraidas: estrela 451 frames, raio
 *    encolhido por posicao 510..90 (fator 0,7), cogumelo dourado
 *    janela 450 + reuso a cada 12 frames, boost 90 - fase6.h;
 *  - decisao dos bots (quando usar): regra simples inspirada no
 *    kart_ai_item_throw (segura um tempo, usa p/ frente se alvo
 *    perto na frente, senao p/ tras), nao a IA completa;
 *  - pool/limite de objetos do original (custo total <= 0x28)
 *    simplificado p/ limite por tipo configuravel.
 *
 * Integracao: race.c (frente B) chama items_init no race_start,
 * items_box_touched quando um kart encosta numa caixa IPOI,
 * items_use no botao de item (jogador e bots via items_bot_wants_use),
 * items_step 1x/frame com posicoes/yaw/posicoes de corrida, e le
 * os eventos + efeitos por kart (boost/invencivel/encolhido/tinta/
 * invisivel) p/ aplicar na fisica. HUD le items_roulette_hud()
 * p/ desenhar os dois icones (cima/baixo) com scroll - icone real
 * vem dos assets; aqui so o id do item e o deslocamento.
 * Sem malloc/gsKit/libpad: igual no EE e no host test. */
#ifndef MKDS_ITEMS_H
#define MKDS_ITEMS_H

#include <tamtypes.h>

#define ITEM_KARTS 8

/* Ordem ITEM_INFO_* do original. */
typedef enum {
    ITEM_GREEN_SHELL = 0,   /* koura_g */
    ITEM_RED_SHELL,         /* koura_r */
    ITEM_BANANA,
    ITEM_FAKE_BOX,          /* f_box */
    ITEM_MUSHROOM,          /* kinoko */
    ITEM_MUSHROOM3,         /* kinoko x3 */
    ITEM_BOBOMB,            /* bomb */
    ITEM_SPINY_SHELL,       /* koura_w (espinhoso/azul) */
    ITEM_LIGHTNING,         /* thunder */
    ITEM_GREEN_SHELL3,
    ITEM_BANANA3,
    ITEM_RED_SHELL3,
    ITEM_STAR,
    ITEM_GOLD_MUSHROOM,     /* kinoko_p */
    ITEM_BULLET_BILL,       /* killer */
    ITEM_BLOOPER,           /* gesso */
    ITEM_BOO,               /* teresa */
    ITEM_BOUNCING_BOX,      /* caixa que pula (so missao/forced) */
    ITEM_COUNT,             /* 18 */
    ITEM_NONE = 19          /* igual ao original (0x13) */
} ItemId;

const char *item_name(ItemId id);       /* nome curto p/ HUD/debug */
const char *item_sfx_name(ItemId id);   /* amostra MK2A sugerida */

/* ---- Contexto da roleta ---- */
typedef enum {
    ITEM_TABLE_GP = 0,      /* GP e Mission (tabela GP do original) */
    ITEM_TABLE_VS,
    ITEM_TABLE_BALLOON,
    ITEM_TABLE_SHINE
} ItemTableKind;

typedef struct {
    ItemTableKind table;
    int is_cpu;             /* 0 humano/ghost, 1 CPU (tabelas distintas) */
    int rank;               /* corrida 1..8; Battle 1..3 (ver helper) */
    int kart_variant;       /* 0/1/2 (variante a/b/c do kart) */
    int forced_row;         /* 0 = normal; 1..11 linha forcada (missao) */
    int held_is_triple;     /* segurando triplo: sorteia so indices < 9,
                               como o original (StartItemSlot) */
} ItemPickCtx;

/* Rank de Battle p/ roleta (formula exata do original).
 * Balloon: my_balloons = baloes inflados; Shine: my_count e
 * highest_count = contagem de Shine (segundos/periodos do modo). */
int item_battle_rank_balloon(int my_balloons);
int item_battle_rank_shine(int my_count, int highest_count);

/* Peso bruto da tabela (antes de variante/bloqueio) - p/ teste/HUD. */
int item_table_weight(ItemTableKind table, int is_cpu, int rank, ItemId id);
int item_forced_weight(int forced_row, ItemId id);

/* ---- Roleta (slot) por kart ---- */
typedef enum {
    ROULETTE_IDLE = 0,
    ROULETTE_SPINNING,      /* girando, icones passando */
    ROULETTE_SHOWING        /* rolagem final pousando no resultado */
} RouletteState;

/* Tempos exatos do original (frames a 60 Hz). */
#define ROULETTE_MIN_SPIN_FRAMES   60    /* 0x3c */
#define ROULETTE_END_FRAME_NORMAL  213   /* 0xd5 */
#define ROULETTE_END_FRAME_SHORT   101   /* 0x65 */
#define ROULETTE_SHORT_START_FRAME 77    /* 0x4d */
#define ROULETTE_FINAL_SCROLL      16    /* frames da rolagem final */
#define ROULETTE_FINAL_SCROLL_SHORT 8
#define ROULETTE_ROW_HEIGHT_PX     32    /* altura da linha do icone */
#define ITEM_BOBOMB_FUSE           300   /* ITEM_BOMB_FUSE_FRAMES */

typedef struct {
    RouletteState state;
    int frames;             /* frames neste estado (como mSlotFrames) */
    int end_frame;          /* frame em que o giro para */
    int final_scroll;       /* 16 ou 8 */
    int short_spin;
    ItemId result;          /* sorteado no inicio, revelado no fim */
    ItemId shown;           /* icone mostrado agora (cima) */
    ItemId shown_prev;      /* icone anterior (baixo, saindo) */
    int press_early;        /* botao apertado: para apos o minimo */
    ItemPickCtx ctx;        /* contexto (icones possiveis da tabela) */
    u32 rng;                /* LCG proprio p/ icones (deterministico) */
} ItemRoulette;

/* Eventos (bitmask) devolvidos por items_step/items_use etc.
 * O runtime traduz p/ som/HUD/modo (ex.: Battle conta hit). */
#define ITEM_EV_ROULETTE_START 0x0001  /* tocar sfx_item_roulette */
#define ITEM_EV_ROULETTE_STOP  0x0002  /* parar roleta + sfx_item_get */
#define ITEM_EV_ROULETTE_STOP_TRIPLE 0x0004 /* sfx_item_get_triple */
#define ITEM_EV_GOT            0x0008  /* item entrou na mao (kart) */
#define ITEM_EV_USED           0x0010
#define ITEM_EV_BOOST          0x0020  /* cogumelo/dourado/bullet */
#define ITEM_EV_HIT            0x0040  /* algum kart foi atingido */
#define ITEM_EV_EXPLOSION      0x0080
#define ITEM_EV_STAR           0x0100
#define ITEM_EV_LIGHTNING      0x0200
#define ITEM_EV_BLOOPER        0x0400
#define ITEM_EV_BOO            0x0800
#define ITEM_EV_STEAL          0x1000  /* boo roubou item */
#define ITEM_EV_SHIELD_BLOCK   0x2000  /* estrela/boo anulou o hit */

/* ---- Efeitos por kart ---- */
typedef struct {
    ItemId held;            /* item na mao (ITEM_NONE = vazio) */
    int held_count;         /* usos restantes (triplo=3, dourado= janela) */
    ItemRoulette roulette;
    /* temporizadores de efeito (frames restantes, 0 = inativo) */
    int boost_timer;        /* cogumelo: velocidade extra */
    int gold_timer;         /* janela do cogumelo dourado (apertar=boost) */
    int gold_delay;         /* fase 6: 12 frames entre reusos do dourado */
    int star_timer;         /* invencivel + rapido + derruba ao encostar */
    int shrink_timer;       /* encolhido pelo raio (lento) */
    int ink_timer;          /* tinta do blooper na tela (so jogador ve) */
    int boo_timer;          /* invisivel/intangivel (rouba ao usar) */
    int bullet_timer;       /* Bullet Bill: piloto automatico rapido */
    int spin_timer;         /* girando por hit (race.c aplica na fisica) */
    int held_behind;        /* banana/casco/fake segurados atras (escudo) */
    int bot_hold_frames;    /* bots: frames segurando o item atual */
} ItemKartState;

/* ---- Objetos no mundo ---- */
typedef enum {
    OBJ_NONE = 0,
    OBJ_BANANA,             /* parado no chao */
    OBJ_FAKE_BOX,           /* parado, parece caixa */
    OBJ_GREEN_SHELL,        /* reto, ricochete e do race.c */
    OBJ_RED_SHELL,          /* persegue o kart a frente do dono */
    OBJ_SPINY_SHELL,        /* persegue o 1o colocado, explode */
    OBJ_BOBOMB,             /* parado/arremessado, fuse -> explosao */
    OBJ_BLOOPER,            /* sobe e tinta todos a frente do dono */
    OBJ_BOO                 /* voa ate roubar item de alguem a frente */
} ItemObjectKind;

#define ITEM_MAX_OBJECTS 32
typedef struct {
    ItemObjectKind kind;
    int owner;              /* kart que soltou (-1 = ambiente) */
    int target;             /* vermelho/espinhoso/boo: kart alvo ou -1 */
    s32 pos[3];             /* fx32 unidades de modelo (race.c) */
    s32 vel[3];             /* fx32 por frame */
    int life;               /* frames restantes (fuse/vida) */
    int armed;              /* bob-omb: contando p/ explodir */
    int hit_cooldown;       /* fase 18: anti re-colisao MapObj */
} ItemObject;

/* Entrada por frame que o race.c fornece (posicoes do RaceKart). */
typedef struct {
    s32 pos[ITEM_KARTS][3];
    s32 yaw[ITEM_KARTS];        /* radianos fx32, convencao do race.h */
    int position[ITEM_KARTS];   /* 1..8 */
    int active_karts;
    int race_over;              /* congela bots/roleta se 1 */
} ItemWorldView;

typedef struct {
    ItemKartState karts[ITEM_KARTS];
    ItemObject objects[ITEM_MAX_OBJECTS];
    /* bloqueios do original (frames restantes) */
    int thunder_block, spiny_block, blooper_block;
    u32 rng;                    /* sorteio principal (deterministico) */
    u32 frame;
    /* ultimos hits deste frame p/ Battle/Mission consumirem:
     * hit_victim[i]/hit_attacker[i], i < hit_count (max 8). */
    int hit_count;
    int hit_victim[ITEM_KARTS];
    int hit_attacker[ITEM_KARTS];
    int last_steal_from;        /* boo: de quem roubou (-1) */
} ItemsState;

/* race_start: race_start_block=1 soma +300 nos bloqueios (original
 * no inicio da corrida p/ raio/espinhoso/blooper nao sairem cedo). */
void items_init(ItemsState *st, u32 rng_seed, int race_start_block);

/* Sorteio puro (sem roleta): respeita tabela/variante/bloqueio/
 * triplo-na-mao. Nao muda estado alem do rng e dos bloqueios
 * quando sai raio/espinhoso/blooper (como o original). */
ItemId items_pick(ItemsState *st, const ItemPickCtx *ctx);

/* Encostou numa caixa: comeca a roleta se a mao estiver vazia e
 * nao estiver girando (original recusa nos dois casos).
 * short_spin = caixa de missao/curta. Retorna eventos. */
int items_box_touched(ItemsState *st, int kart, const ItemPickCtx *ctx,
                      int short_spin);

/* Botao de item apertado durante a roleta: para o giro mais cedo
 * (so depois do frame 60 e se nao for giro curto - original). */
void items_roulette_press(ItemRoulette *r);

/* Usa o item da mao. dir: +1 p/ frente, -1 p/ tras (banana/casco/
 * fake/bob-omb), 0 = padrao do item. world = posicoes atuais.
 * Retorna eventos; item consumido conforme o tipo. */
int items_use(ItemsState *st, int kart, int dir,
              const ItemWorldView *world);

/* Segurar atras (escudo): banana/casco/fake na mao viram protecao
 * enquanto hold=1; soltar o botao com hold=0 nao solta o item
 * (soltar e items_use dir=-1). Retorna 1 se esta protegendo. */
int items_hold_behind(ItemsState *st, int kart, int hold);

/* 1 frame: roleta, temporizadores, objetos (mover, homing simples,
 * colisao por distancia com karts), bloqueios. Colisao com parede/
 * chao NAO e aqui (race.c pode zerar vel/pos antes do proximo
 * passo). Retorna eventos do frame. */
int items_step(ItemsState *st, const ItemWorldView *world);

/* Bots: 1 = deve apertar o item neste frame (e *dir_out a direcao).
 * Regra: itens de efeito (cogumelo/estrela/raio/etc.) usa apos
 * segurar um tempo curto; projeteis esperam alvo perto na frente
 * (frente) ou atras (tras), com teto de espera p/ nao guardar
 * p/ sempre. target_ahead_dist/target_behind_dist em fx32
 * (unidades de modelo; -1 = ninguem). */
int items_bot_wants_use(const ItemsState *st, int kart,
                        s32 target_ahead_dist, s32 target_behind_dist,
                        int *dir_out);

/* HUD da roleta (jogador): icones de cima/baixo e scrollY em px
 * (0..32) p/ desenhar a tira rolando dentro da caixa, igual ao
 * original. running=1 enquanto gira/rola. Fora da roleta, upper=
 * ITEM_NONE e lower=item na mao (ou efeito ativo dourado/bullet). */
typedef struct {
    int running;
    ItemId upper;           /* entrando por cima */
    ItemId lower;           /* saindo por baixo / item parado */
    int scroll_y_px;        /* deslocamento da tira (0..32) */
    int result_locked;      /* 1 na rolagem final (pousando no item) */
} ItemRouletteHud;
void items_roulette_hud(const ItemsState *st, int kart,
                        ItemRouletteHud *out);

/* Multiplicadores p/ fisica (fx32, 4096=1.0) que o race.c aplica:
 * boost/estrela/bullet aceleram, encolhido freia, tinta nao muda
 * fisica (so tela). invincible = estrela/boo/bullet. */
s32 items_speed_factor(const ItemsState *st, int kart);
int items_invincible(const ItemsState *st, int kart);
int items_ink_on_screen(const ItemsState *st, int kart); /* blooper */

#endif
