/*
 * Port a C de Tetris (JUE) (V1.1), rutina por rutina, a partir del
 * desensamblado de https://github.com/kaspermeerts/tetris (tetris.asm).
 *
 * Reglas del port:
 *   - Cada función conserva el nombre de su rutina en el desensamblado.
 *   - Toda la memoria del juego se accede con rd()/wr()/HR() en las mismas
 *     direcciones que el original. Nada de estructuras "bonitas": así se
 *     conservan las copias de más, los desbordes y demás rarezas.
 *   - Las rutinas que todavía no se portan llaman a UNPORTED(): el juego se
 *     congela y avisa, en vez de divergir del original en silencio.
 */
#include "tetris.h"

#include <stdio.h>
#include <string.h>

#include "apu.h"
#include "audio.h"
#include "link.h"
#include "port.h"
#include "ppu.h"

/* ---------------------------------------------------------------------- */
/* Planificación de cuadros (el estado vive en gb.sched, por instancia)     */
/* ---------------------------------------------------------------------- */

#define powered_on         (gb.sched.powered_on)
#define waiting_for_vblank (gb.sched.waiting_for_vblank)
#define frame_consumed     (gb.sched.frame_consumed)
#define frame_base_cycles  (gb.sched.frame_base_cycles)
#define halted_reason      (gb.sched.halted_reason)

void unported(const char *name)
{
    if (!halted_reason) {
        halted_reason = name;
        fprintf(stderr, "[tetris] rutina sin portar: %s (hGameState=$%02X)\n",
                name, HR(hGameState));
    }
}

/* El MainLoop quedó en una espera que nunca termina (el original se cuelga
 * así); los VBlank siguen ocurriendo. */
#define hung               (gb.sched.hung)

static void hang(void)
{
    if (!hung)
        fprintf(stderr, "[tetris] el juego original se cuelga aquí (hGameState=$%02X)\n",
                HR(hGameState));
    hung = 1;
}

int tetris_is_hung(void)
{
    return hung;
}

static void advance_to_next_frame(void)
{
    frame_base_cycles += CYCLES_PER_FRAME;
    if ((int32_t)(gb.cycles - frame_base_cycles) < 0)
        gb.cycles = frame_base_cycles;
}

/*
 * Espera activa hasta que LY llegue a `target` (siempre una línea de VBlank).
 * En el hardware esto deja pasar el resto del cuadro: la PPU termina de
 * dibujarlo y se levanta IF.VBlank, aunque la interrupción quizá esté
 * enmascarada. Con el LCD apagado LY se queda en 0 y el original se cuelga.
 */
static void wait_for_ly(u8 target)
{
    (void)target;
    if (!(rd(rLCDC) & LCDCF_ON)) {
        unported("espera de LY con el LCD apagado (el original se cuelga)");
        return;
    }
    ppu_render_frame();
    gb.io[rIF - 0xFF00] |= IEF_VBLANK;
    gb_check_interrupts();
    advance_to_next_frame();
    frame_consumed = 1;
}

/* ---------------------------------------------------------------------- */
/* Rutinas auxiliares                                                      */
/* ---------------------------------------------------------------------- */

/* Copia BC bytes de HL a DE. Deja HL y DE donde terminaron. */
void CopyData(u16 *hl, u16 *de, u16 bc)
{
    do {
        wr((*de)++, rd((*hl)++));
    } while (--bc);
}

void ClearTilemap(u16 hl)
{
    for (u16 bc = 0x400; bc; bc--)
        wr(hl--, 0x2F);     /* " " */
}

void ClearTilemap9800(void)
{
    ClearTilemap(0x9800 + 0x400 - 1);
}

/* Expande la fuente de 1BPP a 2BPP. Deja HL al final de la fuente. */
static void LoadFontTiles(u16 *hl, u16 *de)
{
    *hl = ROM_FontTiles;
    *de = 0x8000;
    for (u16 bc = 39 * 8; bc; bc--) {
        u8 a = rd((*hl)++);
        wr((*de)++, a);
        wr((*de)++, a);
    }
}

