/* audio.c - ver audio.h. audsrv.irx embutido (ps2dev) p/ funcionar
 * igual em OPL, PCSX2 e uLaunchELF sem arquivo externo. Amostras
 * sobem p/ o SPU2 a partir de 0x5010 (audsrv); o conversor garante
 * o teto de 2 MB e imprime os numeros.
 *
 * FASE 3.2 - CAUSA RAIZ do "nada som nenhum" (teste do Rhuan na 3.1)
 * e da tela preta da fase 3: o IRX embutido era carregado com
 * SifLoadModuleBuffer(), que espera um buffer na RAM DO IOP. O
 * ponteiro passado era da RAM da EE, entao o IOP tentava carregar
 * lixo naquele endereco: o audsrv nunca iniciava, nenhum servidor
 * RPC era registrado e audsrv_init() ficava preso no loop de bind
 * para sempre (fase 3: antes do 1o frame = tela preta; fase 3.1:
 * na thread = timeout e jogo mudo). A API certa p/ buffer na EE e'
 * SifExecModuleBuffer(ptr, size, ...), que transfere EE->IOP.
 * Alem disso: diagnostico por etapa com codigo de retorno visivel
 * no menu/corrida, e vozes de musica/motor fora do canal 0 (o
 * audsrv reserva a voz 0 p/ o stream PCM e o alocador automatico
 * comeca na voz 1).
 *
 * FASE 3.3 - video do Rhuan na 3.2: diag preso a corrida inteira
 * em "audio: carregando CDVDMAN/LIBSD...", sem som. Ou seja, o
 * SifLoadModule("rom0:CDVDMAN") (tentado antes do LIBSD) nunca
 * retornou no PCSX2 dele bootando ELF via host. Os samples do
 * ps2sdk NUNCA carregam CDVDMAN (ele ja e' residente do boot do
 * IOP; audsrv importa cdvdman, mas quem resolve e' o loader do
 * IOP com o modulo residente). Rota nova, sem rom0 nenhum:
 * libsd.irx EMBUTIDO (freesd) + audsrv.irx embutido, os dois via
 * SifExecModuleBuffer -- mesma rota em PCSX2, OPL, uLaunchELF e
 * PS2 real. Se o libsd embutido retornar erro (rapido), tenta
 * rom0:LIBSD como ultimo recurso. Timeout por ETAPA (6 s sem
 * mudar o diag = nomeia a etapa e roda mudo; se a thread voltar
 * depois, o audio entra atrasado).
 *
 * FASE 3.6 - screenshot do Rhuan na 3.5/PCSX2: "audio: timeout 6s
 * em: carregando libsd embutido (15813 B)... - sem som". Ou seja,
 * o SifExecModuleBuffer do freeds embutido NUNCA retornou no
 * PCSX2 dele (tamanho confere com o libsd.irx do ps2dev, buffer
 * alinhado 64, FlushCache feito -- nao e' isso; provavel conflito
 * do freeds com o LIBSD ja residente/HLE do IOP no PCSX2).
 * Revisao dos samples do ps2sdk (rpc/audsrv): TODOS fazem
 * SifLoadModule("rom0:LIBSD") e depois carregam o audsrv -- nenhum
 * carrega libsd embutido. E o hang da 3.2 foi no rom0:CDVDMAN,
 * tentado ANTES; o rom0:LIBSD sozinho nunca foi testado (na fase 3
 * ele passou e a trava foi o audsrv via SifLoadModuleBuffer).
 * Rota nova com watchdog: tentativa 1 = rom0:LIBSD + audsrv
 * embutido (rota dos samples, igual PCSX2 e PS2 real -- LIBSD
 * existe na ROM dos dois); se der timeout de 6 s, o loop
 * principal abandona a thread travada e dispara a tentativa 2 =
 * libsd embutido + audsrv embutido, em thread nova. Erro rapido
 * numa rota cai direto para a seguinte na mesma thread. So uma
 * tentativa pode passar da etapa LIBSD (claim), p/ nao carregar
 * audsrv duas vezes.
 *
 * FASE 3.7 - teste do Rhuan na 3.6/PCSX2: "rota 1 time out rota 2
 * carrega em loop" e screenshot com diag "audio: carregando
 * audsrv.irx (19389 B)..." -- passou do rom0:LIBSD e travou no
 * SifExecModuleBuffer do audsrv embutido. Imports do audsrv.irx
 * conferidos no binario: intrman/thbase/sysmem/sysclib/sifcmd/
 * loadcore/thsemap/stdio/libsd/cdvdman (cdvdman e' residente do
 * boot; samples nunca o carregam -- e rom0:CDVDMAN travou na 3.2).
 * CAUSA RAIZ, enfim: faltava sbv_patch_enable_lmb() no boot. O
 * LOADFILE da ROM nao suporta LoadModuleBuffer por padrao, entao
 * carregar IRX de buffer na RAM da EE trava no IOP -- foi o que
 * aconteceu com TODO IRX embutido (libsd 3.5, audsrv 3.6; a pilha
 * BDM da 3.5 iria pelo mesmo caminho). OPL/uLaunchELF podem ja
 * aplicar o patch; PCSX2/host nao. Agora main.c aplica SBV
 * (lmb+prefix, -lpatches) logo apos SifInitRpc, antes de qualquer
 * IRX embutido, e o resultado aparece no diagnostico.
 * Rotas limitadas (sem loop): 1) rom0:LIBSD + audsrv embutido;
 * 2) audsrv.irx de ARQUIVO (host:/mass:, rota dos samples, arquivo
 * vai no pacote); 3) libsd embutido + audsrv embutido. Watchdog
 * 6 s por rota, token p/ thread abandonada nao duplicar o init,
 * depois mudo nomeando as tentativas.
 *
 * FASE 5 - video do Rhuan na fase 4: a musica subiu pela rota 2/3
 * (audsrv.irx de arquivo) com o diagnostico visivel na corrida.
 * Ou seja, mesmo com o SBV aplicado no boot, o audsrv EMBUTIDO
 * (rota 1 antiga) nao subiu no ambiente dele (PCSX2/host) e so
 * gastou o watchdog de 6 s antes de cair p/ a rota que funciona.
 * Como o main so chama audio_init_async ao carregar a pista, esse
 * atraso aparece dentro da corrida. Correcoes desta frente:
 *  1) ordem das rotas invertida: 1) audsrv.irx de ARQUIVO (a
 *     provada no video dele e a dos samples), 2) audsrv embutido,
 *     3) libsd embutido + audsrv embutido;
 *  2) watchdog por etapa: carregar modulo = 3 s (se nao voltou,
 *     nao volta), init/upload = 6 s;
 *  3) audio_diag_for_race(): na corrida so mostra erro final,
 *     nunca "carregando..." (o menu continua mostrando tudo);
 *  4) MAX_SAMPLES 16 -> 24 p/ caber os SFX de itens/roleta quando
 *     o conversor emitir (ver audio.h).
 * Integracao pendente no main.c (outra frente): chamar
 * audio_init_async ja no menu (primeiro audio.mk2a achado) p/ as
 * rotas resolverem fora da corrida, e usar audio_diag_for_race()
 * no HUD da corrida.
 *
 * FASE 14 frente D - feedback fase 13: "nao saiu mais" som.
 * audio.c/audsrv.irx identicos fase 12->13; a novidade da 13 foi
 * a ISO, que NAO levava audsrv.irx e a rota 1 nem tentava
 * cdrom0: (corrigido em tools/empacotar_iso.py + caminhos abaixo).
 * Alem disso, buracos que escondiam o motivo numa foto:
 *  1) rota 1 tentava 7 caminhos x watchdog 3 s = ate 21 s muda
 *     antes da rota 2 (diag mudava e zerava o watchdog): agora
 *     teto TOTAL por rota (10 s rota 1, 7 s rotas 2/3);
 *  2) "pronto mas mudo" era invisivel: menu esconde diag se
 *     ready e a corrida so mostrava AUDIO_FALHOU -- musica
 *     ausente/play falho/falhas de upload (SPU2 cheio com vozes)
 *     nao apareciam. Agora diag final traz rota/amostras/falhas/
 *     sbv, musica ausente ou play falho fica visivel na corrida,
 *     e o "ok tocando" aparece ~8 s na 1a largada p/ foto;
 *  3) token de geracao: thread abandonada de um init antigo nao
 *     confunde attempt==1 de um init novo; mutex de upload p/
 *     vozes (extra) e troca de pista nao disputarem up_buf/
 *     samples; volumes de motor/loops resetados na troca. */
