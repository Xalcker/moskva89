/*
 * Modo de dos jugadores por cable link (tetris.asm: GameState_16-21, 2A, 2B
 * y rutinas auxiliares). El maestro es Mario; el esclavo, Luigi.
 *
 * Bytes de HRAM sin nombre en el desensamblado:
 *   $CE  el maestro envía hSerialTx en el siguiente VBlank
 *   $D1  $77 si perdimos nosotros, $AA si perdió el otro
 *   $D2  líneas de castigo recibidas; $D3 por aplicar; $D4 recién aplicadas
 *   $D5  terminamos nuestras líneas (ganamos)
 *   $D6  no es la primera ronda
 *   $D9/$DA/$DB  ventaja nuestra / del otro / deuce
 *   $DC  líneas que mandamos al otro
 *   $EF  esta ronda no cuenta (ambos terminaron a la vez)
 *   $F0  el maestro cambió la música
 *   $B1  altura de nuestra pila, lo que enviamos cada cuadro
 */
#include "port.h"

#include "audio.h"

#define TILE_SPACE 0x2F
#define TILE_HEART 0x27

#define hSendOnVBlank   0xFFCE
#define hResult         0xFFD1
#define hGarbageIn      0xFFD2
#define hGarbagePending 0xFFD3
#define hGarbageApplied 0xFFD4
#define hWeWon          0xFFD5
#define hNotFirstRound  0xFFD6
#define hOurAdvantage   0xFFD9
#define hTheirAdvantage 0xFFDA
#define hDeuce          0xFFDB
#define hGarbageOut     0xFFDC
#define hRoundVoid      0xFFEF
#define hMusicChanged   0xFFF0
#define hStackHeight    0xFFB1
#define hTemp           0xFFA0
#define hTimerC6        0xFFC6

static int is_master(void) { return HR(hSerialRole) == MASTER; }

/* PrintCharacter: en el original espera HBlank antes de escribir en VRAM */
static void PrintCharacter(u16 hl, u8 b)
{
    wr(hl, b);
}

static void PrintPauseText(void)
{
    u16 hl = 0x98EE, de = ROM_PauseText;
    for (int c = 5; c; c--) {
        PrintCharacter(hl, rd(de++));
        hl = lo_add(hl, 1);
    }
}

/* Call_725: copia B bytes de DE a HL */
static void Call_725(u16 hl, u16 de, u8 b)
{
    do {
        wr(hl++, rd(de++));
    } while (--b);
}

/*
 * Call_113F: sincroniza a los dos jugadores antes de cambiar de pantalla. El
 * maestro manda B hasta recibirla y entonces manda C; el esclavo contesta B
 * hasta recibir C. Devuelve 1 si el estado que la llamó debe regresar ya
 * (el original lo hace sacando su dirección de retorno de la pila).
 */
static int Call_113F(u8 b, u8 c)
{
    if (!HR(hSerialInterruptTriggered)) return 1;
    HR(hSerialInterruptTriggered) = 0;
    u8 a = HR(hSerialRx);
    if (is_master()) {
        if (a == b) {
            HR(hSerialTx) = c;
            HR(hSendOnVBlank) = c;
            return 0;
        }
        HR(hSerialTx) = 0x02;
        HR(hSendOnVBlank) = 0x02;
        return 1;
    }
    if (a == c) return 0;
    HR(hSerialTx) = b;
    return 1;
}

/* Como NextPiece, pero para llenar la lista de piezas compartida */
static u8 PickRandomPiece(void)
{
    u8 c = HR(hTempPreviewPiece) & ~0x03;
    u8 h = 3, d, e;
    for (;;) {
        u8 b = rd(rDIV);
        u8 a = 0;
        for (;;) {
            gb.cycles += 56;
            if (--b == 0) break;
            a = (u8)(a + 4);
            if (a == 7 * 4) a = 0;
        }
        d = a;
        e = HR(hNextPreviewPiece);
        if (--h == 0 || (u8)((e | d | c) & ~0x03) != c) break;
    }
    HR(hNextPreviewPiece) = d;
    HR(hTempPreviewPiece) = e;
    return e;
}

/* ---------------------------------------------------------------------- */
/* Selección de música                                                     */
/* ---------------------------------------------------------------------- */

/* Init 2P music selection */
void GameState_2A(void)
{
    HR(hSerialState) = 0x03;
    if (!is_master())
        wr(rSC, rd(rSC) | 0x80);    /* Label_5C0: el esclavo se arma */

    GameState_08_loadTiles();
    wr(0xC210, 0x80);               /* En 2P no se elige el tipo de juego */
    RenderCursors();
    /* Aquí A vale 0 al regresar de RenderCursors (el contador de sprites) */
    HR(hSendOnVBlank) = 0;
    wr(rSB, 0);
    HR(hSerialTx) = 0;
    HR(hGarbageOut) = 0;
    HR(hGarbageIn) = 0;
    HR(hGarbagePending) = 0;
    HR(hGarbageApplied) = 0;
    HR(hWeWon) = 0;
    HR(hWipeCounter) = 0;
    InitAudio();
    HR(hGameState) = 0x2B;
}

static void GameState_2B_toHeightSelection(void)
{
    ClearObjects();
    HR(hGameState) = 0x16;
}

