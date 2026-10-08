/*
 * Assets extraídos de la ROM.
 *
 * La primera vez que se corre con la ROM, se extraen a una carpeta solo los
 * bloques que el port lee: tilesets como imágenes BMP (editables), y tilemaps,
 * tablas, textos, demos y el driver de sonido con su música como archivos
 * binarios, cada uno con el nombre de su etiqueta en el desensamblado. A
 * partir de ahí el juego arma su memoria con esa carpeta y ya no necesita la
 * ROM.
 */
#ifndef ASSETS_H
#define ASSETS_H

#include "gb.h"

/* 1 si la carpeta tiene un juego de assets completo de esta versión */
int assets_present(const char *dir);

/* Extrae los assets de una ROM ya validada. 0 si todo salió bien. */
int assets_extract(const u8 *rom, const char *dir);

/*
 * Arma una imagen de 32 KiB con los assets de `dir`. Las direcciones que no
 * vienen en ningún asset quedan marcadas en `covered` (un bit por byte, puede
 * ser NULL) para detectar lecturas inesperadas. Devuelve NULL si falta algo.
 */
const u8 *assets_load(const char *dir, const u8 **covered);

/* Suma de comprobación del contenido (para que dos jugadores en red usen los
 * mismos datos, aunque alguno haya editado sus assets) */
u32 assets_checksum(void);

/* Descripción del último error */
const char *assets_error(void);

#endif
