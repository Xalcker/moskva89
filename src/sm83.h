/*
 * Núcleo del CPU SM83 (el "Z80" del Game Boy), con un bus de memoria
 * intercambiable. Se usa en dos lugares:
 *   - La máquina de referencia (refgb.c), que corre la ROM original completa
 *     para verificar el port.
 *   - Dentro del port, para ejecutar rutinas originales que dependen del
 *     timing exacto del hardware (el driver de audio), sobre la memoria del
 *     propio port.
 */
#ifndef SM83_H
#define SM83_H

#include "gb.h"

typedef struct SM83 {
    u8 a, f, b, c, d, e, h, l;
    u16 sp, pc;
    u8 ime;
    u8 ei_delay;    /* EI activa IME después de la instrucción siguiente */
    u8 halted;

    u8   (*read)(void *ctx, u16 addr);
    void (*write)(void *ctx, u16 addr, u8 value);
    void *ctx;
} SM83;

/* Ejecuta una instrucción. Devuelve los ciclos (T-states) que tomó. */
int sm83_step(SM83 *cpu);

/* Atiende una interrupción: empuja PC y salta al vector. Devuelve los ciclos. */
int sm83_interrupt(SM83 *cpu, u16 vector);

/*
 * Llama a la rutina en `addr` como lo haría un CALL y la ejecuta hasta que
 * regresa. Devuelve los ciclos consumidos (incluyendo el CALL).
 */
u32 sm83_call(SM83 *cpu, u16 addr);

#endif
