/* World lane hooks of the 0083 client frame (include/terraria/client_frame.h).
 * Stubs until the world lane lands UpdateWindyDayState, updateCloudLayer,
 * UpdateWeather on the tape, the quality-1 liquid settings and goreTime, and
 * the first draw's cloud wind. Replace this file; keep the signatures. */

#include "terraria/client_frame.h"

#include "terraria/tick_driver.h"
#include "terraria/tick_sim.h"

int tr_client_frame_world_steps(struct tr_tick_sim *sim)
{
    (void)sim;
    return TR_TICK_OK;
}

int tr_client_frame_draw_bg(struct tr_tick_sim *sim)
{
    (void)sim;
    return TR_TICK_OK;
}
