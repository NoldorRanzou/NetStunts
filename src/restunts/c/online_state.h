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
	/* Place of this player at the start, from 0 to 7. */
	legacy_u8 grid_place;
	/* Nonzero when the program starts directly inside a room. */
	legacy_u8 starts_in_room;
	/* Shows the online screens until the player goes back to the main menu.
	 * NULL if this program has no online mode. */
	void (*run_menu)(void);
};

extern struct ONLINE_STATE online_state;

#endif
