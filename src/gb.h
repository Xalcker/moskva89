/*
 * Modelo mínimo del hardware de Game Boy (DMG) que necesita el port.
 *
 * El juego portado no ejecuta instrucciones SM83: es C. Pero sigue leyendo y
 * escribiendo en el mismo mapa de memoria que el original (VRAM, WRAM, OAM,
 * registros de I/O y HRAM), con las mismas direcciones. Eso permite:
 *   - leer los datos (tiles, tilemaps, tablas, música) directo de la ROM;
 *   - conservar los "bugs" del original (copias de más, desbordes de 8 bits);
 *   - comparar la RAM byte por byte contra la ROM corriendo en un emulador.
 */
#ifndef GB_H
#define GB_H

#include <stdint.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

#define ROM_SIZE 0x8000

/* Ciclos de CPU por cuadro: 154 líneas × 456 ciclos. 4194304 / 70224 = 59.7275 Hz */
#define CYCLES_PER_FRAME 70224
#define FRAME_RATE       (4194304.0 / CYCLES_PER_FRAME)

#define SCREEN_W 160
#define SCREEN_H 144

/* Registros de I/O (igual que hardware.inc) */
#define rP1   0xFF00
#define rSB   0xFF01
#define rSC   0xFF02
#define rDIV  0xFF04
#define rTMA  0xFF06
#define rIF   0xFF0F
#define rNR50 0xFF24
#define rNR51 0xFF25
#define rNR52 0xFF26
#define rLCDC 0xFF40
#define rSTAT 0xFF41
#define rSCY  0xFF42
#define rSCX  0xFF43
#define rLY   0xFF44
#define rDMA  0xFF46
#define rBGP  0xFF47
#define rOBP0 0xFF48
#define rOBP1 0xFF49
#define rWY   0xFF4A
#define rWX   0xFF4B
#define rIE   0xFFFF

#define LCDCF_ON    0x80
#define LCDCF_WIN9C00 0x40
#define LCDCF_WINON 0x20
#define LCDCF_BG8000 0x10
#define LCDCF_BG9C00 0x08
#define LCDCF_OBJ16 0x04
#define LCDCF_OBJON 0x02
#define LCDCF_BGON  0x01

#define IEF_SERIAL 0x08
#define IEF_VBLANK 0x01

#define PADF_DOWN   0x80
#define PADF_UP     0x40
#define PADF_LEFT   0x20
#define PADF_RIGHT  0x10
#define PADF_START  0x08
#define PADF_SELECT 0x04
#define PADF_B      0x02
#define PADF_A      0x01

#define P1F_GET_DPAD 0x20
#define P1F_GET_BTN  0x10
#define P1F_GET_NONE 0x30

/* Estado de un canal del APU (apu.c) */
typedef struct {
    int on;             /* canal activo (bit de NR52) */
    int dac;            /* DAC encendido */
    int length;         /* contador de duración */
    int length_enable;
    int timer;          /* ciclos hasta el siguiente paso de la forma de onda */
    int freq;           /* 11 bits, NRx3/NRx4 */

    /* Envolvente */
    int volume, env_period, env_timer, env_up;

    /* Pulso */
    int duty, step;

    /* Sweep (solo canal 1) */
    int sweep_period, sweep_negate, sweep_shift, sweep_timer, sweep_enabled, shadow_freq;

    /* Onda */
    int position;
    int volume_code;

    /* Ruido */
    u16 lfsr;
    int clock_shift, width7, divisor;
} ApuChannel;

typedef struct {
    u8 regs[0x30];      /* $FF10-$FF3F */
    int power;
    ApuChannel ch[4];
    int seq_timer, seq_step;
    double sample_acc;  /* ciclos acumulados hacia la siguiente muestra */
    double sum[4];      /* salida de cada canal integrada en el intervalo */
    double sum_cycles;
    float hp_l, hp_r;   /* capacitor del filtro pasa-altos */
} ApuState;

/* Planificación de cuadros del port (tetris.c) */
typedef struct {
    int powered_on;
    int waiting_for_vblank;     /* MainLoop está en su bucle .wait */
    int frame_consumed;         /* una espera activa ya gastó el cuadro actual */
    int hung;                   /* el original se quedaría colgado aquí */
    int soft_reset_pending;
    int suspended;              /* vuelta del MainLoop en pausa, esperando al cable */
    u32 frame_base_cycles;
    const char *halted_reason;
} Scheduler;

/* GameState_19: intercambio de basura y piezas por el cable, reanudable */
typedef struct {
    int step;
    u16 hl, de;
    u8 b, c;
} LinkExchange;

/*
 * Todo el estado de una consola. Para tener dos (multijugador) basta con
 * guardar y cargar este struct completo: ver tetris_pair_*.
 */
typedef struct {
    const u8 *rom;          /* ROM o imagen armada con los assets (32 KiB) */
    const u8 *rom_covered;  /* con assets: un bit por byte que sí vino en ellos */
    u8 vram[0x2000];
    u8 wram[0x2000];
    u8 oam[0xA0];
    u8 io[0x80];
    u8 hram[0x7F];
    u8 ie;
    u8 ime;

    u8 pad;                 /* botones presionados, mismo formato que PADF_* */
    u32 cycles;             /* contador de ciclos (aproximado) para DIV */

    /* Se llama cuando se despacha la interrupción de VBlank */
    void (*vblank_handler)(void);

    /* Si está definido, las lecturas de DIV salen de aquí (lo usa el
     * verificador para inyectar los valores exactos de la ROM original). */
    u8 (*div_source)(void);

    /* Se llama cuando se despacha la interrupción serial */
    void (*serial_handler)(void);

    /* Si está definido, las lecturas de LY salen de aquí (lo usa la prueba
     * diferencial para que las esperas activas de la ROM terminen) */
    u8 (*ly_source)(void);

    /* Cable link: transferencia con reloj interno esperando al otro Game Boy */
    u8 serial_master_pending;

    /* --- Estado del port que no existe en el hardware --- */
    u8 framebuffer[SCREEN_H * SCREEN_W];
    ApuState apu;
    Scheduler sched;
    LinkExchange gs19;
} GB;

extern GB gb;

/* Acceso a memoria desde el código portado: cuenta ciclos aproximados. */
u8   rd(u16 addr);
void wr(u16 addr, u8 value);

/* Acceso al bus sin contar ciclos (para el núcleo SM83, que cuenta los suyos). */
u8   gb_bus_read(u16 addr);
void gb_bus_write(u16 addr, u8 value);

/* Acceso directo a HRAM por dirección: HR(hGameState) = 6; */
#define HR(addr) gb.hram[(u16)(addr) - 0xFF80]

/* Despacha la interrupción de VBlank si IME, IE e IF lo permiten. */
void gb_check_interrupts(void);

#endif
