#include "assets.h"

#include "i18n.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define make_dir(p) mkdir(p, 0755)
#endif

#define ASSETS_VERSION 1

typedef enum { BIN, TILES_2BPP, TILES_1BPP } Kind;

typedef struct {
    const char *file;   /* ruta dentro de la carpeta de assets */
    u16 addr;
    u16 size;
    Kind kind;
} Block;

/*
 * Todo lo que el port lee de la ROM. Las direcciones y nombres vienen del
 * desensamblado (src/symbols.h). Si el port llega a leer algo que no está
 * aquí, el guardia de gb.c lo reporta.
 */
static const Block blocks[] = {
    /* El driver de sonido lee $0000-$0001 (el "jp Init" del inicio de la
     * ROM) al seguir el puntero nulo de un canal sin música, y guarda esos
     * bytes en su RAM */
    { "audio/null_pointer.bin",                     0x0000, 0x0002, BIN },

    /* Datos sueltos entre el código */
    { "data/MarioLuigiFaceObjects.bin",             0x0705, 0x0020, BIN },
    { "data/MarioStartHeightCursorCoordinates.bin", 0x07F6, 0x000C, BIN },
    { "data/LuigiStartHeightCursorCoordinates.bin", 0x0802, 0x000C, BIN },
    { "data/LuigiFaceObjects.bin",                  0x08C4, 0x0010, BIN },
    { "data/MarioFaceObjects.bin",                  0x08D4, 0x0010, BIN },
    { "data/PushStartObjects.bin",                  0x0F3C, 0x0024, BIN },
    { "data/DeuceText.bin",                         0x10ED, 0x0006, BIN },
    { "data/MarioWinsText.bin",                     0x10F3, 0x000B, BIN },
    { "data/LuigiWinsText.bin",                     0x10FE, 0x000B, BIN },
    { "data/AdvantageText.bin",                     0x1109, 0x0009, BIN },
    { "data/CongratulationsText.bin",               0x12F5, 0x0010, BIN },
    { "data/LeftTowerLeftSideTilemap.bin",          0x141B, 0x0007, BIN },
    { "data/LeftTowerRightSideTilemap.bin",         0x1422, 0x0007, BIN },
    { "data/RightTowerLeftSideTilemap.bin",         0x1429, 0x0007, BIN },
    { "data/RightTowerRightSideTilemap.bin",        0x1430, 0x0007, BIN },
    { "data/MusicTypeSpriteCoordinates.bin",        0x14A8, 0x0008, BIN },
    { "data/TypeALevelCursorCoordinates.bin",       0x1615, 0x0014, BIN },
    { "data/TypeBLevelCursorCoordinates.bin",       0x16D2, 0x0014, BIN },
    { "data/TypeBHeightCursorCoordinates.bin",      0x1741, 0x000D, BIN },
    { "data/FramesPerDropTable.bin",                0x1B06, 0x0015, BIN },
    { "data/TypeBDemoGarbage.bin",                  0x1B40, 0x0028, BIN },
    { "data/PauseText.bin",                         0x1CDD, 0x0005, BIN },
    { "data/ActivePieceSprite.bin",                 0x26BF, 0x0008, BIN },
    { "data/PreviewPieceSprite.bin",                0x26C7, 0x0008, BIN },
    { "data/MenuCursorSprites.bin",                 0x26CF, 0x001E, BIN },   /* Data_26CF/DB/E1 */
    { "data/MultiplayerCursorSprites.bin",          0x26ED, 0x000C, BIN },   /* Data_26ED */
    { "data/MarioVictorySprites.bin",               0x26F9, 0x0012, BIN },
    { "data/LuigiVictorySprites.bin",               0x270B, 0x0012, BIN },
    { "data/MarioDefeatSprites.bin",                0x271D, 0x000C, BIN },
    { "data/LuigiDefeatSprites.bin",                0x2729, 0x000C, BIN },
    { "data/DancerSprites.bin",                     0x2735, 0x003C, BIN },
    { "data/BuranLaunchSprites.bin",                0x2771, 0x0012, BIN },
    { "data/RocketLaunchSprites.bin",               0x2783, 0x0012, BIN },
    { "data/PauseMessageTilemap.bin",               0x2839, 0x0050, BIN },
    { "data/ScoreboardTilemap.bin",                 0x2889, 0x00B5, BIN },
    { "data/GameOverText.bin",                      0x293E, 0x0038, BIN },   /* Data_293E */
    { "data/PleaseTryAgainText.bin",                0x2976, 0x0030, BIN },   /* Data_2976 */
    { "data/DMARoutine.bin",                        0x2A7F, 0x000C, BIN },   /* se copia con 2 bytes de más */

    /* Sprites */
    { "data/SpriteList.bin",                        0x2B64, 0x00BC, BIN },
    { "data/Sprites.bin",                           0x2C20, 0x0589, BIN },
    { "data/Matrix.bin",                            0x31A9, 0x0096, BIN },

    /* Gráficos y pantallas */
    { "gfx/gameplay.bmp",                           0x323F, 197 * 16, TILES_2BPP },
    { "tilemaps/TypeAGameplay.bin",                 0x3E8F, 0x0168, BIN },
    { "tilemaps/TypeBGameplay.bin",                 0x3FF7, 0x0168, BIN },
    { "gfx/font.bmp",                               0x415F, 39 * 8, TILES_1BPP },
    { "gfx/copyright_title.bmp",                    0x4297, 119 * 16, TILES_2BPP },
    { "tilemaps/CopyrightScreen.bin",               0x4A07, 0x0168, BIN },
    { "tilemaps/TitleScreen.bin",                   0x4B6F, 0x0168, BIN },
    { "tilemaps/ConfigScreen.bin",                  0x4CD7, 0x0168, BIN },
    { "tilemaps/TypeADifficulty.bin",               0x4E3F, 0x0168, BIN },
    { "tilemaps/TypeBDifficulty.bin",               0x4FA7, 0x0168, BIN },
    { "tilemaps/Dancers.bin",                       0x510F, 0x00B5, BIN },
    { "tilemaps/BuranBackdrop.bin",                 0x51C4, 0x0050, BIN },
    { "tilemaps/MultiplayerDifficulty.bin",         0x5214, 0x0168, BIN },
    { "tilemaps/MultiplayerGameplay.bin",           0x537C, 0x0168, BIN },
    { "tilemaps/MultiplayerVictoryTop.bin",         0x54E4, 0x0050, BIN },
    { "tilemaps/MultiplayerVictoryBottom.bin",      0x5534, 0x0078, BIN },
    { "gfx/multiplayer_buran.bmp",                  0x55AC, 207 * 16, TILES_2BPP },
    { "data/Padding_629C.bin",                      0x629C, 0x0014, BIN },

    /* Demos */
    { "demo/TypeADemoData.bin",                     0x62B0, 0x0100, BIN },
    { "demo/TypeBDemoData.bin",                     0x63B0, 0x00A0, BIN },
    { "demo/DemoPieceList.bin",                     0x6450, 0x0030, BIN },

    /* Sonido: el driver original (se ejecuta en el núcleo SM83) y la música */
    { "audio/driver.bin",                           0x6480, 0x0ABF, BIN },
    { "audio/music.bin",                            0x6F3F, 0x10B1, BIN },
    { "audio/entry_points.bin",                     0x7FF0, 0x0010, BIN },
};