/* 2P music selection: el maestro elige y el esclavo lo sigue */
void GameState_2B(void)
{
    if (is_master()) {
        u8 b = HR(hJoyPressed);
        if (!(b & (PADF_A | PADF_START)))
            GameState_0F();         /* Mueve el cursor de música */
    } else if (HR(hMusicChanged)) {
        HR(hMusicChanged) = 0;
        PositionMusicTypeSprite_positionSprite(0xC201);
        SwitchMusic();
        RenderCursors();
    }

    if (!is_master()) {
        if (!HR(hSerialInterruptTriggered)) return;
        HR(hSerialInterruptTriggered) = 0;
        HR(hSerialTx) = 0x39;
        u8 a = HR(hSerialRx);
        if (a == 0x50) {
            GameState_2B_toHeightSelection();
            return;
        }
        if (a == HR(hMusicType)) return;
        HR(hMusicType) = a;
        HR(hMusicChanged) = 1;
        return;
    }

    u8 a;
    if (HR(hJoyPressed) & (PADF_START | PADF_A)) {
        a = 0x50;                   /* Listo: a elegir la altura */
    } else {
        if (!HR(hSerialInterruptTriggered)) return;
        HR(hSerialInterruptTriggered) = 0;
        if (HR(hSerialTx) == 0x50) {
            GameState_2B_toHeightSelection();
            return;
        }
        a = HR(hMusicType);
    }
    HR(hSerialTx) = a;
    HR(hSendOnVBlank) = 0x01;
}

/* ---------------------------------------------------------------------- */
/* Selección de altura                                                     */
/* ---------------------------------------------------------------------- */

static void UpdatePlayerStartHeightCursors(void)
{
    UpdateDigitCursor_afterSFX(ROM_MarioStartHeightCursorCoordinates, 0xC201,
                               HR(hMarioStartHeight));
    UpdateDigitCursor_afterSFX(ROM_LuigiStartHeightCursorCoordinates, 0xC211,
                               HR(hLuigiStartHeight));
}

static void GameState_18_body(void);

/* GameState_17.startGameplay, después de ClearObjects ($076D) */
static void GameState_17_afterClearObjects(void)
{
    if (!HR(hNotFirstRound)) {
        HR(hGameState) = 0x18;
        if (!is_master()) return;
        HR(hTemp) = 0;
        InitGarbage(6, (u16)-0x20, 0xC9A2);
        return;
    }
    /* .nextRound */
    if (is_master()) {
        HR(hTemp) = 0;
        InitGarbage(6, (u16)-0x20, 0xC9A2);
    }
    GameState_18_body();            /* jp $0828: GameState_18 sin DisableLCD */
}

/* Init 2P start height selection */
void GameState_16(void)
{
    HR(hSerialState) = 0x03;
    if (!is_master()) {
        wr(rSC, rd(rSC) | 0x80);    /* Label_670: el esclavo se arma */
    } else {
        PickRandomPiece();
        PickRandomPiece();
        PickRandomPiece();
        u16 hl = wPieceList;
        u8 b = 0;                   /* Da la vuelta: 256 piezas */
        do {
            wr(hl++, PickRandomPiece());
        } while (--b);
    }

    DisableLCD();
    LoadGameplayTiles();
    LoadTilemap_to9800(ROM_MultiplayerDifficultyTilemap);
    ClearObjects();
    FillPlayingFieldAndWipe_fill(TILE_SPACE);
    HR(hSendOnVBlank) = 0x03;
    wr(rSB, 0);
    HR(hSerialTx) = 0;
    HR(hGarbageOut) = 0;
    HR(hGarbageIn) = 0;
    HR(hGarbagePending) = 0;
    HR(hGarbageApplied) = 0;
    HR(hWeWon) = 0;
    HR(hWipeCounter) = 0;
    HR(hSerialInterruptTriggered) = 0;
    for (u16 hl = 0xC400; hl != 0xC400 + 10; hl++)
        wr(hl, 0x28);               /* Renglón de ladrillos para el castigo */

    if (HR(hNotFirstRound)) {
        GameState_17_afterClearObjects();   /* jp nz, $076D */
        return;
    }

    SwitchMusic();
    wr(rLCDC, 0xD3);
    Call_725(wOAMBuffer + 4 * 32, ROM_MarioLuigiFaceObjects, 4 * 8);
    LoadSprites(0xC200, ROM_Data_26ED, 2);
    UpdatePlayerStartHeightCursors();
    RenderCursors();
    HR(hOurWins) = 0;
    HR(hTheirWins) = 0;
    HR(hOurAdvantage) = 0;
    HR(hTheirAdvantage) = 0;
    HR(hDeuce) = 0;
    HR(hGameState) = 0x17;
}

