/* diag_overlay.c - see diag_overlay.h. Puro: without gsKit, without
 * malloc, without float printf (EE). */
#include <stdio.h>
#include "diag_overlay.h"

void diag_toggle_init(DiagToggle *d)
{
    if (!d) return;
    d->on = 0;
    d->combo_was = 0;
}

int diag_toggle_update(DiagToggle *d, unsigned buttons)
{
    if (!d) return 0;
    int combo = (buttons & DIAG_BTN_L3) && (buttons & DIAG_BTN_R3);
    if (combo && !d->combo_was) d->on = !d->on;
    d->combo_was = combo;
    return d->on;
}

int diag_toggle_on(const DiagToggle *d)
{
    return d && d->on;
}

int diag_pct(unsigned part, unsigned total)
{
    if (!total) return 0;
    unsigned long long p = (unsigned long long)part * 100u / total;
    return p > 999u ? 999 : (int)p;
}

int diag_cpu_pct(const DiagMetrics *m)
{
    if (!m) return 0;
    return diag_pct(m->update_us + m->render_us,
                    DIAG_FRAME_BUDGET_US);
}

char diag_bottleneck(const DiagMetrics *m)
{
    if (!m) return 'V';
    unsigned work = m->update_us + m->render_us;
    unsigned wait = m->frame_us > work ? m->frame_us - work : 0;
    if (wait >= m->update_us && wait >= m->render_us) return 'V';
    return m->render_us >= m->update_us ? 'R' : 'U';
}

/* MB with 1 house in decimos, without float. */
static unsigned mb_x10(unsigned bytes)
{
    return (unsigned)(((unsigned long long)bytes * 10u) /
                      (1024u * 1024u));
}

int diag_overlay_lines(const DiagMetrics *m,
                       char *line1, int cap1,
                       char *line2, int cap2)
{
    if (!m || !line1 || cap1 <= 0 || !line2 || cap2 <= 0)
        return -1;
    unsigned ram10 = mb_x10(m->ram_bytes);
    unsigned vram10 = mb_x10(m->vram_bytes);
    unsigned upd10 = m->update_us / 100u;  /* decimos of ms */
    unsigned ren10 = m->render_us / 100u;
    int n1 = snprintf(line1, (size_t)cap1,
                      "FPS %d.%d  RAM %u.%u/32MB %d%%",
                      m->fps_x10 / 10, m->fps_x10 % 10,
                      ram10 / 10, ram10 % 10,
                      diag_pct(m->ram_bytes,
                               DIAG_RAM_TOTAL_BYTES));
    int n2 = snprintf(line2, (size_t)cap2,
                      "VRAM %u.%u/4MB %d%%  CPU %d%%%c "
                      "U%u.%u R%u.%ums",
                      vram10 / 10, vram10 % 10,
                      diag_pct(m->vram_bytes,
                               DIAG_VRAM_TOTAL_BYTES),
                      diag_cpu_pct(m), diag_bottleneck(m),
                      upd10 / 10, upd10 % 10,
                      ren10 / 10, ren10 % 10);
    if (n1 < 0 || n2 < 0) return -1;
    return n1 + n2;
}
