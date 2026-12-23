/* Assets externos (recomps PS2): nada de asset Nintendo no ELF.
 * Fase 3.5, teste do Rhuan no PS2 real (OPL, HD exFAT, TV de tubo):
 * os arquivos ESTAVAM em mass:/MKDSPS2/assets/ (foto do uLaunchELF),
 * mas o ELF nao carregava driver USB nenhum -- quem lancou (OPL/
 * uLaunchELF) nao deixa a pilha mass: viva p/ o aplicativo, entao
 * todo fopen("mass:...") falhava. Correcao: pilha BDM embutida
 * (iomanX+fileXio+bdm+bdmfs_fatfs+usbd+usbmass_bd, ps2dev) carregada
 * por assets_mass_init() quando o ELF veio de mass:/mass0:, com
 * espera de montagem e cada retorno no diagnostico.
 * Busca (sem duplicar "assets"), nome minusculo e MAIUSCULO:
 *   <pasta do ELF>/assets/, <pasta do ELF>/,
 *   mass:/MKDSPS2/assets/, mass0:/MKDSPS2/assets/,
 *   mass:/APPS/MKDSPS2/assets/, mass0:/APPS/MKDSPS2/assets/,
 *   host:assets/, host:, host:MKDSPS2/assets/,
 *   mc0:/MKDSPS2/assets/, cdrom0:\\ASSETS\\, cdrom0:\\
 * Cada tentativa vai p/ assets_report(), mostrado na tela sem assets.
 *
 * FASE 14 (frente E, "taking too long to load" no PCSX2):
 * o caminho selecionar-pista->corrida lia 21 arquivos / ~3,4 MB a
 * cada corrida, sem nenhum cache, e CADA arquivo repetia a busca
 * inteira de pastas: se os assets nao estivessem na 1a pasta, eram
 * ate 12 pastas x 2 (minusculo+MAIUSCULO) fopen por arquivo --
 * incluindo mass:/mc0:/cdrom0: inexistentes no PCSX2 host, cujo
 * fopen pode custar timeout de IOP/CDVD. Correcoes (so aqui, sem
 * mudar formato nem ordem de fallback):
 *  1) pasta fixada: a 1a pasta que entrega um arquivo vira a 1a
 *     tentativa de todos os proximos (fallback completo mantido);
 *  2) pastas do mesmo aparelho do ELF vem antes das outras
 *     (host: no PCSX2 nao sonda mass/mc/cdrom antes de achar);
 *  3) nome MAIUSCULO so no cdrom0: (ISO9660); host/mass/mc sao
 *     case-insensitive, a 2a sonda era fopen jogado fora;
 *  4) cache de conteudo (<=2 MB, arquivo <=1,1 MB, sem .mk2a/ui/
 *     fonte, que tem dono proprio/dedup no main): pista/karts/
 *     piloto/countdown/mk2r relidos a cada corrida/GP/preview
 *     viram memcpy. malloc falhou = sem cache, nunca erro;
 *  5) cache negativo: arquivo opcional ausente (assets antigos:
 *     countdown, drivers, vozes, ghosts) nao re-sonda 12 pastas
 *     a cada corrida. Limpo em assets_init/assets_mass_init
 *     (volume mass que monta depois nao fica "absent" p/ sempre);
 *  6) sem printf por arquivo carregado (printf EE->IOP no PCSX2 e'
 *     RPC sincrono; o diagnostico continua em assets_report());
 *  7) callback de progresso opcional (assets_set_progress_cb):
 *     o main pode redesenhar a tela "Loading... N%" apos cada
 *     arquivo, em vez de tela parada a carga inteira. NULL =
 *     comportamento antigo. Estatisticas em assets_load_stats().
 * assets_load_file continua sendo chamado so da thread principal
 * (a thread de audio nao le arquivo), entao os caches nao tem lock.
 *
 * FASE 15 frente D (PS2 real + ISO: "leitura muito pesada, visual
 * todo bugado"): apos o 1o arquivo entregue, a busca TRAVA no
 * aparelho que entregou (g_lock_family). Antes, todo arquivo
 * opcional ausente na ISO sondava tambem mass:/host:/mc0: -- no
 * PS2 real host: nao existe e mass: nao tem driver no boot ISO,
 * e cada fopen desses pode custar timeout de IOP (o mesmo tipo
 * de espera que a rota de audio sofria tentando host: primeiro).
 * A 1a busca continua completa (assets onde estiverem); depois
 * do lock, arquivo ausente = ausente no aparelho certo, rapido.
 * Tradeoff assumido: assets divididos entre dois aparelhos nao
 * sao mais juntados depois do 1o acerto. NULL em name/buf vira
 * -1 (antes: crash no memcpy/fread -- ex. kart_bufs[i] NULL no
 * fallback de load_race_assets).
 *
 * FASE 16 frente D ("ONLY THE FIGURE-8 TRACK WORKS"): com os
 * assets completos as 32 pistas+6 arenas abrem (host test
 * tests/tracks_host_test.c); a t00 e' a UNICA com fallback p/
 * arquivos da raiz (track.mk2m/race.mk2r), entao esse sintoma =
 * arquivos de subpasta (tracks/ karts/ audio/ ui/) nao achados
 * no aparelho do usuario (copia incompleta/sem subpastas, pasta
 * assets dentro de assets, ou ISO sem ";1" no cdrom0). Defesas:
 *  1) variantes de nome: "tracks/t01.mk2m" tambem tenta
 *     "t01.mk2m" (copia achatada) e "assets/tracks/t01.mk2m"
 *     (assets dentro de assets / pasta-pai na lista de dirs);
 *  2) cdrom0 tenta MAIUSCULO+";1" (o audio.c ja usava
 *     "cdrom0:\\AUDSRV.IRX;1"; aqui faltava o sufixo ISO9660);
 *  3) assets_last_missing() nomeia o ultimo arquivo que falhou
 *     e o motivo (ausente/grande/vazio) p/ a tela de erro --
 *     nunca voltar mudo p/ o menu;
 *  4) report vira anel: cheio, descarta a metade velha (antes
 *     as falhas tardias, ex. a pista escolhida, sumiam). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <kernel.h>
#include <loadfile.h>
#include <delaythread.h>
/* fileXio_rpc.h barra o uso direto no newlib; only precisamos do init */
extern int fileXioInit(void);
#include "mkds_ps2.h"
#include "asset_stream.h"
#include "iomanx_irx.h"
#include "filexio_irx.h"
#include "bdm_irx.h"
#include "bdmfs_fatfs_irx.h"
#include "usbd_irx.h"
#include "usbmass_bd_irx.h"

