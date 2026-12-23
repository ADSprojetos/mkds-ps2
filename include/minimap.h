/* minimap.h - frente 15: duas vistas do minimapa (SELECT).
 *
 * Adaptacao do Y do DS p/ tela unica, a pedido do usuario:
 *   vista 0 (cabecinhas): tracado da pista inteira com a cabeca
 *     de cada corredor sobre ele, objetos de item no mapa e o
 *     item na mao do oponente em badge junto a cabeca (no DS o
 *     item na mao fica na lista de posicoes da tela de baixo;
 *     sem lista na tela unica, o badge e' o equivalente);
 *   vista 1 (tracado limpo): so o tracado + largada, ninguem.
 * No DS as duas paginas do Y sao KART_ICONS (pista inteira com
 * icones) e MAP_TURNING (mapa local girando com a camera, padrao
 * ao largar), ambas com cabecas/itens e lista de posicoes; a
 * vista limpa e' divergencia pedida, nao comportamento original
 * (ver relatorio da frente 15).
 *
 * So logica pura (sem gsKit/libpad): igual no EE e no host test
 * (tests/minimap_host_test.c). Quem desenha e' hud.c; quem le o
 * SELECT (borda pad.pressed) e preenche o estado e' main.c. */
#ifndef MKDS_MINIMAP_H
#define MKDS_MINIMAP_H

enum {
    MINIMAP_VIEW_HEADS = 0, /* cabecinhas + items about o tracado */
    MINIMAP_VIEW_TRACK = 1  /* tracado clean, without ninguem */
};

/* SELECT: alterna as duas vistas. Valor invalido volta p/ a
 * vista das cabecinhas (nunca some o mapa). Chamar so na borda
 * do botao (pad.pressed): segurar nao repete. */
static inline int minimap_toggle(int view)
{
    return view == MINIMAP_VIEW_HEADS ? MINIMAP_VIEW_TRACK
                                      : MINIMAP_VIEW_HEADS;
}

/* Opcao salva (save.options[2]) -> vista inicial da corrida.
 * Valores novos: 0=cabecinhas, 1=tracado. Saves antigos:
 * 1 era "zoom" (vira tracado limpo, o mapa continua visivel) e
 * 2 era "hidden" (vira cabecinhas: mapa sempre visivel ao
 * largar, como ja era forcado antes). Fora da faixa: cabecinhas. */
static inline int minimap_view_from_option(int option)
{
    return option == 1 ? MINIMAP_VIEW_TRACK : MINIMAP_VIEW_HEADS;
}

/* Clamp de u/v: kart fora dos bounds (offroad) para na borda da
 * caixa com 3% de folga, sem invadir TIME/HUD vizinho. */
static inline float minimap_clamp_uv(float v)
{
    if (v < -0.03f) return -0.03f;
    if (v >  1.03f) return  1.03f;
    return v;
}

/* Mundo (x,z do modelo) -> u/v normalizado nos bounds da pista,
 * a MESMA transformada dos pontos EPOI do tracado (main.c
 * build_map_and_trees), p/ cabeca e tracado combinarem.
 * Retorna 0 sem escrever se os bounds forem degenerados. */
static inline int minimap_world_to_uv(float x, float z,
                                      float minx, float maxx,
                                      float minz, float maxz,
                                      float *u, float *v)
{
    if (!(maxx > minx) || !(maxz > minz) || !u || !v) return 0;
    *u = (x - minx) / (maxx - minx);
    *v = (z - minz) / (maxz - minz);
    return 1;
}

/* Caixa do mapa: aspecto do tracado preservado dentro de
 * maxw x maxh, ancorada pelo canto inferior direito (x2,y2).
 * aspect = largura/altura no mundo; a correcao de PAR do 4:3
 * (framebuffer 640x448 exibido em 4:3, pixel nao-quadrado)
 * entra aqui: w_px/h_px = aspect * 1,0714, igual ao 3D. */
static inline void minimap_box(float aspect, float maxw, float maxh,
                               float x2, float y2,
                               float *x1, float *y1,
                               float *w, float *h)
{
    float a = (aspect > 0.05f ? aspect : 0.55f) * 1.0714286f;
    float bw = maxw, bh = bw / a;
    if (bh > maxh) { bh = maxh; bw = bh * a; }
    if (bw < 24.0f) bw = 24.0f;
    if (bh < 24.0f) bh = 24.0f;
    *w = bw; *h = bh;
    *x1 = x2 - bw; *y1 = y2 - bh;
}

/* Transicao entre vistas: mix 0=tracado limpo, 1=cabecinhas.
 * Avanca em direcao ao alvo sem passar dele; frames = frames de
 * logica decorridos desde o ultimo desenho (render a 30 fps
 * chama com delta 2). Duracao total ~16 frames (0,27 s). */
static inline float minimap_mix_step(float mix, int view, int frames)
{
    float target = view == MINIMAP_VIEW_TRACK ? 0.0f : 1.0f;
    float step;
    if (frames < 0) frames = 0;
    if (frames > 16) frames = 16;
    step = (float)frames / 16.0f;
    if (mix < target) {
        mix += step;
        if (mix > target) mix = target;
    } else if (mix > target) {
        mix -= step;
        if (mix < target) mix = target;
    }
    return mix;
}

/* Escala de entrada/saida de um marcador durante a transicao:
 * ease-out cubico com stagger por posicao (lider entra primeiro
 * e sai por ultimo; ultimo colocado o contrario). mix fora de
 * 0..1 e rank fora de 1..8 sao clampados. Retorna 0..1. */
static inline float minimap_marker_scale(float mix, int rank)
{
    float t;
    if (rank < 1) rank = 1;
    if (rank > 8) rank = 8;
    t = mix * 1.21f - (float)(rank - 1) * 0.03f;
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    t = 1.0f - t;
    return 1.0f - t * t * t;
}

#endif
