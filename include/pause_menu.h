/* pause_menu.h - pausa da corrida (frente 11, 2026-12-22).
 *
 * Antes o START na corrida voltava direto ao titulo (portinha
 * completa: limpava o bloco da corrida e recarregava o menu) --
 * o usuario relatou "START restarts the game". No original o
 * START abre a tela de pausa (race_m_pause.NSCR na
 * decompilacao, race_hud_draw.c) com continuar / reiniciar a
 * corrida / sair, e nunca sai sem escolha explicita.
 *
 * Modulo puro (sem gsKit/libpad): maquina de estados do menu
 * de pausa, testavel no host (tests/pause_host_test.c). Os
 * botoes usam os mesmos valores do libpad (PAD_*), com prefixo
 * PAUSE_BTN_ p/ nao depender de <libpad.h> (padrao menu.h).
 * Quem congela a corrida, desenha o painel e executa
 * reiniciar/sair e' o main.c; aqui so transicoes. */
#ifndef MKDS_PAUSE_MENU_H
#define MKDS_PAUSE_MENU_H

#define PAUSE_BTN_START    0x0008
#define PAUSE_BTN_UP       0x0010
#define PAUSE_BTN_DOWN     0x0040
#define PAUSE_BTN_TRIANGLE 0x1000
#define PAUSE_BTN_CIRCLE   0x2000
#define PAUSE_BTN_CROSS    0x4000

typedef enum {
    PAUSE_CHOICE_CONTINUE = 0,
    PAUSE_CHOICE_RESTART,
    PAUSE_CHOICE_QUIT,
    PAUSE_CHOICE_COUNT
} PauseChoice;

typedef enum {
    PAUSE_ACTION_NONE = 0, /* nothing changed in this tick */
    PAUSE_ACTION_OPENED,   /* START opened (freeze a race) */
    PAUSE_ACTION_RESUME,   /* close e resume a race */
    PAUSE_ACTION_RESTART,  /* restart this race (choice) */
    PAUSE_ACTION_QUIT      /* exit p/ o menu (choice explicit) */
} PauseAction;

typedef struct {
    int open;   /* 1 = menu of pause open, race frozen */
    int cursor; /* PauseChoice selected */
} PauseMenu;

void pause_menu_init(PauseMenu *p); /* closed, cursor continue */

/* Um tick de input (pressed = borda de subida, mascara
 * PAUSE_BTN_*; o main injeta UP/DOWN do analogico se quiser).
 * Fechado: so START abre (cursor sempre em CONTINUAR, p/ um
 * X/START repetido nunca cair em reiniciar/sair).
 * Aberto: cima/baixo movem com volta; X confirma a escolha;
 * START ou Triangulo/Circulo retomam direto, qualquer que
 * seja o cursor -- sair/reiniciar so com X na opcao. */
PauseAction pause_menu_update(PauseMenu *p, unsigned pressed);

/* Label of the option ("Continue"/"Restart race"/
 * "Quit to menu"); "" outside of the faixa. */
const char *pause_menu_label(int choice);

#endif