#define MAX_DIRS 20
static char g_dirs[MAX_DIRS][128];
static int g_ndirs = 0;
static int g_pin = -1; /* folder that entregou o last file */
static int g_upper_first; /* cdrom ISO9660: MAIUSCULO already acertou */
static int g_cdrom_semi;  /* phase 16: cdrom only opened with ";1" */
static char g_last_missing[160] = ""; /* phase 16: diag nomeado */
static char g_boot_family[16] = ""; /* device do argv0 (cdrom...) */
static char g_lock_family[16] = ""; /* device do 1o acerto */
static char g_report[4096];
static char g_argv0[160];
static int g_report_len = 0;
/* Correcao2: diagnostico acumulado p/ o titulo. BDM: quantos
 * dos 6 IRX subiram (ret>=0) e se o volume montou (caminho da
 * sonda que acertou). Sem tentativa (host/cdrom) fica "bdm=no". */
static int g_bdm_tried, g_bdm_ok, g_bdm_n;
static char g_bdm_mount[96] = "";

/* Estatisticas/progresso (phase 14): sondas = fopen tentados. */
static int g_stat_probes, g_stat_files, g_stat_cache_hits;
static int g_stat_neg_hits;
static u32 g_stat_bytes;
static u32 g_sess_bytes;
static int g_sess_files;
static AssetsProgressCb g_progress_cb;
static AssetsPulseCb g_pulse_cb; /* correcao2: pulso no fread */
static void *g_pulse_ctx;
static void *g_progress_ctx;

void assets_set_progress_cb(AssetsProgressCb cb, void *ctx)
{
    g_progress_cb = cb;
    g_progress_ctx = ctx;
}

void assets_set_pulse_cb(AssetsPulseCb cb, void *ctx)
{
    g_pulse_cb = cb;
    g_pulse_ctx = ctx;
}

void assets_progress_reset(void)
{
    g_sess_bytes = 0;
    g_sess_files = 0;
}

void assets_load_stats(int *probes, int *files, u32 *bytes,
                       int *cache_hits, int *neg_hits)
{
    if (probes) *probes = g_stat_probes;
    if (files) *files = g_stat_files;
    if (bytes) *bytes = g_stat_bytes;
    if (cache_hits) *cache_hits = g_stat_cache_hits;
    if (neg_hits) *neg_hits = g_stat_neg_hits;
}

static void progress_note(const char *name, int file_bytes)
{
    g_sess_files++;
    if (file_bytes > 0) g_sess_bytes += (u32)file_bytes;
    if (g_progress_cb)
        g_progress_cb(name, file_bytes, g_sess_bytes, g_sess_files,
                      g_progress_ctx);
}

/* ---- cache of conteudo (phase 14) ---- */
#define CACHE_MAX_ENTRIES 40 /* phase 19: 27 previews + pista/karts */
#define CACHE_MAX_FILE (1152 * 1024) /* track larger: ~1,06 MB */
#define CACHE_CAP_BYTES (2 * 1024 * 1024)
typedef struct {
    char name[64];
    u8 *data;
    u32 size;
    unsigned age; /* LRU: smaller = more old */
} CacheEntry;
static CacheEntry g_cache[CACHE_MAX_ENTRIES];
static u32 g_cache_bytes;
static unsigned g_cache_clock;