#include <kernel.h>
#include <delaythread.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <audsrv.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "audio.h"
#include "audsrv_irx.h"
#include "libsd_irx.h"

#define MAX_SAMPLES 320 /* pista ~45 + vozes 8 sets x(14 A + ate 14 B) */
/* Vozes SPU2: 0 e' do stream PCM do audsrv; musica 1/2, motor 3,
 * SFX no alocador automatico (que comeca na voz 1 e pula as
 * ocupadas). */
#define CH_MUSIC_L 1
#define CH_MUSIC_R 2
#define CH_ENGINE  3
typedef struct {
    char name[17];
    audsrv_adpcm_t adpcm;
    int loaded;
} Sample;

static Sample samples[MAX_SAMPLES];
static int sample_count = 0;
/* Escritos pela thread de audio, lidos pelo loop principal. */
static volatile int ready = 0;
static volatile int audio_state = AUDIO_SEM_ARQUIVO;
static char diag[128] = "audio: sem audio.mk2a (gere os assets)";
static volatile int diag_seq = 0; /* muda a cada etapa (timeout) */
static int load_frames = 0; /* frames na mesma etapa (timeout) */
static int seen_seq = 0;
static int attempt_frames = 0; /* frames na rota atual (teto total) */
static int music_playing = 0;
static int music_volume_pct = 85; /* fase 15E: opcao do menu */
static int engine_playing = 0;
static int engine_last_vol = -1;
static int loop_channel_playing[8]; /* fase 6B: canais 4..7 */
static char loop_channel_name[8][17];
static int loop_last_vol[8] = {-1,-1,-1,-1,-1,-1,-1,-1};
static int loop_last_pan[8];
/* Fase 14: diagnostico foto-avel do "pronto mas mudo". */
static volatile int music_bad = 0;    /* sem musica/play falhou */
static volatile int diag_show = 0;    /* frames exibindo diag ok */
static volatile int diag_shown = 0;   /* ja exibiu nesta residencia */
static volatile int last_falhas = 0;  /* falhas do upload da pista */
static volatile int upload_busy = 0;  /* mutex up_buf/samples */
static volatile int generation = 0;   /* token anti-thread velha */
/* Buffer de upload alinhado p/ o audsrv copiar p/ o SPU2. Fica em
 * BSS (fora da stack da thread de audio). Fase 16 (frente D):
 * 800000 -> 1150000. Musica mono longa (music_l sozinha) passa
 * de 800 KB em 4 pistas dos assets fase 15 -- a021 Mansion
 * 827.376 B, a029 Choco Mountain 830.912 B, a034 Baby Park
 * 928.000 B, a041 Rainbow 1.010.544 B -- e upload_samples
 * pulava a amostra (sz > sizeof(up_buf)): essas 4 pistas
 * ficavam SEM musica. 1.150.000 cobre a maior com folga e
 * resolve com asset antigo, sem regenerar. Custo: +350 KB de
 * BSS na EE (32 MB), sem custo de SPU2. */
static u8 up_buf[1150000] __attribute__((aligned(64)));
static const u8 *g_mk2a = NULL;
static unsigned int g_mk2a_size = 0;
/* 3 stacks das rotas de init + reload + extra: nenhuma thread
 * divide stack com outra (extra+reload simultaneos = crash). */
