#ifndef PPU_H
#define PPU_H

#include "gb.h"

/* Cuadro de 160×144; cada byte es un tono 0 (más claro) a 3 (más oscuro). */
#define framebuffer (gb.framebuffer)

void ppu_render_frame(void);
void ppu_render_blank(void);

#endif
