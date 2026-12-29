#include <stdlib.h>
#include <SDL3/SDL.h>
#include "../../c/car/car_model.h"
#include "../../c/car/car_resources.h"
#include "../../c/crash_state.h"
#include "../../c/gamestate.h"
#include "../../c/car/car_audio.h"
#include "../../c/extended/extended_physics_snapshot.h"
#include "../../c/online_cars.h"
#include "../../c/online_state.h"
#include "../../c/opponent/opponent.h"
#include "../../c/physics/physics_internal.h"
#include "online_race.h"

/* The drivers of the original game, without the fastest one of the port. */
#define BOTS_DRIVER_COUNT 6U
#define BOTS_AERO_RESISTANCE_COUNT 64U
#define BOTS_RETURN_SECONDS 3U
#define BOTS_RETRY_SECONDS 2U
/* A bot that pushes against something goes through it, and one that does not
 * get anywhere returns to the track. */
#define BOTS_SLOW_SPEED (5U << 8U)
#define BOTS_BLOCKED_SECONDS 3U
#define BOTS_LOST_SECONDS 12U
#define BOTS_POSITION_SHIFT 6U
/* The original opponent does not accelerate while it skids, and a skid after
 * touching another car only ends when it stops. Bots correct a part each step. */
#define BOTS_SKID_CORRECTION 8
/* Bots only avoid cars this close, in track units. */
#define BOTS_AVOID_DISTANCE 700
#define BOTS_FAR_POSITION (LEGACY_S32_MAX / 2)

extern legacy_u8 oppnentSped[OPPONENT_SPEED_COUNT];

struct BOT {
	legacy_u8 slot;
	legacy_u8 driver;
	legacy_u8 grid_place;
	legacy_u8 life;
	legacy_u8 laps;
	legacy_u8 done;
	legacy_u8 target_speed;
	legacy_u8 surface_adhesion;
	legacy_u8 steering_rate;
	legacy_u8 speeds[OPPONENT_SPEED_COUNT];
	legacy_u16 slow_steps;
	legacy_u32 ended_steps;
	legacy_u32 restarted_at;
	/* The pieces that the driver chose, up to a zero after the first one. */
	legacy_u8 *route;
	struct CAR_SURFACE_ADHESION_SETTINGS adhesion_settings;
	struct SIMD simd;
	legacy_s16 aero_resistance[BOTS_AERO_RESISTANCE_COUNT];
	struct CARSTATE car;
	struct ROUTE_PLACES places;
};

static struct BOT *bots[ONLINE_CARS_CAPACITY];
static struct NET_STUNTS_GAME bots_game;
/* The bot that is moving now, by its index in online_cars. */
static size_t current_bot;
/* The player's car while the state of the game belongs to a bot. */
static struct CARSTATE bots_player;

static legacy_u8 bots_return_to_track(void)
{
	return bots_game.mode == NET_STUNTS_LAPS || bots_game.mode == NET_STUNTS_CUP;
}

static legacy_u8 bots_copy_route(struct BOT *bot)
{
	const legacy_u8 *route = (const legacy_u8 *)opponent_route_track_indices;
	size_t count = 1U;
	while (LEGACY_READ_U16_LE(route + count * LEGACY_WORD_BYTES) != 0) {
		count++;
	}
	count++;
	bot->route = malloc(count * LEGACY_WORD_BYTES);
	if (bot->route == NULL) {
		return 0;
	}
	memcpy(bot->route, route, count * LEGACY_WORD_BYTES);
	return 1;
}

/* Lend the opponent of the original game to a bot. */
static void bots_enter(struct BOT *bot)
{
	gameconfig.game_opponenttype = (legacy_s8)bot->driver;
	opponent_route_track_indices = (legacy_s8 far *)bot->route;
	memcpy(oppnentSped, bot->speeds, sizeof(bot->speeds));
	car_surface_adhesion[OPPONENT_CAR_INDEX] = bot->surface_adhesion;
	car_surface_adhesion_settings[OPPONENT_CAR_INDEX] = bot->adhesion_settings;
	car_steering_rate[OPPONENT_CAR_INDEX] = bot->steering_rate;
	simd_opponent = bot->simd;
	simd_opponent.aerorestable = bot->aero_resistance;
	state.opponentstate = bot->car;
	legacy_s16 skid = bot->car.car_velocity_heading_offset;
	state.opponentstate.car_velocity_heading_offset =
		SDL_abs(skid) < BOTS_SKID_CORRECTION ? 0 : (legacy_s16)(skid - skid / BOTS_SKID_CORRECTION);
	state.game_opponent_target_speed = (legacy_s8)bot->target_speed;
}

static void bots_leave(struct BOT *bot)
{
	bot->car = state.opponentstate;
	bot->target_speed = (legacy_u8)state.game_opponent_target_speed;
}

