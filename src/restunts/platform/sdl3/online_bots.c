#include <stdlib.h>
#include <SDL3/SDL.h>
#include "../../c/car/car_model.h"
#include "../../c/car/car_resources.h"
#include "../../c/crash_state.h"
#include "../../c/gamestate.h"
#include "../../c/math/math.h"
#include "../../c/car/car_audio.h"
#include "../../c/extended/extended_physics_snapshot.h"
#include "../../c/online_cars.h"
#include "../../c/online_state.h"
#include "../../c/opponent/opponent.h"
#include "../../c/physics/physics_internal.h"
#include "../../c/track/track_objects.h"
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
#define BOTS_FAR_POSITION (LEGACY_S32_MAX / 2)
/* The original opponent sees another car at 600 track units. */
#define BOTS_SEEN_DISTANCE 560
/* How many pieces of the track a bot looks at, to brake in time. */
#define BOTS_PIECES_AHEAD 5U
/* The next piece is farther than this only after a jump. */
#define BOTS_JUMP_DISTANCE 1500
#define BOTS_JUMP_SPEED 115U
#define BOTS_JUMP_PIECES 4U
#define BOTS_ROUTE_VECTORS 4U
/* Places of the speed table of the original game. */
#define BOTS_SPEED_JUMP 10U
#define BOTS_SPEED_LOOP 14U
/* The speed of a straight also tells how much the driver uses of the engine, and
 * this is all of it. */
#define BOTS_NO_LIMIT 200U
/* The progress of two pieces of the track. */
#define BOTS_ATTEMPT_UNITS 2048U
#define BOTS_ATTEMPT_COUNT 8U
#define BOTS_ATTEMPT_PARTS 4U
#define BOTS_PUSH_SPEED 160U
#define BOTS_PUSH_STEP 25U
#define BOTS_PUSH_LIMIT 240U
#define BOTS_SPEED_SHIFT 8U
/* Of the physical models of the pieces: from here on they are narrow. */
#define BOTS_LAST_WIDE_MODEL 9
#define BOTS_MISTAKE_SECONDS 1U
#define BOTS_MISTAKE_SPEED 40U
#define BOTS_RANDOM_FACTOR 1103515245U
#define BOTS_RANDOM_TERM 12345U
#define BOTS_RANDOM_SHIFT 16U

/* How each level drives. */
struct BOT_SKILL {
	/* Miles per hour for each kind of piece: a straight, a sharp corner and a wide
	 * one, each on asphalt, dirt and ice; a banked corner, a ramp, a pipe, a
	 * corkscrew, a chicane, a loop and the obstacles. */
	legacy_u8 speeds[OPPONENT_SPEED_COUNT];
	/* What the square of the speed can lose in each track unit. Zero for somebody who
	 * only brakes when the corner is there. */
	legacy_u16 braking;
	/* The original opponent does not accelerate while it skids, and a skid after
	 * touching another car only ends when it stops. Bots correct a part each step. */
	legacy_s16 skid_correction;
	/* From this distance, in track units, it goes around another car. */
	legacy_s16 avoid_distance;
	/* The usual time between two mistakes, and how much it turns the wheel then. */
	legacy_u16 mistake_seconds;
	legacy_s16 mistake_steering;
};

static const struct BOT_SKILL bot_skills[NET_STUNTS_LEVEL_COUNT] = {
	{{90, 65, 50, 30, 22, 15, 48, 36, 22, 85, 115, 20, 30, 70, 90, 40}, 0, 12, 500, 14U, 30},
	{{170, 130, 95, 42, 31, 20, 78, 60, 38, 135, 115, 24, 32, 115, 120, 50}, 8U, 8, 800, 60U, 14},
	{{200, 150, 110, 56, 38, 24, 108, 84, 44, 180, 115, 27, 50, 150, 140, 60}, 10U, 4, 1100, 0, 0},
};

extern legacy_u8 oppnentSped[OPPONENT_SPEED_COUNT];

struct BOT {
	legacy_u8 slot;
	legacy_u8 driver;
	legacy_u8 grid_place;
	legacy_u8 life;
	legacy_u8 laps;
	legacy_u8 done;
	legacy_u8 level;
	legacy_u8 surface_adhesion;
	legacy_u8 steering_rate;
	legacy_u16 slow_steps;
	legacy_u8 crashed_jumping;
	/* Steps until the next mistake, or until this one ends. */
	legacy_u16 mistake_steps;
	legacy_s16 mistake_steering;
	legacy_u8 mistakes_ready;
	legacy_u32 random;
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
	memcpy(oppnentSped, bot_skills[bot->level].speeds, sizeof(bot_skills[bot->level].speeds));
	car_surface_adhesion[OPPONENT_CAR_INDEX] = bot->surface_adhesion;
	car_surface_adhesion_settings[OPPONENT_CAR_INDEX] = bot->adhesion_settings;
	car_steering_rate[OPPONENT_CAR_INDEX] = bot->steering_rate;
	simd_opponent = bot->simd;
	simd_opponent.aerorestable = bot->aero_resistance;
	state.opponentstate = bot->car;
	legacy_s16 skid = bot->car.car_velocity_heading_offset;
	legacy_s16 correction = bot_skills[bot->level].skid_correction;
	state.opponentstate.car_velocity_heading_offset =
		SDL_abs(skid) < correction ? 0 : (legacy_s16)(skid - skid / correction);
}

