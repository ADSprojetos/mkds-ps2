/* audio.h - fase 3/3.1/3.2/3.3: musica/SFX da ROM do usuario via SPU2/audsrv.
 * audio.mk2a e' gerado pelo conversor (tools/extractor/audio_sdat.py)
 * do sound_data.sdat da ROM dele: musica da pista estereo em loop +
 * SFX essenciais, tudo Sony ADPCM dentro dos 2 MB do SPU2.
 *
 * FASE 3.1 (correcao da tela preta no PCSX2 do Rhuan, 2026-12-20):
 * a fase 3 chamava audio_init() ANTES do primeiro frame. Se o
 * carregamento do audsrv/IRX ou o upload das amostras travasse no
 * RPC com o IOP, a tela ficava totalmente preta, sem diagnostico.
 * Agora o audio sobe numa thread separada, DEPOIS do menu ja estar
 * na tela, com timeout: se falhar ou demorar, o jogo roda mudo. */
#ifndef MKDS_AUDIO_H
#define MKDS_AUDIO_H

#include <math.h>

enum {
    AUDIO_SEM_ARQUIVO = 0, /* audio.mk2a not achado/invalido: mudo */
    AUDIO_CARREGANDO  = 1, /* thread of audio uploading o audsrv */
    AUDIO_PRONTO      = 2, /* musica/SFX disponiveis */
    AUDIO_FALHOU      = 3  /* error or timeout: wheel mudo */
};

/* Dispara a inicializacao do audio em thread separada (nao bloqueia).
 * Chamar 1x, ja com o menu apresentado na tela. Retorna o estado. */
/* Resultado dos patches SBV aplicados no boot (main.c), p/ o
 * diagnostico mostrar se o LoadModuleBuffer foi liberado. */
void audio_note_sbv(int lmb, int prefix);
int audio_init_async(const void *mk2a, unsigned int size);
/* Switch a musica/SFX p/ o MK2A of other track (thread, without travar). */
int audio_reload_async(const void *mk2a, unsigned int size);
/* State current (enum above) p/ o menu show diagnostico. */
int audio_status(void);
/* Linha de diagnostico do audio (etapa + codigo de retorno) p/ o
 * menu/corrida mostrarem exatamente onde o audio parou. */
const char *audio_diag_text(void);
/* Correcao2: resumo ACUMULADO do init (rota, retornos de
 * LIBSD/audsrv/init/adpcm, caminho que acertou, sbv) -- nao e'
 * sobrescrito pela etapa seguinte, p/ uma foto do titulo
 * fechar o diagnostico. "" antes do 1o init. */
const char *audio_diag_summary(void);
/* Chamar 1x por frame: aplica o timeout do carregamento. Se a
 * thread terminar depois do timeout, o estado vira AUDIO_PRONTO. */
void audio_poll_frame(void);
int audio_ready(void);
/* 1 = pronto mas sem musica (ausente/play falhou): menu deve
 * mostrar audio_diag_text() mesmo com audio_ready()=1. */
int audio_music_bad(void);
/* Music: L/R in 2 voices SPU2 with pan, loop intro->loop do original. */
void audio_music_start(void);
void audio_music_stop(void);
/* Fase 16 frente A (volta final): o original para a SEQ da pista,
 * toca o jingle SEQ62 (0x3e, ~3,21 s) e reinicia a SEQ da pista
 * com tempo 0x12c/0x100 = 117,1875% (AdvanceSceneSoundLap +
 * UpdateRaceSounds da decompilacao). Aqui o jingle e' a amostra
 * sfx_final_lap embutida no MK2A (mono, canais de musica) e o
 * tempo vira pitch do ADPCM (117%): velocidade igual a do
 * original, altura sobe junto -- limitacao do sample, documentada
 * (o DS acelera so o tempo do sequenciador).
 * audio_final_lap_start: 1 = jingle tocando (musica parada, main
 * conta ~193 frames e chama audio_music_start_pitch(117));
 * 0 = amostra ausente (assets antigos) -- nada foi parado e a
 * musica segue como na fase 15. */
int audio_final_lap_start(void);
void audio_music_start_pitch(int pitch_pct);
/* Fase 15E: volume da musica 0..100 (opcao do menu, save
 * options[0] 0..10 -> x10; antes a opcao nao era aplicada e a
 * musica tocava sempre a 85). Vale na hora se ja tocando e nos
 * proximos starts (menu/corrida/estrela). */