void LoadGameplayTiles(void)
{
    u16 hl, de;
    LoadFontTiles(&hl, &de);
    CopyData(&hl, &de, 10 * 16);    /* Uno de más, igual que el original */
    hl = ROM_GameplayTiles;
    de = 0x8300;
    CopyData(&hl, &de, 208 * 16);   /* Aunque el tileset solo tiene 197 */
}

/* LoadTilesFromHL.loadBCBytes: copia BC bytes de HL a $8000 */
void LoadTilesFromHL(u16 hl, u16 bc)
{
    u16 de = 0x8000;
    CopyData(&hl, &de, bc);
}

void LoadCopyrightAndTitleScreenTiles(void)
{
    u16 hl, de;
    LoadFontTiles(&hl, &de);
    CopyData(&hl, &de, 218 * 16);   /* Copia basura de más, como el original */
}

/* LoadTilemap.columnLoop: B renglones de 20 tiles de DE a HL */
void LoadTilemap_rows(u16 de, u16 hl, u8 b)
{
    do {
        u16 row = hl;
        for (int c = SCRN_X_B; c; c--)
            wr(row++, rd(de++));
        hl += SCRN_VX_B;
    } while (--b);
}

void LoadTilemap_toHL(u16 de, u16 hl)
{
    LoadTilemap_rows(de, hl, SCRN_Y_B);
}

void LoadTilemap_to9800(u16 de)
{
    LoadTilemap_toHL(de, 0x9800);
}

void ClearObjects(void)
{
    for (u16 i = 0; i < 4 * 40; i++)
        wr(wOAMBuffer + i, 0);
}

void ClearLineClearsList(void)
{
    for (u16 i = 0; i < 9; i++)
        wr(wLineClearsList + i, 0);
}

void ClearScoreAndStats(void)
{
    for (u16 i = 0; i < 27; i++)
        wr(wLineClearStats + i, 0);
    for (u16 i = 0; i < 3; i++)
        wr(wScore + i, 0);
}

/* Dibuja una columna de 32 tiles negros (las paredes del campo de juego) */
static void Call_26A9(u16 hl)
{
    for (int b = 0x20; b; b--) {
        wr(hl, 0x8E);
        hl += 0x20;
    }
}

void DelayMillisecond(void)
{
    gb.cycles += 0xFA * 16;     /* 250 vueltas de ld b,b / dec b / jr nz */
}

void DisableLCD(void)
{
    u8 a = rd(rIE);
    HR(hSavedIE) = a;
    wr(rIE, a & ~IEF_VBLANK);
    wait_for_ly(0x91);
    wr(rLCDC, rd(rLCDC) & ~LCDCF_ON);
    /* Al restaurar IE, el VBlank pendiente se despacha de inmediato */
    wr(rIE, HR(hSavedIE));
}

static void ReadJoypad(void)
{
    wr(rP1, P1F_GET_DPAD);
    u8 a = 0;
    for (int i = 0; i < 4; i++)
        a = rd(rP1);                /* Varias lecturas contra el rebote */
    u8 b = (u8)((~a & 0x0F) << 4);  /* Cruceta en el nibble alto */

    wr(rP1, P1F_GET_BTN);
    for (int i = 0; i < 10; i++)
        a = rd(rP1);
    u8 c = (u8)((~a & 0x0F) | b);

    HR(hJoyPressed) = (HR(hJoyHeld) ^ c) & c;
    HR(hJoyHeld) = c;
    wr(rP1, P1F_GET_NONE);
}

/* ---------------------------------------------------------------------- */
/* VBlank                                                                  */
/* ---------------------------------------------------------------------- */

static void VBlank(void)
{
    if (HR(0xFFCE) && HR(hSerialRole) == MASTER) {
        HR(0xFFCE) = 0;
        wr(rSB, HR(hSerialTx));
        wr(rSC, SERIAL_TRANSFER_INTERNAL_CLOCK);
    }

    AnimateLineClear();
    for (u8 n = 19; n >= 2; n--)
        PlayingFieldWipe(n);
    UpdateScoreboard();
    wr(rDMA, wOAMBuffer >> 8);      /* call hDMARoutine */
    DrawTopScoresToVRAM();

    if (rd(0xC0CE) && HR(0xFF98) == 3) {
        Call_243B(0x9800 + SCRN_VX_B * 3 + 13);
        HR(0xFFE0) = 1;
        Call_243B(0x9C00 + SCRN_VX_B * 3 + 13);
        wr(0xC0CE, 0);
    }

    HR(hFrameCounter)++;
    wr(rSCX, 0);
    wr(rSCY, 0);
    HR(hVBlankInterruptTriggered) = 1;
}