/* 2P start height selection */
void GameState_17(void)
{
    u16 de, hl;
    u8 b;

    if (!is_master()) {
        if (HR(hSerialInterruptTriggered)) {
            u8 a = HR(hSerialRx);
            if (a == 0x60) {        /* El maestro empezó la partida */
                ClearObjects();
                GameState_17_afterClearObjects();
                return;
            }
            if (a < 6) HR(hMarioStartHeight) = a;
            HR(hSerialTx) = HR(hLuigiStartHeight);
            HR(hSerialInterruptTriggered) = 0;
        }
        de = 0xC210;
        b = ReadJoypadAndBlinkCursor(de);
        hl = hLuigiStartHeight;
    } else {
        u8 a;
        int send = 0;
        if (HR(hJoyPressed) & PADF_START) {
            a = 0x60;               /* $60: la partida empieza */
            send = 1;
        } else if (HR(hSerialInterruptTriggered)) {
            /* Si ya habíamos mandado $60, empezamos */
            if (HR(hSerialTx) == 0x60) {
                ClearObjects();
                GameState_17_afterClearObjects();
                return;
            }
            a = HR(hSerialRx);
            if (a < 6) HR(hLuigiStartHeight) = a;
            a = HR(hMarioStartHeight);
            send = 1;
        }
        if (send) {
            HR(hSerialTx) = a;
            HR(hSerialInterruptTriggered) = 0;
            HR(hSendOnVBlank) = 1;
        }
        de = 0xC200;
        b = ReadJoypadAndBlinkCursor(de);
        hl = hMarioStartHeight;
    }

    /* .moveCursor: cuadrícula de 3 × 2 */
    u8 a = rd(hl);
    int moved = 1;
    if (b & PADF_RIGHT) {
        if (a == 5) moved = 0; else a++;
    } else if (b & PADF_LEFT) {
        if (a == 0) moved = 0; else a--;
    } else if (b & PADF_UP) {
        if (a < 3) moved = 0; else a -= 3;
    } else if (b & PADF_DOWN) {
        if (a >= 3) moved = 0; else a += 3;
    } else {
        moved = 0;
    }
    if (moved) {
        wr(hl, a);
        wr(wNewSquareSFXID, 0x01);
    }
    UpdatePlayerStartHeightCursors();
    RenderCursors();
}

/* ---------------------------------------------------------------------- */
/* Inicio de la partida                                                    */
/* ---------------------------------------------------------------------- */

static void GameState_18_body(void)
{
    wr(0xC210, 0);
    HR(0xFF98) = 0;
    HR(0xFF9C) = 0;
    HR(0xFF9B) = 0;
    HR(hTopScorePointerHi) = 0;
    HR(0xFF9F) = 0;
    HR(hSerialInterruptTriggered) = 0;
    wr(rSB, 0);
    HR(hSendOnVBlank) = 0;
    HR(hSerialRx) = 0;
    HR(hSerialTx) = 0;
    HR(hResult) = 0;
    ClearScoreAndStats();
    ClearLineClearsList();
    Call_1FF2();
    HR(hWipeCounter) = 0;
    ClearObjects();

    u16 de = ROM_MultiplayerGameplayTilemap;
    HR(hLevel) = 1;
    HR(hIsMultiplayer) = 1;
    LoadTilemap_to9800(de);
    LoadTilemap_toHL(de, 0x9C00);
    Call_1F7D(0x9C63, ROM_PauseMessageTilemap, 10);
    CopyUntilFF(0xC200, ROM_ActivePieceSprite);
    CopyUntilFF(0xC210, ROM_PreviewPieceSprite);

    HR(hLines) = 0x30;              /* 30 líneas */
    wr(0x9951, 0x00);
    wr(0x9950, 0x03);
    LookupGravity();
    HR(hTemp) = 0;

    u8 height;
    if (is_master()) {
        de = ROM_MarioFaceObjects;
        height = HR(hMarioStartHeight);
    } else {
        de = ROM_LuigiFaceObjects;
        height = HR(hLuigiStartHeight);
    }
    wr(0x98B0, height);
    wr(0x9CB0, height);
    Call_725(wOAMBuffer + 4 * 32, de, 0x10);
    HR(hGameType) = 0x77;
    wr(rLCDC, 0xD3);
    HR(hGameState) = 0x19;
    HR(hSerialState) = 0x01;
}

/* Init 2P game */
void GameState_18(void)
{
    DisableLCD();
    GameState_18_body();
}

/* GameState_19.restoreFloor: el renglón invisible bajo el campo */
static void restoreFloor(void)
{
    for (u16 hl = 0xCA42; hl != 0xCA42 + 10; hl++)
        wr(hl, 0x80);
}

/* Manda A como maestro. Si el otro no está armado, la transferencia espera. */
static void send_byte(u8 a)
{
    wr(rSB, a);
    wr(rSC, SERIAL_TRANSFER_INTERNAL_CLOCK);
}

/* Se arma como esclavo con A listo para el otro */
static void arm_byte(u8 a)
{
    wr(rSB, a);
    wr(rSC, SERIAL_TRANSFER_EXTERNAL_CLOCK);
}

/*
 * Init 2P game (2x): el maestro manda 100 bloques de basura y la lista de
 * 256 piezas, byte por byte, esperando a cada transferencia. Es reanudable:
 * WAIT(n) guarda el paso y regresa si el otro Game Boy todavía no contesta;
 * la siguiente llamada continúa desde ahí (s->hl, s->de, s->b y s->c hacen
 * de registros).
 */
#define WAIT(n) do { s->step = (n); case (n): if (!serial_wait()) return; } while (0)

/* Las etiquetas case de WAIT caen a propósito dentro del código anterior */
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif

