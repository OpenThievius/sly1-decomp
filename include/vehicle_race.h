// SPDX-License-Identifier: CC0-1.0
// The contests a vehicle drives in, and who drives it.
#ifndef VEHICLE_RACE_H
#define VEHICLE_RACE_H

#include "level_data_ids.h"

// Vehicle::kind.
enum VehicleKind {
    VEHICLE_KIND_RACE = 0,  // a race of laps with nitros (At the Dog Track, A Desperate Race)
    VEHICLE_KIND_TALLY = 1, // Burning Rubber: the van rams computers with Square and has to break
                            // g_vehicleTallyGoal of them before the fire slugs do
    VEHICLE_KIND_PLAIN = 2  // neither
};

// How the progress of a race is counted, from 0 to 1.
#define RACE_MARKERS_PER_LAP 3
#define RACE_PROGRESS_PER_MARKER 0.1f

// Vehicle::mode.
enum VehicleMode {
    VEHICLE_MODE_IDLE = 0,  // stands still
    VEHICLE_MODE_PATH = 1,  // follows its path by itself
    VEHICLE_MODE_PAD = 2    // driven by the player
};

#endif
