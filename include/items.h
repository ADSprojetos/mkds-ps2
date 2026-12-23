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
 *  - som da roleta: comeca no inicio, para e toca o som de "got it"
 *    no fim, com variante p/ item triplo/especial (indice >= 9)
 *    (SEQ SSAR 0x3e/0x3f/0x40; Waluigi Pinball usa 0x1c4/0x1c5/
 *    0x1c6) - aqui viram eventos ITEM_EV_ROULETTE_*;
 *  - duracoes conferidas: cogumelo 90 frames, blooper 450 frames
 *    (tinta some aos 400), Boo ate 450, Bullet Bill ate 480,
 *    Bob-omb fuse 300 (curto 90), casco verde vida 600 frames;
 *  - (2026-12-22, analise-itens.md linhas 4-8) spin por kind
 *    (banana 45 = 1 volta, casco/fake 75 ~= flip, explosao/raio
 *    80 ~= spin de 2 voltas), fuse curto da bomba solta atras
 *    (90) e contato limitando a 4 frames, raio da explosao azul
 *    5,44 unid. modelo, velocidade de arremesso com a velocidade
 *    do kart (casco nasce 0x500+kart_speed fx modelo e converge
 *    p/ 0x84c/0x880/0xd00; banana/fake com arco vel_y 0x300).
 *
 * O QUE E APROXIMACAO (documentado, nao fingir 1:1):
 *  - fisica dos objetos (homing do vermelho/espinhoso, explosao,
 *    pouso do arco na altura do lancamento) em unidades de
 *    modelo do race.c (fx32, 4096=1.0), sem KCL: quem integra
 *    (frente B) resolve parede/chao;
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

/* Order ITEM_INFO_* do original. */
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
    ITEM_BOUNCING_BOX,      /* box that skips (only missao/forced) */
    ITEM_COUNT,             /* 18 */
    ITEM_NONE = 19          /* equal to the original (0x13) */
} ItemId;

const char *item_name(ItemId id);       /* name curto p/ HUD/debug */
const char *item_sfx_name(ItemId id);   /* sample MK2A sugerida */

/* ---- Context of the roulette ---- */
typedef enum {
    ITEM_TABLE_GP = 0,      /* GP e Mission (table GP do original) */
    ITEM_TABLE_VS,
    ITEM_TABLE_BALLOON,
    ITEM_TABLE_SHINE
} ItemTableKind;

typedef struct {
    ItemTableKind table;
    int is_cpu;             /* 0 humano/ghost, 1 CPU (tabelas distintas) */
    int rank;               /* race 1..8; Battle 1..3 (see helper) */
    int kart_variant;       /* 0/1/2 (variant a/b/c do kart) */
    int forced_row;         /* 0 = normal; 1..11 line forcada (mission) */
    int held_is_triple;     /* segurando triplo: sorteia so indices < 9,
                               como o original (StartItemSlot) */
} ItemPickCtx;

/* Rank de Battle p/ roleta (formula exata do original).
 * Balloon: my_balloons = baloes inflados; Shine: my_count e
 * highest_count = contagem de Shine (segundos/periodos do modo). */
int item_battle_rank_balloon(int my_balloons);
int item_battle_rank_shine(int my_count, int highest_count);

/* Weight bruto of the table (before of variante/bloqueio) - p/ teste/HUD. */
int item_table_weight(ItemTableKind table, int is_cpu, int rank, ItemId id);
int item_forced_weight(int forced_row, ItemId id);

/* ---- Roulette (slot) by kart ---- */
typedef enum {
    ROULETTE_IDLE = 0,
    ROULETTE_SPINNING,      /* turning, icons passando */
    ROULETTE_SHOWING        /* rolagem final pousando no result */
} RouletteState;

/* Tempos exatos do original (frames a 60 Hz). */
#define ROULETTE_MIN_SPIN_FRAMES   60    /* 0x3c */
#define ROULETTE_END_FRAME_NORMAL  213   /* 0xd5 */
#define ROULETTE_END_FRAME_SHORT   101   /* 0x65 */
#define ROULETTE_SHORT_START_FRAME 77    /* 0x4d */
#define ROULETTE_FINAL_SCROLL      16    /* frames of the rolagem final */
#define ROULETTE_FINAL_SCROLL_SHORT 8
#define ROULETTE_ROW_HEIGHT_PX     32    /* height of the line do icon */
#define ITEM_BOBOMB_FUSE           300   /* ITEM_BOMB_FUSE_FRAMES */
#define ITEM_BOBOMB_FUSE_SHORT     90    /* solta behind (0x5a) */
/* Spin por kind (analise-itens.md linha 4/5): banana = spin de
 * 1 volta (~35f + end 10f); casco/fake = flip (~47f + end 30f
 * ~= 75); explosao (bomba/azul) e raio = spin de 2 voltas
 * (~70f + end 10f). Frente 29: a reacao visual por kind entrou
 * (ItemHitReaction abaixo); as duracoes nao mudaram. */
