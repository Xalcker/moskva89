/*
 * Prueba diferencial por estado.
 *
 * Mientras se juegan partidas (de uno o dos jugadores, con controles al azar),
 * justo antes de despachar cada estado del juego se toma una copia de las
 * consolas y se ejecuta ese estado dos veces desde la misma copia:
 *   - con el port en C (tetris_dispatch),
 *   - con el código original de la ROM, en el núcleo SM83 y sobre el mismo
 *     bus de memoria (incluido el cable link hacia la otra consola).
 * Luego se compara toda la memoria de ambas consolas. Para cubrir ramas poco
 * frecuentes, a veces se alteran al azar bytes de HRAM relevantes (botones,
 * banderas seriales, bytes recibidos, victorias...) antes de las dos corridas.
 *
 * Uso: moskva89_fuzz [rom.gb] [--seeds N] [--frames N] [--assets DIR]
 * Con --assets, el port usa los assets extraídos y la ROM original se ejecuta
 * desde la ROM.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "assets.h"
#include "link.h"
#include "rom.h"
#include "sm83.h"
#include "tetris.h"

#define SYMBOLS_TABLE
#include "symbols.h"

#define DISPATCH_ADDR 0x02F8    /* MainLoop.dispatch: ldh a, [hGameState]; rst $28 */
#define CALL_SENTINEL 0xFEA0
#define CYCLE_LIMIT   (50 * 70224u)

static GB start_self, start_peer, port_self, port_peer, keep_self, keep_peer;

static unsigned checks[256], failures[256], mutated_checks;
static int total_failures;

/* ---------------------------------------------------------------------- */
/* Azar reproducible                                                       */
/* ---------------------------------------------------------------------- */

static unsigned rng = 1;

