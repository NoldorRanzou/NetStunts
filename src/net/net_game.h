#ifndef STUNTS_NET_GAME_H
#define STUNTS_NET_GAME_H

#include "../restunts/c/legacy.h"

enum NET_STUNTS_MODE {
	/* One lap. The first three win, and a crash ends the race of that car. */
	NET_STUNTS_CLASSIC = 0,
	/* The best lap of a period. Each crash or finish starts another try. */
	NET_STUNTS_TIME_TRIAL = 1,
	/* Several laps. A car that crashes returns to the track. */
	NET_STUNTS_LAPS = 2,
	/* Several races of laps, where the points of each one add up. */
	NET_STUNTS_CUP = 3,
	NET_STUNTS_MODE_COUNT = 4,
};

/* How well a bot drives. */
enum NET_STUNTS_LEVEL {
	NET_STUNTS_EASY = 0,
	NET_STUNTS_MEDIUM = 1,
	NET_STUNTS_HARD = 2,
	NET_STUNTS_LEVEL_COUNT = 3,
};

#define NET_STUNTS_MAX_LAPS 9U
#define NET_STUNTS_MAX_MINUTES 9U
#define NET_STUNTS_MAX_BOTS 7U
#define NET_STUNTS_MIN_PLAYERS 2U
#define NET_STUNTS_CUP_RACES 4U
#define NET_STUNTS_WINNERS 3U

/* What the host chooses for its room. */
struct NET_STUNTS_GAME {
	/* A value of NET_STUNTS_MODE. */
	legacy_u8 mode;
	/* Nonzero if the cars push each other. Never in a time trial. */
	legacy_u8 collisions;
	/* For the modes with laps. */
	legacy_u8 laps;
	/* Length of a time trial. */
	legacy_u8 minutes;
	/* Places that the computer fills while no player takes them. */
	legacy_u8 bots;
	/* Nonzero if the host chooses the track instead of the players. */
	legacy_u8 host_picks;
	/* A value of NET_STUNTS_LEVEL, for the bots without another one. */
	legacy_u8 bot_level;
	/* Which cars can take part, see net_cars.h. Zero for all of them. */
	legacy_u8 cars;
	/* Nonzero if the players vote for the mode of each race. */
	legacy_u8 mode_vote;
};

#endif
