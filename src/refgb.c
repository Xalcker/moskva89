#include "refgb.h"

#include <string.h>

#define IO(m, reg) (m)->io[(reg) - 0xFF00]

static u8 stat_mode(RefGB *m)
{
    if (!(IO(m, rLCDC) & LCDCF_ON)) return 0;
    if (IO(m, rLY) >= 144) return 1;
    if (m->line_cycles < 80) return 2;
    if (m->line_cycles < 252) return 3;
    return 0;
}

u8 refgb_read(RefGB *m, u16 a)
{
    if (a < 0x8000) return m->rom[a];
    if (a < 0xA000) return m->vram[a - 0x8000];
    if (a < 0xC000) return 0xFF;
    if (a < 0xE000) return m->wram[a - 0xC000];
    if (a < 0xFE00) return m->wram[a - 0xE000];
    if (a < 0xFEA0) return m->oam[a - 0xFE00];
    if (a < 0xFF00) return 0x00;
    if (a == rIE)   return m->ie;
    if (a >= 0xFF80) return m->hram[a - 0xFF80];

    switch (a) {
    case rP1: {
        u8 sel = IO(m, rP1) & 0x30;
        u8 low = 0x0F;
        if (!(sel & 0x10)) low &= ~(m->pad >> 4);
        if (!(sel & 0x20)) low &= ~(m->pad & 0x0F);
        return 0xC0 | sel | (low & 0x0F);
    }
    case rDIV: {
        u8 v = (u8)(m->div >> 8);
        if (m->div_log_len < REFGB_MAX_DIV_LOG)
            m->div_log[m->div_log_len++] = v;
        return v;
    }
    case rSTAT: {
        u8 coincidence = IO(m, rLY) == IO(m, 0xFF45) ? 0x04 : 0;
        return 0x80 | (IO(m, rSTAT) & 0x78) | coincidence | stat_mode(m);
    }
    case rIF:
        return 0xE0 | IO(m, rIF);
    default:
        return m->io[a - 0xFF00];
    }
}

void refgb_write(RefGB *m, u16 a, u8 v)
{
    if (a < 0x8000) return;
    if (a < 0xA000) { m->vram[a - 0x8000] = v; return; }
    if (a < 0xC000) return;
    if (a < 0xE000) { m->wram[a - 0xC000] = v; return; }
    if (a < 0xFE00) { m->wram[a - 0xE000] = v; return; }
    if (a < 0xFEA0) { m->oam[a - 0xFE00] = v; return; }
    if (a < 0xFF00) return;
    if (a == rIE)   { m->ie = v; return; }
    if (a >= 0xFF80) { m->hram[a - 0xFF80] = v; return; }

    switch (a) {
    case rDIV:
        m->div = 0;
        return;
    case rLY:
        return;
    case rSC:
        IO(m, rSC) = v;
        /* Con reloj interno la transferencia siempre termina (sin cable se
         * reciben $FF); con reloj externo espera al otro Game Boy. */
        if ((v & 0x81) == 0x81)
            m->serial_cycles = 8 * 512;
        return;
    case rLCDC: {
        u8 old = IO(m, rLCDC);
        IO(m, rLCDC) = v;
        if ((old ^ v) & LCDCF_ON) {
            IO(m, rLY) = 0;
            m->line_cycles = 0;
        }
        return;
    }
    case rDMA:
        for (int i = 0; i < 0xA0; i++)
            m->oam[i] = refgb_read(m, (u16)((v << 8) + i));
        IO(m, rDMA) = v;
        return;
    case rIF:
        IO(m, rIF) = v & 0x1F;
        return;
    default:
        m->io[a - 0xFF00] = v;
        return;
    }
}

static u8 bus_read(void *ctx, u16 a) { return refgb_read((RefGB *)ctx, a); }
static void bus_write(void *ctx, u16 a, u8 v) { refgb_write((RefGB *)ctx, a, v); }

static void tick(RefGB *m, int cycles)
{
    /* Timer */
    u16 old_div = m->div;
    m->div = (u16)(m->div + cycles);
    u8 tac = IO(m, 0xFF07);
    if (tac & 0x04) {
        static const u16 bit[4] = { 1 << 9, 1 << 3, 1 << 5, 1 << 7 };
        u16 mask = bit[tac & 3];
        /* Cuenta los flancos de bajada del bit seleccionado */
        u32 ticks = ((u32)old_div + cycles) / (mask * 2) - old_div / (mask * 2);
        while (ticks--) {
            if (++IO(m, 0xFF05) == 0) {
                IO(m, 0xFF05) = IO(m, rTMA);
                IO(m, rIF) |= 0x04;
            }
        }
    }

    /* Serial */
    if (m->serial_cycles > 0) {
        m->serial_cycles -= cycles;
        if (m->serial_cycles <= 0) {
            m->serial_cycles = 0;
            IO(m, rSB) = 0xFF;
            IO(m, rSC) &= 0x7F;
            IO(m, rIF) |= IEF_SERIAL;
        }
    }

    /* Temporización de la PPU */
    if (IO(m, rLCDC) & LCDCF_ON) {
        m->line_cycles += (u32)cycles;
        while (m->line_cycles >= 456) {
            m->line_cycles -= 456;
            u8 ly = (u8)(IO(m, rLY) + 1);
            if (ly == 154) ly = 0;
            IO(m, rLY) = ly;
            if (ly == 144)
                IO(m, rIF) |= IEF_VBLANK;
        }
    }

    m->cycles += (u64)cycles;
}

void refgb_reset(RefGB *m, const u8 *rom)
{
    memset(m, 0, sizeof *m);
    m->rom = rom;

    /* Estado de los registros al terminar la boot ROM del DMG */
    m->cpu.a = 0x01; m->cpu.f = 0xB0;
    m->cpu.b = 0x00; m->cpu.c = 0x13;
    m->cpu.d = 0x00; m->cpu.e = 0xD8;
    m->cpu.h = 0x01; m->cpu.l = 0x4D;
    m->cpu.sp = 0xFFFE;
    m->cpu.pc = 0x0100;
    m->cpu.read = bus_read;
    m->cpu.write = bus_write;
    m->cpu.ctx = m;

    m->div = 0xABCC;
    IO(m, rLCDC) = 0x91;
    IO(m, rBGP) = 0xFC;
    IO(m, rIF) = 0x01;
}

int refgb_step(RefGB *m)
{
    u8 pending = m->ie & IO(m, rIF) & 0x1F;
    int cycles;

    if (pending && m->cpu.halted)
        m->cpu.halted = 0;

    if (pending && m->cpu.ime) {
        int bit = 0;
        while (!(pending & (1 << bit))) bit++;
        IO(m, rIF) &= ~(1 << bit);
        cycles = sm83_interrupt(&m->cpu, (u16)(0x40 + bit * 8));
    } else {
        cycles = sm83_step(&m->cpu);
    }

    tick(m, cycles);
    return cycles;
}

int refgb_run_until(RefGB *m, u16 pc, u64 max_cycles)
{
    u64 limit = m->cycles + max_cycles;
    do {
        refgb_step(m);
        if (m->cycles > limit) return 0;
    } while (m->cpu.pc != pc || m->cpu.halted);
    return 1;
}
