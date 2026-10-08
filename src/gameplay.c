/*
 * Gameplay de un jugador (tetris.asm): inicio de partida, piezas, gravedad,
 * rotación, colisiones, líneas completas, barridos del campo, puntaje,
 * pausa, demos, game over y el final con bailarines del Tipo B.
 *
 * El campo de juego existe dos veces: en el tilemap ($9800) y en un búfer en
 * WRAM ($C800, es decir, +$3000). La lógica trabaja sobre el búfer y los
 * "barridos" (PlayingFieldWipe) lo copian a VRAM un renglón por cuadro.
 */
#include "port.h"

#include "audio.h"

#define TILE_SPACE 0x2F
#define TILE_ZERO  0x00
#define TILE_HEART 0x27

/* Bytes de HRAM sin nombre en el desensamblado */
#define hLockState      0xFF98  /* 1 = pieza fijándose, 2 = buscar líneas, 3 = animación */
#define hLineClearFlash 0xFF9C  /* paso de la animación de líneas */
#define hCollision      0xFF9B
#define hStartLevel     0xFF9F
#define hTemp           0xFFA0
#define hTileY          0xFFB2
#define hTileX          0xFFB3
#define hTileAddrLo     0xFFB4
#define hTileAddrHi     0xFFB5
#define hPrintStarted   0xFFE0  /* PrintNumber ya pasó los ceros a la izquierda */
#define hTopOutCounter  0xFFFB  /* reusa hTopScorePointerHi */

/* ---------------------------------------------------------------------- */
/* Números y texto                                                         */
/* ---------------------------------------------------------------------- */

/* Suma el BCD de DE al número de seis dígitos en [HL] (satura en 999999) */
void AddBCD(u16 hl, u16 de)
{
    int carry = 0;
    wr(hl, add_daa(rd(hl), de & 0xFF, &carry)); hl++;
    wr(hl, add_daa(rd(hl), de >> 8, &carry));   hl++;
    wr(hl, add_daa(rd(hl), 0, &carry));
    HR(hPrintStarted) = 1;
    if (!carry) return;
    wr(hl--, 0x99);
    wr(hl--, 0x99);
    wr(hl, 0x99);
}

/* Imprime C pares de dígitos BCD desde DE (el más significativo, hacia atrás)
 * en HL. Los ceros a la izquierda se imprimen como espacios. */
void PrintNumber(u16 hl, u16 de, u8 c)
{
    HR(hPrintStarted) = 0;
    do {
        u8 b = rd(de);
        u8 a = swap8(b) & 0x0F;
        if (a) HR(hPrintStarted) = 1;
        else   a = HR(hPrintStarted) ? TILE_ZERO : TILE_SPACE;
        wr(hl++, a);

        a = b & 0x0F;
        if (a) HR(hPrintStarted) = 1;
        else if (HR(hPrintStarted)) a = TILE_ZERO;
        else a = (c == 1) ? TILE_ZERO : TILE_SPACE;  /* las unidades siempre */
        wr(hl++, a);

        de = lo_add(de, -1);    /* dec e */
    } while (--c);
    HR(hPrintStarted) = 0;
}

void PrintSixDigitNumber(u16 hl, u16 de)
{
    PrintNumber(hl, de, 3);
}

void PrintScore(u16 hl, u16 de)
{
    if (!HR(hPrintStarted)) return;
    PrintSixDigitNumber(hl, de);
}

/* Tile del fondo bajo las coordenadas de objeto (hTileY, hTileX) */
u16 _LookupTile(void)
{
    u8 a = (u8)(HR(hTileY) - 0x10) >> 3;
    u16 hl = 0x9800;
    for (int b = 0x20; b; b--)
        hl += a;
    hl += (u8)(HR(hTileX) - 0x08) >> 3;
    HR(hTileAddrHi) = hl >> 8;
    HR(hTileAddrLo) = hl & 0xFF;
    return hl;
}

void CopyUntilFF(u16 hl, u16 de)
{
    for (u8 a; (a = rd(de)) != 0xFF; de++)
        wr(hl++, a);
}

/* Copia renglones de 8 tiles de DE a HL, C renglones */
void Call_1F7D(u16 hl, u16 de, u8 c)
{
    do {
        u16 row = hl;
        for (int b = 8; b; b--)
            wr(row++, rd(de++));
        hl += 0x20;
    } while (--c);
}

/* Copia renglones de 10 tiles hasta encontrar $FF y empieza un barrido */
void LoadPlayingFieldTilemap(u16 hl, u16 de)
{
    for (;;) {
        u16 row = hl;
        for (int b = 10; b; b--) {
            u8 a = rd(de);
            if (a == 0xFF) {
                HR(hWipeCounter) = 0x02;
                return;
            }
            wr(row++, a);
            de++;
        }
        hl += 0x20;
    }
}

void FillPlayingFieldAndWipe(u8 a)
{
    HR(hWipeCounter) = 0x02;
    FillPlayingFieldAndWipe_fill(a);
}

/* FillPlayingFieldAndWipe.fill: solo rellena el búfer */
void FillPlayingFieldAndWipe_fill(u8 a)
{
    u16 hl = 0xC802;
    for (int c = 18; c; c--) {
        u16 row = hl;
        for (int b = 10; b; b--)
            wr(row++, a);
        hl += 0x20;
    }
}

void Call_1FF2(void)
{
    u16 hl = 0xCBC2;
    for (int c = 2; c; c--) {
        for (int b = 10; b; b--)
            wr(hl++, TILE_SPACE);
        hl += 0x20 - 10;
    }
}