static int cacheable(const char *name, u32 size)
{
    int n = (int)strlen(name);
    if (size == 0 || size > CACHE_MAX_FILE) return 0;
    if (n >= 64) return 0;
    /* .mk2a da pista: main ja dedup por nome e o upload SPU2
     * domina. Vozes (audio/voiceNN.mk2a, <=82 KB) entram: a cada
     * pista do GP o main rele as 8 (~500 KB) porque a musica
     * trocou, mesmo com o mesmo elenco. ui/ e font.mk2f:
     * carregados 1x e retidos pelo dono (copia aqui so dobraria
     * a RAM e expulsaria a pista do cache). */
    if (n > 5 && strcmp(name + n - 5, ".mk2a") == 0 &&
        strncmp(name, "audio/voice", 11) != 0) return 0;
    if (strncmp(name, "ui/", 3) == 0) return 0;
    if (strncmp(name, "ghosts/", 7) == 0) return 0; /* 32 files TT */
    if (strcmp(name, "font.mk2f") == 0) return 0;
    return 1;
}

static CacheEntry *cache_find(const char *name)
{
    for (int i = 0; i < CACHE_MAX_ENTRIES; i++)
        if (g_cache[i].data && strcmp(g_cache[i].name, name) == 0)
            return &g_cache[i];
    return NULL;
}

static void cache_evict_oldest(void)
{
    CacheEntry *old = NULL;
    for (int i = 0; i < CACHE_MAX_ENTRIES; i++)
        if (g_cache[i].data &&
            (!old || g_cache[i].age < old->age))
            old = &g_cache[i];
    if (!old) return;
    g_cache_bytes -= old->size;
    as_set_category_bytes(AS_CAT_CACHE, g_cache_bytes);
    free(old->data);
    old->data = NULL;
    old->name[0] = 0;
    old->size = 0;
}

static void cache_store(const char *name, const void *buf, u32 size)
{
    if (!cacheable(name, size) || cache_find(name)) return;
    while (g_cache_bytes + size > CACHE_CAP_BYTES) {
        u32 before = g_cache_bytes;
        cache_evict_oldest();
        if (g_cache_bytes == before) return; /* nothing p/ expulsar */
    }
    CacheEntry *slot = NULL;
    for (int i = 0; i < CACHE_MAX_ENTRIES; i++)
        if (!g_cache[i].data) { slot = &g_cache[i]; break; }
    if (!slot) { /* full of entries pequenas: expulsa a velha */
        cache_evict_oldest();
        for (int i = 0; i < CACHE_MAX_ENTRIES; i++)
            if (!g_cache[i].data) { slot = &g_cache[i]; break; }
        if (!slot) return;
    }
    slot->data = malloc(size);
    if (!slot->data) return; /* without RAM p/ cache: segue without it */
    memcpy(slot->data, buf, size);
    snprintf(slot->name, sizeof(slot->name), "%s", name);
    slot->size = size;
    slot->age = ++g_cache_clock;
    g_cache_bytes += size;
    as_set_category_bytes(AS_CAT_CACHE, g_cache_bytes);
}

/* Blocos de memoria (2026-12-22, "door"): limpa TODO o
 * cache de conteudo e devolve os bytes liberados. Chamado na
 * transicao menu<->corrida: o cache e' do bloco que esta
 * saindo (previews/karts no menu, pista/karts/vozes na
 * corrida) e nao pode atravessar a portinha ocupando RAM do
 * bloco seguinte. O cache negativo FICA: arquivo opcional
 * ausente continua ausente nos dois blocos, e limpar so
 * custaria sondas de novo no USB. */
u32 assets_cache_clear(void)
{
    u32 freed = g_cache_bytes;
    for (int i = 0; i < CACHE_MAX_ENTRIES; i++) {
        free(g_cache[i].data);
        g_cache[i].data = NULL;
        g_cache[i].name[0] = 0;
        g_cache[i].size = 0;
        g_cache[i].age = 0;
    }
    g_cache_bytes = 0;
    as_set_category_bytes(AS_CAT_CACHE, 0);
    return freed;
}
u32 assets_cache_bytes(void) { return g_cache_bytes; }

/* ---- cache negativo: name absent in all as folders ---- */
#define NEG_MAX 48
static char g_neg[NEG_MAX][64];
static int g_neg_next;

static int neg_contains(const char *name)
{
    if (strlen(name) >= 64) return 0;
    for (int i = 0; i < NEG_MAX; i++)
        if (g_neg[i][0] && strcmp(g_neg[i], name) == 0) return 1;
    return 0;
}

static void neg_add(const char *name)
{
    if (strlen(name) >= 64 || neg_contains(name)) return;
    snprintf(g_neg[g_neg_next], sizeof(g_neg[0]), "%s", name);
    g_neg_next = (g_neg_next + 1) % NEG_MAX;
}

static void neg_clear(void)
{
    memset(g_neg, 0, sizeof(g_neg));
    g_neg_next = 0;
}

static void report_add(const char *line)
{
    int n = (int)strlen(line);
    if (n + 1 >= (int)sizeof(g_report)) return;
    if (g_report_len + n + 1 >= (int)sizeof(g_report)) {
        /* fase 16: anel -- descarta a metade velha alinhando na
         * proxima linha, p/ a falha recente sempre caber */
        int cut = g_report_len / 2;
        while (cut < g_report_len && g_report[cut] != '\n') cut++;
        if (cut < g_report_len) cut++;
        memmove(g_report, g_report + cut, g_report_len - cut);
        g_report_len -= cut;
        g_report[g_report_len] = 0;
    }
    memcpy(g_report + g_report_len, line, n);
    g_report_len += n;
    g_report[g_report_len++] = '\n';
    g_report[g_report_len] = 0;
}

