#ifndef RESTUNTS_ONLINE_CARS_H
#define RESTUNTS_ONLINE_CARS_H

#include "replay/multi_replay.h"

/* Somebody who only watches sees all of them. */
#define ONLINE_CARS_CAPACITY 8U
#define ONLINE_CARS_NAME_SIZE 25U

/* Cars of the other players. They are only drawn: the physics of this computer
 * moves the car of its own player and nothing else. */
struct ONLINE_CAR {
	/* The same description that the viewer of several replays draws. */
	struct MULTI_REPLAY_CAR pose;
	/* Where it was one step before, to draw it between both positions. */
	struct CARSTATE previous;
	legacy_s8 name[ONLINE_CARS_NAME_SIZE];
	/* Place in the room, from 0 to 7. */
	legacy_u8 slot;
	/* Nonzero if an original car replaces one that cannot be loaded. */
	legacy_u8 uses_spare;
	/* The palette color of its paint. */
	legacy_u8 color;
	/* Nonzero if the car is no longer on the track. */
	legacy_u8 hidden;
};

struct ONLINE_CARS {
	struct ONLINE_CAR cars[ONLINE_CARS_CAPACITY];
	size_t count;
	/* The color of the car of this player. */
	legacy_u8 player_color;
	/* Makes the resources of one car available before loading its model. NULL
	 * goes back to the installed cars. */
	void (*select_files)(const struct ONLINE_CAR *car);
};

extern struct ONLINE_CARS online_cars;

#endif
