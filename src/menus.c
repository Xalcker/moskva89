/*
 * Menús: tipo de juego y música, selección de nivel/altura y la tabla de
 * récords (tetris.asm: GameState_08, 0E, 0F, 10-14 y rutinas auxiliares).
 */
#include "port.h"

#define TILE_ELLIPSIS 0x60      /* "…", relleno de los campos vacíos */
#define TILE_A        0x0A      /* "a" */

u8 ReadJoypadAndBlinkCursor(u16 de)
{
    u8 b = HR(hJoyPressed);
    if (HR(hTimer1)) return b;
    HR(hTimer1) = 16;
    wr(de, rd(de) ^ 0x80);
    return b;
}

/* UpdateDigitCursor.afterSFX: coloca un cursor de dígito. HL es la lista de
 * coordenadas (Y, X), DE la Y del sprite y A el índice; el sprite muestra el
 * dígito A. */
void UpdateDigitCursor_afterSFX(u16 hl, u16 de, u8 a)
{
    hl = (u16)(hl + (u8)(a + a));
    wr(de++, rd(hl++));
    wr(de++, rd(hl));
    wr(de, (u8)(a + 0x20));
}

static void UpdateDigitCursor(u16 hl, u16 de, u8 a)
{
    wr(wNewSquareSFXID, 0x01);
    UpdateDigitCursor_afterSFX(hl, de, a);
}

void SwitchMusic(void)
{
    u8 a = (u8)(HR(hMusicType) - 0x17);
    if (a == 0x08) a = 0xFF;    /* "OFF": sin música */
    wr(wNewMusicID, a);
}

/* PositionMusicTypeSprite.positionSprite: escribe Y, X y el sprite del tipo
 * de música a partir de DE, sin el efecto de sonido. Devuelve DE. */
u16 PositionMusicTypeSprite_positionSprite(u16 de)
{
    u8 a = HR(hMusicType);
    u16 hl = (u16)(ROM_MusicTypeSpriteCoordinates + (u8)((u8)(a - 0x1C) * 2));
    wr(de++, rd(hl++));
    wr(de++, rd(hl));
    wr(de++, a);
    return de;
}

static u16 PositionMusicTypeSprite(u16 de)
{
    wr(wNewSquareSFXID, 0x01);
    return PositionMusicTypeSprite_positionSprite(de);
}

/* ---------------------------------------------------------------------- */
/* Tabla de récords                                                        */
/* ---------------------------------------------------------------------- */

static void ClearTopScoreFields(void)
{
    u16 hl = 0xC9A4;
    for (int c = 3; c; c--) {
        u16 p = hl;
        for (int b = 14; b; b--)    /* Dos campos de 6 con 2 espacios */
            wr(p++, TILE_ELLIPSIS);
        hl += 0x20;
    }
}

/* Imprime un número BCD de 3 bytes de HL (hacia atrás) en DE. Los ceros a la
 * izquierda no se imprimen: simplemente se salta el tile (solo avanza E). */
static void PrintTopScore(u16 hl, u16 de)
{
    u8 b = 3, a;
#define INC_E() (de = (u16)((de & 0xFF00) | (u8)(de + 1)))
    for (;;) {
        if (rd(hl) & 0xF0) goto printFirstDigit;
        INC_E();
        a = rd(hl--) & 0x0F;
        if (a) goto printSecondDigit;
        INC_E();
        if (--b == 0) return;
    }

printFirstDigit:
    wr(de, (u8)((rd(hl) & 0xF0) >> 4));
    INC_E();
    a = rd(hl--) & 0x0F;
printSecondDigit:
    wr(de, a);
    INC_E();
    if (--b) goto printFirstDigit;
#undef INC_E
}

/* Copia B bytes de HL a DE, ambos hacia atrás */
static void CopyBytesBackwards(u16 *hl, u16 *de, u8 b)
{
    do {
        wr((*de)--, rd((*hl)--));
    } while (--b);
}