static u8 audio_thread_stack[5][64 * 1024] __attribute__((aligned(16)));
/* FASE 5: rotas limitadas (watchdog no audio_poll_frame):
 * 1 = rom0:LIBSD + audsrv.irx de ARQUIVO (provada no video);
 * 2 = rom0:LIBSD + audsrv embutido;
 * 3 = libsd embutido + audsrv embutido. attempt = rota atual
 * (token: thread abandonada que voltar ve attempt != sua rota e
 * sai sem duplicar). claimed_init: so uma rota entra no
 * audsrv_init/upload. libsd_done: LIBSD ja carregado por alguma
 * rota. sbv_*: resultado dos patches SBV do boot (main.c). */
#define AUDIO_ROTAS 3
static volatile int attempt = 0;
static volatile int claimed_init = 0;
static volatile int libsd_done = 0;
static char attempt_log[160] = "";
static volatile int force_next = 0;
static volatile int route_used = 0; /* rota que subiu (0 = nenhuma) */
/* Fase 6B: fila de MK2A extras (vozes), upload append apos a pista. */
#define MAX_EXTRA 8
static const u8 *extra_buf[MAX_EXTRA];
static unsigned int extra_size[MAX_EXTRA];
static volatile int extra_count = 0;   /* enfileirados */
static volatile int extra_done = 0;    /* ja subidos nesta residencia */
static volatile int extra_thread_running = 0;
static void drain_extra_queue(int gen);
static int sbv_lmb = -999, sbv_prefix = -999;

void audio_note_sbv(int lmb, int prefix)
{
    sbv_lmb = lmb;
    sbv_prefix = prefix;
}

static u32 rd32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
static u16 rd16(const u8 *p) { u16 v; memcpy(&v, p, 2); return v; }

/* Diagnostico visivel na tela (menu e corrida): etapa atual + codigo
 * de retorno, p/ o Rhuan fotografar onde o audio parou. */
static void set_diag(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(diag, sizeof(diag), fmt, ap);
    va_end(ap);
    diag_seq++;
    printf("MKDS-PS2 %s\n", diag);
}

const char *audio_diag_text(void) { return diag; }

static Sample *find_sample(const char *name)
{
    for (int i = 0; i < sample_count; i++)
        if (strcmp(samples[i].name, name) == 0) return &samples[i];
    return NULL;
}

static void audio_fail(int rota, int gen)
{
    if (gen != generation || rota != attempt) {
        ExitDeleteThread(); return;
    }
    if (attempt < AUDIO_ROTAS && !claimed_init) {
        /* Erro rapido: poll dispara a proxima rota nomeada. */
        force_next = 1;
    } else {
        audio_state = AUDIO_FALHOU;
    }
    ExitDeleteThread();
}

static int still_current(int rota, int gen)
{
    return gen == generation && rota == attempt;
}

/* Corpo da inicializacao: roda SO na thread de audio. Qualquer
 * espera de RPC com o IOP (LIBSD/audsrv/upload) acontece aqui, sem
 * segurar o loop principal nem a tela. Cada etapa atualiza o
 * diagnostico ANTES de esperar, entao uma trava aparece nomeada. */
/* audsrv.irx de arquivo (rota 1, a dos samples do ps2sdk): o
 * arquivo vai no pacote ao lado do ELF (PCSX2/host) e em
 * APPS/MKDSPS2 + MKDSPS2/assets (PS2 real). */
/* Fase 15D: familia do aparelho do boot (assets.c). A rota 1
 * tenta primeiro os caminhos DELE: no PS2 real com ISO, tentar
 * host: antes do cdrom0: podia travar no IOP, o watchdog
 * abandonava a rota 1 inteira em 3 s e o audsrv.irx da ISO
 * nunca era tentado (mudo + espera). Fallback completo mantido. */
extern const char *assets_boot_family(void);
static const char *audsrv_file_paths[] = {
    "host:audsrv.irx",              /* ao lado do ELF (PCSX2) */
    "host:assets/audsrv.irx",       /* gerar_assets copia p/ ca */
    "cdrom0:\\AUDSRV.IRX;1",        /* raiz da ISO (fase 14) */
    "cdrom0:\\ASSETS\\AUDSRV.IRX;1",
    "mass:/MKDSPS2/assets/audsrv.irx",
    "mass0:/MKDSPS2/assets/audsrv.irx",
    "mass:/APPS/MKDSPS2/audsrv.irx",
    "mass0:/APPS/MKDSPS2/audsrv.irx",
    "mc0:/MKDSPS2/assets/audsrv.irx",
};

/* Sobe as amostras de um MK2A p/ o SPU2 (thread de audio).
 * append=0: residencia nova (apos adpcm_init); append=1: vozes
 * depois da pista, sem reiniciar o alocador SPU2. */