#define NUM_BLOCKS (int)(sizeof blocks / sizeof blocks[0])

static char error_text[1200];
static u8 image[ROM_SIZE];
static u8 covered[ROM_SIZE / 8];
static u32 checksum;

const char *assets_error(void)
{
    return error_text;
}

u32 assets_checksum(void)
{
    return checksum;
}

static void path_join(char *out, size_t n, const char *dir, const char *file)
{
    snprintf(out, n, "%s/%s", dir, file);
}

/* Crea las carpetas que lleva la ruta (sin el archivo final) */
static void make_parents(const char *path)
{
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char c = *p;
            *p = 0;
            make_dir(tmp);
            *p = c;
        }
    }
}

/* ---------------------------------------------------------------------- */
/* BMP: se escribe indexado de 8 bits con los 4 tonos del Game Boy; se     */
/* leen también BMP de 24 y 32 bits, por si un editor los guarda así.      */
/* ---------------------------------------------------------------------- */

#define TILES_PER_ROW 16

static const u8 shades[4] = { 0xFF, 0xAA, 0x55, 0x00 };   /* índice 0 = blanco */

static void put16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void put32(u8 *p, u32 v) { put16(p, v & 0xFFFF); put16(p + 2, v >> 16); }
static u32 get16(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8; }
static u32 get32(const u8 *p) { return get16(p) | get16(p + 2) << 16; }