#define ITEM_HIT_SPIN_BANANA       45
#define ITEM_HIT_SPIN_SHELL        75    /* shell verde/vermelho/fake */
#define ITEM_HIT_SPIN_EXPLOSION    80    /* bomba/azul */
#define ITEM_HIT_SPIN_LIGHTNING    80    /* radius: TrySpinKart(kart,2) */

/* Frente 29: reacao do kart por tipo de dano, como o original
 * (mkds-main ApplyItemObjectHitToKart, kart_drift.c; contato
 * kart-kart idem). O piloto P_* so tem 4 NSBCA (drive/spin/win/
 * lose, character_animation.c gCharacterNsbcaStems): nao existe
 * animacao esqueletica por item -- quem distingue o dano e o
 * movimento do kart inteiro (piloto junto), e e isso que o
 * main.c desenha proceduralmente a partir daqui:
 *  banana          SPIN1            TrySpinKart(kart,1)
 *  casco/fake      FLIP             TryStartKartFlip (cambalhota
 *                                   p/ frente, 1 volta no eixo
 *                                   lateral, com pulinho)
 *  bomba/azul      LAUNCH_DOUBLE    TryStartKartLaunchDoubleFlip
 *                                   (lancado, 2 voltas; se ja na
 *                                   fase de explosao o original
 *                                   usa spin2 -- o port nao tem
 *                                   essa fase, usa sempre launch)
 *  raio            SPIN2            TrySpinKart(kart,2) + shrink
 *  estrela encosta PUSH_FLIP        TryStartKartPushFlip (1 volta
 *                                   no eixo do empurrao)
 *  bullet encosta  PUSH_DOUBLE      TryStartKartPushDoubleFlip
 *  tinta (blooper) --               sem estado de kart: piloto
 *                                   spin 1x + modelo escurecido
 *                                   + overlay (StartKartGesso)
 * NONE = spin sem kind (MapObj): fisica/visual legados. */
typedef enum {
    ITEM_REACT_NONE = 0,
    ITEM_REACT_SPIN1,
    ITEM_REACT_FLIP,
    ITEM_REACT_LAUNCH_DOUBLE,
    ITEM_REACT_SPIN2,
    ITEM_REACT_PUSH_FLIP,
    ITEM_REACT_PUSH_DOUBLE
} ItemHitReaction;

typedef struct {
    RouletteState state;
    int frames;             /* frames in this state (as mSlotFrames) */
    int end_frame;          /* frame in that o giro for */
    int final_scroll;       /* 16 or 8 */
    int short_spin;
    ItemId result;          /* sorteado no start, revelado no end */
    ItemId shown;           /* icon mostrado now (up) */
    ItemId shown_prev;      /* icon previous (down, saindo) */
    int press_early;        /* button apertado: for after o minimum */
    ItemPickCtx ctx;        /* context (icons possiveis of the table) */
    u32 rng;                /* LCG own p/ icons (deterministico) */
} ItemRoulette;

/* Eventos (bitmask) devolvidos por items_step/items_use etc.
 * O runtime traduz p/ som/HUD/modo (ex.: Battle conta hit). */
#define ITEM_EV_ROULETTE_START 0x0001  /* tocar sfx_item_roulette */
#define ITEM_EV_ROULETTE_STOP  0x0002  /* parar roulette + sfx_item_get */
#define ITEM_EV_ROULETTE_STOP_TRIPLE 0x0004 /* sfx_item_get_triple */
#define ITEM_EV_GOT            0x0008  /* item entrou in the hand (kart) */
#define ITEM_EV_USED           0x0010
#define ITEM_EV_BOOST          0x0020  /* cogumelo/dourado/bullet */
#define ITEM_EV_HIT            0x0040  /* some kart foi atingido */
#define ITEM_EV_EXPLOSION      0x0080
#define ITEM_EV_STAR           0x0100
#define ITEM_EV_LIGHTNING      0x0200
#define ITEM_EV_BLOOPER        0x0400
#define ITEM_EV_BOO            0x0800
#define ITEM_EV_STEAL          0x1000  /* boo roubou item */
#define ITEM_EV_SHIELD_BLOCK   0x2000  /* estrela/boo anulou o hit */
#define ITEM_EV_BULLET_END     0x4000  /* bullet estourou (end) */
#define ITEM_EV_SHRINK_END     0x8000  /* radius: comecou a crescer */

