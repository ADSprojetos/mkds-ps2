/* pause_menu.c - see pause_menu.h. Pure: without gsKit/libpad. */
#include "pause_menu.h"

void pause_menu_init(PauseMenu *p)
{
    if (!p) return;
    p->open = 0;
    p->cursor = PAUSE_CHOICE_CONTINUE;
}

const char *pause_menu_label(int choice)
{
    switch (choice) {
    case PAUSE_CHOICE_CONTINUE: return "Continue";
    case PAUSE_CHOICE_RESTART:  return "Restart race";
    case PAUSE_CHOICE_QUIT:     return "Quit to menu";
    default:                    return "";
    }
}

PauseAction pause_menu_update(PauseMenu *p, unsigned pressed)
{
    if (!p) return PAUSE_ACTION_NONE;
    if (!p->open) {
        if (pressed & PAUSE_BTN_START) {
            p->open = 1;
            p->cursor = PAUSE_CHOICE_CONTINUE;
            return PAUSE_ACTION_OPENED;
        }
        return PAUSE_ACTION_NONE;
    }
    /* START/cancelar retomam antes de qualquer confirmacao:
     * START+X no mesmo tick nunca reinicia nem sai. */
    if (pressed & (PAUSE_BTN_START | PAUSE_BTN_CROSS)) { /* DS B */
        p->open = 0;
        return PAUSE_ACTION_RESUME;
    }
    if (pressed & PAUSE_BTN_UP)
        p->cursor = (p->cursor + PAUSE_CHOICE_COUNT - 1) %
                    PAUSE_CHOICE_COUNT;
    if (pressed & PAUSE_BTN_DOWN)
        p->cursor = (p->cursor + 1) % PAUSE_CHOICE_COUNT;
    if (pressed & PAUSE_BTN_CIRCLE) { /* DS A */
        int choice = p->cursor;
        p->open = 0;
        if (choice == PAUSE_CHOICE_RESTART)
            return PAUSE_ACTION_RESTART;
        if (choice == PAUSE_CHOICE_QUIT)
            return PAUSE_ACTION_QUIT;
        return PAUSE_ACTION_RESUME;
    }
    return PAUSE_ACTION_NONE;
}
