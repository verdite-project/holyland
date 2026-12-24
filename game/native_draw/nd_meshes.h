/* nd_meshes.h: PC-only. A model's meshes for the adapter files of game/native_draw/: one a part, made from all its
   data blocks (native_draw.c). */
#ifndef ND_MESHES_H
#define ND_MESHES_H

#include "model/model.h"
#include "port/render.h"

/* the parts at most of a model drawn natively (each file keeps its model's meshes by part, from the check that they
   can all be drawn to the draws); one of more is left to the PS2 path */
#define ND_MAX_PARTS 2048

/* The part's data blocks, what Model_DrawPosed and Model_DrawSkinned send a DMA REF each of, as one mesh of fmt into
   *mesh (0: the part has none). 1; or 0 if one cannot be drawn natively (rd_mesh_why), or the first does not start
   VU1 program program (its MSCAL and set-up: else its vertex matrix would be the part's before, which a draw of its
   own cannot say). */
int NativeDraw_PartMesh(const ModelPart *part, RdVertexFormat fmt, u32 program, RdMesh *mesh);

/* The meshes a draw of the part names: its one, or none */
#define ND_MESH_COUNT(mesh) ((mesh) != 0 ? 1u : 0u)

#endif