void GameState_19(void)
{
    LinkExchange *s = &gb.gs19;

    switch (s->step) {
    case 0:
        wr(rIE, IEF_SERIAL);        /* Sin VBlank mientras dura el intercambio */
        wr(rIF, 0);
        if (!is_master()) goto slave;

    waitForSlave:
        DelayMillisecond();
        DelayMillisecond();
        HR(hSerialInterruptTriggered) = 0;
        send_byte(MASTER);
        WAIT(1);
        if (rd(rSB) != SLAVE) goto waitForSlave;

        /* 10 renglones de basura, de arriba hacia abajo */
        s->de = 0x20 - 10;
        s->c = 10;
        s->hl = 0xC902;
        do {
            s->b = 10;
            do {
                HR(hSerialInterruptTriggered) = 0;
                DelayMillisecond();
                send_byte(rd(s->hl++));
                WAIT(2);
            } while (--s->b);
            s->hl += s->de;
        } while (--s->c);

        /* Baja la basura para dejar visibles 2 × altura renglones */
        {
            u8 a = HR(hMarioStartHeight);
            if (a != 5) {
                u16 hl = 0xCA22, de;
                do {
                    hl += 0x40;
                } while (++a != 5);
                de = 0xCA22;
                for (u8 c = 10; c; c--) {
                    for (u8 b = 10; b; b--) {
                        wr(hl++, rd(de));
                        de = lo_add(de, 1);
                    }
                    hl += (u16)(-0x20 - 10);
                    de += (u16)(-0x20 - 10);
                }
                /* Lo que queda arriba se vacía */
                while ((hl >> 8) != 0xC8) {
                    for (u8 b = 10; b; b--)
                        wr(hl++, TILE_SPACE);
                    hl += (u16)(-0x20 - 10);
                }
            }
        }

    waitForSlave2:
        DelayMillisecond();
        DelayMillisecond();
        HR(hSerialInterruptTriggered) = 0;
        send_byte(MASTER);
        WAIT(3);
        if (rd(rSB) != SLAVE) goto waitForSlave2;

        s->hl = wPieceList;
        s->b = 0;                   /* 256 piezas */
        do {
            HR(hSerialInterruptTriggered) = 0;
            {
                u8 piece = rd(s->hl++);
                DelayMillisecond();
                send_byte(piece);
            }
            WAIT(4);
        } while (++s->b);

    waitForSlave3:
        DelayMillisecond();
        DelayMillisecond();
        HR(hSerialInterruptTriggered) = 0;
        send_byte(0x30);
        WAIT(5);
        if (rd(rSB) != 0x56) goto waitForSlave3;
        goto nextState;

    slave:
        s->hl = 0xCA42;
        for (u8 b = (u8)(HR(hLuigiStartHeight) + 1); --b;)
            s->hl -= 0x40;

    waitForMaster:
        DelayMillisecond();
        HR(hSerialInterruptTriggered) = 0;
        arm_byte(SLAVE);
        WAIT(6);
        if (rd(rSB) != MASTER) goto waitForMaster;

        s->de = 0x20 - 10;
        s->c = 10;
        do {
            s->b = 10;
            do {
                HR(hSerialInterruptTriggered) = 0;
                arm_byte(0);
                WAIT(7);
                wr(s->hl++, rd(rSB));
            } while (--s->b);
            s->hl += s->de;
        } while (--s->c);

    waitForMaster2:
        DelayMillisecond();
        HR(hSerialInterruptTriggered) = 0;
        arm_byte(SLAVE);
        WAIT(8);
        if (rd(rSB) != MASTER) goto waitForMaster2;

        s->b = 0;
        s->hl = wPieceList;
        do {
            HR(hSerialInterruptTriggered) = 0;
            arm_byte(0);
            WAIT(9);
            wr(s->hl++, rd(rSB));
        } while (++s->b);

    waitForMaster3:
        DelayMillisecond();
        HR(hSerialInterruptTriggered) = 0;
        arm_byte(0x56);
        WAIT(10);
        if (rd(rSB) != 0x30) goto waitForMaster3;

    nextState:
        s->step = 0;
        restoreFloor();
        wr(rIE, IEF_VBLANK | IEF_SERIAL);
        HR(hGameState) = 0x1C;
        HR(hWipeCounter) = 0x02;
        HR(hSerialState) = 0x03;
        if (!is_master())
            wr(rSC, rd(rSC) | 0x80);
        {
            u16 hl = wPieceList;
            wr(0xC203, rd(hl++));
            wr(0xC213, rd(hl++));
            HR(0xFFAF) = hl >> 8;
            HR(0xFFB0) = hl & 0xFF;
        }
        return;
    }
}

#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

#undef WAIT

