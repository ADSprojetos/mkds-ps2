/* audio_queue_host_test.c - fase 21: titulo nunca congela no som.
 * Compila src/audio.c no host com stubs (tests/shim_audio) onde
 * audsrv_ch_play_adpcm pode TRAVAR de proposito: prova que as
 * chamadas do loop principal so enfileiram (retornam na hora),
 * o watchdog de tempo real nomeia o comando travado, marca
 * AUDIO_FALHOU e o jogo segue mudo/navegavel.
 * gcc -Wall -Wextra -Itests/shim_audio -Iinclude \
 *   tests/audio_queue_host_test.c src/audio.c -lm -lpthread \
 *   -o /tmp/audio_queue_host_test && /tmp/audio_queue_host_test */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <pthread.h>
#include "audio.h"
#include "kernel.h"
#include "audsrv.h"

char _gp;
const char *assets_boot_family(void) { return "host"; }
/* correcao2: <pasta do ELF>/audsrv.irx generico (host: = dup) */
int assets_elf_dir(char *out, int cap)
{
    if (cap < 6) return 0;
    memcpy(out, "host:", 6);
    return 1;
}

/* ---- stubs EE thread ---- */
#define MAX_TH 32
static ee_thread_t th_reg[MAX_TH];
static int th_next = 1;
int CreateThread(ee_thread_t *th)
{
    if (th_next >= MAX_TH) return -1;
    th_reg[th_next] = *th;
    return th_next++;
}
static void *th_tramp(void *p)
{
    void **a = p;
    void (*fn)(void *) = a[0];
    fn(a[1]);
    return NULL;
}
int StartThread(int tid, void *arg)
{
    void **a = malloc(2 * sizeof(void *));
    a[0] = th_reg[tid].func; a[1] = arg;
    pthread_t t;
    if (pthread_create(&t, NULL, th_tramp, a) != 0) return -1;
    pthread_detach(t);
    return 0;
}
void ExitDeleteThread(void) { pthread_exit(NULL); }
void DelayThread(int usec) { usleep((useconds_t)usec); }
static volatile int hang_load = 0;
static volatile int load_count = 0;
int SifLoadModule(const char *path, int argc, const char *argv)
{ (void)path; (void)argc; (void)argv; load_count++;
  if (hang_load) sleep(10);
  return 1; }
int SifExecModuleBuffer(void *buf, u32 size, int argc,
                        const char *argv, int *res)
{ (void)buf; (void)size; (void)argc; (void)argv; if (res) *res = 0; return 1; }

/* ---- stubs audsrv (play pode travar) ---- */
static volatile int hang_play = 0;
static volatile int play_count = 0;
int audsrv_init(void) { return 0; }
int audsrv_adpcm_init(void) { return 0; }
int audsrv_set_volume(int vol) { (void)vol; return 0; }
int audsrv_load_adpcm(audsrv_adpcm_t *a, void *buf, int size)
{ (void)buf; (void)size; a->pitch = 100; a->loop = 1; return 0; }
int audsrv_ch_play_adpcm(int ch, audsrv_adpcm_t *a)
{
    (void)a;
    play_count++;
    if (hang_play) sleep(10); /* IOP preso: worker trava, main nao */
    return ch < 0 ? 5 : ch;
}
int audsrv_adpcm_set_volume_and_pan(int ch, int vol, int pan)
{ (void)ch; (void)vol; (void)pan; return 0; }
const char *audsrv_get_error_string(void) { return "stub"; }

static int checks, fails;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; \
    printf("FALHOU %d: ", __LINE__); printf(__VA_ARGS__); \
    printf("\n"); } } while (0)

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

