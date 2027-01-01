/* coop_figure.h: PC-only. The figure of the game's Equip screen (menu/equip/: a model a worn piece, on a skeleton of
   21 bones) made into a model file the game draws its creatures from (Model_SetUpSkinned), so that it stands in the
   world with the world's light and fog. The other players of co-op are drawn with it (coop_body.h).

   Pure: files in, a file out; every offset and count read from the pieces is checked, since a mod may replace them. */
#ifndef COOP_FIGURE_H
#define COOP_FIGURE_H

#include <stddef.h>
#include <stdint.h>

#include "coop_hand.h"

#define COOP_FIGURE_BONES 21 /* the Equip screen's pool slots 0 to 20 */

typedef enum {
    COOP_PIECE_LEGS,   /* bones 0-6 */
    COOP_PIECE_BODY,   /* 7, 8, 11, 16 */
    COOP_PIECE_HEAD,   /* 9, 10 */
    COOP_PIECE_ARMS,   /* 12-14, 17-19 */
    COOP_PIECE_WEAPON, /* 15, and 20 for a weapon of two parts */
    COOP_PIECE_SHIELD, /* 20 */
    COOP_PIECE_COUNT
} CoopPiece;

/* a menu/equip/iNNNN.mod as read from the disc; data NULL: nothing there (no weapon, no shield) */
typedef struct {
    const uint8_t *data;
    size_t size;
} CoopPieceFile;

/* The most bytes CoopFigure_Build writes for these pieces, or 0 when one of them is malformed */
size_t CoopFigure_Room(const CoopPieceFile pieces[COOP_PIECE_COUNT]);

/* Writes the model file at out (16-byte aligned, room bytes) and, right behind it, the texture chunk table
   (ModelInstance.texture_data) at *textures_at, its hands closed as `grips` has them. Returns the bytes written, 0 when a piece is malformed or does not fit. */
size_t CoopFigure_Build(const CoopPieceFile pieces[COOP_PIECE_COUNT], const CoopGrips *grips, uint8_t *out, size_t room, size_t *textures_at);

/* The points of one thing of a weapon's piece, 16 bytes each, 3 floats first: `part` 0 is in the right hand, 1 in the left (a bow).
   Returns how many; 0 when there is no such thing, or the file is malformed */
uint32_t CoopFigure_WeaponPoints(const CoopPieceFile *weapon, int part, const uint8_t **points);

#endif
