/*
 * Motor de audio (audio.asm, $6480-$6F3E).
 *
 * El driver de sonido no se traduce a C: se ejecuta el código máquina original
 * en un núcleo SM83 cuyo bus es la memoria del propio port. Así la música y los
 * efectos programan los registros NR10-NR52 exactamente como en el cartucho,
 * incluidos sus robos de canal y demás particularidades. El driver no usa
 * interrupciones ni espera por hardware; solo lee DIV para dos efectos.
 *
 * TODO (fase 5): sintetizar los registros NR10-NR52 con un emulador del APU.
 */
#include "audio.h"

#include "sm83.h"
#include "symbols.h"

static u8 bus_read(void *ctx, u16 a)        { (void)ctx; return gb_bus_read(a); }
static void bus_write(void *ctx, u16 a, u8 v) { (void)ctx; gb_bus_write(a, v); }

/* Llama a una rutina de la ROM como lo haría el MainLoop: con la pila en el
 * mismo lugar ($CFFF, que fija Init) y sumando sus ciclos al reloj del port. */
static void call_rom(u16 addr)
{
    SM83 cpu = { 0 };
    cpu.sp = 0xCFFF;
    cpu.read = bus_read;
    cpu.write = bus_write;
    gb.cycles += sm83_call(&cpu, addr);
}

void InitAudio(void)
{
    call_rom(ROM_InitAudio);
}

void UpdateAudio(void)
{
    call_rom(ROM_UpdateAudio);
}
