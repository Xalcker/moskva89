/*
 * Captura del nombre para la tabla de récords y los finales: el despegue del
 * Buran (Tipo B, nivel 9, altura 5) y los cohetes del Tipo A (100 000 puntos
 * o más). tetris.asm: GameState_15, 02, 03, 26-29, 2C-34 y auxiliares.
 */
#include "port.h"

#include "audio.h"

#define TILE_SPACE    0x2F
#define TILE_A        0x0A
#define TILE_TIMES    0x26  /* "×" */
#define TILE_HEART    0x27
#define TILE_ELLIPSIS 0x60

#define hBlink        0xFF9C
#define hEntryRow     0xFFC8  /* renglón del récord nuevo (1-3) */
#define hEntryColumn  0xFFC6  /* letra del nombre en edición (0-5) */
#define hEntryHi      0xFFC9  /* dirección de esa letra */
#define hEntryLo      0xFFCA

/* En el original espera HBlank antes de escribir en VRAM */
static void PrintCharacter(u16 hl, u8 b)
{
    wr(hl, b);
}

/* ---------------------------------------------------------------------- */
/* Récords                                                                 */
/* ---------------------------------------------------------------------- */

static void GameState_15_submitName(u16 hl, u16 de)
{
    PrintCharacter(hl, rd(de));
    SwitchMusic();
    HR(hNewTopScore) = 0;
    HR(hGameState) = HR(hGameType) == 0x37 ? 0x11 : 0x13;
}

static void GameState_15_movePointer(u16 de)
{
    HR(hEntryHi) = de >> 8;
    HR(hEntryLo) = de & 0xFF;
}

/* Entering topscore for either game type */
void GameState_15(void)
{
    u16 hl = 0x9800 + 0x20 * 15 + 4;
    for (u8 a = HR(hEntryRow); --a;)
        hl -= 0x20;
    hl += HR(hEntryColumn);
    u16 de = (u16)(HR(hEntryHi) << 8 | HR(hEntryLo));

    if (!HR(hTimer1)) {             /* Cursor parpadeante */
        HR(hTimer1) = 7;
        HR(hBlink) ^= 1;
        PrintCharacter(hl, HR(hBlink) ? TILE_SPACE : rd(de));
    }

    u8 b = HR(hJoyPressed);
    u8 c = HR(hJoyHeld);
    u8 last = HR(hHeartMode) ? TILE_HEART : TILE_TIMES;
    u8 a = 23;

    if ((b & PADF_UP) || (c & PADF_UP)) {
        if (!(b & PADF_UP)) {
            if (--HR(hKeyRepeatTimer)) return;
            a = 9;                  /* Autorepeat cada 9 cuadros */
        }
        HR(hKeyRepeatTimer) = a;
        a = rd(de);
        if (a == last)            a = TILE_SPACE;   /* Tras el último, el espacio */
        else if (a == TILE_SPACE) a = TILE_A;       /* Tras el espacio, la "a" */
        else                      a++;
        wr(de, a);
        wr(wNewSquareSFXID, 0x01);
        return;
    }

    if ((b & PADF_DOWN) || (c & PADF_DOWN)) {
        if (!(b & PADF_DOWN)) {
            if (--HR(hKeyRepeatTimer)) return;
            a = 9;
        }
        HR(hKeyRepeatTimer) = a;
        a = rd(de);
        if (a == TILE_A)          a = TILE_SPACE;
        else if (a == TILE_SPACE) a = last;
        else                      a--;
        wr(de, a);
        wr(wNewSquareSFXID, 0x01);
        return;
    }

    if (b & PADF_A) {
        PrintCharacter(hl, rd(de));     /* Para no dejar un hueco a mitad del parpadeo */
        wr(wNewSquareSFXID, 0x02);
        a = (u8)(HR(hEntryColumn) + 1);
        if (a == 6) {                   /* Máximo 6 letras */
            GameState_15_submitName(hl, de);
            return;
        }
        HR(hEntryColumn) = a;
        de++;
        if (rd(de) == TILE_ELLIPSIS)    /* Casilla nueva: empieza en "a" */
            wr(de, TILE_A);
        GameState_15_movePointer(de);
        return;
    }

    if (b & PADF_B) {
        if (!HR(hEntryColumn)) return;
        PrintCharacter(hl, rd(de));
        HR(hEntryColumn)--;
        de--;
        GameState_15_movePointer(de);
        return;
    }

    if (b & PADF_START)
        GameState_15_submitName(hl, de);
}