static int write_bmp(const char *path, const u8 *pixels, int w, int h)
{
    int stride = (w + 3) & ~3;
    u32 data = (u32)(stride * h);
    u32 offset = 14 + 40 + 4 * 4;
    u8 header[14 + 40 + 16] = { 0 };

    header[0] = 'B';
    header[1] = 'M';
    put32(header + 2, offset + data);
    put32(header + 10, offset);
    put32(header + 14, 40);
    put32(header + 18, (u32)w);
    put32(header + 22, (u32)h);             /* positivo: filas de abajo hacia arriba */
    put16(header + 26, 1);
    put16(header + 28, 8);
    put32(header + 34, data);
    put32(header + 46, 4);                  /* colores en la paleta */
    for (int i = 0; i < 4; i++) {
        u8 *c = header + 54 + i * 4;
        c[0] = c[1] = c[2] = shades[i];
    }

    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fwrite(header, 1, sizeof header, f);
    u8 row[1024] = { 0 };
    for (int y = h - 1; y >= 0; y--) {
        memcpy(row, pixels + y * w, (size_t)w);
        fwrite(row, 1, (size_t)stride, f);
    }
    return fclose(f);
}

/* Tono más cercano (0-3) a un color, por su luminancia */
static u8 shade_of(u8 r, u8 g, u8 b)
{
    int lum = (r * 299 + g * 587 + b * 114) / 1000;
    int v = (255 - lum + 42) / 85;
    return (u8)(v > 3 ? 3 : v);
}

/* Lee un BMP a un arreglo de tonos 0-3 de w × h */
static u8 *read_bmp(const char *path, int *w, int *h)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(error_text, sizeof error_text, tr(T_AS_MISSING_FMT), path);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *file = malloc((size_t)size);
    if (!file || fread(file, 1, (size_t)size, f) != (size_t)size || size < 54 ||
        file[0] != 'B' || file[1] != 'M') {
        fclose(f);
        free(file);
        snprintf(error_text, sizeof error_text, tr(T_AS_BMP_FMT), path);
        return NULL;
    }
    fclose(f);

    u32 offset = get32(file + 10);
    u32 header = get32(file + 14);
    int32_t height32 = (int32_t)get32(file + 22);
    int width = (int)get32(file + 18);
    int bpp = (int)get16(file + 28);
    u32 compression = get32(file + 30);
    int top_down = height32 < 0;
    /* -INT32_MIN no cabe en int; ese valor no es una altura válida */
    if (height32 == -2147483647 - 1) height32 = 0;
    int height = top_down ? -height32 : height32;

    /* El encabezado DIB debe caber en el archivo y llegar hasta el campo de
     * colores (offset 46), o la paleta se leería fuera del búfer. */
    if (compression != 0 || (bpp != 8 && bpp != 24 && bpp != 32) ||
        width <= 0 || height <= 0 || header < 40 || (long long)header > size - 14) {
        free(file);
        snprintf(error_text, sizeof error_text,
                 tr(T_AS_BMP_KIND_FMT), path);
        return NULL;
    }

    /* Calculado en 64 bits: width * bpp puede desbordar un int */
    long long stride64 = (((long long)width * bpp + 31) / 32) * 4;
    long long pixels64 = (long long)width * height;
    if (stride64 > size || height > size / stride64 ||
        (long long)offset + stride64 * height > size || pixels64 > 0x7fffffffLL) {
        free(file);
        snprintf(error_text, sizeof error_text, tr(T_AS_BMP_SHORT_FMT), path);
        return NULL;
    }
    int stride = (int)stride64;

    u8 lut[256];
    if (bpp == 8) {
        u32 colors = get32(file + 46);
        if (!colors || colors > 256) colors = 256;
        if ((long long)14 + header + (long long)colors * 4 > size) {
            free(file);
            snprintf(error_text, sizeof error_text, tr(T_AS_BMP_SHORT_FMT), path);
            return NULL;
        }
        const u8 *pal = file + 14 + header;
        for (u32 i = 0; i < 256; i++)
            lut[i] = i < colors ? shade_of(pal[i * 4 + 2], pal[i * 4 + 1], pal[i * 4]) : 0;
    }

    u8 *out = malloc((size_t)pixels64);
    for (int y = 0; y < height; y++) {
        const u8 *row = file + offset + (size_t)stride * (size_t)(top_down ? y : height - 1 - y);
        for (int x = 0; x < width; x++) {
            u8 v;
            if (bpp == 8) v = lut[row[x]];
            else {
                const u8 *px = row + x * (bpp / 8);
                v = shade_of(px[2], px[1], px[0]);
            }
            out[y * width + x] = v;
        }
    }
    free(file);
    *w = width;
    *h = height;
    return out;
}