static void add_dir(const char *dir)
{
    if (!dir || !dir[0] || g_ndirs >= MAX_DIRS) return;
    for (int i = 0; i < g_ndirs; i++)
        if (strcmp(g_dirs[i], dir) == 0) return;
    snprintf(g_dirs[g_ndirs], sizeof(g_dirs[0]), "%s", dir);
    g_ndirs++;
}

/* Familia do aparelho: "mass0:"/"mass:" = mass, "mc0:" = mc,
 * "cdrom0:" = cdrom, "host:" = host. */
static void device_family(const char *path, char *out, int cap)
{
    int n = 0;
    while (path[n] && path[n] != ':' && n < cap - 1) {
        out[n] = path[n];
        n++;
    }
    out[n] = 0;
    while (n > 0 && out[n - 1] >= '0' && out[n - 1] <= '9')
        out[--n] = 0;
}

/* Fase 15D: aparelho de onde o ELF veio ("cdrom", "mass",
 * "host", "mc", "" se desconhecido). O audio usa p/ tentar o
 * audsrv.irx do MESMO aparelho primeiro, sem sondar host: no
 * PS2 real/ISO (timeout de IOP queimando o watchdog da rota). */
const char *assets_boot_family(void) { return g_boot_family; }

/* Correcao2: pasta do ELF a partir do argv0, mesma derivacao do
 * assets_init. Sem ':' (argv0 so o nome) ou cdrom (barra
 * invertida/ISO) devolve 0: quem chama usa os caminhos fixos. */
int assets_elf_dir(char *out, int cap)
{
    if (!out || cap < 2 || !g_argv0[0]) return 0;
    if (strcmp(g_boot_family, "cdrom") == 0) return 0;
    const char *colon = strchr(g_argv0, ':');
    if (!colon) return 0;
    const char *slash = strrchr(g_argv0, '/');
    int len = slash ? (int)(slash - g_argv0) + 1
                    : (int)(colon - g_argv0) + 1;
    if (len >= cap) len = cap - 1;
    memcpy(out, g_argv0, len);
    out[len] = 0;
    return 1;
}

/* Correcao2: 1 line acumulada p/ photo do titulo. */
void assets_diag_line(char *buf, int cap)
{
    if (!buf || cap < 2) return;
    char bdm[128];
    if (!g_bdm_tried)
        snprintf(bdm, sizeof(bdm), "bdm=no(%s)",
                 g_boot_family[0] ? g_boot_family : "?");
    else
        snprintf(bdm, sizeof(bdm), "bdm=%d/%d%s%s", g_bdm_ok,
                 g_bdm_n, g_bdm_mount[0] ? " mounted:" : " not-mounted",
                 g_bdm_mount);
    snprintf(buf, cap, "argv0=%s fam=%s %s assets=%s",
             g_argv0[0] ? g_argv0 : "(empty)",
             g_boot_family[0] ? g_boot_family : "?",
             bdm, g_pin >= 0 ? g_dirs[g_pin] : "?");
}

/* Trava de aparelho (fase 15D): 1o acerto fixa a familia; as
 * sondas seguintes so vao p/ pastas dela. */
static void lock_note(int dir_idx)
{
    if (g_lock_family[0]) return;
    device_family(g_dirs[dir_idx], g_lock_family,
                  sizeof(g_lock_family));
    char line[64];
    snprintf(line, sizeof(line), "assets: device stuck at %s:",
             g_lock_family);
    report_add(line);
}

static int dir_locked_out(int dir_idx)
{
    if (!g_lock_family[0]) return 0;
    char fam[16];
    device_family(g_dirs[dir_idx], fam, sizeof(fam));
    return strcmp(fam, g_lock_family) != 0;
}

