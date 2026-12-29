#ifndef RESTUNTS_ONLINE_STATE_H
#define RESTUNTS_ONLINE_STATE_H

#include "legacy.h"

struct CARSTATE;
struct SIMD;
struct VECTOR;

#define ONLINE_HUD_TEXT_SIZE 120U
/* Enough for all the cars below the clock, for somebody who only watches. */
#define ONLINE_HUD_SIDE_LINES 10U
#define ONLINE_HUD_NOTICES 3U

/* What the race and the menus need to know about the online mode. The game
 * library stays independent of the network, which only the program links. */
struct ONLINE_STATE {
	/* Nonzero while driving a race of a room: no pause, rewind or replay. */
	legacy_u8 racing;
	/* Nonzero when the room ended that race and it must close. */
	legacy_u8 stop;
	/* Place of this player at the start, from 0 to 7. */
	legacy_u8 grid_place;
	/* Nonzero while nobody can see the race, so it does not have to be drawn. */
	legacy_u8 hidden;
	/* Nonzero when the program starts directly inside a room. */
	legacy_u8 starts_in_room;
	/* Nonzero until all the players start together: the cars do not move. */
	legacy_u8 held;
	/* Nonzero while looking at the car of somebody else, which takes the place of
	 * the player's car in the state of the game. */
	legacy_u8 watching;
	/* The index in online_cars of the car being looked at. */
	legacy_u8 watched;
	/* Changes when the camera jumps, because nothing can be blended then. */
	legacy_u8 view;
	/* Shows the online screens until the player goes back to the main menu.
	 * NULL if this program has no online mode. */
	void (*run_menu)(void);
	/* The main menu calls this while it waits for the player. */
	void (*idle)(void);
	/* The race calls these only while racing is set. This one before each frame,
	 * where the state of the game can be replaced. */
	void (*update)(void);
	/* After each step of the player's car. */
	void (*step)(void);
	/* Returns nonzero if the key was for the online race. */
	legacy_s16 (*handle_key)(legacy_s16 key);
	/* A car reached the finish line. Returns nonzero if it has another lap to do,
	 * after preparing it. */
	legacy_s16 (*next_lap)(legacy_s16 car_index);
	/* Whether another player's car blocks the way of this one, whose position is
	 * the first vector of the pose and its rotation the second. */
	legacy_s16 (*collide)(struct CARSTATE *car, struct SIMD *simd, struct VECTOR *pose,
						  legacy_s16 car_index);
};

/* Texts over the race. An empty text is not drawn. */
struct ONLINE_HUD {
	legacy_s8 title[ONLINE_HUD_TEXT_SIZE];
	legacy_s8 subtitle[ONLINE_HUD_TEXT_SIZE];
	legacy_s8 left[ONLINE_HUD_SIDE_LINES][ONLINE_HUD_TEXT_SIZE];
	legacy_s8 right[ONLINE_HUD_SIDE_LINES][ONLINE_HUD_TEXT_SIZE];
	/* What the player is writing to the room. */
	legacy_s8 input[ONLINE_HUD_TEXT_SIZE];
	/* What happened in the race, the newest one at the end. */
	legacy_s8 notices[ONLINE_HUD_NOTICES][ONLINE_HUD_TEXT_SIZE];
};

extern struct ONLINE_STATE online_state;
extern struct ONLINE_HUD online_hud;

#endif
