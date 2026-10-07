#ifndef TERRARIA_TABLES_TEXTURE_SIZES_H
#define TERRARIA_TABLES_TEXTURE_SIZES_H

#include <stdint.h>

/* TextureAssets sizes for the client-faithful full mode (oracle strip 0083).
 * Each returns 0 when the type has no texture. src/tables/texture_sizes.c. */
int tr_item_texture_size(int32_t type, int32_t *width, int32_t *height);
int tr_npc_texture_size(int32_t type, int32_t *width, int32_t *height);
int tr_proj_texture_size(int32_t type, int32_t *width, int32_t *height);

#endif