/* ---------------------------------------------------------------------- */
/* Cable link                                                              */
/* ---------------------------------------------------------------------- */

/* A transfer has occurred. If we received the slave code, we're the master,
 * and vice versa. */
static void Handshake(void)
{
    u8 state = HR(hGameState);
    if (state != 0x07) {
        if (state != 0x06)
            HR(hGameState) = 0x06;  /* Expulsado del demo: de vuelta al título */
        return;
    }

    u8 a = rd(rSB);
    if (a == SLAVE) {
        HR(hSerialRole) = MASTER;
        wr(rSC, 0x01);
    } else if (a == MASTER) {
        HR(hSerialRole) = SLAVE;
        wr(rSC, 0x00);
    }
}

/* Durante el juego: guarda lo recibido y, si somos el esclavo, deja listo el
 * siguiente byte y nos volvemos a armar */
static void SerialState_02(void)
{
    HR(hSerialRx) = rd(rSB);
    if (HR(hSerialRole) == MASTER) return;
    wr(rSB, HR(hSerialTx));
    HR(hSerialTx) = 0xFF;
    wr(rSC, SERIAL_TRANSFER_EXTERNAL_CLOCK);
}

static void SerialState_03(void)
{
    HR(hSerialRx) = rd(rSB);
    if (HR(hSerialRole) == MASTER) return;
    wr(rSB, HR(hSerialTx));
    DelayMillisecond();             /* Con EI: aquí podría entrar un VBlank */
    wr(rSC, SERIAL_TRANSFER_EXTERNAL_CLOCK);
}

/* Manejador de la interrupción serial (_Serial) */
static void Serial(void)
{
    switch (HR(hSerialState)) {
    case 0x00: Handshake(); break;
    case 0x01: HR(hSerialRx) = rd(rSB); break;  /* SerialState_01 */
    case 0x02: SerialState_02(); break;
    case 0x03: SerialState_03(); break;
    case 0x04: break;                           /* Apunta a un RET */
    default:
        UNPORTED("_Serial con hSerialState fuera de la tabla");
    }
    HR(hSerialInterruptTriggered) = 1;
}

/*
 * WAIT_FOR_SERIAL_INTERRUPT. Devuelve 1 si la interrupción ya llegó. Si no,
 * deja en pausa la vuelta del MainLoop: la rutina debe regresar y se reanuda
 * en el siguiente turno de esta consola, cuando la otra haya avanzado.
 */
int serial_wait(void)
{
    gb.cycles += 8 * 512;
    gb_check_interrupts();
    if (HR(hSerialInterruptTriggered)) return 1;
    if (!link_peer) {
        hang();                     /* Nadie va a contestar nunca */
        return 0;
    }
    gb.sched.suspended = 1;
    return 0;
}

/* ---------------------------------------------------------------------- */
/* Estados del juego                                                       */
/* ---------------------------------------------------------------------- */

static void StartDemo(void)
{
    HR(hGameType) = 0x37;
    HR(hTypeALevel) = 9;            /* Los demos van rápido */
    HR(hIsMultiplayer) = 0;
    HR(hNumPiecesPlayed) = 0;
    HR(0xFFED) = 0;
    HR(hDemoJoypadTimer) = 0;
    HR(hDemoJoypadDataHi) = ROM_TypeADemoData >> 8;
    HR(hDemoJoypadDataLo) = ROM_TypeADemoData & 0xFF;

    u8 a = 2;
    if (HR(hDemoNumber) == 2) {     /* Primero el demo 2, luego el 1 */
        HR(hGameType) = 0x77;
        HR(hTypeBLevel) = 9;
        HR(hTypeBStartHeight) = 2;
        HR(hDemoJoypadDataHi) = ROM_TypeBDemoData >> 8;
        HR(hDemoJoypadDataLo) = ROM_TypeBDemoData & 0xFF;
        HR(hNumPiecesPlayed) = 17;
        a = 1;
    }
    HR(hDemoNumber) = a;
    HR(hGameState) = 0x0A;

    DisableLCD();
    LoadGameplayTiles();
    LoadTilemap_to9800(ROM_ConfigScreenTilemap);
    ClearObjects();
    wr(rLCDC, 0xD3);
}

