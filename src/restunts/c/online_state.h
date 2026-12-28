#ifndef RESTUNTS_ONLINE_STATE_H
#define RESTUNTS_ONLINE_STATE_H

#include "legacy.h"

/* What the race and the menus need to know about the online mode. The game
 * library stays independent of the network, which only the program links. */
struct ONLINE_STATE {
	/* Nonzero while driving a race of a room: no pause, rewind or replay. */
	legacy_u8 racing;
	/* Nonzero when the room ended that race and it must close. */
	legacy_u8 stop;
	/* Shows the room until the player leaves it. NULL when playing alone. */
	void (*run_room)(void);
};

extern struct ONLINE_STATE online_state;

#endif