static int upload_samples_locked(const u8 *buf, unsigned int size, int append)
{
    /* Fase 18: chamador ja segura upload_busy (mutex cobre
     * adpcm_init + upload; antes o reset da SPU2 ficava fora e
     * um reload perdedor podia resetar depois do vencedor:
     * ready=1, diag ok, silencio total). */
    audsrv_set_volume(100);
    int n = rd16(buf + 6);
    u32 ofs_table = rd32(buf + 8);
    if (ofs_table + (u32)n * 32 > size) {
        set_diag("audio: tabela MK2A invalida - sem som");
        return -1;
    }
    if (!append) sample_count = 0;
    int falhas = 0;
    for (int i = 0; i < n; i++) {
        const u8 *e = buf + ofs_table + i * 32;
        u32 off = rd32(e + 16), sz = rd32(e + 20);
        char name[17];
        memcpy(name, e, 16); name[16] = 0;
        if (off + sz > size || sz < 32 || sz > sizeof(up_buf)) {
            printf("MKDS-PS2 audio: %s fora dos limites, pulando\n", name);
            falhas++;
            continue;
        }
        set_diag("audio: subindo %s (%u/%d, %u B)...",
                 name, i + 1, n, sz);
        if (sample_count >= MAX_SAMPLES) { falhas++; continue; }
        Sample tmp;
        memset(&tmp, 0, sizeof(tmp));
        memcpy(tmp.name, name, sizeof(tmp.name));
        memcpy(up_buf, buf + off, sz);
        FlushCache(0);
        int lret = audsrv_load_adpcm(&tmp.adpcm, up_buf, (int)sz);
        tmp.loaded = (lret == 0);
        printf("MKDS-PS2 audio: %s %u B load ret=%d pitch=%d loop=%d\n",
               tmp.name, sz, lret, tmp.adpcm.pitch, tmp.adpcm.loop);
        if (tmp.loaded) {
            samples[sample_count] = tmp;   /* publica so completa */
            sample_count++;
        }
        else {
            falhas++;
            set_diag("audio: load %s falhou (ret=%d)", name, lret);
        }
    }
    if (append) {
        /* Vozes: nao apaga o diag da pista; so avisa se o SPU2
         * encheu (falhas) -- musica/SFX da pista ja estao dentro
         * (music_l/r sao as primeiras amostras do MK2A). */
        if (falhas > 0) {
            set_diag("audio: vozes %d falhas SPU2 (rota %d, %d amostras)",
                     falhas, route_used, sample_count);
            if (!diag_shown) diag_show = 480;
        }
        return sample_count;
    }
    last_falhas = falhas;
    ready = sample_count > 0;
    audio_state = ready ? AUDIO_PRONTO : AUDIO_FALHOU;
    music_bad = ready && !find_sample("music_l");
    if (music_bad)
        set_diag("audio: SEM musica (rota %d, %d amostras, %d falhas)",
                 route_used, sample_count, falhas);
    else if (ready)
        set_diag("audio: ok rota %d (%d amostras, %d falhas, sbv %d)",
                 route_used, sample_count, falhas, sbv_lmb);
    else
        set_diag("audio: nenhuma amostra subiu (rota %d, %d falhas)",
                 route_used, falhas);
    return sample_count;
}
static int upload_samples(const u8 *buf, unsigned int size, int append)
{
    while (upload_busy) DelayThread(1000);
    upload_busy = 1;
    int r = upload_samples_locked(buf, size, append);
    upload_busy = 0;
    return r;
}

static void audio_thread(void *arg)
{
    const u8 *buf = g_mk2a;
    unsigned int size = g_mk2a_size;
    /* FASE 3.7: rotas limitadas (ver cabecalho). NADA de CDVDMAN:
     * audsrv importa cdvdman, mas ele e' residente do boot do IOP
     * e os samples nunca o carregam (rom0:CDVDMAN travou na 3.2).
     * IRX embutido so carrega com o patch SBV/LMB do boot. */
    int rota = (int)(long)arg & 15;
    int gen = (int)(long)arg >> 4;
    int ret = -1, mod_res = -999;

    /* --- LIBSD --- */
    if (!libsd_done && rota == 3) {
        set_diag("audio: rota 3/3 carregando libsd embutido (%u B, sbv_lmb=%d)...",
                 (unsigned int)libsd_irx_len, sbv_lmb);
        FlushCache(0);
        ret = SifExecModuleBuffer((void *)libsd_irx,
                                  (u32)libsd_irx_len, 0, NULL, &mod_res);
        printf("MKDS-PS2 audio: libsd embutido id=%d mod_res=%d\n",
               ret, mod_res);
        if (!still_current(rota, gen)) { ExitDeleteThread(); return; }
        if (ret < 0) {
            set_diag("audio: libsd embutido falhou (ret=%d) - sem som (%s)",
                     ret, attempt_log);
            audio_fail(rota, gen);
            return;
        }
        libsd_done = 1;
    } else if (!libsd_done) {
        set_diag("audio: rota %d/3 carregando rom0:LIBSD (sbv_lmb=%d)...",
                 rota, sbv_lmb);
        ret = SifLoadModule("rom0:LIBSD", 0, NULL);
        printf("MKDS-PS2 audio: rom0:LIBSD ret=%d\n", ret);
        if (!still_current(rota, gen)) { ExitDeleteThread(); return; }
        if (ret < 0) {
            set_diag("audio: rota %d/3 rom0:LIBSD falhou (ret=%d), proxima rota...",
                     rota, ret);
            audio_fail(rota, gen);
            return;
        }
        libsd_done = 1;
    }

    /* --- audsrv --- */
    if (rota == 1) {
        ret = -1;
        /* Fase 15D: 2 passadas -- aparelho do boot primeiro
         * (cdrom0: na ISO, mass: no OPL/HD, host: no PCSX2),
         * resto depois. Ordem dentro de cada grupo inalterada. */
        const char *fam = assets_boot_family();
        int fam_len = (int)strlen(fam);
        for (int pass = 0; pass < 2 && ret < 0; pass++)
        for (unsigned i = 0;
             i < sizeof(audsrv_file_paths) / sizeof(audsrv_file_paths[0]);
             i++) {
            int same = fam_len > 0 &&
                strncmp(audsrv_file_paths[i], fam, fam_len) == 0 &&
                (audsrv_file_paths[i][fam_len] == ':' ||
                 (audsrv_file_paths[i][fam_len] >= '0' &&
                  audsrv_file_paths[i][fam_len] <= '9'));
            if ((pass == 0) != (same != 0)) continue;
            set_diag("audio: rota 1/3 carregando %s...",
                     audsrv_file_paths[i]);
            ret = SifLoadModule(audsrv_file_paths[i], 0, NULL);
            printf("MKDS-PS2 audio: %s ret=%d\n",
                   audsrv_file_paths[i], ret);
            if (!still_current(rota, gen)) { ExitDeleteThread(); return; }
            if (ret >= 0) break;
        }
        if (ret < 0) {
            set_diag("audio: rota 1/3 audsrv.irx arquivo nao carregou (ret=%d), proxima rota...",
                     ret);
            audio_fail(rota, gen);
            return;
        }
        mod_res = 0;
    } else {
        /* IRX embutido na RAM da EE: SifExecModuleBuffer transfere
         * EE->IOP. Sem sbv_patch_enable_lmb() no boot isto TRAVA
         * (causa raiz 3.5/3.6); com o patch, e' a rota normal. */
        set_diag("audio: rota %d/3 carregando audsrv embutido (%u B, sbv_lmb=%d)...",
                 rota, (unsigned int)audsrv_irx_len, sbv_lmb);
        FlushCache(0);
        mod_res = -999;
        ret = SifExecModuleBuffer((void *)audsrv_irx,
                                  (u32)audsrv_irx_len, 0, NULL, &mod_res);
        printf("MKDS-PS2 audio: audsrv embutido id=%d mod_res=%d\n",
               ret, mod_res);
        if (!still_current(rota, gen)) { ExitDeleteThread(); return; }
        if (ret < 0) {
            set_diag("audio: rota %d/3 audsrv embutido falhou (ret=%d mod_res=%d), proxima rota...",
                     rota, ret, mod_res);
            audio_fail(rota, gen);
            return;
        }
    }

    /* So uma rota entra no init/upload (fase 18: claim sob o
     * mesmo mutex do upload, sem check-then-set solto). */
    while (upload_busy) DelayThread(1000);
    upload_busy = 1;
    if (claimed_init) { upload_busy = 0; ExitDeleteThread(); return; }
    claimed_init = 1;
    route_used = rota;
    set_diag("audio: rota %d/3 audsrv_init (id=%d mod_res=%d)...",
             rota, ret, mod_res);
    ret = audsrv_init();
    if (ret != 0) {
        set_diag("audio: audsrv_init falhou (ret=%d %s) - sem som",
                 ret, audsrv_get_error_string());
        upload_busy = 0;
        audio_fail(rota, gen);
        return;
    }
    set_diag("audio: audsrv_adpcm_init...");
    ret = audsrv_adpcm_init();
    if (ret != 0) {
        set_diag("audio: adpcm_init falhou (ret=%d) - sem som", ret);
        upload_busy = 0;
        audio_fail(rota, gen);
        return;
    }
    int up = upload_samples_locked(buf, size, 0);
    upload_busy = 0;
    if (up < 0) { audio_fail(rota, gen); return; }
    drain_extra_queue(gen);
    ExitDeleteThread();
}