static unsigned next_random(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

typedef struct { unsigned state; int remaining; u8 current; } RandomPad;

static u8 random_pad(RandomPad *r)
{
    if (r->remaining-- > 0) return r->current;
    r->remaining = (int)(next_random() % 40);
    unsigned k = next_random() % 10;
    if (k < 5)      r->current = 0;
    else if (k < 9) r->current = (u8)(1u << (next_random() % 8));
    else            r->current = (u8)next_random();
    if ((r->current & 0x0F) == 0x0F) r->current &= ~PADF_A;    /* sin soft reset */
    if ((r->current & (PADF_LEFT | PADF_RIGHT)) == (PADF_LEFT | PADF_RIGHT)) r->current &= ~PADF_LEFT;
    if ((r->current & (PADF_UP | PADF_DOWN)) == (PADF_UP | PADF_DOWN)) r->current &= ~PADF_UP;
    return r->current;
}

/* ---------------------------------------------------------------------- */
/* Fuentes deterministas de DIV y LY para ambas corridas                  */
/* ---------------------------------------------------------------------- */

static u8 div_value, ly_toggle;

static u8 fake_div(void)
{
    div_value = (u8)(div_value * 5 + 17);
    return div_value;
}

/* Alterna entre las líneas que esperan DisableLCD ($91) e Init ($94) */
static u8 fake_ly(void)
{
    ly_toggle ^= 1;
    return ly_toggle ? 0x91 : 0x94;
}

static void prepare_run(u8 seed)
{
    gb.ime = 0;                 /* sin despachar interrupciones en ninguna corrida */
    gb.div_source = fake_div;
    gb.ly_source = fake_ly;
    div_value = seed;
    ly_toggle = 0;
}

/* ---------------------------------------------------------------------- */
/* Mutaciones                                                              */
/* ---------------------------------------------------------------------- */

static void mutate(void)
{
    static const u16 joy[] = { hJoyPressed, hJoyHeld };
    static const struct { u16 addr; u8 values[6]; int n; } table[] = {
        { hSerialInterruptTriggered, { 0, 1 }, 2 },
        { hSerialRx, { 0, 0x77, 0xAA, 0x94, 0x83, 0x60 }, 6 },
        { hSerialTx, { 0, 0x50, 0x60, 0x02 }, 4 },
        { 0xFFD1, { 0, 0x77, 0xAA }, 3 },
        { 0xFFD2, { 0, 1, 3 }, 3 },
        { 0xFFD3, { 0, 0x02, 0x82, 0x84 }, 4 },
        { 0xFFD5, { 0, 1 }, 2 },
        { 0xFFD6, { 0, 1 }, 2 },
        { hOurWins, { 0, 1, 3, 4, 5 }, 5 },
        { hTheirWins, { 0, 2, 4, 5 }, 4 },
        { 0xFFD9, { 0, 4 }, 2 },
        { 0xFFDA, { 0, 3 }, 2 },
        { 0xFFDB, { 0, 1 }, 2 },
        { 0xFFDC, { 0, 1, 2, 4 }, 4 },
        { 0xFFEF, { 0, 1 }, 2 },
        { 0xFFF0, { 0, 1 }, 2 },
        { 0xFFC6, { 0, 5, 6, 7, 9, 0x1D }, 6 },
        { hTimer1, { 0, 0, 1, 20 }, 4 },
        { hTimer2, { 0, 0, 3 }, 3 },
        { hPaused, { 0, 1 }, 2 },
    };

    int n = 1 + (int)(next_random() % 4);
    for (int i = 0; i < n; i++) {
        if (next_random() % 3 == 0) {
            u16 a = joy[next_random() % 2];
            gb.hram[a - 0xFF80] = (u8)(1u << (next_random() % 8));
        } else {
            int k = (int)(next_random() % (sizeof table / sizeof table[0]));
            gb.hram[table[k].addr - 0xFF80] = table[k].values[next_random() % (unsigned)table[k].n];
        }
    }
}

/* ---------------------------------------------------------------------- */
/* Comparación                                                             */
/* ---------------------------------------------------------------------- */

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

static int report(const char *who, u16 addr, u8 port, u8 rom, int printed)
{
    if (printed < 16) {
        char where[64] = "";
        unsigned off;
        const char *name = addr >= 0xC000 ? symbol_for(addr, &off) : NULL;
        if (name && off < 0x100) snprintf(where, sizeof where, "  (%s+$%X)", name, off);
        printf("      %s $%04X: port=$%02X  rom=$%02X%s\n", who, addr, port, rom, where);
    }
    return printed + 1;
}

static int compare_range(const char *who, const u8 *p, const u8 *r, u16 base, u16 len, int printed)
{
    for (u16 i = 0; i < len; i++)
        if (p[i] != r[i]) printed = report(who, (u16)(base + i), p[i], r[i], printed);
    return printed;
}

static int compare(const char *who, const GB *p, const GB *r, int printed)
{
    printed = compare_range(who, p->vram, r->vram, 0x8000, 0x2000, printed);
    printed = compare_range(who, p->wram, r->wram, 0xC000, 0x0F00, printed);  /* sin la pila */
    printed = compare_range(who, p->wram + 0x1000, r->wram + 0x1000, 0xD000, 0x1000, printed);
    printed = compare_range(who, p->oam, r->oam, 0xFE00, 0xA0, printed);
    printed = compare_range(who, p->hram, r->hram, 0xFF80, 0x7F, printed);
    for (u16 i = 0; i < 0x80; i++) {
        if (i == 0x04 || i == 0x0F || i == 0x41 || i == 0x44) continue;    /* DIV IF STAT LY */
        if (p->io[i] != r->io[i]) printed = report(who, (u16)(0xFF00 + i), p->io[i], r->io[i], printed);
    }
    if (p->ie != r->ie) printed = report(who, rIE, p->ie, r->ie, printed);
    if (p->serial_master_pending != r->serial_master_pending)
        printed = report(who, 0x0000, p->serial_master_pending, r->serial_master_pending, printed);
    return printed;
}

/* ---------------------------------------------------------------------- */
/* Gancho: un estado, dos implementaciones                                 */
/* ---------------------------------------------------------------------- */

static u8 bus_read(void *ctx, u16 a) { (void)ctx; return gb_bus_read(a); }
static void bus_write(void *ctx, u16 a, u8 v) { (void)ctx; gb_bus_write(a, v); }

static const u8 *real_rom;

static int mutation_rate;   /* de cada 4 revisiones, cuántas con mutación */
static long current_frame;
static int current_console;

static void on_dispatch(void)
{
    u8 state = gb.hram[hGameState - 0xFF80];
    /* 07 y 19 esperan al cable dentro del estado; ya se cubren de otra forma */
    if (state == 0x07 || state == 0x19) return;

    keep_self = gb;
    if (link_peer) keep_peer = *link_peer;

    int mutated = (int)(next_random() % 4) < mutation_rate;
    if (mutated) mutate();
    u8 div_seed = (u8)next_random();
    start_self = gb;
    if (link_peer) start_peer = *link_peer;

    /* 1) El port */
    prepare_run(div_seed);
    tetris_dispatch();
    int skip = gb.sched.suspended || gb.sched.hung || gb.sched.halted_reason ||
               gb.sched.soft_reset_pending;
    port_self = gb;
    if (link_peer) port_peer = *link_peer;

    /* 2) La ROM, desde la misma copia */
    gb = start_self;
    if (link_peer) *link_peer = start_peer;
    gb.rom = real_rom;              /* el código original viene de la ROM */
    gb.rom_covered = NULL;
    prepare_run(div_seed);
    SM83 cpu = { 0 };
    cpu.sp = 0xCFFD;
    cpu.read = bus_read;
    cpu.write = bus_write;
    cpu.sp -= 2;
    gb_bus_write(cpu.sp, CALL_SENTINEL & 0xFF);
    gb_bus_write((u16)(cpu.sp + 1), CALL_SENTINEL >> 8);
    cpu.pc = DISPATCH_ADDR;
    u32 cycles = 0;
    int timeout = 0;
    while (cpu.pc != CALL_SENTINEL) {
        cycles += (u32)sm83_step(&cpu);
        if (cycles > CYCLE_LIMIT || cpu.halted) { timeout = 1; break; }
    }

    if (!skip) {
        checks[state]++;
        if (mutated) mutated_checks++;
        int printed = 0;
        if (timeout) {
            printf("    la ROM no regresó del estado $%02X\n", state);
            printed = 1;
        }
        printed = compare("consola", &port_self, &gb, printed);
        if (link_peer) printed = compare("la otra", &port_peer, link_peer, printed);
        if (printed) {
            failures[state]++;
            total_failures++;
            printf("  DIFERENCIA en el estado $%02X (cuadro %ld, consola %d%s): %d bytes\n",
                   state, current_frame, current_console + 1,
                   mutated ? ", con mutación" : "", printed);
        }
    }

    /* La partida sigue con el estado original, sin la mutación */
    gb = keep_self;
    if (link_peer) *link_peer = keep_peer;
}

/* ---------------------------------------------------------------------- */
/* Sesiones                                                                */
/* ---------------------------------------------------------------------- */

static void session_single(const u8 *rom, long frames, unsigned seed)
{
    rng = seed * 2654435761u + 7;
    RandomPad pad = { 0, 0, 0 };
    tetris_power_on(rom);
    for (current_frame = 0; current_frame < frames; current_frame++) {
        u8 p = random_pad(&pad);
        if (current_frame == 300 || current_frame == 700) p = PADF_START;
        current_console = 0;
        tetris_run_frame(p);
        if (tetris_halted_reason()) break;
    }
}

static void session_pair(const u8 *rom, long frames, unsigned seed)
{
    rng = seed * 2246822519u + 3;
    RandomPad pads[2] = { { 0, 0, 0 }, { 0, 0, 0 } };
    tetris_pair_power_on(rom);
    for (current_frame = 0; current_frame < frames; current_frame++) {
        u8 p0 = 0, p1 = 0;
        /* Entra al modo 2P y elige música y altura; luego, al azar */
        if (current_frame == 300) p0 = p1 = PADF_START;
        else if (current_frame == 600) p0 = PADF_RIGHT;
        else if (current_frame == 620 || current_frame == 800 || current_frame == 900) p0 = PADF_START;
        else if (current_frame > 950) {
            p0 = random_pad(&pads[0]);
            p1 = random_pad(&pads[1]);
        }
        tetris_pair_run_frame(p0, p1);
        if (tetris_halted_reason()) break;
    }
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    const char *rom_path = "tetris.gb";
    unsigned seeds = 4;
    const char *assets_dir = NULL;
    long frames = 30000;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--seeds") && i + 1 < argc) seeds = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atol(argv[++i]);
        else if (!strcmp(argv[i], "--assets") && i + 1 < argc) assets_dir = argv[++i];
        else rom_path = argv[i];
    }

    real_rom = rom_load(rom_path);
    if (!real_rom) return 2;
    /* El port corre con la ROM o con los assets; la ROM original, siempre con la ROM */
    const u8 *rom = real_rom;
    if (assets_dir) {
        const u8 *covered;
        rom = assets_load(assets_dir, &covered);
        if (!rom) {
            fprintf(stderr, "Assets: %s\n", assets_error());
            return 2;
        }
        tetris_set_rom_coverage(covered);
    }
    tetris_dispatch_hook = on_dispatch;

    for (unsigned s = 1; s <= seeds; s++) {
        mutation_rate = 0;
        session_single(rom, frames, s);
        session_pair(rom, frames, s);
        mutation_rate = 2;
        session_single(rom, frames, s + 1000);
        session_pair(rom, frames, s + 1000);
        printf("semilla %u terminada (%d diferencias hasta ahora)\n", s, total_failures);
    }

    unsigned total = 0;
    printf("\nEstado  revisiones  diferencias\n");
    for (int st = 0; st < 256; st++) {
        if (!checks[st]) continue;
        total += checks[st];
        printf("  $%02X   %9u   %u\n", st, checks[st], failures[st]);
    }
    printf("\n%u revisiones (%u con mutación), %d con diferencias.\n",
           total, mutated_checks, total_failures);
    return total_failures ? 1 : 0;
}