/* ---------------------------------------------------------------------- */
/* Inicio de partida                                                       */
/* ---------------------------------------------------------------------- */

void LookupGravity(void)
{
    u8 e = HR(hLevel);
    if (HR(hHeartMode)) {
        u8 a = (u8)(10 + e);
        if (a >= 21) a = 20;    /* La gravedad tope es la del nivel 20 */
        e = a;
    }
    u8 frames = rd(ROM_FramesPerDropTable + e);
    HR(hDropTimer) = frames;
    HR(hFramesPerDrop) = frames;
}

/* En el demo la basura del Tipo B es fija */
static void InitDemoGarbage(void)
{
    u16 hl = 0x99C2, de = ROM_TypeBDemoGarbage;
    for (int c = 4; c; c--) {
        u16 p = hl;
        for (int b = 10; b; b--) {
            u8 a = rd(de);
            wr(p, a);
            wr((u16)(p + 0x3000), rd(de));
            p = lo_add(p, 1);
            de++;
        }
        hl += 0x20;
    }
}

/* Ciclos aproximados de una vuelta de los bucles que "gastan" DIV */
#define GARBAGE_LOOP_CYCLES 40
#define PIECE_LOOP_CYCLES   56

/* A renglones de basura aleatoria, subiendo desde HL con el paso DE */
void InitGarbage(u8 a, u16 de, u16 hl)
{
    for (u8 b = a; --b;)
        hl += de;

    for (;;) {                  /* .fillLoop */
        u8 b = rd(rDIV);
        a = 0x80;
        /* Alterna entre bloque ($80) y hueco mientras cuenta B hasta cero: en
         * la práctica, 50 % de probabilidad para cada uno. */
        for (;;) {
            gb.cycles += GARBAGE_LOOP_CYCLES;
            if (--b == 0) break;
            a = (a == 0x80) ? TILE_SPACE : 0x80;
        }

        if (a == TILE_SPACE)
            HR(hTemp) = a;
        else
            a = (u8)((rd(rDIV) & 0x07) | 0x80);

        /* Si el renglón no tuvo huecos, la última casilla queda vacía */
        if ((hl & 0x0F) == 0x0B && HR(hTemp) != TILE_SPACE)
            a = TILE_SPACE;

        wr(hl, a);
        wr(HR(hIsMultiplayer) ? hl : (u16)(hl + 0x3000), a);
        hl++;

        if ((hl & 0x0F) != 0x0C)
            continue;
        HR(hTemp) = 0;
        if ((hl >> 8 & 0x0F) == 0x0A && (hl & 0xFF) == 0x2C)
            return;
        hl += 0x20 - 10;
    }
}

/* Init game */
void GameState_0A(void)
{
    DisableLCD();
    wr(0xC210, 0);
    HR(hLockState) = 0;
    HR(hLineClearFlash) = 0;
    HR(hCollision) = 0;
    HR(hTopScorePointerHi) = 0;
    HR(hStartLevel) = 0;
    FillPlayingFieldAndWipe(TILE_SPACE);
    Call_1FF2();
    ClearScoreAndStats();
    HR(hWipeCounter) = 0;
    ClearObjects();

    u16 de, level;
    u8 a;
    if (HR(hGameType) == 0x77) {
        de = ROM_TypeBGameplayTilemap;
        level = hTypeBLevel;
        a = 0x50;
    } else {
        de = ROM_TypeAGameplayTilemap;
        level = hTypeALevel;
        a = 0xF1;
    }
    HR(hLevelTilemapPointerLo) = a;
    HR(hLevel) = HR(level);
    LoadTilemap_to9800(de);
    LoadTilemap_toHL(de, 0x9C00);
    Call_1F7D(0x9C63, ROM_PauseMessageTilemap, 10);

    u16 hl = (u16)(0x9800 | HR(hLevelTilemapPointerLo));
    wr(hl, HR(hLevel));
    hl = (u16)(0x9C00 | (hl & 0xFF));
    wr(hl, HR(hLevel));
    if (HR(hHeartMode)) {
        hl++;
        wr(hl, TILE_HEART);
        wr((u16)(0x9800 | (hl & 0xFF)), TILE_HEART);
    }

    CopyUntilFF(0xC200, ROM_ActivePieceSprite);
    CopyUntilFF(0xC210, ROM_PreviewPieceSprite);

    a = HR(hGameType) == 0x77 ? 0x25 : 0x00;    /* El Tipo B empieza en 25 líneas */
    HR(hLines) = a;
    a &= 0x0F;
    wr(0x9951, a);
    if (a) wr(0x9950, 0x02);

    LookupGravity();
    if (rd(wHidePreviewPiece))
        wr(0xC210, 0x80);
    NextPiece();
    NextPiece();
    NextPiece();
    RenderActivePieceSprite();
    HR(hTemp) = 0;

    if (HR(hGameType) == 0x77) {
        HR(hDropTimer) = 0x34;
        a = HR(hTypeBStartHeight);
        wr(0x98B0, a);              /* La altura, a la derecha */
        wr(0x9CB0, a);
        if (a) {
            if (HR(hDemoNumber))
                InitDemoGarbage();
            else
                InitGarbage(a, (u16)-0x40, 0x9A02);   /* Dos renglones por altura */
        }
    }

    wr(rLCDC, 0xD3);
    HR(hGameState) = 0x00;
}

/* ---------------------------------------------------------------------- */
/* Piezas                                                                  */
/* ---------------------------------------------------------------------- */