static void bots_place_on_grid(struct BOT *bot)
{
	init_car_on_grid(&state.opponentstate, &simd_opponent, TRANSMISSION_AUTOMATIC, bot->grid_place);
	legacy_u8 route_point = (legacy_u8)state.opponentstate.car_route_point_index;
	opponent_route_advance((legacy_s16)route_point);
	state.opponentstate.car_route_point_index = LEGACY_S8_WRAP_ADD(route_point, ROUTE_POINT_STEP);
}

static void bots_free(size_t index)
{
	if (bots[index] != NULL) {
		free(bots[index]->route);
		free(bots[index]);
		bots[index] = NULL;
	}
}

void online_bots_add(size_t index, void far *car_resource, const struct NET_STUNTS_RIVAL *rival)
{
	bots_free(index);
	struct BOT *bot = calloc(1U, sizeof(*bot));
	if (bot == NULL) {
		return;
	}
	legacy_s8 own_opponent = gameconfig.game_opponenttype;
	bot->slot = rival->slot;
	bot->grid_place = rival->grid_place;
	bot->driver = (legacy_u8)((rival->slot + BOTS_DRIVER_COUNT - 1U) % BOTS_DRIVER_COUNT + 1U);
	memcpy(gameconfig.game_opponentcarid, online_cars.cars[index].pose.id,
		   sizeof(gameconfig.game_opponentcarid));
	setup_aero_trackdata(car_resource, OPPONENT_CAR_INDEX);
	bot->simd = simd_opponent;
	memcpy(bot->aero_resistance, opponent_aero_resistance_table, sizeof(bot->aero_resistance));
	bot->surface_adhesion = car_surface_adhesion[OPPONENT_CAR_INDEX];
	bot->adhesion_settings = car_surface_adhesion_settings[OPPONENT_CAR_INDEX];
	bot->steering_rate = car_steering_rate[OPPONENT_CAR_INDEX];

	gameconfig.game_opponenttype = (legacy_s8)bot->driver;
	load_opponent_data();
	gameconfig.game_opponenttype = own_opponent;
	memcpy(bot->speeds, oppnentSped, sizeof(bot->speeds));
	if (!bots_copy_route(bot)) {
		free(bot);
		return;
	}
	bots[index] = bot;
}

/* What the ticks of the bots change and the player's car needs unchanged. */
struct BOTS_BACKUP {
	struct EXTENDED_PHYSICS_SNAPSHOT physics;
	struct SIMD opponent_simd;
	legacy_s8 far *route;
	legacy_s8 opponent;
	legacy_s8 audio_ready;
};

static struct BOTS_BACKUP backup;

static void bots_save(void)
{
	extended_physics_capture(&backup.physics);
	backup.opponent_simd = simd_opponent;
	backup.route = opponent_route_track_indices;
	backup.opponent = gameconfig.game_opponenttype;
	backup.audio_ready = audio_car_state_ready;
	bots_player = state.playerstate;
	/* The bots have no engine of their own in the sound driver. */
	audio_car_state_ready = 0;
}

static void bots_restore(void)
{
	extended_physics_restore(&backup.physics);
	simd_opponent = backup.opponent_simd;
	opponent_route_track_indices = backup.route;
	gameconfig.game_opponenttype = backup.opponent;
	audio_car_state_ready = backup.audio_ready;
}

void online_bots_begin(const struct NET_STUNTS_GAME *game)
{
	bots_game = *game;
	bots_save();
	for (size_t index = 0; index < online_cars.count; index++) {
		struct BOT *bot = bots[index];
		if (bot != NULL) {
			bots_enter(bot);
			bots_place_on_grid(bot);
			bots_leave(bot);
			online_route_reset(&bot->places, &bot->car, 0);
		}
	}
	bots_restore();
}

void online_bots_end(void)
{
	for (size_t index = 0; index < ONLINE_CARS_CAPACITY; index++) {
		bots_free(index);
	}
}

legacy_u8 online_bots_owns(size_t index)
{
	return bots[index] != NULL;
}

size_t online_bots_current(void)
{
	return current_bot;
}

const struct CARSTATE *online_bots_player(void)
{
	return &bots_player;
}

legacy_s32 online_bots_distance(const struct CARSTATE *first, const struct CARSTATE *second)
{
	legacy_s32 x = SDL_abs((first->car_position.lx >> BOTS_POSITION_SHIFT) -
						   (second->car_position.lx >> BOTS_POSITION_SHIFT));
	legacy_s32 z = SDL_abs((first->car_position.lz >> BOTS_POSITION_SHIFT) -
						   (second->car_position.lz >> BOTS_POSITION_SHIFT));
	return SDL_max(x, z);
}