/* ---------------------------------------------------------------------- */
/* Tiles <-> imagen                                                        */
/* ---------------------------------------------------------------------- */

static int tile_bytes(Kind k) { return k == TILES_1BPP ? 8 : 16; }

static void tiles_to_pixels(const u8 *data, int count, Kind kind, u8 *pixels, int w)
{
    for (int t = 0; t < count; t++) {
        int tx = (t % TILES_PER_ROW) * 8, ty = (t / TILES_PER_ROW) * 8;
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x++) {
                int bit = 7 - x;
                u8 v;
                if (kind == TILES_1BPP) {
                    v = ((data[t * 8 + y] >> bit) & 1) ? 3 : 0;
                } else {
                    const u8 *row = data + t * 16 + y * 2;
                    v = (u8)(((row[0] >> bit) & 1) | (((row[1] >> bit) & 1) << 1));
                }
                pixels[(ty + y) * w + tx + x] = v;
            }
        }
    }
}

static void pixels_to_tiles(const u8 *pixels, int w, int count, Kind kind, u8 *data)
{
    for (int t = 0; t < count; t++) {
        int tx = (t % TILES_PER_ROW) * 8, ty = (t / TILES_PER_ROW) * 8;
        for (int y = 0; y < 8; y++) {
            u8 lo = 0, hi = 0;
            for (int x = 0; x < 8; x++) {
                u8 v = pixels[(ty + y) * w + tx + x];
                if (kind == TILES_1BPP) v = v >= 2 ? 1 : 0;
                lo |= (u8)((v & 1) << (7 - x));
                hi |= (u8)(((v >> 1) & 1) << (7 - x));
            }
            if (kind == TILES_1BPP) {
                data[t * 8 + y] = lo;
            } else {
                data[t * 16 + y * 2] = lo;
                data[t * 16 + y * 2 + 1] = hi;
            }
        }
    }
}

/* ---------------------------------------------------------------------- */
/* Extracción y carga                                                      */
/* ---------------------------------------------------------------------- */

int assets_present(const char *dir)
{
    char path[1024];
    path_join(path, sizeof path, dir, "manifest.txt");
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int version = 0;
    int ok = fscanf(f, "tetris-assets %d", &version) == 1 && version == ASSETS_VERSION;
    fclose(f);
    return ok;
}

