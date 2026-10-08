#include "gb.h"

#include <stdio.h>
#include <string.h>

#include "apu.h"
#include "link.h"

GB gb;

/*
 * El juego usa DIV (que avanza cada 256 ciclos) como generador aleatorio, así
 * que necesitamos una noción de "cuánto tiempo pasó". Como no ejecutamos
 * instrucciones, cada acceso a memoria cuenta como una instrucción promedio.
 * El modo de verificación contra la ROM inyectará el valor exacto.
 */
#define CYCLES_PER_ACCESS 8

u8 rd(u16 a)
{
    gb.cycles += CYCLES_PER_ACCESS;
    return gb_bus_read(a);
}

void wr(u16 a, u8 v)
{
    gb.cycles += CYCLES_PER_ACCESS;
    gb_bus_write(a, v);
}

/* Con assets, una lectura de algo que no se extrajo es un error del port (o
 * de la tabla de assets): se avisa, sin detener el juego */
static void uncovered_read(u16 a)
{
    static int reported;
    if (reported++ < 8)
        fprintf(stderr, "[assets] lectura de $%04X, que no viene en los assets\n", a);
}

u8 gb_bus_read(u16 a)
{
    if (a < 0x8000) {
        if (gb.rom_covered && !(gb.rom_covered[a >> 3] & (1 << (a & 7))))
            uncovered_read(a);
        return gb.rom[a];
    }
    if (a < 0xA000) return gb.vram[a - 0x8000];
    if (a < 0xC000) return 0xFF;                    /* sin RAM de cartucho */
    if (a < 0xE000) return gb.wram[a - 0xC000];
    if (a < 0xFE00) return gb.wram[a - 0xE000];     /* eco de WRAM */
    if (a < 0xFEA0) return gb.oam[a - 0xFE00];
    if (a < 0xFF00) return 0x00;                    /* zona no usable */
    if (a == rIE)   return gb.ie;
    if (a >= 0xFF80) return gb.hram[a - 0xFF80];

    switch (a) {
    case rP1: {
        u8 sel = gb.io[0] & 0x30;
        u8 low = 0x0F;
        if (!(sel & 0x10)) low &= ~(gb.pad >> 4);   /* cruceta */
        if (!(sel & 0x20)) low &= ~(gb.pad & 0x0F); /* botones */
        return 0xC0 | sel | (low & 0x0F);
    }
    case rDIV:
        if (gb.div_source) return gb.div_source();
        return (u8)(gb.cycles >> 8);
    case rLY:
        if (gb.ly_source) return gb.ly_source();
        /* Solo lo leen las esperas activas, que el port modela por separado */
        return (gb.io[rLCDC - 0xFF00] & LCDCF_ON) ? 0x90 : 0x00;
    default:
        return gb.io[a - 0xFF00];
    }
}

void gb_bus_write(u16 a, u8 v)
{
    if (a >= 0xFF10 && a <= 0xFF3F)
        apu_write(a, v);    /* Los registros de sonido también van al APU */

    if (a < 0x8000) return;     /* escritura a "MBC" inexistente: se ignora */
    if (a < 0xA000) { gb.vram[a - 0x8000] = v; return; }
    if (a < 0xC000) return;
    if (a < 0xE000) { gb.wram[a - 0xC000] = v; return; }
    if (a < 0xFE00) { gb.wram[a - 0xE000] = v; return; }
    if (a < 0xFEA0) { gb.oam[a - 0xFE00] = v; return; }
    if (a < 0xFF00) return;
    if (a == rIE)   { gb.ie = v; gb_check_interrupts(); return; }
    if (a >= 0xFF80) { gb.hram[a - 0xFF80] = v; return; }

    switch (a) {
    case rDIV:
        gb.cycles &= ~0xFFFFu;  /* cualquier escritura reinicia DIV */
        return;
    case rLY:
        return;
    case rDMA: {
        u16 src = (u16)v << 8;
        for (int i = 0; i < 0xA0; i++)
            gb.oam[i] = gb_bus_read((u16)(src + i));
        gb.io[a - 0xFF00] = v;
        return;
    }
    case rIF:
        gb.io[a - 0xFF00] = v & 0x1F;
        gb_check_interrupts();
        return;
    case rSC:
        gb.io[a - 0xFF00] = v;
        link_sc_written();
        return;
    default:
        gb.io[a - 0xFF00] = v;
        return;
    }
}

/* Atiende las interrupciones pendientes, VBlank primero */
void gb_check_interrupts(void)
{
    u8 *iflag = &gb.io[rIF - 0xFF00];
    for (;;) {
        if (!gb.ime) return;
        u8 pending = gb.ie & *iflag;
        void (*handler)(void);
        if (pending & IEF_VBLANK) {
            *iflag &= ~IEF_VBLANK;
            handler = gb.vblank_handler;
        } else if (pending & IEF_SERIAL) {
            *iflag &= ~IEF_SERIAL;
            handler = gb.serial_handler;
        } else {
            return;
        }
        gb.ime = 0;                 /* el CPU deshabilita IME al despachar */
        if (handler) handler();
        gb.ime = 1;                 /* reti */
    }
}