void audio_set_music_volume_pct(int pct);
/* Volume dos efeitos/vozes/motor 0..100 (save options[1] 0..10
 * -> x10). Escala cada SFX na hora de enfileirar, sem RPC. */
void audio_set_sfx_volume_pct(int pct);
int audio_music_playing(void);
/* SFX por nome: sfx_count, sfx_go, sfx_hop, sfx_drift_ready,
 * sfx_boost, sfx_collision, sfx_engine (loop, volume por velocidade),
 * sfx_item_* (fase 5, ver abaixo). */
void audio_sfx(const char *name, int volume_pct);
void audio_engine(int on, int volume_pct);
/* Frente 22: motor com pitch por velocidade (original: pitch
 * continuo por velocidade/RPM + rev na contagem, kart_sound.c).
 * O audsrv so aceita pitch no start (audsrv_adpcm_t.pitch, o
 * mesmo campo ja usado p/ musica a 117%); nao ha pitch ao vivo
 * em voz tocando. Entao pitch_pct e' quantizado em buckets de
 * 10% e a amostra em loop so re-dispara quando o bucket muda
 * (na aceleracao sao ~8 re-disparos; entre eles so volume, pelo
 * mesmo CMD_ENGINE coalescido de sempre). pitch_pct 100 =
 * altura original da amostra. Sem amostra/motor: silencio. */
void audio_engine_pitch(int on, int volume_pct, int pitch_pct);
/* Fase 5: rota que subiu o audsrv (1=arquivo host:/cdrom0:/mass:,
 * 2=embutido, 3=libsd embutido, 0=nenhuma) p/ diagnostico. */
int audio_route_used(void);
/* Diagnostico p/ HUD da corrida: "" enquanto carrega; erro final
 * e "ready but no music" ficam visiveis; "ok rota N tocando
 * (amostras/falhas)" aparece ~8 s na 1a largada p/ foto (fase 14).
 * O menu usa audio_diag_text() (tudo). */
const char *audio_diag_for_race(void);
int audio_sample_present(const char *name);
/* Roleta do item: phase 0=comecou a girar, 1=parou (pegou),
 * 2=parou em triplo/especial. Nomes MK2A: sfx_item_roulette,
 * sfx_item_get, sfx_item_get_triple (SSAR 0x3e/0x3f/0x40 do
 * original; Waluigi Pinball usa 0x1c4/0x1c5/0x1c6).
 * PENDENTE no conversor (tools/extractor/audio_sdat.py, outra
 * frente): acrescentar a SFX_IDS essas tres entradas e os SFX
 * de itens (sfx_item_shell/banana/mushroom/star/thunder/blooper/
 * boo/bobomb/fakebox/spiny/bullet) quando os ids SSAR forem
 * confirmados na decompilacao - nao inventar id. O audio.c ja
 * aceita ate 24 amostras por MK2A. */
void audio_sfx_item_roulette(int phase);

/* ---- phase 6 stage B: voices + SFX of items completos ---- */
/* Fila de MK2A extras (audio/voiceNN.mk2a dos 8 corredores): sobem
 * p/ a SPU2 DEPOIS do MK2A da pista, sem reiniciar o alocador.
 * Buffer precisa viver ate o upload (o main mantem os buffers).
 * Chamar depois de audio_init_async/audio_reload_async. */
int audio_load_extra_async(const void *mk2a, unsigned int size);
/* Personagem do menu (0..11, ordem menu.c) -> set de voz SSAR2
 * (KART_SOUND_SET_*); -1 fora da faixa. Shy Guy = set 12 (sem menu). */
int audio_voice_set_for_menu_char(int menu_char);
/* Voz do personagem: offset 0..13 (0 hit/queda, 1 spin, 2 tumble,
 * 3/4 largada falhou, 5/6 boost de largada, 7 usou item, 8 acertou
 * rival, 9/10/11 resultado, 12/13 vitoria/derrota battle). */