/* ---------------------------------------------------------------------- */
/* Escenario de lanzamiento                                                */
/* ---------------------------------------------------------------------- */

/* Una columna de B tiles de DE hacia abajo desde HL */
static void LoadTilemap9C00Row(u16 hl, u16 de, u8 b)
{
    do {
        wr(hl, rd(de++));
        hl += 0x20;
    } while (--b);
}

static void InitRocketLaunchGraphics(void)
{
    DisableLCD();
    LoadTilesFromHL(ROM_MultiplayerAndBuranTiles, 256 * 16);   /* Copia de más */
    ClearTilemap(0x9FFF);
    LoadTilemap_rows(ROM_BuranBackdropTilemap, 0x9DC0, 4);
    LoadTilemap9C00Row(0x9CEC, ROM_RightTowerLeftSideTilemap, 7);
    LoadTilemap9C00Row(0x9CED, ROM_RightTowerRightSideTilemap, 7);
}

/* Parpadeo del humo del lanzamiento */
static void Call_13FA(void)
{
    if (HR(hTimer2)) return;
    HR(hTimer2) = 10;
    wr(wNewNoiseSFXID, 0x03);
    wr(0xC210, rd(0xC210) ^ 0x80);
    wr(0xC220, rd(0xC220) ^ 0x80);
    RenderSprites(3);
}

/* Init Buran */
void GameState_26(void)
{
    InitRocketLaunchGraphics();
    LoadTilemap9C00Row(0x9CE6, ROM_LeftTowerLeftSideTilemap, 7);
    LoadTilemap9C00Row(0x9CE7, ROM_LeftTowerRightSideTilemap, 7);
    wr(0x9D08, 0x72);               /* Brazos de la torre */
    wr(0x9D09, 0xC4);
    wr(0x9D28, 0xB7);
    wr(0x9D29, 0xB8);
    LoadSprites(0xC200, ROM_BuranLaunchSprites, 3);
    RenderSprites(3);
    wr(rLCDC, 0xDB);                /* LCD encendido, tilemap en $9C00 */
    HR(hTimer1) = 187;
    HR(hGameState) = 0x27;
    wr(wNewMusicID, 0x10);
}

/* Prepare Buran launch */
void GameState_27(void)
{
    if (HR(hTimer1)) return;
    wr(0xC210, 0x00);               /* Humo */
    wr(0xC220, 0x00);
    HR(hTimer1) = 255;
    HR(hGameState) = 0x28;
}

/* Buran ignition */
void GameState_28(void)
{
    if (HR(hTimer1)) {
        Call_13FA();
        return;
    }
    HR(hGameState) = 0x29;
    wr(0xC213, 0x35);
    wr(0xC223, 0x35);
    HR(hTimer1) = 255;
    FillPlayingFieldAndWipe(TILE_SPACE);
}

/* Buran ignition for real this time */
void GameState_29(void)
{
    if (HR(hTimer1)) {
        Call_13FA();
        return;
    }
    HR(hGameState) = 0x02;
    PrintCharacter(0x9D08, TILE_SPACE);     /* Retira los brazos */
    PrintCharacter(0x9D09, TILE_SPACE);
    PrintCharacter(0x9D28, TILE_SPACE);
    PrintCharacter(0x9D29, TILE_SPACE);
}

/* Buran liftoff */
void GameState_02(void)
{
    if (HR(hTimer1)) {
        Call_13FA();
        return;
    }
    HR(hTimer1) = 10;
    u8 y = (u8)(rd(0xC201) - 1);
    wr(0xC201, y);
    if (y != 0x58) {
        Call_13FA();
        return;
    }
    wr(0xC210, 0x00);
    wr(0xC211, (u8)(y + 0x20));
    wr(0xC212, 0x4C);
    wr(0xC213, 0x40);
    wr(0xC220, 0x80);
    RenderSprites(3);
    HR(hGameState) = 0x03;
    wr(wNewNoiseSFXID, 0x04);
}

/* Fuego del motor: alterna el sprite cada 6 cuadros */
static void animate_exhaust(void)
{
    if (!HR(hTimer2)) {
        HR(hTimer2) = 6;
        wr(0xC213, rd(0xC213) ^ 0x01);
    }
    RenderSprites(3);
}

