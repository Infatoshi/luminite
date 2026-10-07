#ifndef TERRARIA_TABLES_ITEM_SIZES_H
#define TERRARIA_TABLES_ITEM_SIZES_H

#include <stdint.h>

/* TextureAssets.Item[type] size for the client-faithful full mode (oracle
 * strip 0083). Returns 0 when the type has no texture.
 * src/tables/item_sizes.c. */
int tr_item_texture_size(int32_t type, int32_t *width, int32_t *height);

#endif