int assets_extract(const u8 *rom, const char *dir)
{
    char path[1024];
    make_dir(dir);

    for (int i = 0; i < NUM_BLOCKS; i++) {
        const Block *b = &blocks[i];
        path_join(path, sizeof path, dir, b->file);
        make_parents(path);

        if (b->kind == BIN) {
            FILE *f = fopen(path, "wb");
            if (!f || fwrite(rom + b->addr, 1, b->size, f) != b->size) {
                if (f) fclose(f);
                snprintf(error_text, sizeof error_text, tr(T_AS_WRITE_FMT), path);
                return -1;
            }
            fclose(f);
        } else {
            int count = b->size / tile_bytes(b->kind);
            int w = TILES_PER_ROW * 8, h = (count + TILES_PER_ROW - 1) / TILES_PER_ROW * 8;
            u8 *pixels = calloc((size_t)(w * h), 1);
            tiles_to_pixels(rom + b->addr, count, b->kind, pixels, w);
            int r = write_bmp(path, pixels, w, h);
            free(pixels);
            if (r != 0) {
                snprintf(error_text, sizeof error_text, tr(T_AS_WRITE_FMT), path);
                return -1;
            }
        }
    }

    /* El manifiesto va al final: si se interrumpe, la carpeta no cuenta */
    path_join(path, sizeof path, dir, "manifest.txt");
    FILE *f = fopen(path, "w");
    if (!f) {
        snprintf(error_text, sizeof error_text, tr(T_AS_WRITE_FMT), path);
        return -1;
    }
    fprintf(f, "tetris-assets %d\n", ASSETS_VERSION);
    fprintf(f, "# Extraído de Tetris (JUE) (V1.1). Los BMP se pueden editar con 4 tonos de gris.\n");
    fprintf(f, "# archivo  dirección  tamaño\n");
    for (int i = 0; i < NUM_BLOCKS; i++)
        fprintf(f, "%s $%04X %u\n", blocks[i].file, blocks[i].addr, blocks[i].size);
    fclose(f);
    return 0;
}

const u8 *assets_load(const char *dir, const u8 **covered_out)
{
    char path[1024];
    if (!assets_present(dir)) {
        snprintf(error_text, sizeof error_text, tr(T_AS_NONE_FMT), dir);
        return NULL;
    }

    memset(image, 0xFF, sizeof image);
    memset(covered, 0, sizeof covered);

    for (int i = 0; i < NUM_BLOCKS; i++) {
        const Block *b = &blocks[i];
        path_join(path, sizeof path, dir, b->file);

        if (b->kind == BIN) {
            FILE *f = fopen(path, "rb");
            if (!f) {
                snprintf(error_text, sizeof error_text, tr(T_AS_MISSING_FMT), path);
                return NULL;
            }
            size_t n = fread(image + b->addr, 1, b->size, f);
            fclose(f);
            if (n != b->size) {
                snprintf(error_text, sizeof error_text, tr(T_AS_SIZE_FMT), path, b->size);
                return NULL;
            }
        } else {
            int w, h;
            u8 *pixels = read_bmp(path, &w, &h);
            if (!pixels) return NULL;
            int count = b->size / tile_bytes(b->kind);
            int rows = (count + TILES_PER_ROW - 1) / TILES_PER_ROW;
            if (w < TILES_PER_ROW * 8 || h < rows * 8) {
                free(pixels);
                snprintf(error_text, sizeof error_text, tr(T_AS_BMP_DIM_FMT),
                         path, TILES_PER_ROW * 8, rows * 8);
                return NULL;
            }
            pixels_to_tiles(pixels, w, count, b->kind, image + b->addr);
            free(pixels);
        }

        for (u32 a = b->addr; a < (u32)b->addr + b->size; a++)
            covered[a >> 3] |= (u8)(1 << (a & 7));
    }

    checksum = 2166136261u;
    for (int i = 0; i < ROM_SIZE; i++)
        checksum = (checksum ^ image[i]) * 16777619u;

    if (covered_out) *covered_out = covered;
    return image;
}
