/*
 * Máquina de referencia: un Game Boy (DMG) mínimo que corre la ROM original.
 * No dibuja ni suena; solo reproduce la memoria y la temporización con la
 * fidelidad necesaria para comparar contra el port.
 */
#ifndef REFGB_H
#define REFGB_H

#include "sm83.h"

#define REFGB_MAX_DIV_LOG 4096

typedef struct {
    SM83 cpu;
    const u8 *rom;
    u8 vram[0x2000];
    u8 wram[0x2000];
    u8 oam[0xA0];
    u8 io[0x80];
    u8 hram[0x7F];
    u8 ie;

    u16 div;            /* contador interno; DIV son sus 8 bits altos */
    u32 line_cycles;    /* ciclos dentro de la línea actual */
    int serial_cycles;  /* ciclos restantes de una transferencia serial */
    u8 pad;             /* botones presionados (PADF_*) */
    u64 cycles;

    /* Valores de DIV que leyó el programa, en orden (para inyectarlos al port) */
    u8 div_log[REFGB_MAX_DIV_LOG];
    int div_log_len;
} RefGB;

void refgb_reset(RefGB *m, const u8 *rom);

/* Ejecuta una instrucción (o atiende una interrupción). Devuelve los ciclos. */
int refgb_step(RefGB *m);

/* Ejecuta hasta que PC == pc (en un límite de instrucción). Primero avanza al
 * menos una instrucción. Devuelve 0 si se pasó de max_cycles. */
int refgb_run_until(RefGB *m, u16 pc, u64 max_cycles);

u8   refgb_read(RefGB *m, u16 addr);
void refgb_write(RefGB *m, u16 addr, u8 value);

#endif
