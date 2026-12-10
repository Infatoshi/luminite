/* Minecart.PlaceTrack / FrameTrack / Initialize. Minecart.cs 57-482, 840-1019,
 * 1313-1332. Used by pass 102 TrackGenerator and TileFrame of type 314. */

#ifndef TERRARIA_WORLDGEN_MINECART_H
#define TERRARIA_WORLDGEN_MINECART_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

void tr_worldgen_minecart_init(void);
int tr_worldgen_minecart_place_track(tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y, int32_t style);
int tr_worldgen_minecart_frame_track(tr_worldgen_sim_t *sim, int32_t i,
                                     int32_t j, int pound, int mute);
/* Minecart._trackType[frame] (Minecart.cs 57-482 Initialize); -1 when
 * frame is out of range. */
int tr_worldgen_minecart_track_type(int32_t frame);

#endif
