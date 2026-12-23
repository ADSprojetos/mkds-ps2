/* drift_fx.h - particulas de corrida: faiscas/fogo do drift e
 * do mini-turbo (frente 4) + caixa de item, poeira de superficie,
 * aterissagem, faísca de batida, chama de cogumelo/painel,
 * brilho de estrela, rastro de bullet, spin, escape e vento do
 * slipstream/boost (frente 7, 2026-12-22).
 *
 * Modulo puro (sem gsKit, sem malloc, sem asset): pool fixo de
 * particulas atualizado 1x por tick de logica (60 Hz) e desenhado
 * pelo main.c como primitiva solida projetada (mesmo caminho da
 * sombra blob e dos sprites de item: gsKit_prim_triangle_3d /
 * gsKit_prim_sprite). NENHUMA textura nova -> 0 B de VRAM (a VRAM
 * da corrida esta em ~3,7/4 MB) e 0 B de asset/RAM de bloco; o
 * pool inteiro vive em .bss (96 * 32 B = 3 KB).
 *
 * Estagios a partir da carga existente (race.h: drift_charge
 * 0..4, incrementada alternando o volante; som ja usa os mesmos
 * limiares: sfx_drift_charge em >=2, sfx_drift_ready em >=4):
 *   0 sem emissao
 *   1 fumaca cinza-clara   (drift, carga 0..1)
 *   2 faisca azul          (drift, carga 2..3)
 *   3 faisca laranja       (drift, carga 4 = mini-turbo pronto)
 *   4 chama laranja/amarela (mini-turbo ativo apos soltar)
 * Particula guarda o estagio da emissao: ao subir a carga, as
 * novas ja nascem na cor nova e as velhas terminam na cor velha
 * (transicao azul -> laranja gradual, como no video de ref.).
 *
 * Orcamento (pior caso, por tick de logica): emissao so em tick
 * par (30 Hz); jogador 2 particulas/emissao (1 por roda) nos
 * estagios 2..4 e 1 alternando rodas na fumaca; bots so nos
 * estagios 2..4, so ate DRIFT_FX_BOT_RANGE do jogador, no maximo
 * DRIFT_FX_MAX_BOTS emissores por emissao, 1 particula cada
 * (rodas alternadas). Vida 12..22 ticks => regime ~16 do jogador
 * + ~8/bot (<=40 vivas tipico); teto duro do pool = 96, com
 * sobrescrita circular da mais antiga (nunca aloca, nunca falha).
 * Desenho: 1 primitiva por particula viva por frame renderizado.
 *
 * Frente 7: TODOS os efeitos novos dividem o MESMO pool de 96
 * (teto total fechado nao sobe: 0 B de VRAM/RAM novos alem do
 * estado do emissor na pilha). Emissao continua so em tick par,
 * com orcamento global por emissao (DRIFT_FX_EMIT_BUDGET) alem
 * dos tetos por emissor; bots so perto do jogador e com teto de
 * emissores por tipo. Bursts (caixa/hit/aterrissagem) sao
 * eventos raros, so perto do jogador, com teto por burst.
 * Origem no original (decompilacao, ids de efeito): caixa
 * 0x2d/0x2e (jogador) + 0x2f (todos), superficie por kind/
 * variant (tabelas gKartSurfaceKind*Effects -> linhas de
 * gKartSurfaceEffectRows), contato 0x53 (perto do rank do
 * jogador, vel > 0x1000 mundo), estrela 0x42..0x44, spin
 * 0x58 x2 + 0x5e, bullet 0x63, vento do slipstream 0x80
 * (jogador acumulando) / 0x7f (boost), vento de boost na
 * camera 6/7. Escape continuo e poeira de aterissagem nao tem
 * emissor proprio no original: escape entra esparso so no
 * jogador em baixa velocidade e a aterissagem reaproveita a
 * poeira de superficie (pedido do usuario, anotado).
 */
#ifndef MKDS_DRIFT_FX_H
#define MKDS_DRIFT_FX_H