/* Recarrega musica/SFX de outra pista (audio/aNNN.mk2a): audsrv ja
 * esta vivo, so reinicia o alocador ADPCM e sobe as amostras novas
 * em thread (nunca bloqueia o menu/corrida). */
static const u8 *g_reload_buf = NULL;
static unsigned int g_reload_size = 0;
static void audio_reload_thread(void *arg)
{
    int gen = (int)(long)arg;
    music_playing = 0; engine_playing = 0; engine_last_vol = -1;
    music_bad = 0; diag_show = 0; diag_shown = 0;
    memset(loop_channel_playing, 0, sizeof(loop_channel_playing));
    for (int i = 0; i < 8; i++) loop_last_vol[i] = -1;
    set_diag("audio: trocando musica da pista...");
    /* Fase 18 (B1): serializa reset+upload e confere a geracao
     * ANTES do adpcm_init. Reload perdedor sai sem tocar na SPU2. */
    while (upload_busy) DelayThread(1000);
    upload_busy = 1;
    if (gen != generation) { upload_busy = 0; ExitDeleteThread(); return; }
    int ret = audsrv_adpcm_init();
    if (ret != 0) {
        set_diag("audio: adpcm_init na troca falhou (ret=%d) - sem som", ret);
        ready = 0; audio_state = AUDIO_FALHOU;
        upload_busy = 0;
        ExitDeleteThread(); return;
    }
    upload_samples_locked(g_reload_buf, g_reload_size, 0);
    upload_busy = 0;
    drain_extra_queue(gen);
    ExitDeleteThread();
}

int audio_reload_async(const void *mk2av, unsigned int size)
{
    const u8 *buf = (const u8 *)mk2av;
    if (!buf || size < 32 || memcmp(buf, "MK2A", 4) != 0)
        return audio_state;
    if (!claimed_init) /* audsrv ainda nao subiu: init normal */
        return audio_init_async(mk2av, size);
    g_reload_buf = buf; g_reload_size = size;
    generation++;
    extra_count = 0; extra_done = 0;
    ready = 0; audio_state = AUDIO_CARREGANDO;
    load_frames = 0; attempt_frames = 0; seen_seq = diag_seq;
    ee_thread_t th;
    memset(&th, 0, sizeof(th));
    th.func = (void *)audio_reload_thread;
    th.stack = audio_thread_stack[3];
    th.stack_size = (int)sizeof(audio_thread_stack[0]);
    th.gp_reg = &_gp;
    th.initial_priority = 80;
    int tid = CreateThread(&th);
    if (tid < 0 || StartThread(tid, (void *)(long)generation) < 0) {
        set_diag("audio: thread de troca nao subiu - sem som");
        audio_state = AUDIO_FALHOU;
    }
    return audio_state;
}

static int spawn_attempt(int rota)
{
    ee_thread_t th;
    memset(&th, 0, sizeof(th));
    th.func = (void *)audio_thread;
    th.stack = audio_thread_stack[rota - 1];
    th.stack_size = (int)sizeof(audio_thread_stack[0]);
    th.gp_reg = &_gp;
    th.initial_priority = 80; /* abaixo do jogo (64): ver 3.3 */
    attempt_frames = 0;
    int tid = CreateThread(&th);
    if (tid < 0 ||
        StartThread(tid, (void *)(long)(rota | (generation << 4))) < 0)
        return -1;
    return 0;
}

int audio_init_async(const void *mk2av, unsigned int size)
{
    const u8 *buf = (const u8 *)mk2av;
    if (!buf || size < 32 || memcmp(buf, "MK2A", 4) != 0) {
        set_diag("audio: sem audio.mk2a (gere os assets) - sem som");
        audio_state = AUDIO_SEM_ARQUIVO;
        return audio_state;
    }
    g_mk2a = buf;
    g_mk2a_size = size;
    generation++;
    extra_count = 0; extra_done = 0;
    music_playing = 0; engine_playing = 0; engine_last_vol = -1;
    music_bad = 0; diag_show = 0; diag_shown = 0; last_falhas = 0;
    memset(loop_channel_playing, 0, sizeof(loop_channel_playing));
    for (int i = 0; i < 8; i++) loop_last_vol[i] = -1;
    load_frames = 0; attempt_frames = 0;
    seen_seq = diag_seq;
    attempt = 1;
    claimed_init = 0;
    route_used = 0;
    libsd_done = 0;
    attempt_log[0] = 0;
    force_next = 0;
    audio_state = AUDIO_CARREGANDO;
    set_diag("audio: iniciando rota 1/3 (sbv_lmb=%d prefix=%d)...",
             sbv_lmb, sbv_prefix);
    if (spawn_attempt(1) < 0) {
        set_diag("audio: thread nao subiu - sem som");
        audio_state = AUDIO_FALHOU;
    }
    return audio_state;
}

