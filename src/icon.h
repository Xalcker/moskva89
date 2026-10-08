/*
 * Ícono del programa: la cúpula de la pantalla de título, sacada de los
 * propios datos del juego (no hay arte del juego en el código).
 */
#ifndef ICON_H
#define ICON_H

#include "gb.h"

#define ICON_SIZE 48

/* Corre el juego hasta el título y recorta la cúpula (ARGB, ICON_SIZE²).
 * Deja la consola encendida en ese estado: hay que volver a encenderla. */
void icon_render(const u8 *rom, u32 *argb);

/* Escala con vecino más cercano (para agrandar) o promedio (para achicar) */
void icon_scale(const u32 *src, int src_size, u32 *dst, int dst_size);

/* Escribe un .ico con varios tamaños. 0 si salió bien. */
int icon_write_ico(const char *path, const u32 *argb);

#endif