static void bots_leave(struct BOT *bot)
{
	bot->car = state.opponentstate;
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
	bot->level = SDL_min(rival->level, NET_STUNTS_LEVEL_COUNT - 1U);
	bot->random = net_stunts_clock() + rival->slot;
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

/* How far in front of the bot the other car is. Negative if it is behind. */
static legacy_s32 bots_ahead(const struct BOT *bot, const struct CARSTATE *other)
{
	legacy_s16 heading = LEGACY_S16_WRAP_NEGATE(bot->car.car_rotate.x);
	legacy_s16 x = (legacy_s16)((other->car_position.lx >> BOTS_POSITION_SHIFT) -
								(bot->car.car_position.lx >> BOTS_POSITION_SHIFT));
	legacy_s16 z = (legacy_s16)((other->car_position.lz >> BOTS_POSITION_SHIFT) -
								(bot->car.car_position.lz >> BOTS_POSITION_SHIFT));
	return multiply_and_scale(sin_fast((legacy_u16)heading), x) +
		   multiply_and_scale(cos_fast((legacy_u16)heading), z);
}

/* A car in front matters before the ones beside or behind, which are only a danger
 * when they are near. Returns the distance, or a longer one if it does not matter. */
static legacy_s32 bots_neighbor_distance(const struct BOT *bot, const struct CARSTATE *other)
{
	legacy_s32 distance = online_bots_distance(other, &bot->car);
	if (bots_ahead(bot, other) > 0 || distance < BOTS_SEEN_DISTANCE / 2) {
		return distance;
	}
	return LEGACY_S32_MAX;
}

static legacy_s16 bots_route_piece(const struct BOT *bot, legacy_u16 index)
{
	return LEGACY_READ_S16_LE(bot->route + index * LEGACY_WORD_BYTES);
}

static legacy_u16 bots_next_index(const struct BOT *bot, legacy_u16 index)
{
	index++;
	return bots_route_piece(bot, index) == 0 ? 0 : index;
}

/* Whether there is room to leave the middle of this piece: a plain road, a corner, a
 * chicane or a fork. The others have walls, or nothing, at their sides. */
static legacy_u8 bots_piece_is_wide(const struct BOT *bot, legacy_u16 index)
{
	legacy_u8 element = (legacy_u8)track_route_element_ids[bots_route_piece(bot, index)];
	return trkObjectList[element].ss_physicalModel <= BOTS_LAST_WIDE_MODEL;
}

static legacy_u8 bots_has_room(const struct BOT *bot)
{
	legacy_u16 index = (legacy_u16)bot->car.car_route_index;
	return bots_piece_is_wide(bot, index) &&
		   bots_piece_is_wide(bot, bots_next_index(bot, index));
}

/* The original opponent avoids the player's car. A bot avoids the nearest one. */
static void bots_choose_neighbor(const struct BOT *bot, size_t own_index)
{
	const struct CARSTATE *nearest = NULL;
	legacy_s32 nearest_distance = bot_skills[bot->level].avoid_distance;
	if (bots_game.mode != NET_STUNTS_TIME_TRIAL && bots_has_room(bot)) {
		if (!online_state.watching) {
			legacy_s32 distance = bots_neighbor_distance(bot, &bots_player);
			if (distance < nearest_distance) {
				nearest = &bots_player;
				nearest_distance = distance;
			}
		}
		for (size_t index = 0; index < online_cars.count; index++) {
			const struct CARSTATE *car = &online_cars.cars[index].pose.state;
			if (index == own_index || online_cars.cars[index].hidden) {
				continue;
			}
			legacy_s32 distance = bots_neighbor_distance(bot, car);
			if (distance < nearest_distance) {
				nearest = car;
				nearest_distance = distance;
			}
		}
	}
	if (nearest == NULL) {
		state.playerstate = bots_player;
		state.playerstate.car_position.ly = BOTS_FAR_POSITION;
		return;
	}
	state.playerstate = *nearest;
	if (nearest_distance > BOTS_SEEN_DISTANCE) {
		/* Bring it nearer, so that the bot starts to go around it now. */
		struct VECTORLONG *place = &state.playerstate.car_position;
		const struct VECTORLONG *own = &bot->car.car_position;
		place->lx = own->lx + (place->lx - own->lx) / nearest_distance * BOTS_SEEN_DISTANCE;
		place->lz = own->lz + (place->lz - own->lz) / nearest_distance * BOTS_SEEN_DISTANCE;
	}
}

static legacy_s32 bots_flat_distance(legacy_s32 x, legacy_s32 z)
{
	return (legacy_s32)SDL_sqrt((legacy_f64)x * x + (legacy_f64)z * z);
}

/* The first point of a piece of the route, and the speed that the level has for it. */
static legacy_u8 bots_read_piece(const struct BOT *bot, legacy_u16 index, struct VECTOR *place)
{
	struct VECTOR points[BOTS_ROUTE_VECTORS];
	legacy_s8 speed = 0;
	(void)get_track_route_point(bots_route_piece(bot, index), points, ROUTE_POINT_FIRST, &speed);
	*place = points[0];
	return (legacy_u8)speed;
}

/* The speed to jump from this piece, or zero if the next one touches it. From a ramp
 * it is always the same, and from an elevated road only the distance matters. */
static legacy_u8 bots_jump_speed(const struct BOT *bot, legacy_u16 index)
{
	struct VECTOR start;
	struct VECTOR landing;
	legacy_u8 element = (legacy_u8)track_route_element_ids[bots_route_piece(bot, index)];
	if (trkObjectList[element].ss_multiTileFlag != 0) {
		return 0;
	}
	legacy_u8 speed = bots_read_piece(bot, index, &start);
	(void)bots_read_piece(bot, bots_next_index(bot, index), &landing);
	if (bots_flat_distance(landing.x - start.x, landing.z - start.z) <= BOTS_JUMP_DISTANCE) {
		return 0;
	}
	return speed == bot_skills[bot->level].speeds[BOTS_SPEED_JUMP] ? BOTS_JUMP_SPEED
																   : LEGACY_U8_MAX;
}

/* The same for a jump that starts here or after the ramp or the road that is here. */
static legacy_u8 bots_next_jump_speed(const struct BOT *bot, legacy_u16 index)
{
	const legacy_u8 *speeds = bot_skills[bot->level].speeds;
	for (legacy_u32 ahead = 0; ahead < BOTS_JUMP_PIECES; ahead++) {
		struct VECTOR place;
		legacy_u8 speed = bots_jump_speed(bot, index);
		if (speed != 0) {
			return speed;
		}
		speed = bots_read_piece(bot, index, &place);
		if (speed != speeds[BOTS_SPEED_JUMP] && speed != speeds[0]) {
			break;
		}
		index = bots_next_index(bot, index);
	}
	return 0;
}

/* The speed for this place: the one of the piece, or less if the bot has to brake
 * now for a slower piece ahead. A jump and a loop need all their speed, whatever
 * comes later. */
static legacy_u8 bots_target_speed(const struct BOT *bot)
{
	const struct BOT_SKILL *skill = &bot_skills[bot->level];
	legacy_u16 index = (legacy_u16)bot->car.car_route_index;
	struct VECTOR place;
	legacy_u32 limit = bots_read_piece(bot, index, &place);
	legacy_u8 jump_speed = bots_next_jump_speed(bot, index);
	if (jump_speed != 0) {
		return (legacy_u8)SDL_max(limit, jump_speed);
	}
	if (limit == BOTS_NO_LIMIT) {
		/* As fast as the car goes. */
		limit = LEGACY_U8_MAX;
	}
	if (skill->braking == 0 || limit == skill->speeds[BOTS_SPEED_LOOP]) {
		return (legacy_u8)limit;
	}
	legacy_s32 from_x = bot->car.car_position.lx >> BOTS_POSITION_SHIFT;
	legacy_s32 from_z = bot->car.car_position.lz >> BOTS_POSITION_SHIFT;
	legacy_u32 distance = (legacy_u32)bots_flat_distance(place.x - from_x, place.z - from_z);
	for (legacy_u32 ahead = 1U; ahead < BOTS_PIECES_AHEAD; ahead++) {
		struct VECTOR next;
		index = bots_next_index(bot, index);
		legacy_u32 speed = bots_read_piece(bot, index, &next);
		distance += (legacy_u32)bots_flat_distance(next.x - place.x, next.z - place.z);
		speed = (legacy_u32)SDL_sqrt((legacy_f64)(speed * speed + skill->braking * distance));
		limit = SDL_min(limit, speed);
		if (bots_next_jump_speed(bot, index) != 0) {
			break;
		}
		place = next;
	}
	return (legacy_u8)limit;
}

static legacy_s16 bots_piece(const struct BOT *bot)
{
	return bots_route_piece(bot, (legacy_u16)bot->car.car_route_index);
}

static legacy_u32 bots_progress(const struct BOT *bot)
{
	return online_route_progress(&bot->car, bots_piece(bot), bot->laps);
}

/* A driver who crashed there tries it at another speed: first slower, then faster,
 * and each time a little more. A jump only needs more. */
static legacy_u8 bots_other_speed(const struct BOT *bot, legacy_u8 speed)
{
	legacy_u16 attempts = bot->places.attempts;
	legacy_u32 progress = bots_progress(bot);
	if (attempts == 0 || progress > bot->places.last_crash + BOTS_ATTEMPT_UNITS) {
		return speed;
	}
	legacy_u32 change = (attempts - 1U) % BOTS_ATTEMPT_COUNT / 2U + 1U;
	legacy_u32 other = attempts % 2U != 0 && !bot->crashed_jumping
						   ? speed * BOTS_ATTEMPT_PARTS / (BOTS_ATTEMPT_PARTS + change)
						   : speed * (BOTS_ATTEMPT_PARTS + change) / BOTS_ATTEMPT_PARTS;
	return (legacy_u8)SDL_min(other, LEGACY_U8_MAX);
}

/* There may be no room for a longer approach to a jump, and some are too long for the
 * car. From the second attempt on the bot flies as fast as it has to, and faster each
 * time, instead of falling there all the race. */
static void bots_push(const struct BOT *bot)
{
	legacy_u16 attempts = bot->places.attempts;
	legacy_u16 index = (legacy_u16)bot->car.car_route_index;
	legacy_u32 jump_speed = bots_jump_speed(bot, index);
	if (attempts == 0 || !bot->crashed_jumping || jump_speed == 0 ||
		bots_progress(bot) > bot->places.last_crash + BOTS_ATTEMPT_UNITS) {
		return;
	}
	legacy_u32 speed =
		SDL_min(jump_speed, BOTS_PUSH_SPEED) + (legacy_u32)(attempts - 1U) * BOTS_PUSH_STEP;
	speed = SDL_min(speed, BOTS_PUSH_LIMIT) << BOTS_SPEED_SHIFT;
	if (state.opponentstate.car_actual_speed < speed) {
		state.opponentstate.car_actual_speed = (legacy_u16)speed;
		state.opponentstate.car_rev_speed = (legacy_u16)speed;
	}
}

static legacy_u32 bots_random(struct BOT *bot)
{
	bot->random = bot->random * BOTS_RANDOM_FACTOR + BOTS_RANDOM_TERM;
	return bot->random >> BOTS_RANDOM_SHIFT;
}

/* From time to time a driver enters too fast and turns the wheel too much. */
static void bots_make_mistakes(struct BOT *bot)
{
	const struct BOT_SKILL *skill = &bot_skills[bot->level];
	legacy_u32 rate = (legacy_u16)framespersec;
	if (skill->mistake_seconds == 0) {
		return;
	}
	if (bot->mistake_steps == 0) {
		if (bot->mistake_steering != 0 || !bot->mistakes_ready) {
			bot->mistakes_ready = 1;
			bot->mistake_steering = 0;
			bot->mistake_steps =
				(legacy_u16)(rate * (skill->mistake_seconds / 2U +
									 bots_random(bot) % skill->mistake_seconds));
		} else {
			bot->mistake_steps = (legacy_u16)(rate * BOTS_MISTAKE_SECONDS);
			bot->mistake_steering = bots_random(bot) % 2U != 0
										? skill->mistake_steering
										: (legacy_s16)-skill->mistake_steering;
		}
	}
	bot->mistake_steps--;
	if (bot->mistake_steering != 0 &&
		state.opponentstate.car_sumSurfFrontWheels != CAR_WHEEL_CONTACT_NONE &&
		bots_has_room(bot)) {
		legacy_u32 speed = (legacy_u8)state.game_opponent_target_speed + BOTS_MISTAKE_SPEED;
		state.game_opponent_target_speed = (legacy_s8)(legacy_u8)SDL_min(speed, LEGACY_U8_MAX);
		state.opponentstate.car_steeringAngle =
			(legacy_s16)(state.opponentstate.car_steeringAngle + bot->mistake_steering / 2);
	}
}

static void bots_restart(struct BOT *bot, size_t index, legacy_u32 step)
{
	legacy_u16 crash_index = (legacy_u16)bot->car.car_route_index;
	bot->crashed_jumping =
		bots_jump_speed(bot, crash_index) != 0 ||
		(crash_index > 0 && bots_jump_speed(bot, (legacy_u16)(crash_index - 1U)) != 0);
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
	/* The next mistake is far. */
	bot->mistakes_ready = 0;
	bot->mistake_steps = 0;
	bot->mistake_steering = 0;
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
		state.game_opponent_target_speed = (legacy_s8)bots_other_speed(bot, bots_target_speed(bot));
		bots_make_mistakes(bot);
		bots_push(bot);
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
