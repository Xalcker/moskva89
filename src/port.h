/*
 * Header interno del port: constantes y rutinas compartidas entre los archivos
 * que traducen tetris.asm. Cada rutina conserva su nombre del desensamblado.
 */
#ifndef PORT_H
#define PORT_H

#include "gb.h"
#include "symbols.h"

#define MASTER 0x29
#define SLAVE  0x55
#define SERIAL_TRANSFER_EXTERNAL_CLOCK 0x80
#define SERIAL_TRANSFER_INTERNAL_CLOCK 0x81

#define SCRN_X_B  20
#define SCRN_Y_B  18
#define SCRN_VX_B 32

/* Para rutinas aún sin portar: congela el juego y avisa */
#define UNPORTED(name) do { unported(name); return; } while (0)
void unported(const char *name);

/* Aritmética de 8 bits con acarreo, para traducir ADD/ADC/SUB/SBC literalmente */
static inline u8 add8(u8 a, u8 b, int *carry)
{
    unsigned r = (unsigned)a + b + (unsigned)*carry;
    *carry = r > 0xFF;
    return (u8)r;
}

static inline u8 sub8(u8 a, u8 b, int *carry)
{
    int r = (int)a - b - *carry;
    *carry = r < 0;
    return (u8)r;
}

/* ADD/ADC seguido de DAA: suma BCD con acarreo de entrada y de salida */
static inline u8 add_daa(u8 a, u8 b, int *carry)
{
    int cin = *carry;
    int r = a + b + cin;
    int h = ((a & 0xF) + (b & 0xF) + cin) > 0xF;
    int c = r > 0xFF;
    u8 v = (u8)r, adj = 0;
    if (h || (v & 0x0F) > 9) adj |= 0x06;
    if (c || v > 0x99) { adj |= 0x60; c = 1; }
    *carry = c;
    return (u8)(v + adj);
}

/* INC A seguido de DAA (INC no toca el acarreo, pero DAA sí lo usa) */
static inline u8 inc_daa(u8 a, int *carry)
{
    int h = (a & 0x0F) == 0x0F;
    u8 v = (u8)(a + 1), adj = 0;
    if (h || (v & 0x0F) > 9) adj |= 0x06;
    if (*carry || v > 0x99) { adj |= 0x60; *carry = 1; }
    return (u8)(v + adj);
}

/* SUB seguido de DAA. Devuelve el resultado; `carry` recibe el préstamo. */
static inline u8 sub_daa(u8 a, u8 b, int *carry)
{
    int h = (a & 0x0F) < (b & 0x0F);
    int c = a < b;
    u8 v = (u8)(a - b), adj = 0;
    if (h) adj |= 0x06;
    if (c) adj |= 0x60;
    *carry = c;
    return (u8)(v - adj);
}

static inline u8 swap8(u8 a) { return (u8)(a << 4 | a >> 4); }

/* Operaciones de 8 bits sobre una mitad de un par de registros (INC L, DEC E...) */
static inline u16 lo_add(u16 rr, int n) { return (u16)((rr & 0xFF00) | (u8)(rr + n)); }

/* tetris.c */
void request_soft_reset(void);
int  soft_reset_requested(void);
int  serial_wait(void);
void DisableLCD(void);
void CopyData(u16 *hl, u16 *de, u16 bc);
void LoadGameplayTiles(void);
void LoadCopyrightAndTitleScreenTiles(void);
void LoadTilemap_rows(u16 de, u16 hl, u8 b);
void LoadTilemap_toHL(u16 de, u16 hl);
void LoadTilesFromHL(u16 hl, u16 bc);
void ClearTilemap(u16 hl);
void LoadTilemap_to9800(u16 de);
void ClearObjects(void);
void ClearLineClearsList(void);
void ClearScoreAndStats(void);
void DelayMillisecond(void);

/* sprites.c */
void _RenderSprites(u16 hl);
void RenderSprites(u8 count);
void RenderCursors(void);
void RenderActivePieceSprite(void);
void RenderPreviewPieceSprite(void);
u16  LoadSprites(u16 hl, u16 de, u8 c);

/* menus.c */
void GameState_08(void);
void GameState_0E(void);
void GameState_0F(void);
void GameState_10(void);
void GameState_11(void);
void GameState_12(void);
void GameState_13(void);
void GameState_14(void);
void SwitchMusic(void);
void DrawTopScoresToVRAM(void);
void UpdateTypeATopScores(void);
void UpdateTypeBTopScores(void);

/* gameplay.c */
void AddBCD(u16 hl, u16 de);
void PrintScore(u16 hl, u16 de);
void PrintSixDigitNumber(u16 hl, u16 de);
void PrintNumber(u16 hl, u16 de, u8 c);
u16  _LookupTile(void);
void CopyUntilFF(u16 hl, u16 de);
void LoadPlayingFieldTilemap(u16 hl, u16 de);
void Call_1F7D(u16 hl, u16 de, u8 c);
void FillPlayingFieldAndWipe(u8 a);
void LookupGravity(void);
void NextPiece(void);
void AnimateLineClear(void);
void PlayingFieldWipe(u8 n);
void UpdateScoreboard(void);
void Call_243B(u16 hl);
void GameState_00(void);
void GameState_01(void);
void GameState_04(void);
void GameState_05(void);
void GameState_0A(void);
void GameState_0B(void);
void GameState_0C(void);
void GameState_0D(void);
void GameState_22(void);
void GameState_23(void);

void FillPlayingFieldAndWipe_fill(u8 a);
void Call_1FF2(void);
void InitGarbage(u8 a, u16 de, u16 hl);
void RotateAndShiftPiece(void);
void DropPiece(void);
void CheckForCompletedRows(void);
void LockPieceIntoBackground(void);
void MoveBlocksDownAfterLineClear(void);
void HandleStartSelect(void);

/* menus.c (además de lo de arriba) */
u8   ReadJoypadAndBlinkCursor(u16 de);
void UpdateDigitCursor_afterSFX(u16 hl, u16 de, u8 a);
u16  PositionMusicTypeSprite_positionSprite(u16 de);
void GameState_08_loadTiles(void);

/* tetris.c (además de lo de arriba) */
void ClearTilemap9800(void);

/* multiplayer.c */
void GameState_16(void);
void GameState_17(void);
void GameState_18(void);
void GameState_19(void);
void GameState_1A(void);
void GameState_1B(void);
void GameState_1C(void);
void GameState_1D(void);
void GameState_1E(void);
void GameState_1F(void);
void GameState_20(void);
void GameState_21(void);
void GameState_2A(void);
void GameState_2B(void);
void HandleStartSelect_pauseUnpauseMultiplayer(void);

/* endings.c */
void GameState_02(void);
void GameState_03(void);
void GameState_15(void);
void GameState_26(void);
void GameState_27(void);
void GameState_28(void);
void GameState_29(void);
void GameState_2C(void);
void GameState_2D(void);
void GameState_2E(void);
void GameState_2F(void);
void GameState_30(void);
void GameState_31(void);
void GameState_32(void);
void GameState_33(void);
void GameState_34(void);

#endif