void NextPiece(void)
{
    wr(0xC200, 0x00);
    wr(0xC201, 0x18);
    wr(0xC202, 0x3F);               /* Centro de la parte superior del campo */
    u8 a = rd(0xC210 + 3);
    wr(0xC203, a);                  /* La pieza siguiente pasa a ser la activa */
    u8 c = a & ~0x03;               /* Los 2 bits bajos son la orientación */
    u8 e;

    if (HR(hDemoNumber) || HR(hIsMultiplayer)) {
        u16 hl = (u16)((wPieceList & 0xFF00) | HR(hNumPiecesPlayed));
        e = rd(hl++);
        if ((hl >> 8) == 0xC4)      /* Tras 256 piezas vuelve a empezar */
            hl = wPieceList;
        HR(hNumPiecesPlayed) = hl & 0xFF;
        if (HR(0xFFD3))
            HR(0xFFD3) |= 0x80;
    } else {
        u8 h = 3;
        for (;;) {                  /* .tryAgain */
            u8 b = rd(rDIV);
            a = 0;
            /* Equivale a (DIV - 1) * 4 módulo 28: 7 piezas × 4 orientaciones */
            for (;;) {
                gb.cycles += PIECE_LOOP_CYCLES;
                if (--b == 0) break;
                a = (u8)(a + 4);
                if (a == 7 * 4) a = 0;
            }
            u8 d = a;
            e = HR(hNextPreviewPiece);
            /* Rechaza hasta 2 veces si (siguiente | candidata | actual) da la actual */
            if (--h == 0 || (u8)((e | d | c) & ~0x03) != c) {
                HR(hNextPreviewPiece) = d;
                break;
            }
        }
    }

    wr(0xC210 + 3, e);
    RenderPreviewPieceSprite();
    HR(hDropTimer) = HR(hFramesPerDrop);
}

/* 1 si algún objeto de la pieza activa choca con un tile no vacío del búfer */
static u8 DetectCollision(void)
{
    u16 hl = 0xC010;                /* Objetos de la pieza activa en el búfer de OAM */
    for (int b = 4; b; b--) {
        HR(hTileY) = rd(hl++);
        u8 x = rd(hl++);
        if (!x) break;
        HR(hTileX) = x;
        u16 tile = _LookupTile();
        if (rd((u16)(tile + 0x3000)) != TILE_SPACE) {
            HR(hCollision) = 1;
            return 1;
        }
        hl = lo_add(hl, 2);
    }
    HR(hCollision) = 0;
    return 0;
}

void RotateAndShiftPiece(void)
{
    if (rd(0xC200) == 0x80) return;

    u16 hl = 0xC203;
    HR(hTemp) = rd(hl);
    u8 b = HR(hJoyPressed);

    if (b & (PADF_A | PADF_B)) {
        u8 a = rd(hl);
        if (b & PADF_B)             /* Contrarreloj */
            a = ((a & 0x03) == 0x03) ? (a & ~0x03) : (u8)(a + 1);
        else                        /* A: a favor del reloj */
            a = ((a & 0x03) == 0x00) ? (a | 0x03) : (u8)(a - 1);
        wr(hl, a);

        wr(wNewSquareSFXID, 0x03);
        RenderActivePieceSprite();  /* Se dibuja en el búfer de OAM, que es lo */
        if (DetectCollision()) {    /* que usa la detección de colisiones */
            wr(wNewSquareSFXID, 0);
            wr(0xC203, HR(hTemp));
            RenderActivePieceSprite();
        }
    }

    /* .shiftPiece */
    hl = 0xC202;
    b = HR(hJoyPressed);
    u8 c = HR(hJoyHeld);
    HR(hTemp) = rd(hl);

    u8 a;
    int right;
    if (b & PADF_RIGHT) {
        a = 23;                     /* 23 cuadros antes del autorepeat */
        right = 1;
    } else if (c & PADF_RIGHT) {
        if (--HR(hKeyRepeatTimer)) return;
        a = 9;                      /* Luego, cada 9 cuadros */
        right = 1;
    } else if (b & PADF_LEFT) {
        a = 23;
        right = 0;
    } else if (c & PADF_LEFT) {
        if (--HR(hKeyRepeatTimer)) return;
        a = 9;
        right = 0;
    } else {
        HR(hKeyRepeatTimer) = 23;
        return;
    }

    HR(hKeyRepeatTimer) = a;
    if (right) {
        wr(hl, (u8)(rd(hl) + 0x08));
        RenderActivePieceSprite();
        wr(wNewSquareSFXID, 0x04);
    } else {
        wr(hl, (u8)(rd(hl) - 0x08));
        wr(wNewSquareSFXID, 0x04);
        RenderActivePieceSprite();
    }
    if (!DetectCollision()) return;

    /* .cancelShift */
    wr(wNewSquareSFXID, 0);
    wr(0xC202, HR(hTemp));
    RenderActivePieceSprite();
    HR(hKeyRepeatTimer) = 1;        /* Reintenta en el siguiente cuadro */
}