/* Buran rising */
void GameState_03(void)
{
    if (HR(hTimer1)) {
        animate_exhaust();
        return;
    }
    HR(hTimer1) = 10;
    wr(0xC211, (u8)(rd(0xC211) - 1));
    u8 y = (u8)(rd(0xC201) - 1);
    wr(0xC201, y);
    if (y != 0xD0) {
        animate_exhaust();
        return;
    }
    HR(hEntryHi) = 0x9C;            /* Aquí apunta al texto de felicitación */
    HR(hEntryLo) = 0x82;
    HR(hGameState) = 0x2C;
}

/* Print congratulations, una letra cada 6 cuadros */
void GameState_2C(void)
{
    static const u16 congratulations = 0x12F5;  /* GameState_2C.data_12F5 */

    if (HR(hTimer1)) return;
    HR(hTimer1) = 6;
    u16 de = (u16)(congratulations + (u8)(HR(hEntryLo) - 0x82));
    u16 hl = (u16)(HR(hEntryHi) << 8 | HR(hEntryLo));
    PrintCharacter(hl, rd(de));
    PrintCharacter((u16)(hl + 0x20), 0xB6);     /* Subrayado */
    hl++;
    wr(wNewSquareSFXID, 0x02);
    HR(hEntryHi) = hl >> 8;
    HR(hEntryLo) = hl & 0xFF;
    if ((hl & 0xFF) != 0x92) return;
    HR(hTimer1) = 0xFF;
    HR(hGameState) = 0x2D;
}

/* Congratulations */
void GameState_2D(void)
{
    if (HR(hTimer1)) return;
    DisableLCD();
    LoadGameplayTiles();
    ClearLineClearsList();
    wr(rLCDC, 0x93);
    HR(hGameState) = 0x05;
}

/* ---------------------------------------------------------------------- */
/* Cohetes del Tipo A                                                      */
/* ---------------------------------------------------------------------- */

/* Game over screen leading to bonus ending */
void GameState_34(void)
{
    if (HR(hTimer1)) return;
    HR(hGameState) = 0x2E;
}

/* Init rocket launch */
void GameState_2E(void)
{
    InitRocketLaunchGraphics();
    LoadSprites(0xC200, ROM_RocketLaunchSprites, 3);
    wr(0xC203, HR(hRocketSpriteIndex));     /* Cohete según el puntaje */
    RenderSprites(3);
    HR(hRocketSpriteIndex) = 0;
    wr(rLCDC, 0xDB);
    HR(hTimer1) = 187;
    HR(hGameState) = 0x2F;
    wr(wNewMusicID, 0x10);
}

/* Rocket */
void GameState_2F(void)
{
    if (HR(hTimer1)) return;
    wr(0xC210, 0x00);
    wr(0xC220, 0x00);
    HR(hTimer1) = 160;
    HR(hGameState) = 0x30;
}

/* Rocket ignition */
void GameState_30(void)
{
    if (HR(hTimer1)) {
        Call_13FA();
        return;
    }
    HR(hGameState) = 0x31;
    HR(hTimer1) = 128;
    FillPlayingFieldAndWipe(TILE_SPACE);
}

/* Rocket liftoff */
void GameState_31(void)
{
    if (HR(hTimer1)) {
        Call_13FA();
        return;
    }
    HR(hTimer1) = 10;
    u8 y = (u8)(rd(0xC201) - 1);
    wr(0xC201, y);
    if (y != 0x6A) {
        Call_13FA();
        return;
    }
    wr(0xC210, 0x00);
    wr(0xC211, (u8)(y + 0x10));
    wr(0xC212, 0x54);
    wr(0xC213, 0x5C);
    wr(0xC220, 0x80);
    RenderSprites(3);
    HR(hGameState) = 0x32;
    wr(wNewNoiseSFXID, 0x04);
}

/* Rocket main engine fire */
void GameState_32(void)
{
    if (HR(hTimer1)) {
        animate_exhaust();
        return;
    }
    HR(hTimer1) = 10;
    wr(0xC211, (u8)(rd(0xC211) - 1));
    u8 y = (u8)(rd(0xC201) - 1);
    wr(0xC201, y);
    if (y != 0xE0) {
        animate_exhaust();
        return;
    }
    HR(hGameState) = 0x33;
}

/* End of bonus scene */
void GameState_33(void)
{
    DisableLCD();
    LoadGameplayTiles();
    InitAudio();
    ClearLineClearsList();
    wr(rLCDC, 0x93);
    HR(hGameState) = 0x10;
}