/* Init title screen */
static void GameState_06(void)
{
    DisableLCD();
    HR(hDemoRecording) = 0;
    HR(0xFF98) = 0;
    HR(0xFF9C) = 0;
    HR(0xFF9B) = 0;
    HR(hTopScorePointerHi) = 0;
    HR(0xFF9F) = 0;
    HR(hWipeCounter) = 0;
    HR(hNewTopScore) = 0;
    ClearLineClearsList();
    ClearScoreAndStats();
    LoadCopyrightAndTitleScreenTiles();

    for (u16 hl = 0xC800; hl != 0xCC00; hl++)
        wr(hl, 0x2F);
    Call_26A9(0xC801);              /* Paredes del campo de juego */
    Call_26A9(0xC80C);
    for (u16 hl = 0xCA41; hl != 0xCA41 + 0x0C; hl++)
        wr(hl, 0x8E);

    LoadTilemap_to9800(ROM_TitleScreenTilemap);
    ClearObjects();
    wr(wOAMBuffer + 0, 0x80);       /* Objeto del cursor */
    wr(wOAMBuffer + 1, 0x10);
    wr(wOAMBuffer + 2, 0x58);
    wr(wNewMusicID, 0x03);
    wr(rLCDC, 0xD3);
    HR(hGameState) = 0x07;
    HR(hTimer1) = 0x7D;
    HR(0xFFC6) = 0x04;
    if (HR(0xFFE4)) return;
    HR(0xFFC6) = 0x13;
}

static void GameState_07_updateCursor(u8 a)
{
    HR(hIsMultiplayer) = a;
    wr(wOAMBuffer + 1, a ? 0x60 : 0x10);
}

static void GameState_07_nextState(u8 a)
{
    HR(hGameState) = a;
    HR(hTimer1) = 0;
    HR(hTypeALevel) = 0;
    HR(hTypeBLevel) = 0;
    HR(hTypeBStartHeight) = 0;
    HR(hDemoNumber) = 0;
}

/* Title screen */
static void GameState_07(void)
{
    if (!HR(hTimer1)) {
        if (--HR(0xFFC6) == 0) {
            StartDemo();
            return;
        }
        HR(hTimer1) = 125;
    }

    DelayMillisecond();
    wr(rSB, SLAVE);
    wr(rSC, SERIAL_TRANSFER_EXTERNAL_CLOCK);

    if (HR(hSerialInterruptTriggered)) {
        if (HR(hSerialRole)) {
            GameState_07_nextState(0x2A);
            return;
        }
        HR(hSerialInterruptTriggered) = 0;
        GameState_07_updateCursor(0);
        return;
    }

    u8 b = HR(hJoyPressed);
    u8 a = HR(hIsMultiplayer);      /* (Ab)usado como posición del cursor */

    if (b & PADF_SELECT) {
        GameState_07_updateCursor(a ^ 1);
        return;
    }
    if (b & PADF_RIGHT) {
        if (a) return;
        GameState_07_updateCursor(1);
        return;
    }
    if (b & PADF_LEFT) {
        if (!a) return;
        GameState_07_updateCursor(0);
        return;
    }
    if (!(b & PADF_START)) return;

    if (!a) {
        /* Abajo + Start: modo corazón */
        if (HR(hJoyHeld) & PADF_DOWN)
            HR(hHeartMode) = HR(hJoyHeld);
        GameState_07_nextState(0x08);
        return;
    }

    if (b != PADF_START) return;
    if (HR(hSerialRole) == MASTER) {
        GameState_07_nextState(0x2A);
        return;
    }
    wr(rSB, MASTER);
    /* Si el otro Game Boy no está armado en el título, la transferencia
     * termina sola con $FF (no hay nada que esperar) */
    link_immediate = 1;
    wr(rSC, SERIAL_TRANSFER_INTERNAL_CLOCK);
    link_immediate = 0;

    /* WAIT_FOR_SERIAL_INTERRUPT */
    gb.cycles += 8 * 512;
    gb_check_interrupts();
    if (!HR(hSerialInterruptTriggered)) {
        hang();                     /* Interrupción serial deshabilitada */
        return;
    }
    if (HR(hSerialRole)) {
        GameState_07_nextState(0x2A);
        return;
    }
    GameState_07_updateCursor(0);
}