/* Bullet Bill (Killer) da decompilacao: velocidade FIXA
 * KART_KILLER_FORWARD_SPEED 0xa800 fx12 mundo (84 mph; nao escala
 * com cc/kart -- 50cc x0,7 e 100cc x0,85 sao so do limite base),
 * maximo KART_KILLER_MAX_FRAMES 480, fim antecipado apos
 * KART_KILLER_RANK_END_FRAMES 180 se rank <= end_rank (rank inicial
 * menos offsets {1,1,1,1,2,2,3,3}[karts-1], minimo 1), contato
 * sustentado 120f (hold 5f) tambem encerra, e a saida (ending)
 * dura ~20f com o raio caindo de 1,4 p/ 1,0 a 0,02/f ainda sob
 * piloto automatico. bullet_timer conta o restante TOTAL
 * (incl. ending); bullet_ending=1 na fase de saida. */
#define ITEM_BULLET_SPEED_WORLD 0xa800
#define ITEM_BULLET_SPEED_MODEL (ITEM_BULLET_SPEED_WORLD >> 4)
#define ITEM_BULLET_MAX_FRAMES 480
#define ITEM_BULLET_RANK_END_FRAMES 180
#define ITEM_BULLET_ENDING_FRAMES 20
#define ITEM_BULLET_CONTACT_END_FRAMES 120

/* ---- Effects by kart ---- */
typedef struct {
    ItemId held;            /* item in the hand (ITEM_NONE = empty) */
    int held_count;         /* usos remaining (triplo=3, golden= window) */
    ItemRoulette roulette;
    /* temporizadores of effect (frames remaining, 0 = inactive) */
    int boost_timer;        /* mushroom: speed extra */
    int gold_timer;         /* window do mushroom golden (apertar=boost) */
    int gold_delay;         /* phase 6: 12 frames between reusos do golden */
    int star_timer;         /* invencivel + fast + derruba to the encostar */
    int shrink_timer;       /* encolhido by the radius (slow) */
    int ink_timer;          /* tinta do blooper in the screen (only player ve) */
    int boo_timer;          /* invisivel/intangivel (rouba to the use) */
    int bullet_timer;       /* Bullet Bill: driver automatic fast */
    int bullet_frames;      /* frames decorridos do bullet */
    int bullet_end_rank;    /* rank target do end antecipado */
    int bullet_ending;      /* 1 = phase of output (~20f) */
    int bullet_contact_count; /* contact sustentado (end 120f) */
    int bullet_contact_hold;
    s32 bullet_radius;      /* fator of radius fx12: 4096..5734 (1,4) */
    s32 shrink_scale;       /* scale base fx12: 4096 -> 2048 (0,5) */
    int shrink_recover;     /* 0 = not; 1..25 = table of lap */
    int spin_timer;         /* turning by hit (race.c aplica in the fisica) */
    int hit_reaction;       /* ItemHitReaction do hit current (front 29) */
    int held_behind;        /* banana/casco/fake segurados behind (escudo) */
    int bot_hold_frames;    /* bots: frames segurando o item current */
} ItemKartState;

/* ---- Objects no world ---- */
typedef enum {
    OBJ_NONE = 0,
    OBJ_BANANA,             /* stopped no floor */
    OBJ_FAKE_BOX,           /* stopped, parece box */
    OBJ_GREEN_SHELL,        /* reto, ricochete e do race.c */
    OBJ_RED_SHELL,          /* persegue o kart a front do dono */
    OBJ_SPINY_SHELL,        /* persegue o 1o colocado, explode */
    OBJ_BOBOMB,             /* parado/arremessado, fuse -> explosao */
    OBJ_BLOOPER,            /* goes up e tinta all a front do dono */
    OBJ_BOO                 /* voa until roubar item of alguem a front */
} ItemObjectKind;