/* Last preparations for multiplayer game */
void GameState_1C(void)
{
    wr(rIE, IEF_VBLANK);
    u8 wipe = HR(hWipeCounter);

    if (!wipe) {
        if (Call_113F(0x44, 0x20)) return;
        HR(hSerialState) = 0x02;
        if (rd(wHidePreviewPiece))
            wr(0xC210, 0x80);
        RenderActivePieceSprite();
        RenderPreviewPieceSprite();
        SwitchMusic();
        HR(hNotFirstRound) = 0;
        HR(hGameState) = 0x1A;
        return;
    }

    /* .prepareHeightGaugeAndGarbageAttack, a mitad del barrido */
    if (wipe != 5) return;
    u16 hl = wOAMBuffer + 4 * 12;
    for (int b = 18; b; b--) {      /* Medidor: un objeto por renglón */
        wr(hl++, 0xF0);
        wr(hl++, 0x10);
        wr(hl++, 0xB6);
        wr(hl++, 0x80);
    }

    /* El hueco del renglón de castigo: la última pieza de la lista, módulo 10 */
    u8 a = rd(wPieceList + 0xFF);
    for (;;) {
        hl = 0xC400;
        u8 b = 10;
        for (;;) {
            if (--a == 0) {
                wr(hl, TILE_SPACE);
                HR(hSendOnVBlank) = 0x03;
                return;
            }
            hl = lo_add(hl, 1);
            if (--b == 0) break;
        }
    }
}

/* ---------------------------------------------------------------------- */
/* Partida                                                                 */
/* ---------------------------------------------------------------------- */

static void HandlePausedMultiplayer_unpause(void)
{
    HR(hSerialRx) = HR(hSavedSerialRx);
    HR(hSerialTx) = HR(hSavedSerialTx);
    wr(wPauseUnpauseSound, 2);
    HR(hPaused) = 0;
    u16 hl = 0x98EE;
    for (int c = 5; c; c--) {       /* Borra "pause" */
        PrintCharacter(hl, 0x8E);
        hl = lo_add(hl, 1);
    }
}

/* HandleStartSelect.pauseUnpauseMultiplayer: solo pausa el maestro */
void HandleStartSelect_pauseUnpauseMultiplayer(void)
{
    if (!is_master()) return;
    u8 paused = HR(hPaused) ^ 1;
    HR(hPaused) = paused;
    if (!paused) {
        HandlePausedMultiplayer_unpause();
        return;
    }
    wr(wPauseUnpauseSound, 1);
    HR(hSavedSerialRx) = HR(hSerialRx);
    HR(hSavedSerialTx) = HR(hSerialTx);
    PrintPauseText();
}

/* Devuelve 1 si GameState_1A debe regresar ya (el original saca la dirección
 * de retorno de la pila) */
static int HandlePausedMultiplayer(void)
{
    if (!HR(hPaused)) return 0;
    /* El original sigue sin mirar si llegó algo: ese JR Z usa las banderas
     * del AND anterior, que nunca dan cero aquí */
    HR(hSerialInterruptTriggered) = 0;
    if (is_master()) {
        HR(hSerialTx) = 0x94;       /* "Seguimos en pausa" */
        HR(hSendOnVBlank) = 0x94;
        return 1;
    }
    HR(hSerialTx) = 0;
    if (HR(hSerialRx) == 0x94) return 1;
    HandlePausedMultiplayer_unpause();
    return 0;
}

/* Altura de nuestra pila (renglones desde el piso) y música de peligro */
static void Call_B9B(void)
{
    u16 hl = 0xC802;
    u8 c = 18;
    for (;;) {
        int found = 0;
        u16 p = hl;
        for (int b = 10; b; b--, p++)
            if (rd(p) != TILE_SPACE) { found = 1; break; }
        if (found) break;
        hl += 0x20;
        if (--c == 0) break;
    }

    HR(hStackHeight) = c;
    u8 music = rd(wCurrentMusicID);
    if (c >= 12) {
        if (music == 0x08) return;
        if (rd(wNewWaveSFXID) == 0x02) return;  /* Ya suena el game over */
        wr(wNewMusicID, 0x08);
        return;
    }
    if (music != 0x08) return;
    SwitchMusic();
}

/* Envía nuestra altura (o las líneas de castigo) */
static void Call_BF0_send(void)
{
    if (HR(hGarbageOut)) {
        HR(hStackHeight) = HR(hGarbageOut) | 0x80;
        HR(hGarbageOut) = 0;
    }
    /* .label_C3A */
    HR(hSerialRx) = 0xFF;
    HR(hSerialTx) = HR(hStackHeight);
    if (is_master())
        HR(hSendOnVBlank) = 0x01;
}

static void Call_BF0_noGarbageSend(void)
{
    HR(hSerialRx) = 0xFF;
    HR(hSerialTx) = HR(hStackHeight);
    if (is_master())
        HR(hSendOnVBlank) = 0x01;
}