/* DE apunta al byte más significativo del primer récord del nivel elegido */
static void UpdateTopScores(u16 de)
{
    HR(hTopScorePointerHi) = de >> 8;
    HR(hTopScorePointerLo) = de & 0xFF;

    u8 c = 3;
    for (;;) {                  /* .checkScoreAgainstTopScores */
        u16 hl = wScore + 2;
        u16 saved_de = de;
        int new_top = 0;
        for (u8 b = 3; b; b--) {
            u8 top = rd(de), score = rd(hl);
            if (top < score) { new_top = 1; break; }
            if (top != score) break;
            hl = (u16)((hl & 0xFF00) | (u8)(hl - 1));   /* dec l */
            de--;
        }
        de = saved_de;
        if (new_top) goto newTopScore;
        de += 3;
        if (--c == 0) goto printTopScores;
    }

newTopScore: {
        de = (u16)(HR(hTopScorePointerHi) << 8 | HR(hTopScorePointerLo));
        u16 pointer = de;
        u8 saved_c = c;
        u16 hl = (u16)(de + 6);
        de = hl;
        hl -= 3;
        while (--c)             /* Corre los récords de abajo un lugar */
            CopyBytesBackwards(&hl, &de, 3);

        hl = wScore + 2;
        for (u8 b = 3; b; b--) {
            wr(de, rd(hl--));
            de = (u16)((de & 0xFF00) | (u8)(de - 1));   /* dec e */
        }

        c = saved_c;
        de = pointer;
        HR(0xFFC8) = c;
        hl = (u16)(de + 0x12);
        de = (u16)(hl + 6);
        while (--c)             /* Igual con los nombres */
            CopyBytesBackwards(&hl, &de, 6);

        for (u8 b = 5; b; b--)
            wr(de--, TILE_ELLIPSIS);
        wr(de, TILE_A);
        HR(0xFFC9) = de >> 8;
        HR(0xFFCA) = de & 0xFF;
        HR(0xFF9C) = 0;
        HR(0xFFC6) = 0;
        wr(wNewMusicID, 0x01);
        HR(hNewTopScore) = 0x01;
    }

printTopScores: {
        de = 0xC9AC;
        u16 hl = (u16)(HR(hTopScorePointerHi) << 8 | HR(hTopScorePointerLo));
        for (int b = 3; b; b--) {
            PrintTopScore(hl, de);
            de += 0x20;
            hl += 3;
        }

        hl -= 2;
        de = 0xC9A4;
        for (int b = 3; b; b--) {
            u16 row = de;
            for (int n = 6; n; n--) {
                u8 a = rd(hl++);
                if (!a) break;  /* Los nombres terminan en cero */
                wr(row++, a);
            }
            de += 0x20;
        }

        ClearScoreAndStats();
        HR(hRedrawTopScoresDuringVBlank) = 1;
    }
}

void UpdateTypeATopScores(void)
{
    ClearTopScoreFields();
    u16 hl = (u16)(wTypeATopScores + HR(hTypeALevel) * 3 * (6 + 3));
    UpdateTopScores((u16)(hl + 2));
}

void UpdateTypeBTopScores(void)
{
    ClearTopScoreFields();
    u16 hl = (u16)(wTypeBTopScores + HR(hTypeBLevel) * 3 * 6 * (6 + 3));
    hl = (u16)(hl + HR(hTypeBStartHeight) * 0x1B);
    UpdateTopScores((u16)(hl + 2));
}

/* Copia los récords del búfer ($C9A4) al tilemap ($99A4) */
void DrawTopScoresToVRAM(void)
{
    if (!HR(hRedrawTopScoresDuringVBlank)) return;

    u16 hl = 0x99A4, de = 0xC9A4;
    u8 c = 6;                   /* 3 renglones con dos campos */
    for (;;) {
        u16 row = hl;
        for (;;) {              /* .fieldLoop */
            for (int b = 6; b; b--) {
                wr(hl++, rd(de));
                de = (u16)((de & 0xFF00) | (u8)(de + 1));   /* inc e */
            }
            /* Dos espacios entre nombre y puntaje (inc e / inc l) */
            de = (u16)((de & 0xFF00) | (u8)(de + 2));
            hl = (u16)((hl & 0xFF00) | (u8)(hl + 2));
            if (--c == 0) {
                HR(hRedrawTopScoresDuringVBlank) = 0;
                return;
            }
            if (!(c & 1)) break;
        }
        hl = (u16)(row + 0x20);
        de = (u16)(hl + 0x3000);
    }
}

