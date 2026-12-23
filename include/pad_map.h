/* pad_map.h - frente 26: mapeamento DualShock 2 da corrida,
 * num lugar so, puro e testavel no host (tests/pad_host_test.c).
 * Valores = PAD_* do libpad, sem depender de <libpad.h>
 * (padrao menu.h/pause_menu.h/diag_overlay.h).
 *
 * DS -> DualShock 2 (decompilacao fontes/mkds-main,
 * include/Main/System/input_slots.h + key_recording.c:
 * A=acelerar, B=frear/re, R=hop/drift, L/X=item segurar/soltar,
 * cima/baixo=direcao do arremesso e tilt no ar, Y=mapa,
 * START=pausa, SELECT/mic=encher balao; sem olhar-para-tras):
 *   Circle        accelerate          (DS A, right position;
 *                                      also confirms in menus)
 *   Cross         brake / reverse     (DS B, bottom position;
 *                                      also back in menus)
 *   Triangle      look back (hold)    (DS X, top position)
 *   Square        minimap toggle      (DS Y, left position;
 *                                      SELECT also toggles)
 *   R1 or R2      hop / drift         (DS R)
 *   L1            item                (DS L; hold/release)
 *   D-Pad / left stick  steer
 *   Up/down       throw direction + air tilt
 *   SELECT        minimap toggle      (same as Square)
 *   START         pause
 *   L2 (hold)     inflate balloon     (Battle)
 *   R3            look back (extra)
 *   L3+R3         diagnostics overlay
 *   Right stick up/down: alternative accelerate / reverse.
 * Button pressure is ignored (DS is digital). */
#ifndef MKDS_PAD_MAP_H
#define MKDS_PAD_MAP_H

#define PADMAP_BTN_SELECT   0x0001
#define PADMAP_BTN_L3       0x0002
#define PADMAP_BTN_R3       0x0004
#define PADMAP_BTN_START    0x0008
#define PADMAP_BTN_UP       0x0010
#define PADMAP_BTN_RIGHT    0x0020
#define PADMAP_BTN_DOWN     0x0040
#define PADMAP_BTN_LEFT     0x0080
#define PADMAP_BTN_L2       0x0100
#define PADMAP_BTN_R2       0x0200
#define PADMAP_BTN_L1       0x0400
#define PADMAP_BTN_R1       0x0800
#define PADMAP_BTN_TRIANGLE 0x1000
#define PADMAP_BTN_CIRCLE   0x2000
#define PADMAP_BTN_CROSS    0x4000
#define PADMAP_BTN_SQUARE   0x8000

typedef struct {
    float steer;      /* -1..1, + = left (convencao race.h);
                         main converte p/ fx32 (*4096) */
    int steer_pressed; /* edge p/ load do mini-turbo:
                          +1 left, -1 right, 0 nothing */
    int tilt;         /* +1 up, -1 down, 0 neutro */
    int accel, brake, drift, item_use;
    int balloon;      /* segurar L2 enche o balloon (Battle) */
    int look_back;    /* segurar Triangulo/R3: camera behind */
} PadMapRace;

/* buttons = botoes SEGURADOS (pad.buttons, bit ligado =
 * pressionado); lx/ly = eixo ja mesclado com o D-Pad
 * (pad_input.c); prev_lx = lx do tick de corrida anterior
 * (p/ a borda do snaking). Limiar da borda: |lx| cruza 0,5 --
 * D-Pad gera +-1 na hora; no analogico e' curso de ~metade
 * apos a deadzone, por isso snaking fino e' no D-Pad, igual
 * ao DS digital. */
static inline PadMapRace pad_map_race(unsigned buttons,
                                      float lx, float ly,
                                      float prev_lx, float ry)
{
    PadMapRace m;
    m.steer = -lx; /* world espelhado, direction normal (main) */
    m.steer_pressed = 0;
    if (lx < -0.5f && prev_lx >= -0.5f) m.steer_pressed = 1;
    if (lx > 0.5f && prev_lx <= 0.5f) m.steer_pressed = -1;
    /* Tilt so pelo ly mesclado: cima+baixo juntos se anulam no
     * pad_axis_merge_dpad (antes cima vencia sempre no main) e
     * D-Pad vence analogico em sentido contrario. */
    m.tilt = ly < -0.5f ? 1 : ly > 0.5f ? -1 : 0;
    /* DS positional layout: Circle=A (right), Cross=B (bottom),
     * Triangle=X (top, look back), Square=Y (left, minimap,
     * handled in main). Right stick up/down is an alternative
     * throttle/reverse. */
    m.accel = (buttons & PADMAP_BTN_CIRCLE) != 0 || ry < -0.5f;
    m.brake = (buttons & PADMAP_BTN_CROSS) != 0 || ry > 0.5f;
    m.drift = (buttons & (PADMAP_BTN_R1 | PADMAP_BTN_R2)) != 0;
    m.item_use = (buttons & PADMAP_BTN_L1) != 0; /* DS L */
    m.balloon = (buttons & PADMAP_BTN_L2) != 0;
    m.look_back = (buttons & (PADMAP_BTN_TRIANGLE |
                              PADMAP_BTN_R3)) != 0;
    return m;
}

#endif