void assets_init(const char *argv0)
{
    g_ndirs = 0; g_report_len = 0; g_report[0] = 0;
    g_pin = -1;
    g_upper_first = 0;
    g_cdrom_semi = 0;
    g_last_missing[0] = 0;
    g_boot_family[0] = 0;
    g_lock_family[0] = 0;
    g_bdm_tried = 0; g_bdm_ok = 0; g_bdm_n = 0; g_bdm_mount[0] = 0;
    if (argv0 && strchr(argv0, ':'))
        device_family(argv0, g_boot_family, sizeof(g_boot_family));
    neg_clear();
    assets_progress_reset();
    snprintf(g_argv0, sizeof(g_argv0), "%s", argv0 ? argv0 : "");
    char line[160];
    snprintf(line, sizeof(line), "ELF: %s", argv0 ? argv0 : "(no argv0)");
    report_add(line);
    if (argv0 && strncmp(argv0, "cdrom", 5) == 0) {
        /* ISO: argv0 tipo cdrom0:\\SLUS_989.99;1 derivaria
         * "cdrom0:assets/" (barra p/ frente, nao existe no disco);
         * assets da ISO ficam em ASSETS\\ (package_iso.py). */
        add_dir("cdrom0:\\ASSETS\\");
        add_dir("cdrom0:\\");
    } else if (argv0 && argv0[0]) {
        const char *slash = strrchr(argv0, '/');
        const char *colon = strchr(argv0, ':');
        char dir[128]; dir[0] = 0;
        if (slash) {
            int len = (int)(slash - argv0) + 1;
            if (len > 100) len = 100;
            memcpy(dir, argv0, len); dir[len] = 0;
        } else if (colon) {
            int len = (int)(colon - argv0) + 1;
            memcpy(dir, argv0, len); dir[len] = 0;
        }
        if (dir[0]) {
            /* Sem duplicar: se o ELF ja esta numa pasta assets/,
             * nao gerar .../assets/assets/. */
            int dl = (int)strlen(dir);
            if (!(dl >= 7 && strcmp(dir + dl - 7, "assets/") == 0)) {
                char sub[140];
                snprintf(sub, sizeof(sub), "%sassets/", dir);
                add_dir(sub);
            }
            add_dir(dir);
        }
    }
    add_dir("mass:/MKDSPS2/assets/");
    add_dir("mass0:/MKDSPS2/assets/");
    add_dir("mass:/APPS/MKDSPS2/assets/");
    add_dir("mass0:/APPS/MKDSPS2/assets/");
    /* fase 16: pastas-pai + variante "assets/<name>" cobrem a
     * copia com assets dentro de assets (MKDSPS2/assets/assets/) */
    add_dir("mass:/MKDSPS2/");
    add_dir("mass0:/MKDSPS2/");
    add_dir("mass:/APPS/MKDSPS2/");
    add_dir("mass0:/APPS/MKDSPS2/");
    add_dir("host:assets/");
    add_dir("host:");
    add_dir("host:MKDSPS2/assets/");
    add_dir("mc0:/MKDSPS2/assets/");
    /* ISO nativa (package_iso.py): assets inside do disco */
    add_dir("cdrom0:\\ASSETS\\");
    add_dir("cdrom0:\\");
    /* Fase 14: pastas do aparelho de onde o ELF veio primeiro
     * (estavel: ordem original dentro de cada grupo). No PCSX2
     * host, mass/mc/cdrom inexistentes so sao sondados se nada
     * do host entregar o arquivo. */
    if (argv0 && strchr(argv0, ':')) {
        char fam[16];
        device_family(argv0, fam, sizeof(fam));
        char sorted[MAX_DIRS][128];
        int m = 0;
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0; i < g_ndirs; i++) {
                char dfam[16];
                device_family(g_dirs[i], dfam, sizeof(dfam));
                if ((strcmp(dfam, fam) == 0) == (pass == 0))
                    memcpy(sorted[m++], g_dirs[i],
                           sizeof(sorted[0]));
            }
        memcpy(g_dirs, sorted, sizeof(g_dirs));
    }
}

/* Pilha BDM embutida: sem ela, mass:/mass0: nao existem p/ o ELF
 * no PS2 real (OPL/uLaunchELF nao deixam o driver vivo). So carrega
 * se o ELF veio de mass (no PCSX2/host nao mexe em USB). Cada
 * retorno vai p/ o diagnostico; espera a montagem do volume. */
static int load_irx(const char *nome, const unsigned char *irx,
                    unsigned int len)
{
    int mod_res = -1;
    FlushCache(0);
    int ret = SifExecModuleBuffer((void *)irx, (u32)len, 0, NULL,
                                  &mod_res);
    char line[128];
    snprintf(line, sizeof(line), "irx %s ret=%d res=%d", nome, ret,
             mod_res);
    report_add(line);
    g_bdm_n++;
    if (ret >= 0) g_bdm_ok++;
    return ret;
}

void assets_mass_init(void)
{
    /* Correcao2: antes so subia com argv0 mass* -- se o lancador
     * passar argv0 vazio/so o nome/mc0:/hdd0:, a pilha nunca
     * subia e mass: ficava invisivel (assets + audsrv). Agora
     * tenta sempre que NAO for host: (PCSX2, host filesystem e'
     * o caminho) nem cdrom: (ISO, sem USB no boot). Familia
     * desconhecida/vazia tenta: no PS2 real e' o que salva o
     * lancamento; a sonda abaixo limita a espera a ~5 s. */
    if (strcmp(g_boot_family, "host") == 0 ||
        strcmp(g_boot_family, "cdrom") == 0)
        return;
    g_bdm_tried = 1;
    load_irx("iomanX", iomanx_irx, iomanx_irx_len);
    load_irx("fileXio", filexio_irx, filexio_irx_len);
    fileXioInit();
    load_irx("bdm", bdm_irx, bdm_irx_len);
    load_irx("bdmfs_fatfs", bdmfs_fatfs_irx, bdmfs_fatfs_irx_len);
    load_irx("usbd", usbd_irx, usbd_irx_len);
    load_irx("usbmass_bd", usbmass_bd_irx, usbmass_bd_irx_len);
    /* Montagem do volume (exFAT/FAT32) e' assincrona: espera ate
     * ~5 s o manifest/track aparecer. Correcao2: sonda inclui a
     * pasta do ELF (uLaunchELF em pasta qualquer nao espera os
     * 5 s a toa) e o manifest dentro de APPS/MKDSPS2. */
    char elf_probe[160] = "", elf_probe2[160] = "";
    char elf_dir[128];
    if (assets_elf_dir(elf_dir, sizeof(elf_dir))) {
        snprintf(elf_probe, sizeof(elf_probe),
                 "%sassets/manifest.txt", elf_dir);
        snprintf(elf_probe2, sizeof(elf_probe2),
                 "%smanifest.txt", elf_dir);
    }
    const char *probe[] = {
        elf_probe, elf_probe2,
        "mass0:/APPS/MKDSPS2/assets/manifest.txt",
        "mass:/APPS/MKDSPS2/assets/manifest.txt",
        "mass0:/MKDSPS2/assets/manifest.txt",
        "mass:/MKDSPS2/assets/manifest.txt",
        "mass0:/MKDSPS2/assets/track.mk2m",
        "mass:/MKDSPS2/assets/track.mk2m",
        "mass0:/APPS/MKDSPS2/assets/track.mk2m",
        "mass:/APPS/MKDSPS2/assets/track.mk2m",
    };
    for (int t = 0; t < 50; t++) {
        for (unsigned i = 0; i < sizeof(probe) / sizeof(probe[0]); i++) {
            if (!probe[i][0]) continue;
            FILE *f = fopen(probe[i], "rb");
            if (f) {
                fclose(f);
                char line[192];
                snprintf(line, sizeof(line), "mass mounted: %s",
                         probe[i]);
                report_add(line);
                snprintf(g_bdm_mount, sizeof(g_bdm_mount), "%s",
                         probe[i]);
                /* Phase 14: o that "did not exist" before of the montagem
                 * can existir agora. */
                neg_clear();
                return;
            }
        }
        DelayThread(100 * 1000);
    }
    report_add("mass: volume did not mount in 5s");
    neg_clear();
}