/* Procesa lo que llegó del otro: su altura, líneas de castigo, pausa o fin */
static void Call_BF0(void)
{
    if (!HR(hSerialInterruptTriggered)) return;
    u16 hl = wOAMBuffer + 4 * 12;   /* Medidor de altura del otro */
    HR(hSerialInterruptTriggered) = 0;
    u8 a = HR(hSerialRx), b, c;

    if (a == 0xAA) {                /* El otro perdió */
        if (HR(hResult) == 0x77) {
            HR(hRoundVoid) = 1;
            Call_BF0_send();
            return;
        }
        HR(hResult) = 0xAA;
        HR(hGameState) = 0x1B;
        HR(hTimer2) = 5;
        c = 1;
        b = 18;
        goto updateGauge;
    }
    if (a == 0x77) {                /* El otro ganó */
        if (HR(hResult) == 0xAA) {
            HR(hRoundVoid) = 1;
        } else {
            HR(hResult) = 0x77;
            HR(hGameState) = 0x01;
        }
        Call_BF0_send();
        return;
    }
    if (a == 0x94) {                /* pauseMultiplayerGame */
        if (is_master()) {
            Call_BF0_send();
            return;
        }
        wr(wPauseUnpauseSound, 1);
        HR(hPaused) = 1;
        HR(hSavedSerialTx) = HR(hSerialTx);
        HR(hSavedSerialRx) = 0;
        HR(hSerialTx) = 0;
        PrintPauseText();
        return;
    }

    b = a;
    if (a == 0) {
        c = 0x13;
        goto clearRest;
    }
    if (a & 0x80) {                 /* Nos mandan líneas de castigo */
        a &= 0x7F;
        if (a >= 5) {
            Call_BF0_send();
            return;
        }
        HR(hGarbageIn) = a;
        Call_BF0_noGarbageSend();
        return;
    }
    if (a >= 0x13) {
        Call_BF0_send();
        return;
    }
    c = (u8)(0x12 - b + 1);

updateGauge:
    a = 0x98;
    do {
        wr(hl, a);
        hl += 4;
        a = (u8)(a - 0x08);
    } while (--b);

clearRest:
    while (--c) {
        wr(hl, 0xF0);               /* Oculta el resto del medidor */
        hl += 4;
    }
    Call_BF0_send();
}

/* Aplica las líneas de castigo recibidas: sube la pila y mete renglones */
static void Call_C8C(void)
{
    u8 a = HR(hGarbagePending);
    if (!a) {
        a = HR(hGarbageIn);
        if (!a) return;
        HR(hGarbagePending) = a;
        HR(hGarbageIn) = 0;
        return;
    }
    if (!(a & 0x80)) return;
    u8 lines = a & 0x07;

    u16 hl = 0xC822;
    for (u8 c = lines; c; c--)
        hl -= 0x20;
    u16 de = 0xC822;
    for (u8 c = 17; c; c--) {
        for (u8 b = 10; b; b--) {
            wr(hl++, rd(de));
            de = lo_add(de, 1);
        }
        hl += 0x20 - 10;
        de += 0x20 - 10;
    }
    for (u8 c = lines; c; c--) {
        u16 src = 0xC400;
        for (u8 b = 10; b; b--)
            wr(hl++, rd(src++));
        hl += 0x20 - 10;
    }
    HR(hWipeCounter) = 0x02;
    HR(hGarbageApplied) = 0x02;
    HR(hGarbagePending) = 0;
}

/* Multiplayer gameplay */
void GameState_1A(void)
{
    wr(rIE, IEF_VBLANK);
    u16 hl = wOAMBuffer + 39 * 4;   /* Objeto 39: un corazón oculto */
    wr(hl++, 0);
    wr(hl, 0x50);
    hl = lo_add(hl, 1);
    wr(hl, TILE_HEART);
    hl = lo_add(hl, 1);
    wr(hl, 0x00);

    HandleStartSelect();
    if (soft_reset_requested()) return;
    if (HandlePausedMultiplayer()) return;
    RotateAndShiftPiece();
    DropPiece();
    CheckForCompletedRows();
    LockPieceIntoBackground();
    MoveBlocksDownAfterLineClear();
    Call_B9B();

    int reset = 0;
    if (HR(hWeWon)) {
        HR(hSerialTx) = 0x77;
        HR(hStackHeight) = 0x77;
        HR(hResult) = 0xAA;
        HR(hGameState) = 0x1B;
        HR(hTimer2) = 5;
        reset = 1;
    } else if (HR(hGameState) == 0x01) {   /* Nos llenamos: perdimos */
        HR(hSerialTx) = 0xAA;
        HR(hStackHeight) = 0xAA;
        HR(hResult) = 0x77;
        reset = 1;
    }
    if (reset) {
        HR(hGarbageOut) = 0;
        HR(hGarbageIn) = 0;
        HR(hGarbagePending) = 0;
        HR(hGarbageApplied) = 0;
        if (is_master())
            HR(hSendOnVBlank) = MASTER;
    }

    Call_BF0();
    Call_C8C();
}

/* 2P end of game jingle */
void GameState_1B(void)
{
    if (HR(hTimer1)) return;
    wr(rIE, IEF_VBLANK);
    HR(hSerialState) = 0x03;

    u8 result = HR(hResult);
    if ((result == 0x77 && HR(hSerialRx) == 0xAA) ||
        (result == 0xAA && HR(hSerialRx) == 0x77))
        HR(hRoundVoid) = 1;         /* Terminaron los dos a la vez */

    if (Call_113F(0x34, 0x43)) return;
    HR(hWipeCounter) = 0;
    HR(hGameState) = HR(hResult) == 0xAA ? 0x1D : 0x1E;
    HR(hTimer1) = 40;
    HR(hTimerC6) = 0x1D;
}

/* ---------------------------------------------------------------------- */
/* Pantallas de victoria y derrota                                         */
/* ---------------------------------------------------------------------- */

/* Dibuja C sellos de 2 × 2 tiles, desde el tile hTemp, en HL */
static void DrawVictoryStamps(u16 hl, u8 c)
{
    do {
        u8 a = HR(hTemp);
        u16 row = hl;
        for (int b = 2; b; b--) {
            wr(row, a++);
            wr((u16)(row + 1), a++);
            row += 0x20;
        }
        hl += 3;
    } while (--c);
}

