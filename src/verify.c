/*
 * Verificador: corre la ROM original (en refgb) y el port en paralelo, con los
 * mismos controles, y compara la memoria al inicio de cada vuelta del MainLoop.
 * Los valores de DIV que lee la ROM se inyectan al port en el mismo orden, de
 * modo que el "azar" coincida.
 *
 * Uso:
 *   moskva89_verify [rom.gb] [--frames N] [--seed S] [--mask HEX] [--key CUADRO:MASCARA ...]
 *                 [--poke CUADRO:DIR:VALOR ...]
 *
 * Sin --key, los controles son pseudoaleatorios (reproducibles con --seed).
 * --poke CUADRO:DIR:VALOR escribe un byte en ambas máquinas (para forzar,
 * p. ej., los finales).
 * --mask limita los botones que usa el azar (formato PADF_*) y permite
 * combinarlo con --key, p. ej. para entrar a un menú y luego recorrerlo.
 * Devuelve 0 si no hubo diferencias, 1 si las hubo.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "assets.h"
#include "refgb.h"
#include "rom.h"
#include "tetris.h"

#define SYMBOLS_TABLE
#include "symbols.h"

#define MAX_REPORTED_DIFFS 24

static RefGB ref;
static long iteration;
static long frame;
static int started;
static int diverged;

typedef struct { long frame; unsigned addr, value; int done; } Poke;
static Poke pokes[64];
static int npokes;

static u8 states_seen[256];
static int ref_hung;

static u8 div_queue[REFGB_MAX_DIV_LOG];
static int div_len, div_pos, div_underflow;

static u8 div_from_ref(void)
{
    if (div_pos < div_len) return div_queue[div_pos++];
    div_underflow = 1;
    return 0;
}

/* Nombre de la etiqueta de RAM más cercana por debajo de `addr` */
static const char *symbol_for(u16 addr, unsigned *offset)
{
    const char *best = NULL;
    unsigned best_addr = 0;
    for (size_t i = 0; i < sizeof symbol_table / sizeof symbol_table[0]; i++) {
        unsigned a = symbol_table[i].addr;
        if (a >= 0x8000 && a <= addr && a >= best_addr) {
            best = symbol_table[i].name;
            best_addr = a;
        }
    }
    *offset = addr - best_addr;
    return best;
}

static int diff_count;
static int print_diffs;

static void report_diff(u16 addr, u8 port, u8 rom)
{
    if (diff_count++ >= MAX_REPORTED_DIFFS || !print_diffs) return;
    char where[64] = "";
    if (addr >= 0xC000) {
        unsigned off;
        const char *name = symbol_for(addr, &off);
        if (name && off < 0x100)
            snprintf(where, sizeof where, "  (%s+$%X)", name, off);
    }
    printf("    $%04X: port=$%02X  rom=$%02X%s\n", addr, port, rom, where);
}

static void compare_range(const u8 *port, const u8 *rom, u16 base, u16 len)
{
    for (u16 i = 0; i < len; i++)
        if (port[i] != rom[i])
            report_diff((u16)(base + i), port[i], rom[i]);
}

static int compare_state(void)
{
    diff_count = 0;

    compare_range(gb.vram, ref.vram, 0x8000, 0x2000);
    /* $CF00-$CFFF es la pila; el port no tiene una igual */
    compare_range(gb.wram, ref.wram, 0xC000, 0x0F00);
    compare_range(gb.wram + 0x1000, ref.wram + 0x1000, 0xD000, 0x1000);
    compare_range(gb.oam, ref.oam, 0xFE00, 0xA0);
    compare_range(gb.hram, ref.hram, 0xFF80, 0x7F);

    static const u16 io_regs[] = {
        rP1, rSB, rSC, rTMA, rLCDC, rSCY, rSCX, rBGP, rOBP0, rOBP1, rWY, rWX,
    };
    for (size_t i = 0; i < sizeof io_regs / sizeof io_regs[0]; i++) {
        u16 r = io_regs[i];
        if (gb.io[r - 0xFF00] != ref.io[r - 0xFF00])
            report_diff(r, gb.io[r - 0xFF00], ref.io[r - 0xFF00]);
    }
    /* Registros de sonido y wave RAM */
    compare_range(gb.io + 0x10, ref.io + 0x10, 0xFF10, 0x17);
    compare_range(gb.io + 0x30, ref.io + 0x30, 0xFF30, 0x10);
    if (gb.ie != ref.ie) report_diff(rIE, gb.ie, ref.ie);

    if (print_diffs && diff_count > MAX_REPORTED_DIFFS)
        printf("    ... y %d diferencias más\n", diff_count - MAX_REPORTED_DIFFS);
    return diff_count;
}

static void fail(const char *what)
{
    diverged = 1;
    printf("\nDIVERGENCIA en la iteración %ld (cuadro %ld), hGameState=$%02X (ROM: $%02X)\n  %s\n",
           iteration, frame, HR(hGameState), ref.hram[hGameState - 0xFF80], what);
}