const char *assets_report(void) { return g_report; }

/* Order of sondagem: folder fixada first, resto in the ordem. */
static int dir_at(int step)
{
    if (g_pin < 0) return step;
    if (step == 0) return g_pin;
    return step - 1 < g_pin ? step - 1 : step;
}

/* Uma grafia so (1 fopen): a leitura fatiada chama isto 1x por
 * frame. Retorna passes restantes via *passes. */
static FILE *try_open_pass(int dir_idx, const char *name, char *path,
                           int path_cap, int pass, int *passes)
{
    char fam[16];
    device_family(g_dirs[dir_idx], fam, sizeof(fam));
    int cd = strcmp(fam, "cdrom") == 0;
    if (passes) *passes = cd ? 3 : 1;
    if (pass >= (cd ? 3 : 1)) return NULL;
    int mode; /* 0 as this, 1 maiusculo, 2 maiusculo+;1 */
    if (!cd) mode = 0;
    else if (g_cdrom_semi) mode = pass == 0 ? 2 : pass == 1 ? 1 : 0;
    else if (g_upper_first) mode = pass == 0 ? 1 : pass == 1 ? 2 : 0;
    else mode = pass;
    char nm[80];
    if (mode) {
        int j;
        for (j = 0; name[j] && j < 63; j++) {
            char c = name[j];
            if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            if (c == '/') c = '\\';
            nm[j] = c;
        }
        nm[j] = 0;
        if (mode == 2) snprintf(nm + j, sizeof(nm) - j, ";1");
    } else {
        snprintf(nm, sizeof(nm), "%s", name);
    }
    snprintf(path, path_cap, "%.110s%.70s", g_dirs[dir_idx], nm);
    g_stat_probes++;
    FILE *f = fopen(path, "rb");
    if (f) {
        if (mode == 1) g_upper_first = 1;
        if (mode == 2) { g_upper_first = 1; g_cdrom_semi = 1; }
    }
    return f;
}

static FILE *try_open(int dir_idx, const char *name, char *path,
                      int path_cap)
{
    int passes = 1;
    for (int pass = 0; pass < passes; pass++) {
        FILE *f = try_open_pass(dir_idx, name, path, path_cap,
                                pass, &passes);
        if (f) return f;
    }
    return NULL;
}

const char *assets_last_missing(void) { return g_last_missing; }

static void note_missing(const char *name, const char *motivo)
{
    snprintf(g_last_missing, sizeof(g_last_missing),
             "missing %.48s (%.24s) - copy the WHOLE assets folder, "
             "with tracks/ karts/ audio/ ui/", name, motivo);
    report_add(g_last_missing);
}

/* Fase 16: variantes de grafia do mesmo arquivo -- nome como
 * pedido, achatado (sem subpasta) e com "assets/" na frente.
 * Retorna quantas variantes distintas (1..3) em out[][80]. */
static int name_variants(const char *name, char out[3][80])
{
    int n = 0;
    snprintf(out[n++], 80, "%s", name);
    const char *slash = strrchr(name, '/');
    if (slash && slash[1]) {
        snprintf(out[n++], 80, "%s", slash + 1);
        if (strncmp(name, "assets/", 7) != 0)
            snprintf(out[n++], 80, "assets/%s", name);
    }
    return n;
}

/* Fase 14: so existe? (boot detectar assets sem ler a corrida
 * inteira). Fixa a pasta se achar; nao le conteudo. */
