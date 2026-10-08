#ifndef TETRIS_H
#define TETRIS_H

#include "gb.h"

/* Equivale a encender la consola con el cartucho puesto. */
void tetris_power_on(const u8 *rom);

/*
 * Mejora: récords que sobreviven al apagar. Las tablas del original viven en
 * $D000-$D761 (wTypeBTopScores y wTypeATopScores). Si se indica un búfer con
 * tetris_set_saved_scores, se copia ahí justo después de que Init borre la
 * RAM al encender; con NULL, el juego se comporta como el original.
 */
#define TETRIS_SCORES_ADDR 0xD000
#define TETRIS_SCORES_SIZE 0x0762
void tetris_set_saved_scores(const u8 *data);
void tetris_get_scores(u8 *out);    /* de la consola actual */
void tetris_clear_scores(void);

/* Si el juego corre con assets en vez de la ROM: qué bytes vinieron en ellos
 * (para avisar de cualquier lectura de algo que no se extrajo) */
void tetris_set_rom_coverage(const u8 *covered);

/* Avanza exactamente un cuadro (70224 ciclos) con los botones `pad`
 * (combinación de PADF_*). El resultado queda en `framebuffer` (ppu.h). */
void tetris_run_frame(u8 pad);

/*
 * Multijugador: dos consolas en el mismo proceso unidas por un cable link
 * emulado. Para jugar en red, cada computadora simula las dos y solo se
 * intercambian los controles; el resultado es idéntico en ambas.
 */
void tetris_pair_power_on(const u8 *rom);
void tetris_pair_run_frame(u8 pad0, u8 pad1);

/* Elige qué consola del par queda como "actual" (para leer su framebuffer o
 * generar su audio con apu_render). */
void tetris_pair_select(int which);

/* Suma de comprobación de la RAM de ambas consolas */
u32 tetris_pair_checksum(void);

/* Para el verificador: se llama al inicio de cada vuelta del MainLoop, antes
 * de ReadJoypad (el mismo punto en que la ROM original pasa por MainLoop, $02C4). */
extern void (*tetris_iteration_hook)(void);

/* Para la prueba diferencial: se llama justo antes de despachar el estado
 * del juego, y tetris_dispatch ejecuta solo ese despacho. */
extern void (*tetris_dispatch_hook)(void);
void tetris_dispatch(void);

/* 1 si el juego quedó colgado igual que el original (p. ej. 2PLAYER sin
 * cable después de pasar por el menú). La pantalla sigue, el juego no. */
int tetris_is_hung(void);

/* Si el juego llegó a código que todavía no se porta, devuelve su nombre. */
const char *tetris_halted_reason(void);

#endif
