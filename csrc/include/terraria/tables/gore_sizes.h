#ifndef TERRARIA_TABLES_GORE_SIZES_H
#define TERRARIA_TABLES_GORE_SIZES_H

#include <stdint.h>

/* TextureAssets.Gore[type] size in full mode (oracle strip 0080). Returns 0
 * when the type has no texture. src/tables/gore_sizes.c. */
int tr_gore_texture_size(int32_t type, int32_t *width, int32_t *height);

#endif
