/* mem_blocks_host_test.c - arena/blocos/portinha no host.
 * gcc -Wall -Wextra -Itests/shim -Iinclude \
 *     tests/mem_blocks_host_test.c src/mem_blocks.c \
 *     -o /tmp/mem_blocks_host_test */
#include <stdio.h>
#include <string.h>
#include "mem_blocks.h"

static int checks, fails;
#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FALHOU %s:%d: ", __FILE__, __LINE__); \
                   printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static unsigned char arena_mem[1024 * 1024];

int main(void)
{
    /* Arena: alloc alinhado, teto, reset, reserve/commit. */
    MbArena a;
    mb_arena_init(&a, arena_mem, sizeof(arena_mem));
    void *p1 = mb_arena_alloc(&a, 100, 64);
    CHECK(p1 == arena_mem, "primeiro alloc na base");
    void *p2 = mb_arena_alloc(&a, 50, 64);
    CHECK((unsigned char *)p2 - arena_mem == 128,
          "alinhamento 64: off=%d",
          (int)((unsigned char *)p2 - arena_mem));
    CHECK(a.used == 178, "used=%u", a.used);
    CHECK(mb_arena_alloc(&a, sizeof(arena_mem), 64) == NULL,
          "alloc maior que o restante falha");
    CHECK(a.fails == 1, "fails=%d", a.fails);
    CHECK(mb_arena_alloc(&a, 10, 48) == NULL,
          "align nao-potencia-de-dois recusado");
    u32 cap = 0;
    void *slice = mb_arena_reserve(&a, 64, &cap);
    CHECK(slice != NULL && cap == sizeof(arena_mem) - 192,
          "reserve cap=%u", cap);
    CHECK(mb_arena_commit(&a, slice, 1000) == 0, "commit ok");
    CHECK(a.used == 1192, "used pos-commit=%u", a.used);
    CHECK(mb_arena_commit(&a, slice, 10) != 0,
          "commit atras do used recusado");
    u32 peak = a.peak;
    mb_arena_reset(&a);
    CHECK(a.used == 0 && a.peak == peak, "reset mantem peak");
    CHECK(mb_arena_free_bytes(&a) == sizeof(arena_mem),
          "free bytes apos reset");

    /* Bloco do menu real cabe na arena de 5 MB (medido):
     * bundles 3.833.120 + previews 822.816 + alinhamentos. */
    static const u32 bundle_sizes[11] = {
        247968, 387744, 634784, 342976, 150368, 746976,
        337024, 369152, 107200, 313440, 195488
    };
    MbArena menu;
    static unsigned char menu_mem[MB_MENU_ARENA_BYTES];
    mb_arena_init(&menu, menu_mem, MB_MENU_ARENA_BYTES);
    for (int i = 0; i < 11; i++)
        CHECK(mb_arena_alloc(&menu, bundle_sizes[i], 64) != NULL,
              "bundle %d cabe", i);
    for (int i = 0; i < 27; i++)
        CHECK(mb_arena_alloc(&menu, 30475, 64) != NULL,
              "preview %d cabe", i);
    CHECK(menu.used < MB_MENU_ARENA_BYTES,
          "bloco do menu %u < arena %u", menu.used,
          MB_MENU_ARENA_BYTES);
    printf("bloco do menu simulado: %u KB de %u KB\n",
           menu.used / 1024, MB_MENU_ARENA_BYTES / 1024);

    /* Portinhas: menu -> corrida -> menu sem vazamento. */
    mb_init();
    CHECK(mb_current() == MB_NONE, "comeca sem bloco");
    mb_transition_begin(0);
    int leak = mb_transition_end(MB_MENU, menu.used);
    CHECK(leak == 0x7fffffff, "1a carga sem comparacao");
    CHECK(mb_current() == MB_MENU && mb_menu_loads() == 1,
          "bloco menu ativo");
    mb_transition_begin(menu.used);
    CHECK(mb_current() == MB_NONE, "portinha: nenhum bloco");
    mb_transition_end(MB_RACE, 9u * 1024u * 1024u);
    CHECK(mb_current() == MB_RACE && mb_race_loads() == 1,
          "bloco corrida ativo");
    mb_transition_begin(9u * 1024u * 1024u);
    leak = mb_transition_end(MB_MENU, menu.used);
    CHECK(leak == 0, "volta ao menu sem vazamento: %d", leak);
    /* vazamento simulado: menu volta maior */
    mb_transition_begin(menu.used);
    mb_transition_end(MB_RACE, 9u * 1024u * 1024u);
    mb_transition_begin(9u * 1024u * 1024u);
    leak = mb_transition_end(MB_MENU, menu.used + 65536);
    CHECK(leak == 65536, "vazamento detectado: %d", leak);
    CHECK(mb_transition_count() == 5, "portinhas=%d",
          mb_transition_count());
    char line[128];
    mb_diag_line(line, sizeof(line), &menu);
    CHECK(strstr(line, "bloco MENU") != NULL, "diag: %s", line);
    CHECK(strstr(line, "vazamento 64KB") != NULL, "diag: %s", line);
    printf("%s\n", line);

    printf("mem_blocks: %d checks, %d falhas\n", checks, fails);
    return fails ? 1 : 0;
}