/* MK2A sintetico: music_l + music_r + sfx_go, 64 B cada. */
static unsigned char mk2a[4096];
static unsigned int build_mk2a(void)
{
    memset(mk2a, 0x55, sizeof(mk2a));
    memcpy(mk2a, "MK2A", 4);
    const char *names[3] = { "music_l", "music_r", "sfx_go" };
    mk2a[6] = 3; mk2a[7] = 0;                 /* n amostras */
    unsigned int table = 32;
    memcpy(mk2a + 8, &table, 4);              /* ofs_table */
    for (int i = 0; i < 3; i++) {
        unsigned char *e = mk2a + table + i * 32;
        memset(e, 0, 32);
        memcpy(e, names[i], strlen(names[i]));
        unsigned int off = 256 + i * 64, sz = 64;
        memcpy(e + 16, &off, 4);
        memcpy(e + 20, &sz, 4);
    }
    return 512;
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "hang-load") == 0) {
        /* Rota 1 presa no loadfile: watchdog timeout NAO inicia
         * outra rota, marca FALHOU mudo, chamador livre. */
        hang_load = 1;
        unsigned int sz = build_mk2a();
        audio_note_sbv(0, 0);
        double t0 = now_s();
        audio_init_async(mk2a, sz);
        CHECK(now_s() - t0 < 0.2, "init nao bloqueia");
        while (audio_status() != AUDIO_FALHOU && now_s() - t0 < 8)
            usleep(20000);
        CHECK(audio_status() == AUDIO_FALHOU,
              "timeout vira FALHOU (status=%d diag=%s)",
              audio_status(), audio_diag_text());
        CHECK(strstr(audio_diag_text(), "timeout") != NULL,
              "diag nomeia timeout: %s", audio_diag_text());
        CHECK(load_count == 1,
              "nenhuma outra rota iniciada (loads=%d)", load_count);
        printf("audio_queue_host_test hang-load: %d checks, %d falhas\n",
               checks, fails);
        return fails ? 1 : 0;
    }
    unsigned int sz = build_mk2a();
    audio_note_sbv(0, 0);
    audio_init_async(mk2a, sz);
    double t0 = now_s();
    while (audio_status() == AUDIO_CARREGANDO && now_s() - t0 < 5)
        usleep(10000);
    CHECK(audio_status() == AUDIO_PRONTO && audio_ready(),
          "init pronto (status=%d diag=%s)", audio_status(),
          audio_diag_text());
    CHECK(audio_route_used() == 1, "rota 1 arquivo");

    audio_music_start();
    t0 = now_s();
    while (!audio_music_playing() && now_s() - t0 < 3) usleep(5000);
    CHECK(audio_music_playing(), "musica tocando via fila");
    CHECK(strstr(audio_diag_text(), "ok rota 1 tocando") != NULL,
          "diag ok tocando: %s", audio_diag_text());

    /* Fila cheia de SFX nao bloqueia o chamador. */
    t0 = now_s();
    for (int i = 0; i < 500; i++) audio_sfx("sfx_go", 80);
    CHECK(now_s() - t0 < 0.5, "500 sfx enfileirados sem travar");

    /* RPC travado: chamador retorna na hora, watchdog mata audio. */
    usleep(300000); /* drena a fila */
    hang_play = 1;
    t0 = now_s();
    audio_sfx("sfx_go", 80);
    audio_music_stop();
    audio_engine(1, 50);
    double dt = now_s() - t0;
    CHECK(dt < 0.2, "chamadas com IOP travado retornam (%.3fs)", dt);
    t0 = now_s();
    while (audio_status() != AUDIO_FALHOU && now_s() - t0 < 6)
        usleep(20000);
    CHECK(audio_status() == AUDIO_FALHOU,
          "watchdog marca FALHOU (status=%d)", audio_status());
    CHECK(strstr(audio_diag_text(), "travado") != NULL,
          "diag nomeia travado: %s", audio_diag_text());
    CHECK(!audio_ready() && !audio_music_playing(),
          "mudo apos trava");
    /* Retry nao ressuscita nem trava. */
    t0 = now_s();
    audio_init_async(mk2a, sz);
    audio_reload_async(mk2a, sz);
    audio_music_start();
    CHECK(now_s() - t0 < 0.2, "retry pos-trava nao bloqueia");
    CHECK(audio_status() == AUDIO_FALHOU, "segue FALHOU na sessao");

    printf("audio_queue_host_test: %d checks, %d falhas\n",
           checks, fails);
    return fails ? 1 : 0;
}
