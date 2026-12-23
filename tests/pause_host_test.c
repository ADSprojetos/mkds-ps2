/* pause_host_test.c - pausa da corrida + toggle de
 * diagnostico (frente 11, modulos puros).
 * gcc -Wall -Wextra -Iinclude tests/pause_host_test.c \
 *     src/pause_menu.c src/diag_overlay.c \
 *     -o /tmp/pause_host_test && /tmp/pause_host_test */
#include <stdio.h>
#include <string.h>
#include "pause_menu.h"
#include "diag_overlay.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FALHA %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void)
{
    PauseMenu p;
    pause_menu_init(&p);
    CHECK(!p.open && p.cursor == PAUSE_CHOICE_CONTINUE);

    /* Fechado: nada abre alem do START (X nao sai/reinicia). */
    CHECK(pause_menu_update(&p, PAUSE_BTN_CIRCLE) ==
          PAUSE_ACTION_NONE && !p.open);
    CHECK(pause_menu_update(&p, PAUSE_BTN_DOWN) ==
          PAUSE_ACTION_NONE && !p.open);

    /* START abre em Continuar; START de novo retoma. */
    CHECK(pause_menu_update(&p, PAUSE_BTN_START) ==
          PAUSE_ACTION_OPENED && p.open &&
          p.cursor == PAUSE_CHOICE_CONTINUE);
    CHECK(pause_menu_update(&p, PAUSE_BTN_START) ==
          PAUSE_ACTION_RESUME && !p.open);

    /* Reabrir sempre volta o cursor p/ Continuar. */
    pause_menu_update(&p, PAUSE_BTN_START);
    pause_menu_update(&p, PAUSE_BTN_DOWN);
    pause_menu_update(&p, PAUSE_BTN_DOWN);
    CHECK(p.cursor == PAUSE_CHOICE_QUIT);
    /* Triangulo cancela mesmo com cursor em Sair. */
    CHECK(pause_menu_update(&p, PAUSE_BTN_CROSS) ==
          PAUSE_ACTION_RESUME && !p.open);
    pause_menu_update(&p, PAUSE_BTN_START);
    CHECK(p.cursor == PAUSE_CHOICE_CONTINUE);

    /* Navegacao com volta nos dois sentidos. */
    pause_menu_update(&p, PAUSE_BTN_UP);
    CHECK(p.cursor == PAUSE_CHOICE_QUIT);
    pause_menu_update(&p, PAUSE_BTN_DOWN);
    CHECK(p.cursor == PAUSE_CHOICE_CONTINUE);
    pause_menu_update(&p, PAUSE_BTN_DOWN);
    CHECK(p.cursor == PAUSE_CHOICE_RESTART);

    /* START+X no mesmo tick retoma, nunca reinicia. */
    CHECK(pause_menu_update(&p, PAUSE_BTN_START |
                            PAUSE_BTN_CIRCLE) ==
          PAUSE_ACTION_RESUME && !p.open);

    /* X em Reiniciar / Sair / Continuar. */
    pause_menu_update(&p, PAUSE_BTN_START);
    pause_menu_update(&p, PAUSE_BTN_DOWN);
    CHECK(pause_menu_update(&p, PAUSE_BTN_CIRCLE) ==
          PAUSE_ACTION_RESTART && !p.open);
    pause_menu_update(&p, PAUSE_BTN_START);
    pause_menu_update(&p, PAUSE_BTN_DOWN);
    pause_menu_update(&p, PAUSE_BTN_DOWN);
    CHECK(pause_menu_update(&p, PAUSE_BTN_CIRCLE) ==
          PAUSE_ACTION_QUIT && !p.open);
    pause_menu_update(&p, PAUSE_BTN_START);
    CHECK(pause_menu_update(&p, PAUSE_BTN_CIRCLE) ==
          PAUSE_ACTION_RESUME && !p.open);

    /* Circulo tambem retoma; rotulos. */
    pause_menu_update(&p, PAUSE_BTN_START);
    CHECK(pause_menu_update(&p, PAUSE_BTN_CIRCLE) ==
          PAUSE_ACTION_RESUME && !p.open);
    CHECK(strcmp(pause_menu_label(PAUSE_CHOICE_CONTINUE),
                 "Continue") == 0);
    CHECK(strcmp(pause_menu_label(PAUSE_CHOICE_RESTART),
                 "Restart race") == 0);
    CHECK(strcmp(pause_menu_label(PAUSE_CHOICE_QUIT),
                 "Quit to menu") == 0);
    CHECK(pause_menu_label(99)[0] == 0);
    CHECK(pause_menu_update(NULL, PAUSE_BTN_START) ==
          PAUSE_ACTION_NONE);

    /* Diagnostico: desligado por padrao, L3+R3 alterna na
     * (frente 26: L2+R2 colidia com balao/drift)
     * borda, segurar nao repete, soltar um e reapertar alterna. */
    DiagToggle d;
    diag_toggle_init(&d);
    CHECK(!diag_toggle_on(&d));
    CHECK(diag_toggle_update(&d, 0) == 0);
    CHECK(diag_toggle_update(&d, 0x0100 | 0x0200) == 0);
    /* L2+R2 = balao+drift, nao diag (frente 26) */
    CHECK(diag_toggle_update(&d, DIAG_BTN_L3) == 0);
    CHECK(diag_toggle_update(&d, DIAG_BTN_R3) == 0);
    CHECK(diag_toggle_update(&d, DIAG_BTN_L3 | DIAG_BTN_R3) == 1);
    CHECK(diag_toggle_update(&d, DIAG_BTN_L3 | DIAG_BTN_R3) == 1);
    CHECK(diag_toggle_update(&d, DIAG_BTN_L3) == 1);
    CHECK(diag_toggle_update(&d, DIAG_BTN_L3 | DIAG_BTN_R3) == 0);
    CHECK(diag_toggle_update(&d, 0) == 0);
    CHECK(diag_toggle_update(&d, DIAG_BTN_L3 | DIAG_BTN_R3) == 1);
    CHECK(diag_toggle_on(&d) && !diag_toggle_on(NULL));
    CHECK(diag_toggle_update(NULL, DIAG_BTN_L3 | DIAG_BTN_R3) == 0);

    printf(fails ? "pause_host_test: %d falhas\n"
                 : "pause_host_test OK\n", fails);
    return fails ? 1 : 0;
}