/* Init copyright screen */
static void GameState_24(void)
{
    DisableLCD();
    LoadCopyrightAndTitleScreenTiles();
    LoadTilemap_to9800(ROM_CopyrightScreenTilemap);
    ClearObjects();

    /* Copia hasta que H llega a $C4: 256 bytes, mucho más que la lista */
    u16 de = ROM_DemoPieceList;
    for (u16 hl = wPieceList; (hl >> 8) != 0xC4; hl++)
        wr(hl, rd(de++));

    wr(rLCDC, 0xD3);                /* LCD, fondo y objetos encendidos */
    HR(hTimer1) = 4 * 60 + 10;      /* 250 cuadros */
    HR(hGameState) = 0x25;
}

/* Copyright screen */
static void GameState_25(void)
{
    if (HR(hTimer1)) return;
    HR(hTimer1) = 4 * 60 + 10;
    HR(hGameState) = 0x35;
}

/* Copyright screen, but skippable */
static void GameState_35(void)
{
    if (!HR(hJoyPressed) && HR(hTimer1)) return;
    HR(hGameState) = 0x06;
}

static void Dispatch(void)
{
    u8 state = HR(hGameState);
    switch (state) {
    case 0x00: GameState_00(); break;
    case 0x01: GameState_01(); break;
    case 0x02: GameState_02(); break;
    case 0x03: GameState_03(); break;
    case 0x04: GameState_04(); break;
    case 0x05: GameState_05(); break;
    case 0x06: GameState_06(); break;
    case 0x07: GameState_07(); break;
    case 0x08: GameState_08(); break;
    case 0x09: break;               /* Apunta a un RET suelto */
    case 0x0A: GameState_0A(); break;
    case 0x0B: GameState_0B(); break;
    case 0x0C: GameState_0C(); break;
    case 0x0D: GameState_0D(); break;
    case 0x0E: GameState_0E(); break;
    case 0x0F: GameState_0F(); break;
    case 0x10: GameState_10(); break;
    case 0x11: GameState_11(); break;
    case 0x12: GameState_12(); break;
    case 0x13: GameState_13(); break;
    case 0x14: GameState_14(); break;
    case 0x15: GameState_15(); break;
    case 0x16: GameState_16(); break;
    case 0x17: GameState_17(); break;
    case 0x18: GameState_18(); break;
    case 0x19: GameState_19(); break;
    case 0x1A: GameState_1A(); break;
    case 0x1B: GameState_1B(); break;
    case 0x1C: GameState_1C(); break;
    case 0x1D: GameState_1D(); break;
    case 0x1E: GameState_1E(); break;
    case 0x1F: GameState_1F(); break;
    case 0x20: GameState_20(); break;
    case 0x21: GameState_21(); break;
    case 0x22: GameState_22(); break;
    case 0x23: GameState_23(); break;
    case 0x24: GameState_24(); break;
    case 0x25: GameState_25(); break;
    case 0x26: GameState_26(); break;
    case 0x27: GameState_27(); break;
    case 0x28: GameState_28(); break;
    case 0x29: GameState_29(); break;
    case 0x2A: GameState_2A(); break;
    case 0x2B: GameState_2B(); break;
    case 0x2C: GameState_2C(); break;
    case 0x2D: GameState_2D(); break;
    case 0x2E: GameState_2E(); break;
    case 0x2F: GameState_2F(); break;
    case 0x30: GameState_30(); break;
    case 0x31: GameState_31(); break;
    case 0x32: GameState_32(); break;
    case 0x33: GameState_33(); break;
    case 0x34: GameState_34(); break;
    case 0x35: GameState_35(); break;
    case 0x36: break;               /* $27EA, otro RET */
    default: {
        static char msg[48];
        snprintf(msg, sizeof msg, "GameState_%02X", state);
        unported(msg);
        break;
    }
    }
}