/* The original opponent avoids the player's car. A bot avoids the nearest one. */
static void bots_choose_neighbor(const struct BOT *bot, size_t own_index)
{
	const struct CARSTATE *nearest = NULL;
	legacy_s32 nearest_distance = BOTS_AVOID_DISTANCE;
	if (bots_game.mode != NET_STUNTS_TIME_TRIAL) {
		if (!online_state.watching) {
			legacy_s32 distance = online_bots_distance(&bots_player, &bot->car);
			if (distance < nearest_distance) {
				nearest = &bots_player;
				nearest_distance = distance;
			}
		}
		for (size_t index = 0; index < online_cars.count; index++) {
			const struct CARSTATE *car = &online_cars.cars[index].pose.state;
			legacy_s32 distance = online_bots_distance(car, &bot->car);
			if (index != own_index && !online_cars.cars[index].hidden &&
				distance < nearest_distance) {
				nearest = car;
				nearest_distance = distance;
			}
		}
	}
	if (nearest != NULL) {
		state.playerstate = *nearest;
	} else {
		state.playerstate = bots_player;
		state.playerstate.car_position.ly = BOTS_FAR_POSITION;
	}
}

static legacy_s16 bots_piece(const struct BOT *bot)
{
	return LEGACY_READ_S16_LE(bot->route +
							  (legacy_u16)bot->car.car_route_index * LEGACY_WORD_BYTES);
}

static legacy_u32 bots_progress(const struct BOT *bot)
{
	return online_route_progress(&bot->car, bots_piece(bot), bot->laps);
}

static void bots_restart(struct BOT *bot, size_t index, legacy_u32 step)
{
	if (bots_game.mode == NET_STUNTS_TIME_TRIAL) {
		bots_place_on_grid(bot);
		bot->restarted_at = step;
	} else {
		online_route_restore(&bot->places, &state.opponentstate, &simd_opponent,
							 bots_progress(bot), step);
		/* The point that it was driving to when it was there. */
		const struct CARSTATE *place = online_route_place(&bot->places);
		state.opponentstate.car_route_index = place->car_route_index;
		state.opponentstate.car_route_point_index = place->car_route_point_index;
	}
	bot->life++;
	bot->ended_steps = 0;
	bot->slow_steps = 0;
	online_rivals_protect(index);
}

static void bots_step_ended(struct BOT *bot, size_t index, legacy_u32 step)
{
	legacy_u8 finished = bot->car.car_crashBmpFlag == CRASH_EVENT_FINISH;
	legacy_u8 timed = bots_game.mode == NET_STUNTS_TIME_TRIAL;
	if (bot->ended_steps == 0 && (finished || (!timed && !bots_return_to_track()))) {
		net_stunts_finish_race(bot->slot, finished, finished ? step - bot->restarted_at : 0);
		bot->done = !timed;
	}
	bot->ended_steps++;
	legacy_u32 seconds = timed ? BOTS_RETRY_SECONDS : BOTS_RETURN_SECONDS;
	if (!bot->done && bot->ended_steps >= seconds * (legacy_u16)framespersec) {
		bots_restart(bot, index, step);
	}
}

static void bots_step_driving(struct BOT *bot, size_t index, legacy_u32 step)
{
	online_route_keep(&bot->places, &bot->car, step);
	if (state.opponentstate.car_actual_speed >= BOTS_SLOW_SPEED) {
		bot->slow_steps = 0;
		return;
	}
	bot->slow_steps++;
	if (bot->slow_steps == BOTS_BLOCKED_SECONDS * (legacy_u16)framespersec) {
		online_rivals_protect(index);
	} else if (bot->slow_steps >= BOTS_LOST_SECONDS * (legacy_u16)framespersec) {
		bots_restart(bot, index, step);
	}
}

void online_bots_step(legacy_u32 step)
{
	bots_save();
	for (size_t index = 0; index < online_cars.count; index++) {
		struct BOT *bot = bots[index];
		if (bot == NULL) {
			continue;
		}
		current_bot = index;
		bots_enter(bot);
		bots_choose_neighbor(bot, index);
		update_opponent_tick();
		bots_leave(bot);
		if (bot->car.car_crashBmpFlag != CRASH_EVENT_NONE) {
			bots_step_ended(bot, index, step);
		} else {
			bots_step_driving(bot, index, step);
		}
		bots_leave(bot);
		online_rivals_send(bot->slot, &bot->car, step, bot->life, (legacy_u8)(bot->laps + 1U),
						   bots_progress(bot));
	}
	bots_restore();
}

void online_bots_read_pose(size_t index, struct NET_STUNTS_POSE *pose)
{
	const struct BOT *bot = bots[index];
	online_rivals_make_pose(pose, &bot->car);
	pose->life = bot->life;
	pose->lap = (legacy_u8)(bot->laps + 1U);
}

legacy_u8 online_bots_next_lap(legacy_u8 total_laps, legacy_u32 step)
{
	struct BOT *bot = bots[current_bot];
	if (bot->laps + 1U >= total_laps) {
		return 0;
	}
	bot->laps++;
	state.opponentstate.car_lap_count = 0;
	online_route_reset(&bot->places, &state.opponentstate, step);
	return 1;
}