#define DRIFT_FX_POOL 96        /* cap duro of particulas vivas */
#define DRIFT_FX_MAX_EMITTERS 8 /* = RACE_KARTS */
#define DRIFT_FX_MAX_BOTS 3     /* bots emissores by emissao */
#define DRIFT_FX_BOT_RANGE 55.0f /* unid. of model until o player */
#define DRIFT_FX_EMIT_BUDGET 9   /* teto global de emissoes/tick par
                                    (drift tem prioridade: emite
                                    primeiro; o resto usa a sobra) */

enum {
    DRIFT_FX_NONE = 0,
    DRIFT_FX_SMOKE,  /* load 0..1 */
    DRIFT_FX_BLUE,   /* load 2..3 */
    DRIFT_FX_ORANGE, /* load 4 (ready) */
    DRIFT_FX_BOOST,  /* calls of boost (MT/cogumelo/painel) */
    /* front 7 */
    DRIFT_FX_DUST,   /* dust of superficie/aterrissagem */
    DRIFT_FX_SPLASH, /* respingo (kind10 water) */
    DRIFT_FX_SHARD,  /* caco of the box of item (burst) */
    DRIFT_FX_SPARK,  /* faisca of batida parede/kart (0x53) */
    DRIFT_FX_STAR,   /* shine of the star (0x42..0x44) */
    DRIFT_FX_SPIN,   /* estrelinhas do spin (0x58/0x5e) */
    DRIFT_FX_WIND,   /* line of wind slipstream/boost */
    DRIFT_FX_EXHAUST /* fumacinha of escape (only player) */
};

typedef struct {
    float pos[3];       /* units of model */
    float vel[3];       /* unidades/tick of logic (1/60) */
    float size;         /* radius visual in units of model */
    unsigned char life;     /* ticks remaining; 0 = morta */
    unsigned char max_life;
    unsigned char stage;    /* DRIFT_FX_* of the emissao */
    unsigned char variant;  /* 0..255: jitter of cor/tamanho */
} DriftFxParticle;

/* Entrada por kart, montada pelo main.c a cada tick a partir do
 * RaceKart (pos/vel/yaw/ground_y ja em float, unidades de modelo).
 * charge = carga efetiva 0..4 (bots: derivada no main, pois o
 * drift_charge deles nao incrementa -- ver main.c). boosting =
 * mini-turbo ativo (detectado na transicao soltar-com-carga, p/
 * nao acender em cogumelo/painel). dist2 = distancia^2 ao jogador
 * (0 p/ o proprio jogador). */
typedef struct {
    float pos[3];
    float vel[3];
    float yaw;          /* radianos, convencao do RaceKart */
    float ground_y;
    float dist2;
    int charge;
    int drifting;
    int boosting;   /* calls: MT or boost of item/painel/largada */
    int is_player;
    /* front 7 (0 = off; main mounts a partir do RaceKart) */
    float speed;    /* speed p/ front, modelo/frame */
    int dust_kind;  /* kind KCL of the surface (0 = without dust) */
    int dust_variant; /* variant KCL 0..7 */
    int star;       /* star active */
    int bullet;     /* bullet active (rastro) */
    int spin;       /* turning by hit */
    int contact;    /* batida parede/kart in this frame */
    int wind;       /* 0 nao, 1 fraco (drift rapido/slipstream
                       acumulando), 2 forte (boost/estrela/vacuo);
                       ver drift_fx_wind_wanted (frente 17) */
    int exhaust;    /* escape esparso (only player) */
    float rev;      /* frente 18: rev da largada 0..1 (fumaca
                       de escape conforme RPM, todos os karts) */
} DriftFxEmitter;

typedef struct {
    DriftFxParticle pool[DRIFT_FX_POOL];
    int head;           /* next slot (circular) */
    unsigned rng;       /* xorshift32, without rand() of the libc */
    unsigned tick;      /* ticks since o reset (emissao no par) */
    int alive;          /* vivas after o last tick */
    unsigned emitted;   /* total emitido (diagnostico/teste) */
} DriftFx;

void drift_fx_reset(DriftFx *fx);

/* Estagio p/ (drifting, charge, boosting). Boosting vence o
 * drift (na soltura o drifting ja caiu); sem drift nem boost = 0. */
int drift_fx_stage(int drifting, int charge, int boosting);

/* Um tick de logica: envelhece/move as vivas e emite (tick par).
 * emitters pode ser NULL com count 0 (so envelhece). */