/* Gravedad y caída suave */
void DropPiece(void)
{
    if ((HR(hJoyHeld) & (PADF_DOWN | PADF_LEFT | PADF_RIGHT)) == PADF_DOWN) {
        /* DownHeld */
        if (rd(0xC0C7)) {
            /* Tras fijar una pieza hay que volver a presionar abajo */
            if ((HR(hJoyPressed) & (PADF_DOWN | PADF_LEFT | PADF_RIGHT)) != PADF_DOWN)
                goto cancelSoftDrop;
            wr(0xC0C7, 0);
        }
        if (HR(hTimer2) || HR(hLockState) || HR(hWipeCounter)) {
            RenderActivePieceSprite();
            return;
        }
        HR(hTimer2) = 3;            /* 3 cuadros entre caídas suaves */
        HR(hSoftDropCounter)++;
        goto drop;
    }

cancelSoftDrop:
    HR(hSoftDropCounter) = 0;
    if (HR(hDropTimer)) {
        HR(hDropTimer)--;
        RenderActivePieceSprite();
        return;
    }
    if (HR(hLockState) == 3) return;
    if (HR(hWipeCounter)) return;   /* La pila está cayendo tras una línea */
    HR(hDropTimer) = HR(hFramesPerDrop);

drop: {
        u8 y = rd(0xC201);
        HR(hTemp) = y;
        wr(0xC201, (u8)(y + 0x08));
        RenderActivePieceSprite();
        if (!DetectCollision()) return;

        wr(0xC201, HR(hTemp));      /* Deshace la caída y empieza a fijar */
        RenderActivePieceSprite();
        HR(hLockState) = 1;
        wr(0xC0C7, 1);

        u8 c = HR(hSoftDropCounter);
        if (c) {
            if (HR(hGameType) == 0x37) {
                /* .addSoftDropPointsToScore: c - 1 puntos, en BCD */
                u8 a = 0;
                int carry = 0;
                while (--c)
                    a = inc_daa(a, &carry);
                AddBCD(wScore, a);
                wr(0xC0CE, 1);
            } else {
                u16 points = (u16)(rd(wSoftDropPoints) | rd(wSoftDropPoints + 1) << 8);
                points = (u16)(points + (u8)(c - 1));
                wr(wSoftDropPoints + 1, points >> 8);
                wr(wSoftDropPoints, points & 0xFF);
            }
            HR(hSoftDropCounter) = 0;
        }

        /* .checkForTopout: dos piezas fijadas en la posición inicial */
        if (rd(0xC201) != 0x18) return;
        if (rd(0xC202) != 0x3F) return;
        if (HR(hTopOutCounter) != 1) {
            HR(hTopOutCounter)++;
            return;
        }
        InitAudio();
        HR(hGameState) = 0x01;
        wr(wNewWaveSFXID, 0x02);
    }
}

/* Convierte los objetos de la pieza que se está fijando en tiles del fondo */
void LockPieceIntoBackground(void)
{
    if (HR(hLockState) != 1) return;

    u16 hl = 0xC010;
    for (int b = 4; b; b--) {
        HR(hTileY) = rd(hl++);
        u8 x = rd(hl++);
        if (!x) break;
        HR(hTileX) = x;
        u16 de = _LookupTile();
        u8 tile = rd(hl);
        wr(de, tile);
        wr((u16)(de + 0x3000), rd(hl++));
        hl = lo_add(hl, 1);
    }
    HR(hLockState) = 2;
    wr(0xC200, 0x80);
}

/* ---------------------------------------------------------------------- */
/* Líneas completas                                                        */
/* ---------------------------------------------------------------------- */

void CheckForCompletedRows(void)
{
    if (HR(hLockState) != 2) return;

    wr(wNewNoiseSFXID, 0x02);       /* Sonido de fijar */
    HR(hTemp) = 0;
    u16 de = wLineClearsList;
    u16 hl = 0xC842;                /* Empieza en el tercer renglón: solo revisa 16 */
    for (int b = 16; b; b--) {
        u16 p = hl;
        int complete = 1;
        for (int c = 10; c; c--)
            if (rd(p++) == TILE_SPACE) { complete = 0; break; }
        if (complete) {
            wr(de++, hl >> 8);
            wr(de++, hl & 0xFF);
            HR(hTemp)++;
        }
        hl += 0x20;
    }

    HR(hLockState) = 3;
    HR(hTimer1) = 2;
    u8 b = HR(hTemp);
    if (!b) return;

    hl = hLines;
    int carry = 0;
    if (HR(hGameType) != 0x77) {
        wr(hl, add_daa(b, rd(hl), &carry)); hl++;
        wr(hl, add_daa(0, rd(hl), &carry));
        if (carry) {                /* Tope de 9999 líneas */
            wr(hl, 0x99);
            wr((u16)(hl - 1), 0x99);
        }
    } else {
        u8 a = rd(hl);
        if (a == b || a < b) {
            HR(hLines) = 0;         /* .typeBDone */
        } else {
            a = sub_daa(a, b, &carry);
            wr(hl, a);
            if ((a & 0xF0) == 0x90)
                HR(hLines) = 0;
        }
    }

    /* .tallyCompletedLines */
    u8 c = 0x06;                    /* Efecto de línea */
    u8 kind;
    if (b == 1)      { hl = wSinglesCount; kind = 0; }
    else if (b == 2) { hl = wDoublesCount; kind = 1; }
    else if (b == 3) { hl = wTriplesCount; kind = 2; }
    else             { hl = wTetrisCount;  kind = 4; c = 0x07; }
    wr(hl, (u8)(rd(hl) + 1));
    HR(0xFFDC) = kind;
    wr(wNewSquareSFXID, c);
}