/* ---------------------------------------------------------------------- */
/* Tipo de juego y música                                                  */
/* ---------------------------------------------------------------------- */

/* Init Game Type/Music Type selection screen */
void GameState_08(void)
{
    wr(rIE, IEF_VBLANK);
    wr(rSB, 0);
    wr(rSC, 0);
    wr(rIF, 0);
    GameState_08_loadTiles();
}

/* GameState_08.loadTiles: también lo usa el menú de música del modo 2P */
void GameState_08_loadTiles(void)
{
    DisableLCD();
    LoadGameplayTiles();
    LoadTilemap_to9800(ROM_ConfigScreenTilemap);
    ClearObjects();
    LoadSprites(0xC200, ROM_Data_26CF, 2);
    u16 de = PositionMusicTypeSprite(0xC201);

    u8 a = HR(hGameType);
    de = (u16)((de & 0xFF00) | 0x12);   /* $C212: X del cursor = tipo de juego */
    wr(de++, a);
    wr(de, a == 0x37 ? 0x1C : 0x1D);    /* Sprite "A-TYPE" o "B-TYPE" */
    RenderCursors();
    SwitchMusic();
    wr(rLCDC, 0xD3);
    HR(hGameState) = 0x0E;
}

static void GameState_0E_nextState(u16 de, u8 state)
{
    HR(hGameState) = state;
    wr(de, 0);                  /* Deja el cursor visible */
    RenderCursors();
}

static void GameState_0E_pressedStart(u16 de)
{
    wr(wNewSquareSFXID, 0x02);
    GameState_0E_nextState(de, HR(hGameType) == 0x37 ? 0x10 : 0x12);
}

/* Select Game Type */
void GameState_0E(void)
{
    u16 de = 0xC210;
    u8 b = ReadJoypadAndBlinkCursor(de);
    u8 a = HR(hGameType);

    if (b & PADF_START) { GameState_0E_pressedStart(de); return; }
    if (b & PADF_A)     { GameState_0E_nextState(de, 0x0F); return; }

    de += 2;                    /* X del sprite */
    u8 sprite;
    if (b & PADF_RIGHT) {
        if (a == 0x77) { RenderCursors(); return; }
        a = 0x77;
        sprite = 0x1D;
    } else if (b & PADF_LEFT) {
        if (a == 0x37) { RenderCursors(); return; }
        a = 0x37;
        sprite = 0x1C;
    } else {
        RenderCursors();
        return;
    }

    HR(hGameType) = a;
    wr(wNewSquareSFXID, 0x01);
    wr(de++, a);
    wr(de, sprite);
    RenderCursors();
}

static void GameState_0F_updateCursor(u8 a)
{
    HR(hMusicType) = a;
    PositionMusicTypeSprite(0xC201);
    SwitchMusic();
    RenderCursors();
}

/* Select Music Type */
void GameState_0F(void)
{
    u16 de = 0xC200;
    u8 b = ReadJoypadAndBlinkCursor(de);
    u8 a = HR(hMusicType);

    if (b & (PADF_START | PADF_A)) {
        GameState_0E_pressedStart(de);
        return;
    }
    if ((b & PADF_B) && !HR(hIsMultiplayer)) {
        GameState_0E_nextState(de, 0x0E);
        return;
    }

    /* .handleDPad (en multijugador B cae aquí) */
    if (b & PADF_RIGHT) {
        if (a == 0x1D || a == 0x1F) { RenderCursors(); return; }
        GameState_0F_updateCursor((u8)(a + 1));
    } else if (b & PADF_LEFT) {
        if (a == 0x1C || a == 0x1E) { RenderCursors(); return; }
        GameState_0F_updateCursor((u8)(a - 1));
    } else if (b & PADF_UP) {
        if (a < 0x1E) { RenderCursors(); return; }
        GameState_0F_updateCursor((u8)(a - 2));
    } else if (b & PADF_DOWN) {
        if (a >= 0x1E) { RenderCursors(); return; }
        GameState_0F_updateCursor((u8)(a + 2));
    } else {
        RenderCursors();
    }
}

/* ---------------------------------------------------------------------- */
/* Selección de nivel                                                      */
/* ---------------------------------------------------------------------- */

