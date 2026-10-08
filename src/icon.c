#include "icon.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ppu.h"
#include "tetris.h"

/* Recorte de la pantalla de título (160 × 144) donde está la cúpula */
#define CROP_X 100
#define CROP_Y 58

/* Paleta verde del DMG */
static const u32 shades[4] = { 0xFF9BBC0F, 0xFF8BAC0F, 0xFF306230, 0xFF0F380F };

void icon_render(const u8 *rom, u32 *argb)
{
    tetris_set_saved_scores(NULL);
    tetris_power_on(rom);
    /* El copyright se puede saltar a partir del cuadro 251 */
    for (int f = 0; f < 330; f++)
        tetris_run_frame(f == 260 ? PADF_START : 0);

    for (int y = 0; y < ICON_SIZE; y++)
        for (int x = 0; x < ICON_SIZE; x++)
            argb[y * ICON_SIZE + x] = shades[framebuffer[(CROP_Y + y) * SCREEN_W + CROP_X + x] & 3];
}

void icon_scale(const u32 *src, int src_size, u32 *dst, int dst_size)
{
    for (int y = 0; y < dst_size; y++) {
        for (int x = 0; x < dst_size; x++) {
            if (dst_size >= src_size) {
                dst[y * dst_size + x] = src[(y * src_size / dst_size) * src_size + x * src_size / dst_size];
                continue;
            }
            /* Promedio del bloque de origen que cae en este pixel */
            int x0 = x * src_size / dst_size, x1 = (x + 1) * src_size / dst_size;
            int y0 = y * src_size / dst_size, y1 = (y + 1) * src_size / dst_size;
            u32 r = 0, g = 0, b = 0, n = 0;
            for (int sy = y0; sy < y1; sy++)
                for (int sx = x0; sx < x1; sx++) {
                    u32 c = src[sy * src_size + sx];
                    r += (c >> 16) & 0xFF;
                    g += (c >> 8) & 0xFF;
                    b += c & 0xFF;
                    n++;
                }
            dst[y * dst_size + x] = 0xFF000000u | (r / n) << 16 | (g / n) << 8 | (b / n);
        }
    }
}

static void put16(FILE *f, unsigned v) { fputc(v & 0xFF, f); fputc((v >> 8) & 0xFF, f); }
static void put32(FILE *f, unsigned v) { put16(f, v & 0xFFFF); put16(f, v >> 16); }

int icon_write_ico(const char *path, const u32 *argb)
{
    static const int sizes[] = { 16, 32, 48, 96, 256 };
    enum { COUNT = sizeof sizes / sizeof sizes[0] };

    FILE *f = fopen(path, "wb");
    if (!f) return -1;

    /* Cada imagen: BITMAPINFOHEADER + pixeles BGRA (de abajo hacia arriba)
     * + máscara AND de 1 bit (toda transparente: se usa el alfa) */
    unsigned bytes[COUNT], offset = 6 + 16 * COUNT;
    for (int i = 0; i < COUNT; i++) {
        int s = sizes[i];
        unsigned mask_row = ((s + 31) / 32) * 4;
        bytes[i] = 40 + (unsigned)(s * s * 4) + mask_row * (unsigned)s;
    }

    put16(f, 0);            /* reservado */
    put16(f, 1);            /* tipo: ícono */
    put16(f, COUNT);
    for (int i = 0; i < COUNT; i++) {
        int s = sizes[i];
        fputc(s >= 256 ? 0 : s, f);
        fputc(s >= 256 ? 0 : s, f);
        fputc(0, f);        /* sin paleta */
        fputc(0, f);
        put16(f, 1);        /* planos */
        put16(f, 32);       /* bits por pixel */
        put32(f, bytes[i]);
        put32(f, offset);
        offset += bytes[i];
    }

    for (int i = 0; i < COUNT; i++) {
        int s = sizes[i];
        u32 *img = malloc((size_t)(s * s) * sizeof *img);
        icon_scale(argb, ICON_SIZE, img, s);

        put32(f, 40);
        put32(f, (unsigned)s);
        put32(f, (unsigned)(s * 2));    /* el alto incluye la máscara */
        put16(f, 1);
        put16(f, 32);
        put32(f, 0);
        put32(f, (unsigned)(s * s * 4));
        put32(f, 0); put32(f, 0); put32(f, 0); put32(f, 0);
        for (int y = s - 1; y >= 0; y--)
            for (int x = 0; x < s; x++)
                put32(f, img[y * s + x]);
        unsigned mask_row = ((s + 31) / 32) * 4;
        for (unsigned k = 0; k < mask_row * (unsigned)s; k++)
            fputc(0, f);
        free(img);
    }
    return fclose(f);
}