static void on_iteration(void)
{
    if (diverged) return;

    if (!started) {
        started = 1;
        if (!refgb_run_until(&ref, ROM_MainLoop, 10 * CYCLES_PER_FRAME)) {
            fail("la ROM no llegó al MainLoop tras el encendido");
            return;
        }
    } else if (div_underflow || div_pos != div_len) {
        char msg[96];
        snprintf(msg, sizeof msg, "lecturas de DIV en la vuelta anterior: port=%d%s, ROM=%d",
                 div_pos, div_underflow ? "+" : "", div_len);
        fail(msg);
        return;
    }

    if (compare_state()) {
        fail("la memoria difiere:");
        print_diffs = 1;
        compare_state();
        return;
    }

    /* Mismo byte en ambas máquinas, en el único instante en que las dos están
     * en el mismo punto (el inicio de la vuelta) */
    for (int p = 0; p < npokes; p++)
        if (!pokes[p].done && pokes[p].frame <= frame) {
            pokes[p].done = 1;
            gb_bus_write((u16)pokes[p].addr, (u8)pokes[p].value);
            refgb_write(&ref, (u16)pokes[p].addr, (u8)pokes[p].value);
        }

    /* La ROM ejecuta la vuelta que el port está por ejecutar, con los mismos
     * botones; sus lecturas de DIV quedan listas para el port. */
    ref.pad = gb.pad;
    ref.div_log_len = 0;
    if (!refgb_run_until(&ref, ROM_MainLoop, 10 * CYCLES_PER_FRAME)) {
        /* La ROM se colgó; el port debe colgarse en esta misma vuelta */
        ref_hung = 1;
        div_len = div_pos = 0;
        return;
    }
    memcpy(div_queue, ref.div_log, (size_t)ref.div_log_len);
    div_len = ref.div_log_len;
    div_pos = 0;
    div_underflow = 0;

    states_seen[HR(hGameState)] = 1;
    iteration++;
}

/* Controles pseudoaleatorios: segmentos de 1 a 40 cuadros con una combinación fija */
static u32 rng_state;

static u32 next_random(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static u8 random_pad(void)
{
    static int remaining;
    static u8 current;
    if (remaining-- > 0) return current;

    remaining = (int)(next_random() % 40);
    u32 r = next_random() % 10;
    if (r < 5)      current = 0;
    else if (r < 9) current = (u8)(1u << (next_random() % 8));
    else            current = (u8)next_random();
    if ((current & 0x0F) == 0x0F) current &= ~PADF_A;   /* sin soft reset */
    if ((current & (PADF_LEFT | PADF_RIGHT)) == (PADF_LEFT | PADF_RIGHT)) current &= ~PADF_LEFT;
    if ((current & (PADF_UP | PADF_DOWN)) == (PADF_UP | PADF_DOWN)) current &= ~PADF_UP;
    return current;
}

typedef struct { long frame; unsigned mask; } KeyEvent;

int main(int argc, char **argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);    /* Los mensajes llevan acentos */
#endif
    const char *rom_path = "tetris.gb";
    const char *assets_dir = NULL;
    long frames = 20000;
    u32 seed = 1;
    int mask = -1;
    KeyEvent keys[256];
    int nkeys = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc)
            frames = strtol(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--assets") && i + 1 < argc)
            assets_dir = argv[++i];
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc)
            seed = (u32)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--mask") && i + 1 < argc)
            mask = (int)strtol(argv[++i], NULL, 16);
        else if (!strcmp(argv[i], "--key") && i + 1 < argc && nkeys < 256) {
            if (sscanf(argv[++i], "%ld:%x", &keys[nkeys].frame, &keys[nkeys].mask) == 2)
                nkeys++;
        } else if (!strcmp(argv[i], "--poke") && i + 1 < argc && npokes < 64) {
            if (sscanf(argv[++i], "%ld:%x:%x", &pokes[npokes].frame, &pokes[npokes].addr,
                       &pokes[npokes].value) == 3)
                npokes++;
        } else
            rom_path = argv[i];
    }

    const u8 *rom = rom_load(rom_path);
    if (!rom) return 2;

    rng_state = seed ? seed : 1;
    /* La referencia siempre corre la ROM; el port, la ROM o los assets */
    const u8 *port_rom = rom;
    if (assets_dir) {
        const u8 *covered;
        port_rom = assets_load(assets_dir, &covered);
        if (!port_rom) {
            fprintf(stderr, "Assets: %s\n", assets_error());
            return 2;
        }
        tetris_set_rom_coverage(covered);
    }
    refgb_reset(&ref, rom);
    tetris_power_on(port_rom);
    gb.div_source = div_from_ref;
    tetris_iteration_hook = on_iteration;

    for (frame = 0; frame < frames && !diverged; frame++) {
        u8 pad = 0;
        for (int k = 0; k < nkeys; k++)
            if (keys[k].frame == frame) pad |= (u8)keys[k].mask;
        if (!nkeys || mask >= 0)
            pad |= random_pad() & (u8)(mask >= 0 ? mask : 0xFF);
        tetris_run_frame(pad);
        if (tetris_halted_reason()) break;
        if (ref_hung || tetris_is_hung()) {
            if (ref_hung && tetris_is_hung()) {
                printf("La ROM y el port se cuelgan en la misma vuelta (hGameState=$%02X), "
                       "como en el hardware.\n", HR(hGameState));
                break;
            }
            fail(ref_hung ? "la ROM se colgó y el port no" : "el port se colgó y la ROM no");
            break;
        }
    }

    if (diverged) return 1;

    printf("OK: %ld iteraciones del MainLoop idénticas a la ROM (%ld cuadros).\n", iteration, frame);
    printf("Estados visitados:");
    for (int s = 0; s < 256; s++)
        if (states_seen[s]) printf(" %02X", s);
    printf("\n");
    if (tetris_halted_reason())
        printf("El port se detuvo en código sin portar: %s (hGameState=$%02X)\n",
               tetris_halted_reason(), HR(hGameState));
    return 0;
}