void AnimateLineClear(void)
{
    if (HR(hLockState) != 3) return;
    if (HR(hTimer1)) return;

    u16 de = wLineClearsList;
    if (HR(hLineClearFlash) & 1) {
        /* .flashBlocks: restaura los renglones desde el búfer */
        u8 a;
        do {
            u16 hl = (u16)(rd(de) << 8);
            u8 c = (u8)(rd(de) - 0x30);
            de++;
            hl |= rd(de);
            for (int b = 10; b; b--) {
                wr((u16)(c << 8 | (hl & 0xFF)), rd(hl));
                hl++;
            }
            de++;
            a = rd(de);
        } while (a);
    } else {
        u8 a = rd(de);
        if (!a) {
            /* Sin líneas: prepara la siguiente pieza */
            NextPiece();
            HR(hLockState) = 0;
            return;
        }
        do {
            u16 hl = (u16)((u8)(a - 0x30) << 8);    /* Del búfer al tilemap */
            de++;
            hl |= rd(de);
            u8 tile = HR(hLineClearFlash) == 6 ? TILE_SPACE : 0x8C;
            for (int c = 10; c; c--)
                wr(hl++, tile);
            de++;
            a = rd(de);
        } while (a);
    }

    /* .cycleAnimation */
    if (++HR(hLineClearFlash) != 7) {
        HR(hTimer1) = 10;
        return;
    }
    HR(hLineClearFlash) = 0;
    HR(hTimer1) = 13;
    HR(hWipeCounter) = 1;           /* Ahora bajan los bloques */
    HR(hLockState) = 0;
}

void MoveBlocksDownAfterLineClear(void)
{
    if (HR(hTimer1)) return;
    if (HR(hWipeCounter) != 1) return;

    u16 list = wLineClearsList;
    u8 a = rd(list);
    do {
        u16 hl = (u16)(a << 8);
        list++;
        hl |= rd(list);
        u16 de = hl;
        hl -= 0x20;
        /* Baja un renglón todo lo que está arriba de la línea */
        do {
            u16 src = hl;
            for (int b = 10; b; b--)
                wr(de++, rd(src++));
            de = hl;
            hl -= 0x20;
        } while ((hl >> 8) != 0xC7);
        list++;
        a = rd(list);
    } while (a);

    for (u16 hl = 0xC802; hl != 0xC802 + 10; hl++)
        wr(hl, TILE_SPACE);         /* Vacía el renglón superior */
    ClearLineClearsList();
    HR(hWipeCounter) = 2;
}

/* ---------------------------------------------------------------------- */
/* Puntaje                                                                 */
/* ---------------------------------------------------------------------- */

static void AddLineClearScore(void)
{
    if (HR(hGameType) != 0x37) return;
    if (HR(hGameState)) return;
    if (HR(hWipeCounter) != 0x05) return;

    static const u16 points[4] = { 0x0040, 0x0100, 0x0300, 0x1200 };
    u16 hl = wLineClearStats;
    int kind;
    for (kind = 0; kind < 4; kind++, hl += 5)
        if (rd(hl)) break;
    if (kind == 4) return;

    wr(hl, 0);
    for (u8 b = (u8)(HR(hLevel) + 1); b; b--)   /* × (nivel + 1) */
        AddBCD(wScore, points[kind]);
}

/* Muestra el puntaje, solo en partidas del Tipo A en curso */
void Call_243B(u16 hl)
{
    if (HR(hGameState)) return;
    if (HR(hGameType) != 0x37) return;
    PrintScore(hl, wScore + 2);
}

/* Devuelve en BCD el valor binario de [HL] */
static u8 Call_249D(u16 hl)
{
    u8 b = rd(hl);
    if (!b) return 0;
    u8 a = 0;
    do {
        int carry = 0;              /* OR A limpia el acarreo */
        a = inc_daa(a, &carry);
    } while (--b);
    return a;
}

/* Sube de nivel según las líneas (Tipo A) */
static void Call_244B(void)
{
    if (HR(hGameState)) return;
    if (HR(hGameType) != 0x37) return;
    u16 hl = hLevel;
    if (rd(hl) == 0x14) return;

    u8 b = Call_249D(hl);
    u8 d = HR(hStartLevel);
    if (d & 0xF0) return;
    d = swap8(d & 0x0F);
    u8 a = (u8)(swap8(HR(hLines) & 0xF0) | d);
    if (a <= b) return;

    wr(hl, (u8)(rd(hl) + 1));
    b = Call_249D(hl);
    u8 c = b & 0x0F;
    hl = 0x98F1;                    /* Nivel en pantalla */
    for (;;) {
        wr(hl, c);
        hl = (u16)(0x9C00 | (hl & 0xFF));
        wr(hl, c);
        a = b & 0xF0;
        if (!a) break;
        c = swap8(a);
        if ((hl & 0xFF) == 0xF0) break;
        hl = 0x98F0;
    }
    wr(wNewSquareSFXID, 0x08);
    LookupGravity();
}

/* ---------------------------------------------------------------------- */
/* Barridos del campo                                                      */
/* ---------------------------------------------------------------------- */

static void WipePlayingFieldRow(u16 hl, u16 de)
{
    for (int b = 10; b; b--) {
        wr(hl, rd(de));
        hl = lo_add(hl, 1);
        de = lo_add(de, 1);
    }
    HR(hWipeCounter)++;
}

/* PlayingFieldWipe02 ... PlayingFieldWipe19: copian el renglón N del búfer
 * al tilemap, de abajo hacia arriba, uno por cuadro. Algunos hacen más. */
