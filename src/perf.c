/* perf.c - see perf.h. Pure: without gsKit, without malloc, without float. */
#include <stdio.h>
#include <string.h>
#include "perf.h"

void perf_init(PerfStats *p)
{
    if (p) memset(p, 0, sizeof(*p));
}

int perf_should_render(unsigned tick)
{
    return (tick & 1u) == 0;
}

static unsigned ema(unsigned cur, unsigned sample)
{
    if (!cur) return sample;
    /* alpha 1/8: stable in the screen, reage in ~8 frames (~0,27 s) */
    int diff = (int)sample - (int)cur;
    return (unsigned)((int)cur + diff / 8);
}

void perf_present(PerfStats *p, unsigned frame_us,
                  unsigned update_us, unsigned render_us)
{
    if (!p) return;
    p->presents++;
    if (frame_us > PERF_GAP_US) { p->gaps++; return; } /* loading */
    if (update_us > 100000u) update_us = 100000u;
    if (render_us > 100000u) render_us = 100000u;
    p->update_us_avg = ema(p->update_us_avg, update_us);
    p->render_us_avg = ema(p->render_us_avg, render_us);
    if (!frame_us) return; /* first present: without previous */
    p->last_frame_us = frame_us;
    p->frame_us[p->head] = frame_us;
    p->head = (p->head + 1) % PERF_WINDOW;
    if (p->count < PERF_WINDOW) p->count++;
}

static int fps_x10_from_us(unsigned us)
{
    if (!us) return 0;
    return (int)(10000000u / us); /* 1e6 us/s * 10 / us */
}

int perf_fps_now_x10(const PerfStats *p)
{
    return p ? fps_x10_from_us(p->last_frame_us) : 0;
}

unsigned perf_frame_avg_us(const PerfStats *p)
{
    if (!p || !p->count) return 0;
    unsigned long long sum = 0;
    for (int i = 0; i < p->count; i++) sum += p->frame_us[i];
    return (unsigned)(sum / (unsigned)p->count);
}

unsigned perf_frame_peak_us(const PerfStats *p)
{
    unsigned peak = 0;
    if (!p) return 0;
    for (int i = 0; i < p->count; i++)
        if (p->frame_us[i] > peak) peak = p->frame_us[i];
    return peak;
}

int perf_fps_avg_x10(const PerfStats *p)
{
    return fps_x10_from_us(perf_frame_avg_us(p));
}

int perf_fps_min_x10(const PerfStats *p)
{
    return fps_x10_from_us(perf_frame_peak_us(p));
}

int perf_diag_line(const PerfStats *p, char *out, int cap)
{
    if (!p || !out || cap <= 0) return -1;
    int now = perf_fps_now_x10(p);
    int avg = perf_fps_avg_x10(p);
    int min = perf_fps_min_x10(p);
    unsigned ft = perf_frame_avg_us(p) / 100u;   /* decimos of ms */
    unsigned pk = perf_frame_peak_us(p) / 100u;
    unsigned upd = p->update_us_avg / 100u;
    unsigned ren = p->render_us_avg / 100u;
    return snprintf(out, (size_t)cap,
                    "%d.%dfps avg%d.%d min%d.%d ft%u.%u/%u.%ums "
                    "upd%u.%u ren%u.%u",
                    now / 10, now % 10, avg / 10, avg % 10,
                    min / 10, min % 10,
                    ft / 10, ft % 10, pk / 10, pk % 10,
                    upd / 10, upd % 10, ren / 10, ren % 10);
}