/* Ventaja y deuce cuando alguno llega a 4 victorias */
static void Call_1085(void)
{
    u16 ours = hOurWins, theirs = hTheirWins;

    if (HR(hOurAdvantage)) {
        if (rd(ours) == 5) goto usFourWins;
        goto clearAdvantages;
    }
    if (HR(hTheirAdvantage)) {
        if (rd(theirs) == 5) goto themFourWins;
        goto clearAdvantages;
    }
    if (HR(hDeuce)) {
        u8 a = rd(ours);
        if (a == 4) HR(hOurAdvantage) = a;
        else        HR(hTheirAdvantage) = a;
        HR(hDeuce) = 0;
        return;
    }
    if (rd(ours) == 4) goto usFourWins;
    if (rd(theirs) != 4) return;

themFourWins:
    wr(theirs, 5);
    goto clearDeuce;
usFourWins:
    wr(ours, 5);
clearDeuce:
    HR(hDeuce) = 0;
clearAdvantages:
    HR(hOurAdvantage) = 0;
    HR(hTheirAdvantage) = 0;
}

/* B caracteres de DE en HL, subrayados en el renglón de abajo */
static void PrintUnderlinedText(u16 hl, u16 de, u8 b)
{
    u16 p = hl;
    for (u8 n = b; n; n--)
        wr(p++, rd(de++));
    p = (u16)(hl + 0x20);
    for (u8 n = b; n; n--)
        wr(p++, 0xB6);
}

static void DrawVictoryScreen(void)
{
    DisableLCD();
    LoadTilesFromHL(ROM_MultiplayerAndBuranTiles, 0x1000);
    ClearTilemap9800();
    LoadTilemap_rows(ROM_MultiplayerVictoryTopTilemap, 0x9800, 4);
    LoadTilemap_rows(ROM_MultiplayerVictoryTopTilemap + 4 * SCRN_X_B, 0x9980, 6);

    if (is_master()) {
        /* Nuestro nombre (Mario) va abajo */
        static const u8 luigi[5] = { 0xBD, 0xB2, 0x2E, 0xBE, 0x2E };
        static const u8 mario[5] = { 0xB4, 0xB5, 0xBB, 0x2E, 0xBC };
        for (int i = 0; i < 5; i++) {
            wr((u16)(0x9841 + i), luigi[i]);
            wr((u16)(0x9A01 + i), mario[i]);
        }
    }

    if (!HR(hRoundVoid))
        Call_1085();

    u8 a = HR(hOurWins);
    if (a) {
        if (a == 5) {
            PrintUnderlinedText(0x98A5, is_master() ? ROM_MarioWinsText : ROM_LuigiWinsText, 11);
            a = 4;
        }
        HR(hTemp) = is_master() ? 0x8F : 0x93;
        DrawVictoryStamps(0x99E7, a);
        if (HR(hOurAdvantage)) {
            HR(hTemp) = 0xAC;
            DrawVictoryStamps(0x99F0, 1);
            PrintUnderlinedText(0x98A6, ROM_AdvantageText, 9);
        }
    }

    a = HR(hTheirWins);
    if (a) {
        if (a == 5) {
            PrintUnderlinedText(0x98A5, is_master() ? ROM_LuigiWinsText : ROM_MarioWinsText, 11);
            a = 4;
        }
        HR(hTemp) = is_master() ? 0x93 : 0x8F;
        DrawVictoryStamps(0x9827, a);
        if (HR(hTheirAdvantage)) {
            HR(hTemp) = 0xAC;
            DrawVictoryStamps(0x9830, 1);
        }
    }

    if (HR(hDeuce))
        PrintUnderlinedText(0x98A7, ROM_DeuceText, 6);

    wr(rLCDC, 0xD3);
    ClearObjects();
}

static void ShowPushStart(void)
{
    if (HR(hOurWins) == 5) return;
    if (HR(hTheirWins) == 5) return;
    if (!is_master()) return;       /* Solo el Start del maestro cuenta */
    u16 hl = wOAMBuffer + 4 * 24, de = ROM_PushStartObjects;
    for (int b = 4 * 9; b; b--)
        wr(hl++, rd(de++));
}

static void HidePushStart(void)
{
    u16 hl = wOAMBuffer + 24 * 4;
    for (int b = 9; b; b--) {
        wr(hl, 0);
        hl += 4;
    }
}

/* Init victory */
void GameState_1D(void)
{
    if (HR(hTimer1)) return;
    if (!HR(hRoundVoid))
        HR(hOurWins)++;
    DrawVictoryScreen();
    LoadSprites(0xC200, is_master() ? ROM_MarioVictorySprites : ROM_LuigiVictorySprites, 3);
    HR(hTimer1) = 25;
    if (HR(hRoundVoid))
        wr(0xC220, 0x80);           /* Sin el perdedor llorando */
    RenderSprites(3);
    HR(hGameState) = 0x20;
    wr(wNewMusicID, 0x09);
    if (HR(hOurWins) == 5)
        wr(wNewMusicID, 0x11);
}