int audio_status(void) { return audio_state; }

void audio_poll_frame(void)
{
    if (diag_show > 0) diag_show--;
    if (audio_state != AUDIO_CARREGANDO) return;
    attempt_frames++;
    /* Watchdog por etapa + rotas limitadas (3.7): 6 s sem o diag
     * mudar = etapa travada. Abandona a thread travada (pode estar
     * presa num syscall do IOP p/ sempre; o token attempt faz ela
     * sair sem duplicar se voltar) e dispara a proxima rota
     * nomeada. Maximo 3 rotas, depois mudo nomeando as tentativas
     * -- nada de loop de tentativas. */
    /* Teto TOTAL da rota (fase 14): a rota 1 tenta 9 caminhos e
     * cada diag novo zerava o watchdog de etapa (ate 27 s muda).
     * Rota 1: 10 s no total; rotas 2/3: 7 s. So vale antes do
     * claimed_init (depois e' init/upload, watchdog de etapa). */
    int route_cap = (attempt == 1) ? 600 : 420;
    int route_timeout = !claimed_init && attempt_frames > route_cap;
    if (diag_seq != seen_seq && !force_next && !route_timeout) {
        seen_seq = diag_seq;
        load_frames = 0;
        return;
    }
    /* Watchdog por etapa: modulo 3 s, upload de amostra 10 s
     * (musica ~530 KB), init/resto 6 s. */
    int limit = strstr(diag, "carregando") ? 180
              : strstr(diag, "subindo") ? 600 : 360;
    if (force_next || route_timeout || ++load_frames > limit) {
        int timeout = !force_next; /* inclui teto da rota */
        force_next = 0;
        char etapa[128];
        snprintf(etapa, sizeof(etapa), "%s", diag);
        if (attempt < AUDIO_ROTAS && !claimed_init) {
            int prev = attempt;
            attempt++;
            load_frames = 0;
            snprintf(attempt_log + strlen(attempt_log),
                     sizeof(attempt_log) - strlen(attempt_log),
                     "%srota%d %s; ", attempt_log[0] ? "" : "",
                     prev, timeout ? "timeout" : "erro");
            set_diag("audio: rota %d/3 %s, tentando rota %d/3...",
                     prev, timeout ? "timeout" : "falhou", attempt);
            seen_seq = diag_seq;
            if (spawn_attempt(attempt) < 0) {
                set_diag("audio: sem som (%srota %d nao subiu, sbv_lmb=%d)",
                         attempt_log, attempt, sbv_lmb);
                audio_state = AUDIO_FALHOU;
            }
        } else {
            set_diag("audio: timeout em: %s - sem som (%ssbv_lmb=%d)",
                     etapa + 7, attempt_log, sbv_lmb);
            audio_state = AUDIO_FALHOU;
        }
    }
}

int audio_ready(void) { return ready; }
int audio_music_bad(void) { return music_bad; }

void audio_music_start_pitch(int pitch_pct)
{
    if (!ready || music_playing) return;
    if (pitch_pct < 50) pitch_pct = 50;
    if (pitch_pct > 200) pitch_pct = 200;
    Sample *l = find_sample("music_l");
    Sample *r = find_sample("music_r");
    if (!r) r = l;   /* musica mono (SEQ longa): mesmo sample L/R */
    if (!l || !r) {
        music_bad = 1;
        set_diag("audio: SEM musica (rota %d, %d amostras, %d falhas)",
                 route_used, sample_count, last_falhas);
        return;
    }
    /* Copia do descritor: pitch escalado so neste play (volta
     * final a 117%); a amostra residente nao muda e o proximo
     * start normal volta a 100%. */
    audsrv_adpcm_t al = l->adpcm, ar = r->adpcm;
    al.pitch = al.pitch * pitch_pct / 100;
    ar.pitch = ar.pitch * pitch_pct / 100;
    int cl = audsrv_ch_play_adpcm(CH_MUSIC_L, &al);
    int cr = audsrv_ch_play_adpcm(CH_MUSIC_R, &ar);
    printf("MKDS-PS2 audio: musica play L=%d R=%d\n", cl, cr);
    if (cl < 0 || cr < 0) {
        music_bad = 1;
        set_diag("audio: play musica falhou rota %d (L=%d R=%d)",
                 route_used, cl, cr);
        return;
    }
    audsrv_adpcm_set_volume_and_pan(CH_MUSIC_L, music_volume_pct, -100);
    audsrv_adpcm_set_volume_and_pan(CH_MUSIC_R, music_volume_pct, 100);
    music_playing = 1;
    music_bad = 0;
    set_diag("audio: ok rota %d tocando vol %d (%d amostras, %d falhas)",
             route_used, music_volume_pct, sample_count, last_falhas);
    /* ~8 s na corrida na 1a largada: foto prova rota/etapa. */
    if (!diag_shown) { diag_show = 480; diag_shown = 1; }
}

void audio_music_start(void) { audio_music_start_pitch(100); }

/* Jingle da volta final (SEQ62) nos canais de musica: substitui
 * a voz da musica (ch_play na mesma voz) e deixa music_playing=0
 * p/ o main reiniciar a pista a 117% quando o jingle acabar.
 * Sem a amostra (assets antigos) retorna 0 sem tocar em nada. */
