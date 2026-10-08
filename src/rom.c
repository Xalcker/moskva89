/*
 * Carga y valida la ROM original. El port no incluye ningún dato del juego:
 * tiles, tilemaps, tablas y música se leen de la ROM del usuario.
 */
#include "rom.h"

#include "i18n.h"

#include <stdio.h>
#include <string.h>

/* Tetris (JUE) (V1.1) [!].gb, la versión que reproduce el desensamblado */
static const char EXPECTED_SHA1[] = "74591cc9501af93873f9a5d3eb12da12c0723bbc";

static u8 rom_data[ROM_SIZE];

/* SHA-1 compacto (FIPS 180-1); solo se usa para validar la ROM. */
static u32 rol(u32 x, int n) { return (x << n) | (x >> (32 - n)); }

static void sha1(const u8 *data, size_t len, u8 out[20])
{
    u32 h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    size_t total = ((len + 8) / 64 + 1) * 64;

    for (size_t off = 0; off < total; off += 64) {
        u8 block[64];
        for (int i = 0; i < 64; i++) {
            size_t p = off + i;
            if (p < len)            block[i] = data[p];
            else if (p == len)      block[i] = 0x80;
            else if (p >= total - 8) block[i] = (u8)((((uint64_t)len * 8) >> ((total - 1 - p) * 8)) & 0xFF);
            else                    block[i] = 0;
        }

        u32 w[80];
        for (int i = 0; i < 16; i++)
            w[i] = (u32)block[i * 4] << 24 | (u32)block[i * 4 + 1] << 16 |
                   (u32)block[i * 4 + 2] << 8 | block[i * 4 + 3];
        for (int i = 16; i < 80; i++)
            w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

        u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            u32 f, k;
            if (i < 20)      { f = (b & c) | (~b & d);          k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d;                   k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else             { f = b ^ c ^ d;                   k = 0xCA62C1D6; }
            u32 t = rol(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }

    for (int i = 0; i < 20; i++)
        out[i] = (u8)(h[i / 4] >> (24 - (i % 4) * 8));
}

static char error_text[512];

const char *rom_error(void)
{
    return error_text;
}

const u8 *rom_load_quiet(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(error_text, sizeof error_text, tr(T_ROM_MISSING_FMT), path);
        return NULL;
    }

    size_t n = fread(rom_data, 1, ROM_SIZE, f);
    int extra = fgetc(f) != EOF;
    fclose(f);

    if (n != ROM_SIZE || extra) {
        snprintf(error_text, sizeof error_text, tr(T_ROM_SIZE_FMT), path);
        return NULL;
    }

    u8 digest[20];
    char hex[41];
    sha1(rom_data, ROM_SIZE, digest);
    for (int i = 0; i < 20; i++)
        sprintf(&hex[i * 2], "%02x", digest[i]);

    if (strcmp(hex, EXPECTED_SHA1) != 0) {
        snprintf(error_text, sizeof error_text, tr(T_ROM_SHA1_FMT), EXPECTED_SHA1, hex);
        return NULL;
    }

    return rom_data;
}

const u8 *rom_load(const char *path)
{
    const u8 *rom = rom_load_quiet(path);
    if (!rom)
        fprintf(stderr, "%s\n", error_text);
    return rom;
}