/* ---------------------------------------------------------------------- */
/* Init y MainLoop                                                         */
/* ---------------------------------------------------------------------- */

static const u8 DMARoutineLength = 10;  /* DMARoutine.end - DMARoutine */

static void Init_softReset(void)
{
    gb.ime = 0;                     /* di */
    wr(rIF, IEF_VBLANK);
    wr(rIE, IEF_VBLANK);
    wr(rSCY, 0);
    wr(rSCX, 0);
    HR(0xFFA4) = 0;
    wr(rSTAT, 0);
    wr(rSB, 0);
    wr(rSC, 0);
    wr(rLCDC, LCDCF_ON);
    wait_for_ly(0x94);
    wr(rLCDC, LCDCF_BGON | LCDCF_OBJON);
    wr(rBGP, 0xE4);                 /* 3210 */
    wr(rOBP0, 0xE4);
    wr(rOBP1, 0xC4);                /* 3010 */
    wr(rNR52, 0x80);                /* Enciende el sonido */
    wr(rNR51, 0xFF);
    wr(rNR50, 0x77);
    wr(0x2000, 1);                  /* "Selecciona" un banco de un MBC inexistente */

    for (u16 hl = 0xDFFF, b = 0; b < 0x100; b++)
        wr(hl--, 0);
    for (u16 hl = 0xCFFF, n = 0; n < 0x1000; n++)
        wr(hl--, 0);
    for (u16 hl = 0x9FFF, n = 0; n < 0x2000; n++)
        wr(hl--, 0);
    for (u16 hl = 0xFEFF, n = 0; n < 0x100; n++)
        wr(hl--, 0);                /* OAM y la zona no usable */
    for (u16 hl = 0xFFFE, n = 0; n < 0x80; n++)
        wr(hl--, 0);                /* HRAM (y uno de más, en I/O) */

    /* Copia la rutina de DMA a HRAM, con los mismos dos bytes de más */
    for (u8 i = 0; i < DMARoutineLength + 2; i++)
        wr(hDMARoutine + i, rd(ROM_DMARoutine + i));

    ClearTilemap9800();
    InitAudio();

    wr(rIE, IEF_SERIAL | IEF_VBLANK);
    HR(hGameType) = 0x37;
    HR(hMusicType) = 0x1C;
    HR(hGameState) = 0x24;
    wr(rLCDC, LCDCF_ON);

    /* ei; xor a — tras la instrucción siguiente a EI se atiende el VBlank que
     * quedó pendiente durante la espera de LY de arriba. */
    gb.ime = 1;
    gb_check_interrupts();

    wr(rIF, 0);
    wr(rWY, 0);
    wr(rWX, 0);
    wr(rTMA, 0);
}

/* Récords guardados para restaurar al encender (mejora; NULL = como el original) */
static const u8 *saved_scores;

void tetris_set_saved_scores(const u8 *data)
{
    saved_scores = data;
}

void tetris_get_scores(u8 *out)
{
    memcpy(out, &gb.wram[TETRIS_SCORES_ADDR - 0xC000], TETRIS_SCORES_SIZE);
}

void tetris_clear_scores(void)
{
    memset(&gb.wram[TETRIS_SCORES_ADDR - 0xC000], 0, TETRIS_SCORES_SIZE);
}

static void Init(void)
{
    /* Solo borra el banco superior de WRAM (¿para conservar los récords al
     * hacer soft reset?) */
    for (u16 hl = 0xDFFF, n = 0; n < 0x1000; n++)
        wr(hl--, 0);

    /* Mejora: las tablas de récords vuelven de un archivo. Nada de lo que
     * sigue en Init_softReset toca $D000-$D761. */
    if (saved_scores)
        memcpy(&gb.wram[TETRIS_SCORES_ADDR - 0xC000], saved_scores, TETRIS_SCORES_SIZE);

    Init_softReset();
}