#define ITEM_MAX_OBJECTS 32
typedef struct {
    ItemObjectKind kind;
    int owner;              /* kart that soltou (-1 = environment) */
    int target;             /* vermelho/espinhoso/boo: kart target or -1 */
    s32 pos[3];             /* fx32 units of model (race.c) */
    s32 vel[3];             /* fx32 by frame */
    int life;               /* frames remaining (fuse/vida) */
    int armed;              /* bob-omb: contando p/ explodir */
    int hit_cooldown;       /* phase 18: anti re-colisao MapObj */
    int age;                /* phase 19F: frames of vida (graca do dono) */
    int route_idx;          /* phase 19F: cursor ITPO (vermelho/azul), -1 without */
    s32 ground_y;           /* height do lancamento (pouso do arco) */
    int falling;            /* banana/fake in arco: gravidade until pousar */
} ItemObject;

/* Entry by frame that o race.c fornece (positions do RaceKart). */
typedef struct {
    s32 pos[ITEM_KARTS][3];
    s32 yaw[ITEM_KARTS];        /* radianos fx32, convencao do race.h */
    s32 speed[ITEM_KARTS];      /* velocidade do kart fx32 modelo/
                                   frame (vel_len do race.c); entra
                                   na velocidade de arremesso.
                                   0 = desconhecida/parado. */
    int position[ITEM_KARTS];   /* 1..8 */
    int contact[ITEM_KARTS];    /* tocando parede/objeto (end do
                                   bullet by contact); 0 = not */
    int active_karts;
    int race_over;              /* congela bots/roleta if 1 */
    /* fase 19F: rota ITPO (pontos de item do NKM, ordem da rota,
     * fx32 modelo) p/ vermelho/espinhoso seguirem a pista em vez
     * de cortar a curva em linha reta; NULL/0 = homing direto. */
    const s32 (*route)[3];
    int route_count;
} ItemWorldView;

/* Explosoes deste frame p/ o visual (main.c): o objeto que
 * explodiu morre no mesmo items_step, entao posicao/tipo/raio
 * saem por esta fila (mesmo padrao de hit_count/last_steal_from).
 * radius = raio real de dano em fx32 modelo (bomba 4,35 =
 * F6_BOMB_EXPLOSION_RADIUS_FX32; azul ~5,44), p/ o burst
 * expandir ate onde o dano alcanca. Zerada a cada items_step;
 * teto ITEM_MAX_EXPLOSIONS (explosoes alem do teto so perdem o
 * visual, o dano/evento ITEM_EV_EXPLOSION seguem normais). */
typedef enum {
    ITEM_EXPLOSION_BOBOMB = 0,
    ITEM_EXPLOSION_SPINY        /* casco espinhoso/azul */
} ItemExplosionKind;

#define ITEM_MAX_EXPLOSIONS 4
typedef struct {
    s32 pos[3];                 /* fx32 units of model (race.c) */
    s32 radius;                 /* fx32 modelo: raio real do dano */
    int kind;                   /* ItemExplosionKind */
} ItemExplosion;

typedef struct {
    ItemKartState karts[ITEM_KARTS];
    ItemObject objects[ITEM_MAX_OBJECTS];
    /* bloqueios do original (frames remaining) */
    int thunder_block, spiny_block, blooper_block;
    u32 rng;                    /* sorteio main (deterministico) */
    u32 frame;
    /* ultimos hits deste frame p/ Battle/Mission consumirem:
     * hit_victim[i]/hit_attacker[i]/hit_spin[i] (duracao do spin
     * por kind, ITEM_HIT_SPIN_*), i < hit_count (max 8). O raio
     * NAO registra hit aqui (senao o Battle estouraria balao de
     * todo mundo): ele so poe spin_timer=80 e o race.c sincroniza. */
    int hit_count;
    int hit_victim[ITEM_KARTS];
    int hit_attacker[ITEM_KARTS];
    int hit_spin[ITEM_KARTS];
    int hit_reaction[ITEM_KARTS]; /* ItemHitReaction by hit (front 29) */
    int last_steal_from;        /* boo: of quem roubou (-1) */
    /* explosoes deste frame (ver ItemExplosion acima):
     * explosions[i], i < explosion_count. */
    int explosion_count;
    ItemExplosion explosions[ITEM_MAX_EXPLOSIONS];
} ItemsState;

/* race_start: race_start_block=1 soma +300 nos bloqueios (original
 * no inicio da corrida p/ raio/espinhoso/blooper nao sairem cedo). */
void items_init(ItemsState *st, u32 rng_seed, int race_start_block);

