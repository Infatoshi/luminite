/* Registered pass 46: WorldGen "Wet Jungle" lambda. */
#ifndef TERRARIA_WORLDGEN_PASS_046_WET_JUNGLE_H
#define TERRARIA_WORLDGEN_PASS_046_WET_JUNGLE_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_wet_jungle(tr_worldgen_sim_t *sim);

/* .NET 8 System.Math.Max(double, double): IEEE 754:2019 maximum.
 * Either NaN is returned. +0.0 is greater than -0.0. */
double tr_cs_math_max(double val1, double val2);

#endif
