/* pad_axis.h - normalizacao do analogico do DualShock 2.
 *
 * FASE 3.3 (video do Rhuan): "o analogico desligado fica puxando
 * pra esquerda". Com o analogico DESLIGADO (modo digital), os
 * bytes ljoy/rjoy do libpad nao sao validos -- no PCSX2 vem 0,
 * e 0 normalizado e' -1.0 = esquerda total o tempo todo. Regras:
 *  - analog_on=0 (modo digital): eixo e' SEMPRE 0; quem dirige
 *    e' o D-Pad (pad_input.c).
 *  - deadzone larga no centro (92..164, ~28% p/ cada lado) com
 *    reescala fora dela: analogico solto/descalibrado nao vira
 *    direcao, e o curso util continua chegando a -1..1.
 * Header puro (sem libpad) p/ host test: tests/pad_host_test.c. */
#ifndef MKDS_PAD_AXIS_H
#define MKDS_PAD_AXIS_H

static inline float pad_axis_normalize(unsigned char v, int analog_on)
{
    if (!analog_on)
        return 0.0f;
    if (v >= 92 && v <= 164)
        return 0.0f; /* deadzone central larga */
    float f;
    if (v < 92)
        f = -((float)(92 - v) / 92.0f);
    else
        f = (float)(v - 164) / 91.0f;
    if (f < -1.0f) f = -1.0f;
    if (f > 1.0f) f = 1.0f;
    return f;
}

#endif