void audio_voice(int menu_char, int offset, int volume_pct);
void audio_voice_set(int voice_set, int offset, int volume_pct);
/* SFX em loop em canal dedicado (4 estrela, 5 blooper, 6 casco/
 * espinhoso, 7 orbita, 8 drift_ready): on=1 comeca/retoma, on=0
 * silencia (audsrv nao tem stop por voz; loop segue mudo no
 * SPU2). Canal 8 = mesma voz SPU2 dedicada dos canais 4..7
 * (musica 1/2, motor 3); drift_ready do original e' loop
 * while-requested, nunca one-shot. */
void audio_sfx_loop(int channel, const char *name, int on,
                    int volume_pct);
#define AUDIO_CH_STAR    4
#define AUDIO_CH_BLOOPER 5
#define AUDIO_CH_SHELL   6
#define AUDIO_CH_ORBIT   7
#define AUDIO_CH_DRIFT   8

/* ---- fase 7 frente A: voz/SFX espacial (falloff + pan) ----
 * Formula do original (decompilacao mkds-main, Sound/
 * sound_falloffs.c: InitSoundFalloffs/ComputeSoundVolume/
 * ComputeSoundPan; kart usa falloff indice 0, outros karts a
 * curva gOtherKartSoundFalloff):
 *   volume DS (0..127): max ate inner, linear ate mid_volume em
 *   mid, linear ate 0 em outer (distancias em unidades DS;
 *   nosso mundo e' modelo = DS/16, race.h).
 *   atras da camera (forward < 54 DS): fator linear 1,0 -> 0,6
 *   em forward = -inner, 0,6 alem disso.
 *   pan DS (-128..127): 127 - angle_idx/128, angle_idx =
 *   atan2(forward, -side) em indice de volta (65536), dobrado
 *   p/ tras do ouvinte; aqui convertido p/ audsrv (-100..100,
 *   negativo = esquerda, igual musica L=-100/R=+100).
 * Aproximacoes documentadas: distancia 2D no plano XZ a partir
 * do kart do jogador (original: 3D ate a camera; dy ignorado e
 * camera fica atras do kart, entao o forward real e' um pouco
 * maior); na origem (dist 0) pan=0/volume max (o atan2(0,0) do
 * original daria pan maximo, artefato que nao reproduzimos).
 * Indices = gSoundFalloffs[] do original; OTHER_KART e' a curva
 * separada dos outros karts (max 95, nao 127). */
#define AUDIO_FALLOFF_OTHER_KART (-1)
#define AUDIO_FALLOFF_KART         0  /* kart do player: max 127 */
#define AUDIO_FALLOFF_SHORT_RANGE  2  /* outer 380 DS */
#define AUDIO_FALLOFF_MEDIUM_RANGE 3  /* outer 800 DS */
#define AUDIO_FALLOFF_LONG_RANGE   4  /* outer 1100 DS */

/* Nucleo puro (host-testavel, sem audsrv): fwd/side_left em
 * unidades de modelo (mundo/16), relativos ao ouvinte: fwd > 0 =
 * a frente, side_left > 0 = a esquerda. base_volume_pct e' o
 * volume "up close" (passe 100 e deixe o falloff atenuar; nao
 * passe os 55-60 antigos dos bots, atenuaria duas vezes).
 * Preenche volume_pct (0..100) e pan (-100..100); retorna 1 se
 * audivel (volume > 0), 0 se fora do outer (nao tocar). */
