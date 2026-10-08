/*
 * Emulación de la unidad de audio (APU) del DMG: dos canales de pulso (uno con
 * sweep), un canal de onda y uno de ruido, con su frame sequencer de 512 Hz.
 * Recibe las escrituras a NR10-NR52 y la wave RAM, y genera audio estéreo.
 */
#ifndef APU_H
#define APU_H

#include "gb.h"

#define APU_SAMPLE_RATE 48000

void apu_reset(void);
void apu_write(u16 addr, u8 value);

/* Avanza el APU `cycles` ciclos de CPU y escribe las muestras resultantes
 * (estéreo intercalado, -1..1) en `out`. Devuelve cuántos pares escribió. */
int apu_render(float *out, int max_frames, u32 cycles);

#endif