void PlayingFieldWipe(u8 n)
{
    if (HR(hWipeCounter) != n) return;

    if (n == 19)
        wr(0xC0C7, n);

    u16 hl = (u16)(0x9A22 - (n - 2) * 0x20);
    WipePlayingFieldRow(hl, (u16)(hl + 0x3000));

    switch (n) {
    case 8:     /* Sonido de la pila cayendo */
        if (HR(hIsMultiplayer)) {
            if (HR(hGameState) != 0x1A) return;
            if (HR(0xFFD4)) {       /* Nos subieron líneas de castigo */
                wr(wNewSquareSFXID, 0x05);
                return;
            }
        } else if (HR(hGameState)) {
            return;
        }
        wr(wNewNoiseSFXID, 0x01);
        return;
    case 16:
        Call_244B();
        return;
    case 17:    /* El puntaje del tilemap de pausa */
        Call_243B(0x9C6D);
        HR(hPrintStarted) = 0x01;
        return;
    case 18:
        Call_243B(0x986D);
        return;
    case 19:
        break;
    default:
        return;
    }

    HR(hWipeCounter) = 0;
    if (HR(hIsMultiplayer)) {
        if (HR(hGameState) != 0x1A) return;
        if (HR(0xFFD4)) {           /* El barrido fue por líneas de castigo */
            HR(0xFFD4) = 0;
            return;
        }
    } else if (HR(hGameState)) {
        return;
    }

    /* .printLines */
    if (HR(hGameType) == 0x37)
        PrintNumber(0x994E, hLines + 1, 2);
    else
        PrintNumber(0x9950, hLines, 1);

    if (HR(hGameType) == 0x37 || HR(hLines)) {
        NextPiece();
        return;
    }

    /* Tipo B terminado (o, en 2P, ya hicimos nuestras líneas: ganamos) */
    HR(hTimer1) = 0x64;
    wr(wNewMusicID, 0x02);
    if (HR(hIsMultiplayer)) {
        HR(0xFFD5) = HR(hIsMultiplayer);
        return;
    }
    HR(hGameState) = HR(hTypeBLevel) == 9 ? 0x22 : 0x05;   /* Nivel 9: bailarines */
}

/* ---------------------------------------------------------------------- */
/* Pausa y demos                                                           */
/* ---------------------------------------------------------------------- */

static void handleSelect(u8 a)
{
    if (!(a & PADF_SELECT)) return;
    u8 hide = rd(wHidePreviewPiece) ^ 1;
    wr(wHidePreviewPiece, hide);
    wr(0xC210, hide ? 0x80 : 0x00);
    RenderPreviewPieceSprite();
}

void HandleStartSelect(void)
{
    if ((HR(hJoyHeld) & 0x0F) == 0x0F) {
        request_soft_reset();       /* jp Init.softReset */
        return;
    }
    if (HR(hDemoNumber)) return;

    u8 a = HR(hJoyPressed);
    if (!(a & PADF_START)) {
        handleSelect(a);
        return;
    }
    if (HR(hIsMultiplayer)) {
        HandleStartSelect_pauseUnpauseMultiplayer();
        return;
    }

    u8 paused = HR(hPaused) ^ 1;
    HR(hPaused) = paused;
    if (paused) {
        wr(rLCDC, rd(rLCDC) | LCDCF_BG9C00);    /* Muestra el tilemap de pausa */
        wr(wPauseUnpauseSound, 1);
        /* Copia las líneas al tilemap de pausa (esperando HBlank en el original) */
        u16 hl = 0x994E, de = 0x9D4E;
        for (int b = 4; b; b--)
            wr(de++, rd(hl++));
        wr(0xC210, 0x80);
        wr(0xC200, 0x80);
    } else {
        wr(rLCDC, rd(rLCDC) & ~LCDCF_BG9C00);
        wr(wPauseUnpauseSound, 2);
        if (!rd(wHidePreviewPiece))
            wr(0xC210, 0x00);
        wr(0xC200, 0x00);
    }
    RenderActivePieceSprite();
    RenderPreviewPieceSprite();
}

static void CheckForEndOfDemo(void)
{
    if (!HR(hDemoNumber)) return;
    DelayMillisecond();
    wr(rSB, 0);
    wr(rSC, SERIAL_TRANSFER_EXTERNAL_CLOCK);
    if (HR(hJoyPressed) & PADF_START) {
        wr(rSB, 0x33);
        wr(rSC, SERIAL_TRANSFER_INTERNAL_CLOCK);
        HR(hGameState) = 0x06;
        return;
    }
    /* El demo 2 va de la pieza 0 a la 15; el demo 1, de la 17 a la 29 */
    u8 last = HR(hDemoNumber) == 2 ? 16 : 29;
    if (HR(hNumPiecesPlayed) == last)
        HR(hGameState) = 0x06;
}

/* Los demos reproducen controles grabados: pares (botones, cuadros) */
static void DemoSimulateJoypad(void)
{
    if (!HR(hDemoNumber)) return;
    if (HR(hDemoRecording) == 0xFF) return;

    if (HR(hDemoJoypadTimer)) {
        HR(hDemoJoypadTimer)--;
        HR(hJoyPressed) = 0;
    } else {
        u16 hl = (u16)(HR(hDemoJoypadDataHi) << 8 | HR(hDemoJoypadDataLo));
        u8 b = rd(hl++);
        HR(hJoyPressed) = (HR(hDemoJoypadHeld) ^ b) & b;
        HR(hDemoJoypadHeld) = b;
        HR(hDemoJoypadTimer) = rd(hl++);
        HR(hDemoJoypadDataHi) = hl >> 8;
        HR(hDemoJoypadDataLo) = hl & 0xFF;
    }
    HR(hSavedJoyHeld) = HR(hJoyHeld);
    HR(hJoyHeld) = HR(hDemoJoypadHeld);
}