static int exists_one(const char *name)
{
    if (!name || !name[0]) return 0;
    if (cache_find(name)) return 1;
    if (neg_contains(name)) { g_stat_neg_hits++; return 0; }
    char path[192];
    for (int step = 0; step < g_ndirs; step++) {
        int i = dir_at(step);
        if (dir_locked_out(i)) continue;
        FILE *f = try_open(i, name, path, sizeof(path));
        if (f) {
            fclose(f);
            g_pin = i;
            lock_note(i);
            return 1;
        }
    }
    return 0;
}

int assets_exists(const char *name)
{
    if (!name || !name[0]) return 0;
    if (neg_contains(name)) { g_stat_neg_hits++; return 0; }
    char variants[3][80];
    int nv = name_variants(name, variants);
    for (int v = 0; v < nv; v++)
        if (exists_one(variants[v])) return 1;
    neg_add(name);
    note_missing(name, "not found");
    return 0;
}

static int load_one(const char *name, void *buf, u32 buf_size,
                    int quiet_miss)
{
    /* Fase 15D: NULL nunca crasha (kart_bufs[i] pode vir NULL do
     * memalign e o fallback chamava com ele mesmo assim). */
    if (!name || !name[0] || !buf || buf_size == 0) return -1;
    char path[192], line[224];
    CacheEntry *hit = cache_find(name);
    if (hit) {
        if (hit->size > buf_size) return -2;
        memcpy(buf, hit->data, hit->size);
        hit->age = ++g_cache_clock;
        g_stat_cache_hits++;
        g_stat_files++;
        g_stat_bytes += hit->size;
        snprintf(line, sizeof(line), "CACHE %.60s (%u B)", name,
                 hit->size);
        report_add(line);
        progress_note(name, (int)hit->size);
        return (int)hit->size;
    }
    if (neg_contains(name)) {
        g_stat_neg_hits++;
        if (!quiet_miss) progress_note(name, -1);
        return -1;
    }
    for (int step = 0; step < g_ndirs; step++) {
        int i = dir_at(step);
        if (dir_locked_out(i)) continue;
        FILE *f = try_open(i, name, path, sizeof(path));
        if (!f) {
            snprintf(line, sizeof(line), "-- %.200s", path);
            report_add(line);
            continue;
        }
        g_pin = i;
        lock_note(i);
        u32 total = 0; int too_big = 0;
        u32 next_pulse = 256u * 1024u;
        for (;;) { /* fseek/ftell nem always funciona in host: */
            if (total >= buf_size) {
                char extra;
                if (fread(&extra, 1, 1, f) == 1) too_big = 1;
                break;
            }
            u32 want = buf_size - total;
            if (want > 64 * 1024) want = 64 * 1024; /* RPC curto to the IOP */
            size_t got = fread((char *)buf + total, 1, want, f);
            if (got == 0) break;
            total += (u32)got;
            /* Correcao2: prova de vida durante arquivo grande
             * (spinner/contador avancam; se o fread prender no
             * IOP, a foto mostra arquivo + bytes parados). */
            if (g_pulse_cb && total >= next_pulse) {
                next_pulse = total + 256u * 1024u;
                g_pulse_cb(name, total, g_pulse_ctx);
            }
        }
        fclose(f);
        if (too_big) {
            snprintf(line, sizeof(line), "LARGE %.190s (>%u)", path, buf_size);
            report_add(line);
            note_missing(name, "file too large for buffer");
            progress_note(name, -2);
            return -2;
        }
        if (total == 0) {
            snprintf(line, sizeof(line), "EMPTY %.200s", path);
            report_add(line);
            continue;
        }
        snprintf(line, sizeof(line), "OK %.190s (%u B)", path, total);
        report_add(line);
        /* Fase 14: sem printf aqui (RPC sincrono EE->IOP por
         * arquivo no PCSX2); assets_report() guarda o mesmo. */
        cache_store(name, buf, total);
        g_stat_files++;
        g_stat_bytes += total;
        progress_note(name, (int)total);
        return (int)total;
    }
    if (!quiet_miss) {
        neg_add(name);
        progress_note(name, -1);
    }
    return -1;
}

/* ---- Leitura FATIADA (fase 20, PS2 real): begin/step devolvem o
 * controle ao loop a cada fatia (ex. 32 KB), entao o frame segue
 * desenhando/lendo pad durante a carga. Mesma busca de pastas/
 * variantes/cache do assets_load_file. Uma leitura por vez.
 * begin: 0 = em andamento (chame step), >0 = pronto (cache), <0 = falhou.
 * step: 0 = continua, >0 = bytes totais (pronto), -1 falhou, -2 grande. */
static struct {
    FILE *f; void *buf; u32 cap, total; int active;
    char name[80];  /* variant in uso (cache/neg) */
    char orig[80];  /* name request (neg/diag) */
    /* Fase 21: busca fatiada -- 1 fopen por step/frame. Antes o
     * begin sondava variantes x pastas x grafias num frame so
     * (titulo congelava carregando som se a sonda custasse). */
    int searching, nv, v, step_idx, pass;
    char variants[3][80];
    u32 progress; /* steps+bytes: watchdog of wait circular */
} g_rd;

int assets_read_busy(void) { return g_rd.active; }
u32 assets_read_progress(void) { return g_rd.active ? g_rd.progress : 0; }
const char *assets_read_name(void)
{ return g_rd.active ? g_rd.orig : ""; }