/* Sorteio puro (sem roleta): respeita tabela/variante/bloqueio/
 * triplo-na-mao. Sem peso disponivel (total 0 / rank invalido):
 * fallback cogumelo (fase 19F; ReplaceUnavailableItem da
 * decompilacao da banana offline e cogumelo no Wi-Fi). Bloqueio
 * de raio/blooper comeca no USO (SetupItemThunder/Gesso), o do
 * espinhoso so na largada -- nao no sorteio. */
int items_held_is_triple(ItemId held); /* >= ITEM_GREEN_SHELL3 */
/* Arremessavel/soltavel (banana/fake/cascos/bomba, incl. triplos;
 * espinhoso NAO entra: usa na borda, como no original). Jogador:
 * apertar segura atras/orbita, soltar lanca com direcao do tilt
 * (race.c); os demais itens usam na borda de subida. */
int items_held_is_throwable(ItemId held);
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
 * enquanto hold=1; bomba tambem marca held_behind (p/ desenhar
 * atras) mas NAO protege como escudo. Soltar o botao com hold=0
 * nao solta o item (lancar e items_use na soltura, race.c).
 * Retorna 1 se esta segurando atras. */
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
    ItemId upper;           /* entrando by up */
    ItemId lower;           /* saindo by down / item stopped */
    int scroll_y_px;        /* deslocamento of the tira (0..32) */
    int result_locked;      /* 1 in the rolagem final (pousando no item) */
} ItemRouletteHud;
void items_roulette_hud(const ItemsState *st, int kart,
                        ItemRouletteHud *out);

/* Multiplicadores p/ fisica (fx32, 4096=1.0) que o race.c aplica:
 * boost/estrela/bullet aceleram, encolhido freia, tinta nao muda
 * fisica (so tela). invincible = estrela/boo/bullet. */
s32 items_speed_factor(const ItemsState *st, int kart);
/* Escala visual do kart encolhido (fx12 por eixo): desce a
 * 0x29/f ate 0,5 enquanto shrink_timer>0 e volta pela tabela
 * gKartScaleFactor{X,Y,Z}Table (25 passos, bounce) na recuperacao;
 * fora do raio = {4096,4096,4096}. */
void items_shrink_scale_xyz(const ItemsState *st, int kart,
                            s32 out[3]);
int items_invincible(const ItemsState *st, int kart);
int items_ink_on_screen(const ItemsState *st, int kart); /* blooper */

/* Frente 29 (puros, host-testaveis): pose procedural da reacao
 * no frame `age` de `total` (age = total - spin_timer). pitch/
 * roll em graus no eixo local do modelo (frente +Z, cima +Y:
 * pitch = cambalhota p/ frente, roll = tombamento lateral),
 * hop = altura extra em unidades de modelo (mundo, pre-escala
 * do kart). Angulos pela soma discreta original (unidades
 * u16/volta): flip 0x666/f -10/f ate 1 volta; push 0x708/f
 * -5/f; push-double 0x898/f -5/f ate 2; launch 0xfa0/f x0,97
 * (piso 0xc8) ate 2 voltas p/ tras + balanco lateral; spin =
 * balanco (roll) decaindo, o yaw e da fisica (race.c). Fora da
 * janela (age<0 ou >=total) tudo zero. */
void items_hit_reaction_visual(int reaction, int age, int total,
                               float *pitch_deg, float *roll_deg,
                               float *hop);
/* Passo de yaw (rad fx32, com sinal de `dir`) da fisica durante
 * a reacao: spin1/spin2 giram 0x750 unid./frame (KART_SPIN_
 * ANGLE_PER_FRAME) so na fase de rotacao (35f/volta; o resto e
 * o end timer de 10f parado); flip/launch/push nao giram o
 * rumo (heading preservado, como o original); NONE mantem o
 * passo legado de 0,25 rad/f dos spins de MapObj. */
s32 items_hit_reaction_yaw_step(int reaction, int age, int dir);
/* Resultado de chegada p/ animacao win/lose (frente 29):
 * gFinishResultByRank da decompilacao (character_animation.c),
 * indexado por (n_karts-2, posicao-1). 0=win, 1=neither
 * (drive), 2=lose. Com 8 karts: 1o-3o win, 4o-6o drive,
 * 7o-8o lose (antes o port fazia 1o win / 4o+ lose). Fora da
 * tabela (1 kart/TT, posicao invalida) = 1 (drive); TT por
 * recorde e Battle/Mission (sem win/lose no original) sao do
 * chamador. */
int items_finish_result(int kart_count, int position);

#endif