/* Grabación de demos: código de desarrollo que nunca se activa */
static void RecordDemo(void)
{
    if (!HR(hDemoNumber)) return;
    if (HR(hDemoRecording) != 0xFF) return;

    u8 b = HR(hJoyHeld);
    if (HR(hDemoJoypadHeld) == b) {
        HR(hDemoJoypadTimer)++;
        return;
    }
    u16 hl = (u16)(HR(hDemoJoypadDataHi) << 8 | HR(hDemoJoypadDataLo));
    wr(hl++, HR(hDemoJoypadHeld));
    wr(hl++, HR(hDemoJoypadTimer));
    HR(hDemoJoypadDataHi) = hl >> 8;
    HR(hDemoJoypadDataLo) = hl & 0xFF;
    HR(hDemoJoypadHeld) = b;
    HR(hDemoJoypadTimer) = 0;
}

static void RestoreDemoSavedJoypad(void)
{
    if (!HR(hDemoNumber)) return;
    if (HR(hDemoRecording)) return;
    HR(hJoyHeld) = HR(hSavedJoyHeld);
}

/* Normal gameplay */
void GameState_00(void)
{
    HandleStartSelect();
    if (soft_reset_requested()) return;
    if (HR(hPaused)) return;
    CheckForEndOfDemo();
    DemoSimulateJoypad();
    RecordDemo();
    RotateAndShiftPiece();
    DropPiece();
    CheckForCompletedRows();
    LockPieceIntoBackground();
    MoveBlocksDownAfterLineClear();
    AddLineClearScore();
    RestoreDemoSavedJoypad();
}

/* ---------------------------------------------------------------------- */
/* Fin de partida                                                          */
/* ---------------------------------------------------------------------- */

/* Init game over */
void GameState_01(void)
{
    wr(0xC200, 0x80);
    wr(0xC210, 0x80);
    RenderActivePieceSprite();
    RenderPreviewPieceSprite();
    HR(hLockState) = 0;
    HR(hLineClearFlash) = 0;
    ClearLineClearsList();
    FillPlayingFieldAndWipe(0x87);  /* Este tile no lo usa ninguna pieza */
    HR(hTimer1) = 70;
    HR(hGameState) = 0x0D;
}

/* Game over curtain */
void GameState_0D(void)
{
    if (HR(hTimer1)) return;
    wr(wNewMusicID, 0x04);          /* Jingle de game over */
    if (HR(hIsMultiplayer)) {
        HR(hTimer1) = 63;
        HR(hSerialInterruptTriggered) = 0x1B;   /* Así en el original (¿error?) */
        HR(hGameState) = 0x1B;
        return;
    }

    FillPlayingFieldAndWipe(TILE_SPACE);
    Call_1F7D(0xC843, ROM_Data_293E, 7);
    Call_1F7D(0xC983, ROM_Data_2976, 6);

    if (HR(hGameType) == 0x37) {
        /* Tipo A con 100 000 puntos o más: final con cohete */
        u8 a = rd(wScore + 2);
        u8 rocket = 0;
        if (a >= 0x20)      rocket = 0x58;
        else if (a >= 0x15) rocket = 0x59;
        else if (a >= 0x10) rocket = 0x5A;
        if (rocket) {
            HR(hRocketSpriteIndex) = rocket;
            HR(hTimer1) = 144;
            HR(hGameState) = 0x34;
            return;
        }
    }
    HR(hGameState) = 0x04;
}

/* Game over screen */
void GameState_04(void)
{
    u8 a = HR(hJoyPressed);
    if (!(a & PADF_A) && !(a & PADF_START)) return;
    HR(hWipeCounter) = 0;
    if (HR(hIsMultiplayer))          HR(hGameState) = 0x16;
    else if (HR(hGameType) == 0x37)  HR(hGameState) = 0x10;
    else                             HR(hGameState) = 0x12;
}

/* Calcula en wScore los puntos de un tipo de línea × (nivel + 1) y los
 * imprime alineados a la izquierda en HL */
static void PrintLineClearScores(u16 de, u16 hl)
{
    for (u16 p = wScore; p != wScore + 3; p++)
        wr(p, 0);
    for (u8 b = (u8)(HR(hTypeBLevel) + 1); b; b--)
        AddBCD(wScore, de);

    de = wScore + 2;
    u8 b = 3;
    for (;;) {
        if (rd(de) & 0xF0) break;
        if (rd(de) & 0x0F) goto printSecondDigit;
        de = lo_add(de, -1);
        if (--b == 0) return;
    }
    for (;;) {
        wr(hl++, swap8(rd(de) & 0xF0));
printSecondDigit:
        wr(hl++, rd(de) & 0x0F);
        de = lo_add(de, -1);
        if (--b == 0) return;
    }
}

/* Type B victory jingle */
void GameState_05(void)
{
    if (HR(hTimer1)) return;
    LoadPlayingFieldTilemap(0xC802, ROM_ScoreboardTilemap);
    if (HR(hTypeBLevel)) {          /* El tilemap ya trae los puntos del nivel 0 */
        PrintLineClearScores(0x0040, 0xC827);
        PrintLineClearScores(0x0100, 0xC887);
        PrintLineClearScores(0x0300, 0xC8E7);
        PrintLineClearScores(0x1200, 0xC947);
        for (u16 p = wScore; p != wScore + 3; p++)
            wr(p, 0);
    }
    HR(hTimer1) = 128;
    wr(0xC200, 0x80);
    wr(0xC210, 0x80);
    RenderActivePieceSprite();
    RenderPreviewPieceSprite();
    InitAudio();
    HR(hLines) = 0x25;
    HR(hGameState) = 0x0B;
}

/* Init Type B scoreboard */
void GameState_0B(void)
{
    if (HR(hTimer1)) return;
    wr(0xC0C6, 1);
    HR(hTimer1) = 5;
}

void GameState_0C(void)
{
    if (!HR(hJoyPressed)) return;
    HR(hGameState) = 0x02;
}

