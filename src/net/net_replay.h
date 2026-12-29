#ifndef STUNTS_NET_REPLAY_H
#define STUNTS_NET_REPLAY_H

#include "../restunts/c/legacy.h"

/* The state of a recorded race that is being shown. */
struct NET_STUNTS_REPLAY {
	/* Milliseconds. */
	legacy_u32 position;
	legacy_u32 length;
	/* Hundredths of the real one, or zero while it is paused. */
	legacy_u16 speed;
};

#endif