int audio_final_lap_start(void)
{
    if (!ready) return 0;
    Sample *s = find_sample("sfx_final_lap");
    if (!s) return 0;
    int cl = audsrv_ch_play_adpcm(CH_MUSIC_L, &s->adpcm);
    int cr = audsrv_ch_play_adpcm(CH_MUSIC_R, &s->adpcm);
    if (cl < 0 || cr < 0) return 0;
    audsrv_adpcm_set_volume_and_pan(CH_MUSIC_L, music_volume_pct, -100);
    audsrv_adpcm_set_volume_and_pan(CH_MUSIC_R, music_volume_pct, 100);
    music_playing = 0;
    printf("MKDS-PS2 audio: jingle volta final (SEQ62) L=%d R=%d\n",
           cl, cr);
    return 1;
}

void audio_set_music_volume_pct(int pct)
{
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    if (pct == music_volume_pct) return;
    music_volume_pct = pct;
    if (ready && music_playing) {
        audsrv_adpcm_set_volume_and_pan(CH_MUSIC_L, pct, -100);
        audsrv_adpcm_set_volume_and_pan(CH_MUSIC_R, pct, 100);
    }
}

int audio_music_playing(void) { return music_playing; }

void audio_music_stop(void)
{
    if (!ready) return;
    /* audsrv nao tem stop por voz no ADPCM: volume 0 silencia;
     * o loop continua no SPU2 e volta com audio_music_start. */
    audsrv_adpcm_set_volume_and_pan(CH_MUSIC_L, 0, -100);
    audsrv_adpcm_set_volume_and_pan(CH_MUSIC_R, 0, 100);
    music_playing = 0;
}

static void play_sample_pan(const char *name, int volume_pct, int pan)
{
    if (!ready || volume_pct <= 0) return;
    Sample *s = find_sample(name);
    if (!s) return;
    int ch = audsrv_ch_play_adpcm(-1, &s->adpcm);
    if (ch >= 0)
        audsrv_adpcm_set_volume_and_pan(ch, volume_pct, pan);
}

void audio_sfx(const char *name, int volume_pct)
{
    play_sample_pan(name, volume_pct, 0);
}

/* Fase 7: SFX posicional (falloff/pan do original, ver audio.h). */
void audio_sfx_at(const char *name, int falloff_index,
                  float fwd_model, float side_left_model,
                  int base_volume_pct)
{
    int vol, pan;
    if (audio_spatial(falloff_index, fwd_model, side_left_model,
                      base_volume_pct, &vol, &pan))
        play_sample_pan(name, vol, pan);
}

void audio_engine(int on, int volume_pct)
{
    if (!ready) return;
    Sample *s = find_sample("sfx_engine");
    if (!s) return;
    if (on && !engine_playing) {
        int ch = audsrv_ch_play_adpcm(CH_ENGINE, &s->adpcm);
        engine_playing = (ch >= 0);
        if (!engine_playing) return; /* tenta de novo no proximo frame */
    }
    /* Throttle (fase 3.3, travadinhas): set_volume e' RPC com o
     * IOP; chamar todo frame disputava com o loop de 60 FPS.
     * So manda quando o volume muda de verdade (>=4) ou liga/
     * desliga -- o ouvido nao percebe, o frame agradece. */
    int vol = on ? volume_pct : 0;
    if (engine_playing && (engine_last_vol < 0 ||
                           (vol == 0 && engine_last_vol != 0) ||
                           vol - engine_last_vol >= 4 || engine_last_vol - vol >= 4)) {
        audsrv_adpcm_set_volume_and_pan(CH_ENGINE, vol, 0);
        engine_last_vol = vol;
    }
}

/* ---- fase 5: diagnostico limpo + SFX de itens/roleta ---- */
int audio_route_used(void) { return route_used; }

const char *audio_diag_for_race(void)
{
    /* Na corrida: silencio enquanto carrega; erro final e
     * "pronto mas sem musica" ficam visiveis; o "ok rota N
     * tocando" aparece ~8 s na 1a largada (foto do Rhuan prova
     * a rota sem poluir a corrida inteira). */
    if (audio_state == AUDIO_FALHOU || music_bad) return diag;
    if (diag_show > 0) return diag;
    return "";
}

int audio_sample_present(const char *name)
{
    return ready && find_sample(name) != NULL;
}

/* Roleta do item (sons do original: SSAR 0x3e girando, 0x3f pegou,
 * 0x40 pegou triplo/especial). As amostras so existem quando o
 * conversor emitir sfx_item_roulette/sfx_item_get/
 * sfx_item_get_triple no MK2A; sem elas, silencio (sem travar). */
void audio_sfx_item_roulette(int phase)
{
    /* Fase 15E: o campo de nome do MK2A tem 16 B, entao o
     * conversor grava "sfx_item_roulett"/"sfx_item_get_tri"
     * truncados (conferido no a074.mk2a gerado) e a busca pelo
     * nome inteiro NUNCA achava a amostra: roleta muda. Aceita
     * os dois nomes (assets atuais e futuros). */
    if (phase == 0) {
        if (audio_sample_present("sfx_item_roulett"))
            audio_sfx("sfx_item_roulett", 80);
        else
            audio_sfx("sfx_item_roulette", 80);
    } else if (phase == 2) {
        if (audio_sample_present("sfx_item_get_tri"))
            audio_sfx("sfx_item_get_tri", 90);
        else
            audio_sfx("sfx_item_get_triple", 90);
    } else audio_sfx("sfx_item_get", 90);
}

/* ---- fase 6 etapa B: vozes, SFX em loop, fila extra ---- */
static void drain_extra_queue(int gen)
{
    /* Roda na thread de audio, depois do MK2A da pista residente. */
    while (gen == generation && extra_done < extra_count) {
        int i = extra_done;
        upload_samples(extra_buf[i], extra_size[i], 1);
        extra_done = i + 1;
    }
}

static void audio_extra_thread(void *arg)
{
    drain_extra_queue((int)(long)arg);
    extra_thread_running = 0;
    ExitDeleteThread();
}