static void Call_25D9_nextState(void)
{
    HR(hTimer1) = 33;
    wr(0xC0C6, 0);
    u8 a = (u8)(rd(wScoreboardState) + 1);
    wr(wScoreboardState, a);
    if (a == 0x05)
        HR(hGameState) = 0x04;
}

/* Cuenta una línea del marcador del Tipo B: DE puntos, BC posición en
 * pantalla, HL el contador de ese tipo de línea */
static void Call_25D9(u16 de, u16 bc, u16 hl)
{
    if (rd(0xC0C6) == 2) {
        PrintSixDigitNumber(0x9A25, wScore + 2);
        wr(wNewSquareSFXID, 0x02);
        wr(0xC0C6, 0);
        return;
    }

    u8 a = rd(hl);
    if (!a) {
        Call_25D9_nextState();
        return;
    }
    wr(hl++, (u8)(a - 1));
    int carry = 0;
    a = inc_daa(rd(hl), &carry);    /* Cuántas se han contado, en BCD */
    wr(hl, a);
    wr(bc, a & 0x0F);
    bc = lo_add(bc, -1);
    a = swap8(rd(hl++)) & 0x0F;
    if (a) wr(bc, a);

    for (u8 b = (u8)(HR(hTypeBLevel) + 1); b; b--)
        AddBCD(hl, de);
    hl += 2;
    PrintSixDigitNumber((u16)(bc + 0x23), hl);

    for (u8 b = (u8)(HR(hTypeBLevel) + 1); b; b--)
        AddBCD(wScore, de);
    wr(0xC0C6, 0x02);
}

static void tallySoftDropPoints(void)
{
    wr(0xC0C6, 0);
    u16 points = (u16)(rd(wSoftDropPoints) | rd(wSoftDropPoints + 1) << 8);
    if (!points) {
        Call_25D9_nextState();
        return;
    }
    points--;
    wr(wSoftDropPoints + 1, points >> 8);
    wr(wSoftDropPoints, points & 0xFF);

    AddBCD(wSoftDropPointsBCD, 1);
    PrintScore(0x99A5, wSoftDropPointsBCD + 2);
    HR(hTimer1) = 0;                /* Este va más rápido */
    AddBCD(wScore, 1);
    PrintSixDigitNumber(0x9A25, wScore + 2);
    wr(wNewSquareSFXID, 0x02);
}

void UpdateScoreboard(void)
{
    if (!rd(0xC0C6)) return;
    u8 state = rd(wScoreboardState);
    switch (state) {
    case 4:  tallySoftDropPoints(); return;
    case 0:  Call_25D9(0x0040, 0x9823, wSinglesCount); return;
    case 1:  Call_25D9(0x0100, 0x9883, wDoublesCount); return;
    case 2:  Call_25D9(0x0300, 0x98E3, wTriplesCount); return;
    default: Call_25D9(0x1200, 0x9943, wTetrisCount); return;
    }
}

/* ---------------------------------------------------------------------- */
/* Final del Tipo B: los bailarines                                        */
/* ---------------------------------------------------------------------- */

/* Init Type B bonus ending */
void GameState_22(void)
{
    static const u8 animation_lengths[10] = {
        0x1C, 0x0F, 0x1E, 0x32, 0x20, 0x18, 0x26, 0x1D, 0x28, 0x2B,
    };

    if (HR(hTimer1)) return;
    LoadPlayingFieldTilemap(0xC802, ROM_DancersTilemap);
    ClearObjects();
    LoadSprites(0xC200, ROM_DancerSprites, 10);
    wr(0xC266, 0x10);               /* Paleta 1 para dos bailarines */
    wr(0xC276, 0x10);

    u16 hl = 0xC20E;
    for (int i = 0; i < 10; i++) {
        wr(hl++, animation_lengths[i]);
        wr(hl++, animation_lengths[i]);
        hl += 0x0E;
    }

    /* Un bailarín más que la altura inicial; con altura 5, diez */
    u8 a = HR(hTypeBStartHeight);
    if (a == 5) a = 9;
    hl = 0xC200;
    for (u8 b = (u8)(a + 1); b; b--) {
        wr(hl, 0);
        hl += 0x10;
    }

    wr(wNewMusicID, (u8)(HR(hTypeBStartHeight) + 0x0A));
    HR(hLines) = 0x25;
    HR(hTimer1) = 27;
    HR(hGameState) = 0x23;
}

/* Dancers */
void GameState_23(void)
{
    u8 t = HR(hTimer1);
    if (t == 20) {
        RenderSprites(10);
        return;
    }
    if (t) return;

    u16 hl = 0xC20E;
    for (int b = 10; b; b--) {
        u16 p = hl;
        u8 n = (u8)(rd(p) - 1);
        wr(p, n);
        if (!n) {
            p = lo_add(p, 1);
            u8 len = rd(p);
            p = lo_add(p, -1);
            wr(p, len);             /* Reinicia el temporizador */
            p = (u16)((p & 0xFF00) | ((p & 0xF0) | 0x03));
            u8 sprite = rd(p) ^ 0x01;   /* Alterna entre dos sprites */
            wr(p, sprite);
            if (sprite == 0x50)
                wr(lo_add(p, -2), 0x67);
            else if (sprite == 0x51)
                wr(lo_add(p, -2), 0x5D);
        }
        hl += 0x10;
    }
    RenderSprites(10);

    if (rd(wCurrentMusicID)) return;   /* Bailan hasta que acaba la música */
    ClearObjects();
    HR(hGameState) = HR(hTypeBStartHeight) == 5 ? 0x26 : 0x05;    /* 5: el Buran */
}
