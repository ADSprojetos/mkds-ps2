/* asset_stream_host_test.c - registro/budget/fila/eviction no host.
 * gcc -Wall -Wextra -Itests/shim -Iinclude \
 *     tests/asset_stream_host_test.c src/asset_stream.c \
 *     -o /tmp/asset_stream_host_test */
#include <stdio.h>
#include <string.h>
#include "asset_stream.h"

static int checks, fails;
#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FALHOU %s:%d: ", __FILE__, __LINE__); \
                   printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static int load_ok(void *ctx) { return *(int *)ctx; }
static int load_fail(void *ctx) { (void)ctx; return -1; }
static int load_later(void *ctx)
{
    int *n = (int *)ctx;
    if (++(*n) < 3) return 0; /* reagenda 2x, depois carrega */
    return 1234;
}

static int evict_calls[AS_MAX_ENTRIES];
static int evict_cb(int id, void *ctx)
{
    (void)ctx;
    evict_calls[id]++;
    const AsEntry *e = as_entry(id);
    int bytes = e ? (int)e->bytes : 0;
    as_mark_evicted(id);
    return bytes;
}

int main(void)
{
    as_init();
    AsStats s;

    /* Registro + dedup */
    int a = as_register("ui/title.mk2u", AS_CAT_UI);
    int b = as_register("ui/menu.mk2u", AS_CAT_UI);
    int c = as_register("ui/cup.mk2u", AS_CAT_UI);
    int d = as_register("ui/char.mk2u", AS_CAT_UI);
    CHECK(a >= 0 && b >= 0 && c >= 0 && d >= 0, "registro");
    CHECK(as_register("ui/title.mk2u", AS_CAT_UI) == a,
          "mesmo nome = mesmo id");
    as_set_pinned(a, 1);
    as_set_pinned(b, 1);
    as_mark_resident(a, 247968);
    as_mark_resident(b, 387744);
    as_tick(); as_mark_resident(c, 746976);
    as_tick(); as_mark_resident(d, 342976);
    as_stats(&s);
    CHECK(s.resident_bytes == 247968u + 387744u + 746976u + 342976u,
          "residente soma %u", s.resident_bytes);
    CHECK(s.peak_bytes == s.resident_bytes, "pico acompanha");
    CHECK(as_resident_count(AS_CAT_UI) == 4, "4 bundles UI");

    /* Budget UI = 2 MB: mais um bundle grande nao cabe */
    CHECK(!as_can_reside(AS_CAT_UI, 634784), "budget UI barra engine");
    CHECK(as_can_reside(AS_CAT_UI, 100000), "bundle pequeno cabe");

    /* Eviction LRU: pinned (title/menu) nunca sai; cup e' mais
     * antigo que char, sai primeiro. */
    u32 freed = as_evict_lru(AS_CAT_UI, 800000, 4, -1, evict_cb, NULL);
    CHECK(freed >= 800000, "liberou %u", freed);
    CHECK(as_entry(a)->state == AS_RESIDENT, "title pinned fica");
    CHECK(as_entry(b)->state == AS_RESIDENT, "menu pinned fica");
    CHECK(as_entry(c)->state == AS_EVICTED, "cup (LRU) saiu");
    CHECK(as_entry(d)->state == AS_EVICTED, "char saiu p/ fechar 800K");
    as_stats(&s);
    CHECK(s.evictions == 2, "2 evictions, %d", s.evictions);
    CHECK(s.peak_bytes > s.resident_bytes, "pico guarda o maximo");

    /* refs > 0 protege da eviction */
    as_mark_resident(c, 746976);
    as_ref(c);
    freed = as_evict_lru(AS_CAT_UI, 1000000, 4, -1, evict_cb, NULL);
    CHECK(freed == 0, "com ref/pinned nada sai (%u)", freed);
    as_unref(c);

    /* Fila: prioridade essencial > proximo > opcional, dedup,
     * orcamento por frame e reagendamento. */
    int sz1 = 30000, sz2 = 30000, sz3 = 30000, later = 0;
    CHECK(as_queue_push("karts/k01.mk2m", AS_CAT_PREVIEW,
                        AS_PRIO_OPTIONAL, 30000, load_ok, &sz1) == 1,
          "push opcional");
    CHECK(as_queue_push("karts/k01.mk2m", AS_CAT_PREVIEW,
                        AS_PRIO_OPTIONAL, 30000, load_ok, &sz1) == 0,
          "push duplicado evitado");
    CHECK(as_queue_push("karts/k02.mk2m", AS_CAT_PREVIEW,
                        AS_PRIO_NEXT, 30000, load_ok, &sz2) == 1,
          "push proximo");
    CHECK(as_queue_push("karts/k03.mk2m", AS_CAT_PREVIEW,
                        AS_PRIO_ESSENTIAL, 30000, load_ok, &sz3) == 1,
          "push essencial");
    CHECK(as_queue_push("audio/a000.mk2a", AS_CAT_AUDIO,
                        AS_PRIO_NEXT, 1000, load_later, &later) == 1,
          "push reagendavel");
    CHECK(as_queue_pending() == 4, "fila com 4");
    /* Orcamento de 32 KB/frame: so o essencial (30 KB) processa. */
    int done = as_queue_process(32 * 1024, 8);
    CHECK(done == 1, "1 job no orcamento, %d", done);
    int k03 = as_find("karts/k03.mk2m", AS_CAT_PREVIEW);
    CHECK(k03 >= 0 && as_entry(k03)->state == AS_RESIDENT,
          "essencial carregou primeiro");
    CHECK(as_queue_pending() == 3, "restam 3");
    /* Sem orcamento apertado: proximo, reagendavel (0), para. */
    done = as_queue_process(1024 * 1024, 8);
    CHECK(done == 2, "proximo + reagendamento, %d", done);
    done = as_queue_process(1024 * 1024, 8);
    done += as_queue_process(1024 * 1024, 8);
    CHECK(as_queue_pending() == 0, "fila drenou");
    int a000 = as_find("audio/a000.mk2a", AS_CAT_AUDIO);
    CHECK(a000 >= 0 && as_entry(a000)->state == AS_RESIDENT &&
          as_entry(a000)->bytes == 1234, "reagendado carregou");

    /* Falha de carga conta e sai da fila */
    CHECK(as_queue_push("karts/k99.mk2m", AS_CAT_PREVIEW,
                        AS_PRIO_OPTIONAL, 100, load_fail, NULL) == 1,
          "push que falha");
    as_queue_process(1024 * 1024, 8);
    as_stats(&s);
    CHECK(s.load_failures == 1, "1 falha registrada");
    CHECK(s.dup_prevented >= 1, "duplicadas evitadas contadas");

    /* Categoria agregada (cache) entra no total e no pico */
    u32 before = s.resident_bytes;
    as_set_category_bytes(AS_CAT_CACHE, 860000);
    as_stats(&s);
    CHECK(s.resident_bytes == before + 860000u, "cache no total");
    CHECK(s.resident_by_cat[AS_CAT_CACHE] == 860000u, "cache por cat");

    /* Diagnostico curto e legivel */
    char diag[96];
    int n = as_diag_line(diag, sizeof(diag));
    CHECK(n > 0 && n < (int)sizeof(diag), "diag cabe: %s", diag);
    CHECK(strstr(diag, "mem ") && strstr(diag, "fila"),
          "diag tem mem/fila: %s", diag);
    printf("diag: %s\n", diag);

    printf("%s: %d checks, %d falhas\n",
           fails ? "FALHOU" : "OK", checks, fails);
    return fails ? 1 : 0;
}