int audio_load_extra_async(const void *mk2av, unsigned int size)
{
    const u8 *buf = (const u8 *)mk2av;
    if (!buf || size < 32 || memcmp(buf, "MK2A", 4) != 0) return -1;
    if (extra_count >= MAX_EXTRA) return -1;
    extra_buf[extra_count] = buf;
    extra_size[extra_count] = size;
    extra_count++;
    /* Se a pista ja esta residente, sobe agora em thread propria;
     * senao a thread de init/reload drena a fila ao terminar. */
    if (claimed_init && audio_state == AUDIO_PRONTO &&
        !extra_thread_running) {
        extra_thread_running = 1;
        ee_thread_t th;
        memset(&th, 0, sizeof(th));
        th.func = (void *)audio_extra_thread;
        th.stack = audio_thread_stack[4];
        th.stack_size = (int)sizeof(audio_thread_stack[0]);
        th.gp_reg = &_gp;
        th.initial_priority = 80;
        int tid = CreateThread(&th);
        if (tid < 0 ||
            StartThread(tid, (void *)(long)generation) < 0)
            extra_thread_running = 0;
    }
    return 0;
}

/* menu.c: Mario Luigi Peach Yoshi Toad DK Wario Bowser Daisy
 * DryBones Waluigi ROB -> KART_SOUND_SET_* da decompilacao. */
static const signed char menu_char_voice_set[12] = {
    4, 3, 5, 7, 1, 0, 6, 2, 8, 10, 9, 11
};
int audio_voice_set_for_menu_char(int menu_char)
{
    if (menu_char < 0 || menu_char >= 12) return -1;
    return menu_char_voice_set[menu_char];
}

/* Fase 7: sorteio da variante de voz (original: b6 var0 random
 * entre A/B; B = wSS_OO no MK2A quando difere da A). LCG simples
 * avancado a cada voz; sem B residente, cai p/ a A. */
static unsigned int voice_rng = 0x2545F491u;
static void play_voice_pan(int voice_set, int offset, int vol, int pan)
{
    char name[16];
    voice_rng = voice_rng * 1664525u + 1013904223u;
    if ((voice_rng >> 31) & 1u) {
        snprintf(name, sizeof(name), "w%02d_%02d", voice_set, offset);
        if (audio_sample_present(name)) {
            play_sample_pan(name, vol, pan);
            return;
        }
    }
    snprintf(name, sizeof(name), "v%02d_%02d", voice_set, offset);
    play_sample_pan(name, vol, pan);
}

void audio_voice_set(int voice_set, int offset, int volume_pct)
{
    if (voice_set < 0 || voice_set > 12 || offset < 0 || offset > 13)
        return;
    play_voice_pan(voice_set, offset, volume_pct, 0);
}

void audio_voice(int menu_char, int offset, int volume_pct)
{
    int set = audio_voice_set_for_menu_char(menu_char);
    if (set >= 0) audio_voice_set(set, offset, volume_pct);
}

/* Fase 7: voz espacial. Outro kart: curva gOtherKartSoundFalloff
 * (max 95/127 de perto, some a 50 unidades de modelo). Jogador:
 * centro e volume cheio (a camera fica atras dele no original,
 * forward > 54 DS, sem reducao de tras). */
void audio_voice_set_at(int voice_set, int offset, float fwd_model,
                        float side_left_model, int base_volume_pct,
                        int is_player)
{
    int vol, pan;
    if (voice_set < 0 || voice_set > 12 || offset < 0 || offset > 13)
        return;
    if (is_player) {
        if (audio_spatial(AUDIO_FALLOFF_KART, 0.0f, 0.0f,
                          base_volume_pct, &vol, &pan))
            play_voice_pan(voice_set, offset, vol, pan);
        return;
    }
    if (audio_spatial(AUDIO_FALLOFF_OTHER_KART, fwd_model,
                      side_left_model, base_volume_pct, &vol, &pan))
        play_voice_pan(voice_set, offset, vol, pan);
}

void audio_voice_at(int menu_char, int offset, float fwd_model,
                    float side_left_model, int base_volume_pct,
                    int is_player)
{
    int set = audio_voice_set_for_menu_char(menu_char);
    if (set >= 0)
        audio_voice_set_at(set, offset, fwd_model, side_left_model,
                           base_volume_pct, is_player);
}

static void sfx_loop_pan(int channel, const char *name, int on,
                         int volume_pct, int pan)
{
    if (!ready || channel < 4 || channel > 7 || !name) return;
    if (!on) {
        if (loop_channel_playing[channel]) {
            audsrv_adpcm_set_volume_and_pan(channel, 0, 0);
            loop_channel_playing[channel] = 0;
            loop_last_vol[channel] = -1;
        }
        return;
    }
    Sample *sm = find_sample(name);
    if (!sm) return;
    if (!loop_channel_playing[channel] ||
        strcmp(loop_channel_name[channel], name) != 0) {
        if (audsrv_ch_play_adpcm(channel, &sm->adpcm) < 0) return;
        loop_channel_playing[channel] = 1;
        loop_last_vol[channel] = -1;
        snprintf(loop_channel_name[channel],
                 sizeof(loop_channel_name[channel]), "%s", name);
    }
    /* Throttle de RPC (igual motor): so manda se mudou de verdade;
     * loop_at e' chamado por frame com o objeto se movendo. */
    int dv = volume_pct - loop_last_vol[channel];
    int dp = pan - loop_last_pan[channel];
    if (loop_last_vol[channel] < 0 || dv >= 2 || dv <= -2 ||
        dp >= 4 || dp <= -4) {
        audsrv_adpcm_set_volume_and_pan(channel, volume_pct, pan);
        loop_last_vol[channel] = volume_pct;
        loop_last_pan[channel] = pan;
    }
}

void audio_sfx_loop(int channel, const char *name, int on,
                    int volume_pct)
{
    sfx_loop_pan(channel, name, on, volume_pct, 0);
}

/* Fase 7: loop posicional (casco/espinhoso viajando, orbita):
 * chamar por frame com a posicao do objeto relativa ao jogador;
 * fora do outer o volume vai a 0 (loop segue mudo no SPU2). */
void audio_sfx_loop_at(int channel, const char *name, int on,
                       int falloff_index, float fwd_model,
                       float side_left_model, int base_volume_pct)
{
    int vol = 0, pan = 0;
    if (on)
        audio_spatial(falloff_index, fwd_model, side_left_model,
                      base_volume_pct, &vol, &pan);
    sfx_loop_pan(channel, name, on, vol, pan);
}
