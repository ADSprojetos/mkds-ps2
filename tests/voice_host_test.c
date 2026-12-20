/* voice_host_test.c - fase 7 frente A (host, sem ROM/audsrv).
 * gcc -Wall -Wextra -Iinclude tests/voice_host_test.c -lm -o /tmp/t
 * Prova o nucleo espacial (audio_spatial, inline em audio.h)
 * contra a formula do original (mkds-main sound_falloffs.c):
 * outros karts {outer 800, mid 500, mid_vol 47, inner 150,
 * max 95} DS = /16 em unidades de modelo; jogador max 127;
 * atras: fator 1,0->0,6; pan -100 esquerda .. +100 direita. */
#include <stdio.h>
#include <math.h>
#include "audio.h"

static int fails;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FALHA: %s\n", msg); fails++; } \
    else printf("ok: %s\n", msg); } while (0)
#define NEAR(a, b) (fabsf((float)(a) - (float)(b)) <= 1.0f)

int main(void)
{
    int vol, pan, aud;

    /* jogador na origem: cheio e centro */
    aud = audio_spatial(AUDIO_FALLOFF_KART, 0, 0, 100, &vol, &pan);
    CHECK(aud && vol == 100 && pan == 0, "jogador origem 100% centro");

    /* outro kart colado a frente (<= inner 150 DS = 9,375 modelo):
     * max 95/127 = 75% */
    aud = audio_spatial(AUDIO_FALLOFF_OTHER_KART, 5, 0, 100, &vol, &pan);
    CHECK(aud && NEAR(vol, 75) && pan == 0, "bot perto 75% centro");

    /* mid: 500 DS = 31,25 modelo a frente -> mid_vol 47/127 = 37% */
    aud = audio_spatial(AUDIO_FALLOFF_OTHER_KART, 31.25f, 0, 100,
                        &vol, &pan);
    CHECK(aud && NEAR(vol, 37), "bot no mid (31,25) 37%");

    /* outer: 800 DS = 50 modelo -> inaudivel; logo antes, baixo */
    aud = audio_spatial(AUDIO_FALLOFF_OTHER_KART, 50, 0, 100,
                        &vol, &pan);
    CHECK(!aud && vol == 0, "bot no outer (50) mudo");
    aud = audio_spatial(AUDIO_FALLOFF_OTHER_KART, 60, 0, 100,
                        &vol, &pan);
    CHECK(!aud, "bot alem do outer mudo");
    aud = audio_spatial(AUDIO_FALLOFF_OTHER_KART, 45, 0, 100,
                        &vol, &pan);
    CHECK(aud && vol > 0 && vol < 12, "bot a 45 baixo mas audivel");

    /* monotonico caindo a frente (a partir de forward=54 DS =
     * 3,375 modelo; antes disso vale a reducao de "atras da
     * camera" do original, entao colado na camera e' mais baixo) */
    int prev = 101, mono = 1;
    for (float d = 3.375f; d <= 50; d += 2.5f) {
        audio_spatial(AUDIO_FALLOFF_OTHER_KART, d, 0, 100, &vol, &pan);
        if (vol > prev) mono = 0;
        prev = vol;
    }
    CHECK(mono, "falloff monotonico 0..50 modelo");

    /* pan: esquerda negativo, direita positivo, lado = extremo */
    audio_spatial(AUDIO_FALLOFF_OTHER_KART, 10, 10, 100, &vol, &pan);
    CHECK(pan < -40 && pan > -60, "frente-esquerda pan ~-50");
    audio_spatial(AUDIO_FALLOFF_OTHER_KART, 10, -10, 100, &vol, &pan);
    CHECK(pan > 40 && pan < 60, "frente-direita pan ~+50");
    audio_spatial(AUDIO_FALLOFF_OTHER_KART, 0, 10, 100, &vol, &pan);
    CHECK(pan <= -95, "so esquerda pan ~-100");
    audio_spatial(AUDIO_FALLOFF_OTHER_KART, 0, -10, 100, &vol, &pan);
    CHECK(pan >= 95, "so direita pan ~+100");

    /* atras: centro de pan (dobra) e volume x0,6 bem atras */
    int vol_front, vol_back;
    audio_spatial(AUDIO_FALLOFF_OTHER_KART, 20, 0, 100, &vol_front, &pan);
    audio_spatial(AUDIO_FALLOFF_OTHER_KART, -20, 0, 100, &vol_back, &pan);
    CHECK(pan >= -2 && pan <= 2, "atras pan centro");
    CHECK(NEAR(vol_back, vol_front * 0.6f), "atras volume x0,6");
    /* atras-esquerda continua esquerda, mas menos extremo que ao lado */
    audio_spatial(AUDIO_FALLOFF_OTHER_KART, -10, 10, 100, &vol, &pan);
    CHECK(pan < -40 && pan > -60, "atras-esquerda pan ~-50");

    /* base escala linear e clamp */
    audio_spatial(AUDIO_FALLOFF_KART, 0, 0, 50, &vol, &pan);
    CHECK(vol == 50, "base 50 -> 50% no jogador");
    audio_spatial(AUDIO_FALLOFF_KART, 0, 0, 200, &vol, &pan);
    CHECK(vol == 100, "base 200 clamp 100");

    /* curvas nomeadas: short some a 380/16=23,75; long alcanca mais */
    aud = audio_spatial(AUDIO_FALLOFF_SHORT_RANGE, 24, 0, 100,
                        &vol, &pan);
    CHECK(!aud, "short mudo a 24 modelo");
    aud = audio_spatial(AUDIO_FALLOFF_LONG_RANGE, 60, 0, 100,
                        &vol, &pan);
    CHECK(aud && vol > 0, "long audivel a 60 modelo");
    /* indice invalido cai p/ medium (sem crash) */
    aud = audio_spatial(99, 5, 0, 100, &vol, &pan);
    CHECK(aud && vol > 0, "indice invalido -> medium");

    /* projecao do ouvinte: yaw 0 olha -Z; fonte em -Z = frente,
     * fonte em -X = esquerda, fonte em +X = direita */
    float fwd, side;
    audio_listener_fwd_side(0, 0, -10, &fwd, &side);
    CHECK(NEAR(fwd, 10) && NEAR(side, 0), "yaw0 fonte -Z a frente");
    audio_listener_fwd_side(0, -10, 0, &fwd, &side);
    CHECK(NEAR(fwd, 0) && NEAR(side, 10), "yaw0 fonte -X a esquerda");
    audio_listener_fwd_side(0, 10, 0, &fwd, &side);
    CHECK(NEAR(side, -10), "yaw0 fonte +X a direita");
    /* yaw +90 graus: frente (-sin,-cos) = -X (race.c/mesh.c) */
    audio_listener_fwd_side(1.5707963f, -10, 0, &fwd, &side);
    CHECK(NEAR(fwd, 10) && NEAR(side, 0), "yaw90 fonte -X a frente");

    printf(fails ? "FALHAS: %d\n" : "TODOS OK\n", fails);
    return fails != 0;
}