/* We lost */
void GameState_1E(void)
{
    if (HR(hTimer1)) return;
    if (!HR(hRoundVoid))
        HR(hTheirWins)++;
    DrawVictoryScreen();
    LoadSprites(0xC200, is_master() ? ROM_MarioDefeatSprites : ROM_LuigiDefeatSprites, 2);
    HR(hTimer1) = 25;
    if (HR(hRoundVoid))
        wr(0xC210, 0x80);
    RenderSprites(2);
    HR(hGameState) = 0x21;
    wr(wNewMusicID, 0x09);
    if (HR(hTheirWins) == 5)
        wr(wNewMusicID, 0x11);
}

static void AnimateVictoryScreen(void)
{
    if (!HR(hTimer1)) {
        HR(hTimerC6)--;
        HR(hTimer1) = 25;
        HidePushStart();
        u8 y = rd(0xC201) ^ 0x30;   /* Salta entre $50 y $60 */
        wr(0xC201, y);
        if (y == 0x60)
            ShowPushStart();
        u8 sprite = rd(0xC203) ^ 1;
        wr(0xC203, sprite);
        wr(0xC213, sprite);         /* Las dos mitades del personaje */
        wr(0xC211, y);
    }

    /* .animateSmallLoser */
    if (HR(hOurWins) == 5) {
        u8 t = HR(hTimerC6);
        if (t == 6) {
            wr(0xC220, 0x80);       /* .hideCrashSmoke */
            return;
        }
        if (t < 8) {
            u8 y = rd(0xC221);
            if (y >= 0x72) {        /* .spawnCrashSmoke */
                wr(0xC221, 0x69);
                wr(0xC223, 0x57);
                wr(wNewSquareSFXID, 0x06);
                return;
            }
            /* Sube de dos en dos y se salta $69, que hace de centinela */
            if (y == 0x69) return;
            wr(0xC221, (u8)(y + 2));
            return;
        }
    }

    /* .animateLoserCry */
    if (HR(hTimer2)) return;
    HR(hTimer2) = 15;
    wr(0xC223, rd(0xC223) ^ 1);
}

static void AnimateDefeatScreen(void)
{
    if (!HR(hTimer1)) {
        HR(hTimerC6)--;
        HR(hTimer1) = 25;
        HidePushStart();
        u8 y = rd(0xC211) ^ 0x08;   /* Entre $60 y $68 */
        wr(0xC211, y);
        if (y == 0x68)
            ShowPushStart();
        wr(0xC213, rd(0xC213) ^ 1);
    }

    /* .animateBigLoser */
    if (HR(hTheirWins) == 5) {
        u8 t = HR(hTimerC6);
        if (t == 5) {
            wr(0xC200, 0x80);       /* .hideCrashSmoke */
            return;
        }
        if (t == 6) {               /* .spawnCrashSmoke */
            wr(0xC200, 0x00);
            wr(0xC201, 0x61);
            wr(0xC203, 0x56);
            wr(wNewSquareSFXID, 0x06);
            return;
        }
        if (t < 8) {
            u8 y = rd(0xC201);
            if (y >= 0x72) {
                wr(0xC200, 0x80);
                return;
            }
            if (y == 0x61) return;
            wr(0xC201, (u8)(y + 4));    /* Se hunde 4 pixeles por cuadro */
            return;
        }
    }

    if (HR(hTimer2)) return;
    HR(hTimer2) = 15;
    wr(0xC203, rd(0xC203) ^ 1);
}

/*
 * GameState_20 y 21: el "LDH A, [hSerialInterruptTriggered] / JR Z, .out"
 * del original no mira el byte leído (LDH no toca las banderas): la bandera
 * Z viene del ADD A de TableJump con el número de estado, que nunca es cero
 * aquí. Así que el salto nunca se toma.
 */
static int end_screen_next_round(u8 our_wins)
{
    if (is_master()) {
        int go;
        if (our_wins == 5)
            go = HR(hTimerC6) == 0;
        else
            go = (HR(hJoyPressed) & PADF_START) != 0;
        if (!go) return 0;
        HR(hSerialTx) = 0x60;
        HR(hSendOnVBlank) = 0x60;
    } else if (HR(hSerialRx) != 0x60) {
        return 0;
    }
    HR(hGameState) = 0x1F;
    HR(hSerialInterruptTriggered) = 0x1F;   /* Así en el original */
    return 1;
}

/* 2P victory screen */
void GameState_20(void)
{
    wr(rIE, IEF_VBLANK);
    if (end_screen_next_round(HR(hOurWins))) return;
    AnimateVictoryScreen();
    RenderSprites(3);
}

/* 2P defeat screen */
void GameState_21(void)
{
    wr(rIE, IEF_VBLANK);
    if (end_screen_next_round(HR(hTheirWins))) return;
    AnimateDefeatScreen();
    RenderSprites(2);
}

/* Init next round */
void GameState_1F(void)
{
    wr(rIE, IEF_VBLANK);
    if (HR(hTimer1)) return;
    ClearObjects();
    HR(hRoundVoid) = 0;
    if (Call_113F(0x27, 0x79)) return;
    InitAudio();
    if (HR(hOurWins) != 5 && HR(hTheirWins) != 5)
        HR(hNotFirstRound) = 1;
    HR(hGameState) = 0x16;
}
