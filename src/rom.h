#ifndef ROM_H
#define ROM_H

#include "gb.h"

/* Carga la ROM y verifica su SHA-1. Devuelve NULL (y explica por qué en la
 * consola) si falla. */
const u8 *rom_load(const char *path);

/* Igual, pero sin imprimir: el motivo queda en rom_error() */
const u8 *rom_load_quiet(const char *path);
const char *rom_error(void);

#endif