void (*tetris_iteration_hook)(void);

/* Init.softReset se puede alcanzar con un salto desde el medio de un estado
 * (HandleStartSelect). Lo marcamos y el MainLoop lo ejecuta en cuanto el
 * estado regresa, sin correr el resto de la vuelta, como el original. */
#define soft_reset_pending (gb.sched.soft_reset_pending)

void request_soft_reset(void)
{
    soft_reset_pending = 1;
}

int soft_reset_requested(void)
{
    return soft_reset_pending;
}

/* Lo que sigue a ReadJoypad. Si el estado queda esperando al cable, la vuelta
 * se pausa aquí y se reanuda desde Dispatch (el estado sabe dónde iba). */
static void MainLoopRest(void)
{
    Dispatch();
    if (halted_reason || hung || gb.sched.suspended) return;
    if (soft_reset_pending) {
        soft_reset_pending = 0;
        Init_softReset();
        return;
    }
    UpdateAudio();

    if ((HR(hJoyHeld) & (PADF_START | PADF_SELECT | PADF_B | PADF_A)) ==
        (PADF_START | PADF_SELECT | PADF_B | PADF_A)) {
        Init_softReset();
        return;
    }

    for (u16 hl = hTimer1; hl <= hTimer2; hl++)
        if (HR(hl)) HR(hl)--;

    if (HR(hIsMultiplayer))
        wr(rIE, IEF_SERIAL | IEF_VBLANK);

    /* Una transferencia serial que terminó durante la vuelta interrumpe aquí,
     * a más tardar (en el hardware, unos 4096 ciclos después de empezar) */
    gb_check_interrupts();

    /* .wait: no hay HALT, el original da vueltas leyendo la bandera */
    if (HR(hVBlankInterruptTriggered))
        HR(hVBlankInterruptTriggered) = 0;
    else
        waiting_for_vblank = 1;
}

static void MainLoopIteration(void)
{
    if (tetris_iteration_hook)
        tetris_iteration_hook();

    ReadJoypad();
    if (tetris_dispatch_hook)
        tetris_dispatch_hook();
    MainLoopRest();
}

void (*tetris_dispatch_hook)(void);

void tetris_dispatch(void)
{
    Dispatch();
}

/* ---------------------------------------------------------------------- */
/* API pública                                                             */
/* ---------------------------------------------------------------------- */

static const u8 *rom_coverage;
static int pair_on;              /* hay dos consolas (tetris_pair_*) */

void tetris_set_rom_coverage(const u8 *covered)
{
    rom_coverage = covered;
}

void tetris_power_on(const u8 *rom)
{
    /* Una sola consola: sin cable (tetris_pair_power_on lo vuelve a conectar) */
    pair_on = 0;
    link_peer = NULL;
    memset(&gb, 0, sizeof gb);
    gb.rom = rom;
    gb.rom_covered = rom_coverage;
    gb.vblank_handler = VBlank;
    gb.serial_handler = Serial;
    apu_reset();
    gb.cycles = 0xABCC;             /* DIV interno al terminar la boot ROM */
    /* Estado que deja la boot ROM del DMG */
    gb.io[rLCDC - 0xFF00] = 0x91;
    gb.io[rBGP - 0xFF00] = 0xFC;

    powered_on = 0;
    soft_reset_pending = 0;
    waiting_for_vblank = 0;
    frame_consumed = 0;
    frame_base_cycles = gb.cycles;
    halted_reason = NULL;
    hung = 0;
}

/* Fin de cuadro: la PPU lo termina de dibujar y llega el VBlank */
static void vblank_arrives(void)
{
    if (rd(rLCDC) & LCDCF_ON) {
        ppu_render_frame();
        gb.io[rIF - 0xFF00] |= IEF_VBLANK;
        gb_check_interrupts();
    } else {
        ppu_render_blank();
    }
    advance_to_next_frame();
}