void assets_read_cancel(void)
{
    if (g_rd.f) fclose(g_rd.f);
    memset(&g_rd, 0, sizeof(g_rd));
}

int assets_read_begin(const char *name, void *buf, u32 buf_size)
{
    if (!name || !name[0] || !buf || buf_size == 0) return -1;
    if (g_rd.active) return -1; /* a by time */
    if (neg_contains(name)) { g_stat_neg_hits++; progress_note(name, -1); return -1; }
    char variants[3][80];
    int nv = name_variants(name, variants);
    for (int v = 0; v < nv; v++) {
        CacheEntry *hit = cache_find(variants[v]);
        if (hit) {
            if (hit->size > buf_size) return -2;
            memcpy(buf, hit->data, hit->size);
            hit->age = ++g_cache_clock;
            g_stat_cache_hits++; g_stat_files++; g_stat_bytes += hit->size;
            progress_note(name, (int)hit->size);
            return (int)hit->size;
        }
    }
    memset(&g_rd, 0, sizeof(g_rd));
    g_rd.buf = buf; g_rd.cap = buf_size; g_rd.active = 1;
    g_rd.searching = 1; g_rd.nv = nv;
    memcpy(g_rd.variants, variants, sizeof(variants));
    snprintf(g_rd.orig, sizeof(g_rd.orig), "%.79s", name);
    snprintf(g_rd.name, sizeof(g_rd.name), "%.79s", variants[0]);
    return 0; /* search starts no 1o step: begin not does fopen */
}

/* Advances a search 1 fopen. 0 = segue buscando/lendo, <0 = falhou. */
static int assets_search_step(void)
{
    g_rd.progress++;
    while (g_rd.v < g_rd.nv) {
        while (g_rd.step_idx < g_ndirs) {
            int i = dir_at(g_rd.step_idx);
            if (dir_locked_out(i)) { g_rd.step_idx++; g_rd.pass = 0; continue; }
            char path[192];
            int passes = 1;
            FILE *f = try_open_pass(i, g_rd.variants[g_rd.v], path,
                                    sizeof(path), g_rd.pass, &passes);
            if (f) {
                g_pin = i;
                lock_note(i);
                g_rd.f = f;
                g_rd.searching = 0;
                snprintf(g_rd.name, sizeof(g_rd.name), "%.79s",
                         g_rd.variants[g_rd.v]);
                return 0;
            }
            g_rd.pass++;
            if (g_rd.pass >= passes) { g_rd.pass = 0; g_rd.step_idx++; }
            return 0; /* 1 fopen in this frame, title respira */
        }
        g_rd.v++; g_rd.step_idx = 0; g_rd.pass = 0;
    }
    char orig[80];
    snprintf(orig, sizeof(orig), "%.79s", g_rd.orig);
    assets_read_cancel();
    neg_add(orig);
    note_missing(orig, "not found");
    progress_note(orig, -1);
    return -1;
}

int assets_read_step(u32 max_bytes)
{
    if (!g_rd.active) return -1;
    g_rd.progress++;
    if (g_rd.searching) return assets_search_step();
    if (max_bytes == 0) max_bytes = 32 * 1024;
    if (g_rd.total < g_rd.cap) {
        u32 want = g_rd.cap - g_rd.total;
        if (want > max_bytes) want = max_bytes;
        size_t got = fread((char *)g_rd.buf + g_rd.total, 1, want, g_rd.f);
        g_rd.total += (u32)got;
        if (got > 0) return 0; /* still reading */
        /* got == 0: EOF (or error of reading) */
    } else {
        char extra;
        if (fread(&extra, 1, 1, g_rd.f) == 1) {
            char nm[80]; snprintf(nm, sizeof(nm), "%.79s", g_rd.name);
            assets_read_cancel();
            note_missing(nm, "file too large for buffer");
            progress_note(nm, -2);
            return -2;
        }
    }
    /* EOF */
    u32 total = g_rd.total;
    char nm[80]; snprintf(nm, sizeof(nm), "%.79s", g_rd.name);
    void *buf = g_rd.buf;
    assets_read_cancel();
    if (total == 0) { note_missing(nm, "empty"); return -1; }
    cache_store(nm, buf, total);
    g_stat_files++; g_stat_bytes += total;
    progress_note(nm, (int)total);
    return (int)total;
}

int assets_load_file(const char *name, void *buf, u32 buf_size)
{
    if (!name || !name[0] || !buf || buf_size == 0) return -1;
    if (neg_contains(name)) {
        g_stat_neg_hits++;
        progress_note(name, -1);
        return -1;
    }
    char variants[3][80];
    int nv = name_variants(name, variants);
    for (int v = 0; v < nv; v++) {
        int rc = load_one(variants[v], buf, buf_size, v + 1 < nv);
        if (rc > 0) {
            if (v > 0) {
                char line[192];
                snprintf(line, sizeof(line),
                         "phase16: %.80s found as %.79s", name,
                         variants[v]);
                report_add(line);
            }
            return rc;
        }
        if (rc == -2) return rc; /* large: variant not resolve */
    }
    neg_add(name);
    note_missing(name, "not found");
    progress_note(name, -1);
    return -1;
}
