/*
 * Renderizador de la PPU del DMG.
 *
 * Tetris no cambia registros a mitad de cuadro (sus interrupciones STAT y de
 * timer son stubs), así que basta con componer el cuadro completo usando el
 * estado de VRAM/OAM/registros al llegar a VBlank. Sí respetamos todas las
 * reglas que afectan lo que se ve: límite de 10 sprites por línea, prioridad
 * por coordenada X, prioridad OBJ-detrás-de-BG, flips, paletas y la ventana
 * con su contador de línea interno.
 */
#include "ppu.h"

#include <string.h>

static u8 io(u16 reg) { return gb.io[reg - 0xFF00]; }

/* Color (0-3, antes de paleta) del pixel (x, y) del tile número `tile`. */
static u8 tile_pixel(u16 tile_addr, int x, int y)
{
    const u8 *row = &gb.vram[tile_addr - 0x8000 + y * 2];
    int bit = 7 - x;
    return (u8)(((row[0] >> bit) & 1) | (((row[1] >> bit) & 1) << 1));
}

static u16 bg_tile_addr(u8 lcdc, u8 index)
{
    if (lcdc & LCDCF_BG8000)
        return (u16)(0x8000 + index * 16);
    return (u16)(0x9000 + (int8_t)index * 16);
}

static u8 apply_palette(u8 pal, u8 color)
{
    return (pal >> (color * 2)) & 3;
}

void ppu_render_frame(void)
{
    u8 lcdc = io(rLCDC);

    if (!(lcdc & LCDCF_ON)) {
        ppu_render_blank();
        return;
    }

    u8 scx = io(rSCX), scy = io(rSCY);
    u8 wx = io(rWX), wy = io(rWY);
    u8 bgp = io(rBGP);
    int sprite_h = (lcdc & LCDCF_OBJ16) ? 16 : 8;
    int window_line = 0;

    for (int ly = 0; ly < SCREEN_H; ly++) {
        u8 bg_color[SCREEN_W];  /* color de BG/ventana antes de paleta */
        u8 *out = &framebuffer[ly * SCREEN_W];

        /* Fondo */
        if (lcdc & LCDCF_BGON) {
            u16 map = (lcdc & LCDCF_BG9C00) ? 0x9C00 : 0x9800;
            u8 y = (u8)(ly + scy);
            for (int x = 0; x < SCREEN_W; x++) {
                u8 px = (u8)(x + scx);
                u8 index = gb.vram[map - 0x8000 + (y / 8) * 32 + px / 8];
                bg_color[x] = tile_pixel(bg_tile_addr(lcdc, index), px % 8, y % 8);
            }
        } else {
            memset(bg_color, 0, sizeof bg_color);
        }

        /* Ventana (en DMG también depende de que el BG esté encendido) */
        if ((lcdc & LCDCF_WINON) && (lcdc & LCDCF_BGON) && ly >= wy && wx <= 166) {
            u16 map = (lcdc & LCDCF_WIN9C00) ? 0x9C00 : 0x9800;
            int start = wx - 7;
            for (int x = start < 0 ? 0 : start; x < SCREEN_W; x++) {
                int px = x - start;
                u8 index = gb.vram[map - 0x8000 + (window_line / 8) * 32 + px / 8];
                bg_color[x] = tile_pixel(bg_tile_addr(lcdc, index), px % 8, window_line % 8);
            }
            window_line++;
        }

        for (int x = 0; x < SCREEN_W; x++)
            out[x] = apply_palette(bgp, bg_color[x]);

        if (!(lcdc & LCDCF_OBJON))
            continue;

        /* Selección de sprites: los primeros 10 en orden de OAM */
        int chosen[10], count = 0;
        for (int i = 0; i < 40 && count < 10; i++) {
            int top = gb.oam[i * 4] - 16;
            if (ly >= top && ly < top + sprite_h)
                chosen[count++] = i;
        }

        /* Prioridad DMG: menor X gana; a igual X, menor índice de OAM.
         * Dibujamos del menos prioritario al más prioritario. */
        for (int a = 1; a < count; a++) {
            int v = chosen[a], b = a - 1;
            while (b >= 0 && gb.oam[chosen[b] * 4 + 1] > gb.oam[v * 4 + 1]) {
                chosen[b + 1] = chosen[b];
                b--;
            }
            chosen[b + 1] = v;
        }

        for (int n = count - 1; n >= 0; n--) {
            const u8 *s = &gb.oam[chosen[n] * 4];
            int top = s[0] - 16, left = s[1] - 8;
            u8 tile = s[2], attr = s[3];
            int row = ly - top;
            if (attr & 0x40) row = sprite_h - 1 - row;
            if (sprite_h == 16) tile &= 0xFE;
            u16 addr = (u16)(0x8000 + tile * 16 + (row >= 8 ? 16 : 0));
            u8 pal = (attr & 0x10) ? io(rOBP1) : io(rOBP0);

            for (int col = 0; col < 8; col++) {
                int x = left + col;
                if (x < 0 || x >= SCREEN_W) continue;
                u8 c = tile_pixel(addr, (attr & 0x20) ? 7 - col : col, row % 8);
                if (c == 0) continue;                       /* transparente */
                if ((attr & 0x80) && bg_color[x] != 0) continue;
                out[x] = apply_palette(pal, c);
            }
        }
    }
}

void ppu_render_blank(void)
{
    memset(framebuffer, 0, sizeof framebuffer);
}
