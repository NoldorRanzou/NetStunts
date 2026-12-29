#ifndef RESTUNTS_SDL3_ONLINE_RACE_H
#define RESTUNTS_SDL3_ONLINE_RACE_H

#include <SDL3/SDL.h>
#include "../../c/externs.h"
#include "../../../net/NetStunts.h"

/* A race of a room, from the grid to the results. */
void online_race_begin(const struct NET_STUNTS_RACE *race);
void online_race_end(void);
/* Look at the car of this slot, if this player watches the race. Returns zero
 * if that is impossible. */
legacy_u8 online_race_follow(legacy_u8 slot);

/* online_route.c: how far a car is, and where it can return to the track. */
void online_route_begin(void);
void online_route_end(void);
/* Grows along the track and with each lap, to know who goes first. */
legacy_u32 online_route_progress(const struct CARSTATE *car, legacy_s16 piece, legacy_u32 laps);

#define ROUTE_PLACE_COUNT 32U

struct ROUTE_PLACE {
	struct CARSTATE car;
	legacy_u32 step;
	/* These belong to the player's car only. */
	legacy_s16 confirmed_route, previous_route;
	legacy_s16 minimum_column, maximum_column, minimum_row, maximum_row;
};

/* The last places where a car was driving well. The first one always stays. */
struct ROUTE_PLACES {
	struct ROUTE_PLACE places[ROUTE_PLACE_COUNT];
	legacy_u16 count;
	/* Crashes in a row at the same spot. */
	legacy_u16 attempts;
	legacy_u32 last_crash;
};

/* The car is at the start of a lap: forget the other places. */
void online_route_reset(struct ROUTE_PLACES *places, const struct CARSTATE *car, legacy_u32 step);
/* Keep the place of the car if it can start again from it. */
void online_route_keep(struct ROUTE_PLACES *places, const struct CARSTATE *car, legacy_u32 step);
/* Put a car, stopped, on a place where it was before. Progress tells where it
 * crashed. */
void online_route_restore(struct ROUTE_PLACES *places, struct CARSTATE *car, struct SIMD *simd,
						  legacy_u32 progress, legacy_u32 step);
/* The place that online_route_restore used. */
const struct CARSTATE *online_route_place(const struct ROUTE_PLACES *places);
/* The same for the player's car, which also has to know its way. */
void online_route_begin_lap(legacy_u32 step);
void online_route_remember(legacy_u32 step);
void online_route_recover(legacy_u32 step);

/* online_rivals.c: the cars of the others and the messages about the own one. */
void online_rivals_begin(void);
void online_rivals_step(void);
/* A recorded race went to another moment, so the cars do not travel there. */
void online_rivals_jump(void);
/* Tell the others where a car of this computer is. Life changes when the car
 * appears in another place, and lap counts from one. */
void online_rivals_send(legacy_u8 slot, const struct CARSTATE *car, legacy_u32 tick, legacy_u8 life,
						legacy_u8 lap, legacy_u32 progress);
/* Fill in what the others see of a car. */
void online_rivals_make_pose(struct NET_STUNTS_POSE *pose, const struct CARSTATE *car);
/* Nothing hits the player's car, or another one, for a while. */
/* The cars leave the grid as ghosts, and collide once they are apart. */
void online_rivals_start(void);
void online_rivals_protect_player(void);
void online_rivals_protect(size_t index);
/* The next car that still drives, or the same one if there is no other. */
legacy_u8 online_rivals_next(legacy_u8 index, legacy_s8 direction);
legacy_u8 online_rival_driving(legacy_u8 index);
/* The lap that it is doing, from one. */
legacy_u8 online_rival_lap(legacy_u8 index);
legacy_s16 online_rivals_collide(struct CARSTATE *car, struct SIMD *simd, struct VECTOR *pose,
								 legacy_s16 car_index);

/* online_bots.c: the cars that this computer drives for the room. The index is
 * the one of online_cars, and the car resource must be loaded. */
void online_bots_add(size_t index, void far *car_resource, const struct NET_STUNTS_RIVAL *rival);
void online_bots_begin(const struct NET_STUNTS_GAME *game);
void online_bots_end(void);
void online_bots_step(legacy_u32 step);
legacy_u8 online_bots_owns(size_t index);
void online_bots_read_pose(size_t index, struct NET_STUNTS_POSE *pose);
/* The bot that is moving now crossed the finish line. Returns zero if that was
 * its last lap. */
legacy_u8 online_bots_next_lap(legacy_u8 total_laps, legacy_u32 step);
/* While a bot moves: which one, and where the player's car is. */
size_t online_bots_current(void);
const struct CARSTATE *online_bots_player(void);
/* In track units, along the axis where they are further apart. */
legacy_s32 online_bots_distance(const struct CARSTATE *first, const struct CARSTATE *second);

/* online_colors.c: the palette color of the paint of a car, from its model. */
legacy_s8 far *online_colors_load(const legacy_s8 *id);
legacy_u16 online_colors_count(legacy_s8 far *model);
legacy_u8 online_colors_paint(legacy_s8 far *model, legacy_u16 paint);
/* Tell the room about all the paints of an installed car. */
void online_colors_add(const legacy_s8 *id);

/* online_map.c: the track from above, and where the cars are. */
void online_map_begin(void);
void online_map_update(void);

/* The buttons of a controller for those who watch. For the event hook. */
legacy_u8 online_race_event(const SDL_Event *event);

/* online_director.c: the automatic camera of those who watch. */
void online_director_begin(legacy_u8 laps);
void online_director_set(legacy_u8 on);
legacy_u8 online_director_active(void);
/* After each step. Returns the index of the car to look at. */
legacy_u8 online_director_step(void);

/* online_chat.c: writing to the room during a race. */
void online_chat_open(void);
void online_chat_end(void);

/* online_hud.c: the texts over the race. */
void online_hud_begin(const struct NET_STUNTS_RACE *race);
void online_hud_notice(const legacy_char *text);
/* What happens to the player in the race. */
struct ONLINE_HUD_PLAYER {
	legacy_u8 lap;
	/* The CRASH_EVENT that ended the drive, or zero. */
	legacy_u8 event;
	/* Seconds until the car returns to the track, or zero if it does not. */
	legacy_u8 seconds_to_return;
	/* Finish time in simulation frames. */
	legacy_u32 time;
};
void online_hud_update(const struct ONLINE_HUD_PLAYER *player);

#endif