static inline int audio_spatial(int falloff_index, float fwd_model,
                                float side_left_model,
                                int base_volume_pct,
                                int *out_volume_pct, int *out_pan)
{
    /* {outer, mid, mid_vol, inner, max_vol} DS, InitSoundFalloffs:
     * [0] jogador, [1..15] gSoundFalloffs, extra = outros karts. */
    static const short tbl[17][5] = {
        {800, 500, 47, 150, 127},  /* 0 kart do player */
        {1100, 500, 71, 150, 95},  /* 1 */
        {380, 304, 66, 150, 95},   /* 2 short */
        {800, 500, 57, 150, 95},   /* 3 medium */
        {1100, 550, 47, 150, 95},  /* 4 long */
        {3000, 1500, 52, 150, 95}, /* 5 */
        {600, 400, 47, 150, 95},   /* 6 */
        {1500, 900, 69, 150, 115}, /* 7 */
        {1200, 600, 47, 150, 95},  /* 8 */
        {5000, 4000, 88, 150, 127},/* 9 */
        {1100, 550, 62, 150, 95},  /* 10 */
        {800, 400, 47, 54, 95},    /* 11 */
        {1000, 650, 55, 300, 110}, /* 12 */
        {1400, 750, 55, 100, 110}, /* 13 */
        {1100, 600, 55, 100, 110}, /* 14 */
        {950, 525, 55, 100, 110},  /* 15 */
        {800, 500, 47, 150, 95},   /* 16 = other karts */
    };
    int i = (falloff_index == AUDIO_FALLOFF_OTHER_KART) ? 16
          : (falloff_index < 0 || falloff_index > 15) ? 3
          : falloff_index;
    float outer = tbl[i][0], mid = tbl[i][1], mid_vol = tbl[i][2];
    float inner = tbl[i][3], max_vol = tbl[i][4];
    float fwd = fwd_model * 16.0f;        /* model -> DS */
    float side = side_left_model * 16.0f;
    float dist = sqrtf(fwd * fwd + side * side);
    float vol;
    if (dist <= inner) vol = max_vol;
    else if (dist <= mid)
        vol = max_vol + (mid_vol - max_vol) * (dist - inner)
              / (mid - inner);
    else if (dist < outer)
        vol = mid_vol * (outer - dist) / (outer - mid);
    else vol = 0.0f;
    if (vol > 0.0f && dist > 0.0f && fwd < 54.0f) {
        float f = (fwd > -inner)
            ? 1.0f - 0.4f * (54.0f - fwd) / (54.0f + inner)
            : 0.6f;
        vol *= f;
    }
    if (vol > max_vol) vol = max_vol;
    int pan = 0;
    if (dist > 0.0f) {
        /* atan2(forward,-side) in index of lap, dobrado behind */
        float ang = 16384.0f + atan2f(side, fwd)
                    * (65536.0f / 6.283185307179586f);
        if (ang < 0.0f) ang += 65536.0f;
        if (ang > 32767.0f) ang = 65535.0f - ang;
        float pan_ds = 127.0f - ang / 128.0f;
        if (pan_ds < -128.0f) pan_ds = -128.0f;
        if (pan_ds > 127.0f) pan_ds = 127.0f;
        pan = (int)(pan_ds * 100.0f / 127.0f);
    }
    int pct = (int)(base_volume_pct * vol / 127.0f + 0.5f);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    if (out_volume_pct) *out_volume_pct = pct;
    if (out_pan) *out_pan = pan;
    return pct > 0;
}

/* Projeta delta (dx,dz) em unidades de modelo (fonte - jogador)
 * nos eixos do ouvinte, com a convencao de race.h (yaw 0 = -Z,
 * frente = (-sin yaw, -cos yaw), esquerda = (-cos yaw, sin yaw)).
 * O main chama isto e passa fwd/side p/ as APIs _at abaixo. */
static inline void audio_listener_fwd_side(float listener_yaw_rad,
                                           float dx_model,
                                           float dz_model,
                                           float *out_fwd,
                                           float *out_side_left)
{
    float s = sinf(listener_yaw_rad), c = cosf(listener_yaw_rad);
    if (out_fwd) *out_fwd = dx_model * -s + dz_model * -c;
    if (out_side_left) *out_side_left = dx_model * -c + dz_model * s;
}

/* Voz espacial: fwd/side_left relativos ao jogador (modelo).
 * is_player=1: voz do proprio kart (centro, volume cheio da
 * curva do jogador; fwd/side ignorados). Sorteia variante A/B
 * quando a B existe no MK2A (wSS_OO, fase 7); sem B, toca a A.
 * Fora do alcance (outer 800 DS = 50 modelo): nao toca. */
void audio_voice_set_at(int voice_set, int offset, float fwd_model,
                        float side_left_model, int base_volume_pct,
                        int is_player);
void audio_voice_at(int menu_char, int offset, float fwd_model,
                    float side_left_model, int base_volume_pct,
                    int is_player);
/* SFX posicional (1 tiro) e em loop (atualizar por frame: o
 * volume/pan so vai p/ o IOP quando muda de verdade). */
void audio_sfx_at(const char *name, int falloff_index,
                  float fwd_model, float side_left_model,
                  int base_volume_pct);
void audio_sfx_loop_at(int channel, const char *name, int on,
                       int falloff_index, float fwd_model,
                       float side_left_model, int base_volume_pct);

#endif