/*
 * Corre la consola actual hasta terminar su cuadro (devuelve 1) o hasta que
 * quede esperando al otro Game Boy (devuelve 0; la siguiente llamada sigue
 * desde ahí, dentro del mismo cuadro).
 */
static int run_slice(void)
{
    if (halted_reason) return 1;
    gb_check_interrupts();

    for (;;) {
        if (waiting_for_vblank || hung) {
            vblank_arrives();
            /* El bucle .wait ve la bandera y la limpia */
            if (!hung && HR(hVBlankInterruptTriggered)) {
                HR(hVBlankInterruptTriggered) = 0;
                waiting_for_vblank = 0;
            }
            return 1;
        }

        frame_consumed = 0;
        if (gb.sched.suspended) {
            gb.sched.suspended = 0;
            MainLoopRest();
        } else if (!powered_on) {
            powered_on = 1;
            Init();
        } else {
            MainLoopIteration();
        }
        if (gb.sched.suspended) return 0;
        if (frame_consumed || halted_reason || hung)
            return 1;
    }
}

/* Una consola que pasó el cuadro entero esperando al cable: la pantalla
 * sigue, el MainLoop no avanza */
static void stall_frame(void)
{
    vblank_arrives();
}

void tetris_run_frame(u8 pad)
{
    gb.pad = pad;
    if (!run_slice())
        stall_frame();
}

/* ---------------------------------------------------------------------- */
/* Dos consolas unidas por el cable link                                   */
/* ---------------------------------------------------------------------- */

static GB pair[2];
static int pair_current;

void tetris_pair_select(int i)
{
    if (!pair_on || i == pair_current) return;
    pair[pair_current] = gb;
    gb = pair[i];
    pair_current = i;
    link_peer = &pair[1 - i];
}

void tetris_pair_power_on(const u8 *rom)
{
    pair_on = 0;
    for (int i = 0; i < 2; i++) {
        tetris_power_on(rom);
        pair[i] = gb;
    }
    pair_on = 1;
    pair_current = 0;
    gb = pair[0];
    link_peer = &pair[1];
}

/*
 * Avanza un cuadro las dos consolas. Se turnan: cada una corre hasta terminar
 * su cuadro o hasta quedar esperando a la otra, y se repite mientras alguna
 * avance. Así, en un intercambio largo por el cable (GameState_19) los bytes
 * van y vienen sin que pase tiempo de más. El orden es fijo, de modo que el
 * resultado es siempre el mismo para los mismos controles.
 */
void tetris_pair_run_frame(u8 pad0, u8 pad1)
{
    const u8 pads[2] = { pad0, pad1 };
    int done[2] = { 0, 0 };

    for (int rounds = 0; rounds < 100000; rounds++) {
        unsigned events = link_events;
        int finished = 0;

        for (int i = 0; i < 2; i++) {
            if (done[i]) continue;
            tetris_pair_select(i);
            gb.pad = pads[i];
            if (run_slice()) {
                done[i] = finished = 1;
                /* Terminó su cuadro sin armarse: la transferencia que el otro
                 * dejó pendiente termina con $FF */
                link_timeout(link_peer);
            }
        }

        if (done[0] && done[1]) return;
        if (!finished && link_events == events) break;  /* nadie puede avanzar */
    }

    for (int i = 0; i < 2; i++) {
        if (done[i]) continue;
        tetris_pair_select(i);
        stall_frame();
        link_timeout(link_peer);
    }
}

/* Suma de comprobación del estado del juego, para detectar desincronización
 * entre dos computadoras que simulan el mismo par de consolas */
u32 tetris_pair_checksum(void)
{
    int keep = pair_current;
    u32 sum = 2166136261u;
    for (int i = 0; i < 2; i++) {
        tetris_pair_select(i);
        for (int k = 0; k < 0x2000; k++) sum = (sum ^ gb.wram[k]) * 16777619u;
        for (int k = 0; k < 0x7F; k++)   sum = (sum ^ gb.hram[k]) * 16777619u;
    }
    tetris_pair_select(keep);
    return sum;
}

const char *tetris_halted_reason(void)
{
    return halted_reason;
}