/* Init Type A difficulty selection */
void GameState_10(void)
{
    DisableLCD();
    LoadTilemap_to9800(ROM_TypeADifficultyTilemap);
    ClearTopScoreFields();
    ClearObjects();
    LoadSprites(0xC200, ROM_Data_26DB, 1);
    UpdateDigitCursor(ROM_Data_1615, 0xC201, HR(hTypeALevel));
    RenderCursors();
    UpdateTypeATopScores();
    DrawTopScoresToVRAM();
    wr(rLCDC, 0xD3);
    HR(hGameState) = 0x11;
    if (HR(hNewTopScore)) {
        HR(hGameState) = 0x15;
        return;
    }
    SwitchMusic();
}

/* Movimiento en una cuadrícula de `cols` columnas y `max + 1` casillas */
static int grid_move(u8 b, u8 *a, u8 cols, u8 max)
{
    if (b & PADF_RIGHT) {
        if (*a == max) return 0;
        (*a)++;
    } else if (b & PADF_LEFT) {
        if (*a == 0) return 0;
        (*a)--;
    } else if (b & PADF_UP) {
        if (*a < cols) return 0;
        *a -= cols;
    } else if (b & PADF_DOWN) {
        if (*a >= cols) return 0;
        *a += cols;
    } else {
        return 0;
    }
    return 1;
}

/* Type A level selection */
void GameState_11(void)
{
    u16 de = 0xC200;
    u8 b = ReadJoypadAndBlinkCursor(de);

    if (b & (PADF_START | PADF_A)) { HR(hGameState) = 0x0A; return; }
    if (b & PADF_B)                { HR(hGameState) = 0x08; return; }

    u8 a = HR(hTypeALevel);
    if (grid_move(b, &a, 5, 9)) {
        HR(hTypeALevel) = a;
        UpdateDigitCursor(ROM_Data_1615, 0xC201, a);
        UpdateTypeATopScores();
    }
    RenderCursors();
}

/* Init Type B difficulty selection */
void GameState_12(void)
{
    DisableLCD();
    LoadTilemap_to9800(ROM_TypeBDifficultyTilemap);
    ClearObjects();
    LoadSprites(0xC200, ROM_Data_26E1, 2);
    UpdateDigitCursor(ROM_Data_16D2, 0xC201, HR(hTypeBLevel));
    UpdateDigitCursor(ROM_Data_1741, 0xC211, HR(hTypeBStartHeight));
    RenderCursors();
    UpdateTypeBTopScores();
    DrawTopScoresToVRAM();
    wr(rLCDC, 0xD3);
    HR(hGameState) = 0x13;
    if (HR(hNewTopScore)) {
        HR(hGameState) = 0x15;
        return;
    }
    SwitchMusic();
}

/* Call_1675 / Call_16E6: cambia de estado y deja visible el cursor */
static void change_state_show_cursor(u16 de, u8 state)
{
    HR(hGameState) = state;
    wr(de, 0);
}

/* Type B level selection */
void GameState_13(void)
{
    u16 de = 0xC200;
    u8 b = ReadJoypadAndBlinkCursor(de);

    if (b & PADF_START) { change_state_show_cursor(de, 0x0A); return; }
    if (b & PADF_A)     { change_state_show_cursor(de, 0x14); return; }
    if (b & PADF_B)     { change_state_show_cursor(de, 0x08); return; }

    u8 a = HR(hTypeBLevel);
    if (grid_move(b, &a, 5, 9)) {
        HR(hTypeBLevel) = a;
        UpdateDigitCursor(ROM_Data_16D2, 0xC201, a);
        UpdateTypeBTopScores();
    }
    RenderCursors();
}

/* Type B start height selection */
void GameState_14(void)
{
    u16 de = 0xC210;
    u8 b = ReadJoypadAndBlinkCursor(de);

    if (b & (PADF_START | PADF_A)) { change_state_show_cursor(de, 0x0A); return; }
    if (b & PADF_B)                { change_state_show_cursor(de, 0x13); return; }

    u8 a = HR(hTypeBStartHeight);
    if (grid_move(b, &a, 3, 5)) {
        HR(hTypeBStartHeight) = a;
        UpdateDigitCursor(ROM_Data_1741, 0xC211, a);
        UpdateTypeBTopScores();
    }
    RenderCursors();
}