void drift_fx_tick(DriftFx *fx, const DriftFxEmitter *emitters,
                   int count);

/* Cor RGBA (0..255, alpha na escala GS 0..128) da particula no
 * instante dado: fade linear com a vida restante. Puro/testavel;
 * o main.c so empacota em GS_SETREG_RGBAQ. */
void drift_fx_color(const DriftFxParticle *p, unsigned char rgba[4]);

/* Linha de efeito de superficie do original p/ (kind, variant):
 * 0 = nenhum, 1..8 = linha de gKartSurfaceEffectRows. Tabelas
 * gKartSurfaceKind{1,2,3,5,6,10,17}Effects da decompilacao;
 * kind sem tabela (pista/painel/queda etc.) = 0. Puro/testavel. */
int drift_fx_surface_row(int kind, int variant);

/* Burst de evento (caixa quebrando/hit/aterrissagem): count
 * particulas do estagio dado saindo de pos (modelo) com
 * velocidade radial ~spread (modelo/tick) + subida. Teto
 * interno de 12 por burst; quem chama decide a distancia do
 * jogador (so perto). Sem alocacao: sobrescreve o pool. */
void drift_fx_burst(DriftFx *fx, int stage, const float pos[3],
                    int count, float spread);

/* Explosao (bob-omb/casco azul/bomba de chefe): burst unico no
 * MESMO pool de 96, so estagios existentes (nucleo BOOST -- ou
 * BLUE no azul --, casca ORANGE, fumaca SMOKE que cresce no
 * desenho), sem textura/VRAM nova. Vida 18..24 ticks e
 * velocidade radial calibrada p/ a frente do fogo alcancar
 * `radius` (unidades de modelo = raio real do dano) no fim da
 * vida: a bola expande ate onde o dano pega. pos = centro.
 * blue != 0 = casco espinhoso (nucleo azul, resto igual).
 * Evento raro: emite ~30 particulas sobrescrevendo as mais
 * antigas do pool (teto duro continua 96). */
void drift_fx_explosion(DriftFx *fx, const float pos[3],
                        float radius, int blue);

/* Frente 17: nivel do vento de velocidade p/ um kart.
 * Original: vento e' efeito de CAMERA do jogador em boost
 * (StartKartBoost: ids 6/7, so kart selecionado, qualquer boost:
 * mini-turbo/cogumelo/painel/largada) + slipstream 0x80
 * acumulando / 0x7f no boost do vacuo. Aqui o desenho e' linha
 * ao redor do kart (frente 7), entao o mesmo gatilho vale p/
 * bots perto tambem (teto do pool manda), e entram dois casos
 * que o usuario pediu e o original sugere pela velocidade:
 * drift rapido (nivel 1) e estrela (nivel 2, +20% de teto).
 * boosting = boost_timer>0 ou chama de mini-turbo; slip =
 * 0 nao, 1 acumulando, 2 boost do vacuo. speed em modelo/frame
 * (topo normal ~0,47 a 150cc; drift lento nao risca vento).
 * Retorna 0/1/2 p/ DriftFxEmitter.wind. Puro/testavel. */
int drift_fx_wind_wanted(int boosting, int drifting, float speed,
                         int star, int slip);

/* Frente 17: cor arco-iris da estrela no frame de logica dado.
 * Original (decompilacao): StartKartStarModels solta a textura,
 * poe polygon mode 2 (toon) e diffuse escuro 0x2108 nos 3
 * modelos (kart/piloto/extra); a cor vem da tabela toon global
 * gToonTableFirstColors[8] (race.c da decomp.), cujo offset
 * avanca a cada 3 frames (gToonTableFramesLimit=2, frames>2
 * troca): vermelho, laranja, amarelo, verde, ciano, azul-claro,
 * azul, magenta -- todos pastel (canais 107/181/255).
 * Aqui nao ha toon nem soltar textura por modelo: devolve o
 * TINTE de modulacao por vertice (128 = neutro) com a mesma
 * ordem/ritmo, reescalado 107->24, 181->140, 255->255 p/ a cor
 * pintar o modelo inteiro sobre a textura (modulacao pura com
 * 107/255 seria so um veu rosado). rgb[3] em 0..255. */
void drift_fx_star_tint(unsigned frame, unsigned char rgb[3]);

#endif
