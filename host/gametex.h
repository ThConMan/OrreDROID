/* The games' own menu textures, read from the disc (host/gametex.c) */
#ifndef COLO_GAMETEX_H
#define COLO_GAMETEX_H

typedef struct { unsigned char* px; int w, h; } GameTex;   /* straight-alpha RGBA, top row first */

/* A member of a disc FSYS, decompressed. The caller frees the result. */
unsigned char* colo_game_entry(const char* fsys, unsigned int id, unsigned int* size, unsigned int* type);

/* the texture with entry id `id` in the disc file `fsys` (e.g. "/common.fsys"), decoded once and kept; NULL if it isn't
 * there or isn't a texture */
const GameTex* colo_game_tex(const char* fsys, unsigned int id);

/* Snagem Hideout sign from the room model. The caller frees out->px on success. */
int colo_snagem_sign(GameTex* out);

#endif
