/*
 * Renderizador de sprites (tetris.asm: _RenderSprites, RenderCursors, ...).
 *
 * Los "sprites" del juego son estructuras de $10 bytes en $C200, $C210, ...
 * Cada una apunta (vía SpriteList) a una lista de objetos de 8×8 que el
 * renderizador escribe en el búfer de OAM ($C000), que luego copia el DMA.
 *
 * Bytes de cada estructura, copiados a $FF86-$FF8C:
 *   +0 visibilidad ($80 = oculto)  +1 Y  +2 X  +3 índice en SpriteList
 *   +4 bit de prioridad  +5 flips  +6 atributos extra
 */
#include "port.h"

/* Bytes de la estructura del sprite que se está dibujando */
#define hSpriteVisible 0xFF86
#define hSpriteY       0xFF87
#define hSpriteX       0xFF88
#define hSpriteIndex   0xFF89   /* luego se reutiliza para el número de tile */
#define hSpritePrio    0xFF8A
#define hSpriteFlip    0xFF8B
#define hSpriteAttr    0xFF8C
#define hObjectAttr    0xFF94

/* Coordenada de un objeto. ADD seguido de ADC (o SUB, SBC, SBC): el acarreo
 * de la primera operación se arrastra, tal como en el original. */
static u8 object_coordinate(u8 pos, u8 sprite_offset, u8 object_offset, int flip)
{
    int carry = 0;
    u8 a;
    if (!flip) {
        a = add8(sprite_offset, pos, &carry);
        return add8(a, object_offset, &carry);
    }
    a = sub8(pos, sprite_offset, &carry);
    a = sub8(a, object_offset, &carry);
    return sub8(a, 0x08, &carry);
}

void _RenderSprites(u16 hl)
{
    for (;;) {
        HR(hSpriteRendererSpriteHi) = hl >> 8;
        HR(hSpriteRendererSpriteLo) = hl & 0xFF;

        u8 a = rd(hl);
        if (a != 0 && a != 0x80)
            goto nextSprite;
        if (a == 0x80)
            HR(hSpriteRendererVisible) = a;
        /* Con a == 0, hSpriteRendererVisible conserva su valor anterior */

        for (int i = 0; i < 7; i++)
            HR(hSpriteVisible + i) = rd(hl++);

        {
            u8 index = HR(hSpriteIndex);
            u8 e = (u8)(index << 1 | index >> 7);       /* rlca */
            u16 entry = (u16)(ROM_SpriteList + e);
            u16 de = (u16)(rd(entry) | rd(entry + 1) << 8);

            hl = (u16)(rd(de) | rd(de + 1) << 8);
            de += 2;
            HR(hSpriteRendererOffsetY) = rd(de++);
            HR(hSpriteRendererOffsetX) = rd(de);

            de = (u16)(rd(hl) | rd(hl + 1) << 8);
            hl++;

            for (;;) {              /* .nextObject */
                hl++;
                HR(hObjectAttr) = HR(hSpriteAttr);
                a = rd(hl);
                if (a == 0xFF) {
                    HR(hSpriteRendererVisible) = 0;
                    break;
                }
                if (a == 0xFD) {    /* Este objeto va volteado en X */
                    HR(hObjectAttr) = HR(hSpriteAttr) ^ 0x20;
                    hl++;
                    a = rd(hl);
                } else if (a == 0xFE) {
                    de += 2;        /* Hueco: salta las coordenadas */
                    continue;
                }

                HR(hSpriteIndex) = a;
                HR(hSpriteRendererObjY) = object_coordinate(
                    HR(hSpriteY), HR(hSpriteRendererOffsetY), rd(de),
                    HR(hSpriteFlip) & 0x40);
                de++;
                u8 x_offset = rd(de++);
                HR(hSpriteRendererObjX) = object_coordinate(
                    HR(hSpriteX), HR(hSpriteRendererOffsetX), x_offset,
                    HR(hSpriteFlip) & 0x20);

                u16 oam = (u16)(HR(hSpriteRendererOAMHi) << 8 | HR(hSpriteRendererOAMLo));
                /* Y = $FF esconde el objeto */
                wr(oam++, HR(hSpriteRendererVisible) ? 0xFF : HR(hSpriteRendererObjY));
                wr(oam++, HR(hSpriteRendererObjX));
                wr(oam++, HR(hSpriteIndex));
                wr(oam++, HR(hObjectAttr) | HR(hSpriteFlip) | HR(hSpritePrio));
                HR(hSpriteRendererOAMHi) = oam >> 8;
                HR(hSpriteRendererOAMLo) = oam & 0xFF;
            }
        }

nextSprite:
        hl = (u16)(HR(hSpriteRendererSpriteHi) << 8 | HR(hSpriteRendererSpriteLo));
        hl += 0x10;
        if (--HR(hSpriteRendererCount) == 0)
            return;
    }
}

void RenderSprites(u8 count)
{
    HR(hSpriteRendererCount) = count;
    HR(hSpriteRendererOAMLo) = 0;
    HR(hSpriteRendererOAMHi) = wOAMBuffer >> 8;
    _RenderSprites(0xC200);
}

void RenderCursors(void)
{
    RenderSprites(2);
}

/* Siempre en la 4ª posición de OAM */
void RenderActivePieceSprite(void)
{
    HR(hSpriteRendererCount) = 1;
    HR(hSpriteRendererOAMLo) = 0x10;
    HR(hSpriteRendererOAMHi) = wOAMBuffer >> 8;
    _RenderSprites(0xC200);
}

/* Siempre en la 8ª posición de OAM */
void RenderPreviewPieceSprite(void)
{
    HR(hSpriteRendererCount) = 1;
    HR(hSpriteRendererOAMLo) = 0x20;
    HR(hSpriteRendererOAMHi) = wOAMBuffer >> 8;
    _RenderSprites(0xC210);
}

/* Copia C estructuras de 6 bytes de DE a HL, HL, HL+$10... (solo suma a L).
 * Al final oculta la estructura siguiente. Devuelve HL. */
u16 LoadSprites(u16 hl, u16 de, u8 c)
{
    do {
        u16 p = hl;
        for (int b = 6; b; b--)
            wr(p++, rd(de++));
        hl = (u16)((hl & 0xFF00) | (u8)((hl & 0xFF) + 0x10));
    } while (--c);
    wr(hl, 0x80);
    return hl;
}
