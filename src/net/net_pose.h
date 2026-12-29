#ifndef STUNTS_NET_POSE_H
#define STUNTS_NET_POSE_H

#include "../restunts/c/legacy.h"

#define NET_STUNTS_WHEELS 4U
#define NET_STUNTS_AXES 3U

/* How a car looks at one step of the physics of its own computer. The units are
 * those of the game: 64 for each unit of the track, and 1024 angles in a turn. */
struct NET_STUNTS_POSE {
	/* Steps since this player started the race. */
	legacy_u32 tick;
	/* Changes when the car jumps to another place, which must not look like a
	 * very fast trip. */
	legacy_u8 life;
	legacy_s32 position[NET_STUNTS_AXES];
	legacy_s16 rotation[NET_STUNTS_AXES];
	legacy_s16 steering;
	legacy_s16 suspension[NET_STUNTS_WHEELS];
	legacy_u8 surfaces[NET_STUNTS_WHEELS];
	legacy_u16 speed;
	legacy_s16 rpm;
	legacy_u8 braking;
	/* A value of CRASH_EVENT. */
	legacy_u8 crash;
	legacy_u8 sounds;
	/* One more than the slot of the car that this one is pushing, or zero. */
	legacy_u8 touched;
	/* Complete laps, and a number that grows along the track with them, to know
	 * who goes first. */
	legacy_u8 lap;
	legacy_u32 progress;
};

#endif
