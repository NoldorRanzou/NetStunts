#include <SDL3/SDL.h>
#include "../../c/car/car_model.h"
#include "../../c/crash_state.h"
#include "../../c/online_cars.h"
#include "../../c/online_state.h"
#include "../../c/physics/physics_internal.h"
#include "online_race.h"

#define RIVALS_MS_PER_SECOND 1000U
/* The clock of the drawn positions follows the real one little by little. */
#define RIVALS_CLOCK_CORRECTION 16
#define RIVALS_CLOCK_JUMP_STEPS 2
/* Of a recorded race, in hundredths. */
#define RIVALS_USUAL_SPEED 100
/* Time to see how a car ended before it leaves the track. */
#define RIVALS_ENDED_MS 4000U
/* A car that returns to the track cannot be hit yet. */
#define RIVALS_PROTECTED_MS 3000U
/* Time to leave the grid without pushing each other. */
#define RIVALS_START_MS 5000U
/* There is no reverse gear, so a car stopped behind another one would never
 * leave. After pushing this long without a pause, it goes through. */
#define RIVALS_BLOCKED_MS 3000U
#define RIVALS_BLOCKED_PAUSE_MS 500U
/* Ghosts this close would cover the view of the driver. */
#define RIVALS_GHOST_DISTANCE 110

struct RIVAL {
	legacy_u8 known;
	legacy_u8 life;
	legacy_u8 lap;
	legacy_u8 crash;
	legacy_u32 ended_at;
	legacy_u32 protected_until;
};

static struct RIVAL rivals[ONLINE_CARS_CAPACITY];
/* Where each one started. */
static struct CARSTATE rivals_grid[ONLINE_CARS_CAPACITY];
static legacy_u32 rivals_clock;
static legacy_u32 player_protected_until;
static legacy_u32 player_blocked_since;
static legacy_u32 player_blocked_at;
/* One more than the slot of the last car that the player pushed, until the next
 * position leaves. */
static legacy_u8 player_touched;
static legacy_u8 rivals_mode;
static legacy_u8 rivals_collisions;
static legacy_u8 rivals_laps;

void online_rivals_begin(void)
{
	SDL_zeroa(rivals);
	rivals_clock = net_stunts_clock();
	player_protected_until = rivals_clock;
	player_blocked_since = rivals_clock;
	player_blocked_at = rivals_clock;
	struct NET_STUNTS_RACE race;
	if (net_stunts_get_race(&race)) {
		rivals_mode = race.game.mode;
		rivals_laps = race.game.laps;
		rivals_collisions = race.game.collisions != 0 && rivals_mode != NET_STUNTS_TIME_TRIAL;
	}
	for (size_t index = 0; index < online_cars.count; index++) {
		online_cars.cars[index].previous = online_cars.cars[index].pose.state;
		online_cars.cars[index].hidden = 0;
		rivals_grid[index] = online_cars.cars[index].pose.state;
		rivals[index].protected_until = rivals_clock;
	}
}

static legacy_u8 rivals_before(legacy_u32 first, legacy_u32 second)
{
	return (legacy_s32)(first - second) < 0;
}

/* One step of the simulation lasts exactly this, whatever the real clock says
 * about when it was calculated. */
static void rivals_advance_clock(void)
{
	legacy_s32 step = (legacy_s32)(RIVALS_MS_PER_SECOND / (legacy_u16)framespersec);
	legacy_u32 now = net_stunts_clock();
	struct NET_STUNTS_REPLAY replay;
	if (net_stunts_get_replay(&replay)) {
		if (replay.speed == 0) {
			rivals_clock = now;
			return;
		}
		step = step * replay.speed / RIVALS_USUAL_SPEED;
	}
	rivals_clock += (legacy_u32)step;
	legacy_s32 difference = (legacy_s32)(now - rivals_clock);
	if (difference > step * RIVALS_CLOCK_JUMP_STEPS ||
		-difference > step * RIVALS_CLOCK_JUMP_STEPS) {
		rivals_clock = now;
	} else {
		rivals_clock += (legacy_u32)(difference / RIVALS_CLOCK_CORRECTION);
	}
}

static void rivals_read_pose(struct CARSTATE *car, const struct NET_STUNTS_POSE *pose)
{
	car->car_previous_position = car->car_position;
	car->car_position.lx = pose->position[0];
	car->car_position.ly = pose->position[1];
	car->car_position.lz = pose->position[2];
	car->car_rotate.x = pose->rotation[0];
	car->car_rotate.y = pose->rotation[1];
	car->car_rotate.z = pose->rotation[2];
	car->car_steeringAngle = pose->steering;
	for (size_t wheel = 0; wheel < CARSTATE_WHEEL_COUNT; wheel++) {
		car->car_suspension_deflection[wheel] = pose->suspension[wheel];
		car->car_surfaceWhl[wheel] = (legacy_s8)pose->surfaces[wheel];
	}
	car->car_actual_speed = pose->speed;
	car->car_rev_speed = pose->speed;
	car->car_currpm = pose->rpm;
	car->car_is_braking = (legacy_s8)pose->braking;
	car->car_crashBmpFlag = (legacy_s8)pose->crash;
	car->car_sound_flags = (legacy_s8)pose->sounds;
	/* The cameras follow the car itself instead of its route. */
	car->car_route_index = ROUTE_INDEX_NONE;
}

void online_rivals_make_pose(struct NET_STUNTS_POSE *pose, const struct CARSTATE *car)
{
	SDL_zerop(pose);
	pose->position[0] = car->car_position.lx;
	pose->position[1] = car->car_position.ly;
	pose->position[2] = car->car_position.lz;
	pose->rotation[0] = car->car_rotate.x;
	pose->rotation[1] = car->car_rotate.y;
	pose->rotation[2] = car->car_rotate.z;
	pose->steering = car->car_steeringAngle;
	for (size_t wheel = 0; wheel < CARSTATE_WHEEL_COUNT; wheel++) {
		pose->suspension[wheel] = car->car_suspension_deflection[wheel];
		pose->surfaces[wheel] = (legacy_u8)car->car_surfaceWhl[wheel];
	}
	pose->speed = car->car_actual_speed;
	pose->rpm = car->car_currpm;
	pose->braking = car->car_is_braking != 0;
	pose->crash = (legacy_u8)car->car_crashBmpFlag;
	pose->sounds = (legacy_u8)car->car_sound_flags;
}

void online_rivals_send(legacy_u8 slot, const struct CARSTATE *car, legacy_u32 tick, legacy_u8 life,
						legacy_u8 lap, legacy_u32 progress)
{
	struct NET_STUNTS_POSE pose;
	online_rivals_make_pose(&pose, car);
	pose.tick = tick;
	pose.life = life;
	pose.lap = lap;
	pose.progress = progress;
	if (slot == net_stunts_own_slot()) {
		pose.touched = player_touched;
		player_touched = 0;
	}
	net_stunts_send_pose(slot, &pose);
}

/* In the other modes the room itself tells who is out. */
static void rivals_tell(const struct ONLINE_CAR *car, const struct RIVAL *rival,
						const struct NET_STUNTS_POSE *pose)
{
	if (rivals_mode != NET_STUNTS_LAPS && rivals_mode != NET_STUNTS_CUP) {
		return;
	}
	legacy_char text[ONLINE_HUD_TEXT_SIZE];
	if (pose->crash != rival->crash &&
		(pose->crash == CRASH_EVENT_COLLISION || pose->crash == CRASH_EVENT_WATER)) {
		SDL_snprintf(text, sizeof(text),
					 pose->crash == CRASH_EVENT_WATER ? "%s fell into the water" : "%s crashed",
					 (const legacy_char *)car->name);
		online_hud_notice(text);
	}
	if (pose->lap != rival->lap && rival->known && pose->lap == rivals_laps && rivals_laps > 1U) {
		SDL_snprintf(text, sizeof(text), "%s starts the last lap", (const legacy_char *)car->name);
		online_hud_notice(text);
	}
}

static legacy_u8 rivals_too_close(const struct CARSTATE *car)
{
	return rivals_mode == NET_STUNTS_TIME_TRIAL && online_state.watching == 0 &&
		   online_bots_distance(car, &state.playerstate) < RIVALS_GHOST_DISTANCE;
}

void online_rivals_step(void)
{
	rivals_advance_clock();
	for (size_t index = 0; index < online_cars.count; index++) {
		struct ONLINE_CAR *car = &online_cars.cars[index];
		struct RIVAL *rival = &rivals[index];
		struct NET_STUNTS_POSE pose;
		car->previous = car->pose.state;
		car->pose.camera.frame++;
		if (online_bots_owns(index)) {
			online_bots_read_pose(index, &pose);
		} else if (!net_stunts_rival_pose(car->slot, rivals_clock, &pose)) {
			/* Either it has not moved yet or its driver left the room. */
			car->hidden = rival->known || rivals_too_close(&car->pose.state);
			continue;
		}
		rivals_read_pose(&car->pose.state, &pose);
		if (!rival->known || pose.life != rival->life) {
			car->previous = car->pose.state;
			car->pose.state.car_previous_position = car->pose.state.car_position;
			if (rival->known) {
				rival->protected_until = rivals_clock + RIVALS_PROTECTED_MS;
			}
		}
		rivals_tell(car, rival, &pose);
		if (pose.crash != CRASH_EVENT_NONE && rival->crash == CRASH_EVENT_NONE) {
			rival->ended_at = rivals_clock;
		}
		rival->known = 1;
		rival->life = pose.life;
		rival->lap = pose.lap;
		rival->crash = pose.crash;
		car->hidden = (rival->crash != CRASH_EVENT_NONE &&
					   !rivals_before(rivals_clock, rival->ended_at + RIVALS_ENDED_MS)) ||
					  rivals_too_close(&car->pose.state);
	}
}

void online_rivals_jump(void)
{
	rivals_clock = net_stunts_clock();
	for (size_t index = 0; index < online_cars.count; index++) {
		/* Nobody sends a position before moving. */
		online_cars.cars[index].pose.state = rivals_grid[index];
		rivals[index].known = 0;
		rivals[index].crash = CRASH_EVENT_NONE;
		rivals[index].lap = 0;
	}
}

void online_rivals_start(void)
{
	player_protected_until = rivals_clock + RIVALS_START_MS;
	for (size_t index = 0; index < online_cars.count; index++) {
		rivals[index].protected_until = player_protected_until;
	}
}

void online_rivals_protect_player(void)
{
	player_protected_until = rivals_clock + RIVALS_PROTECTED_MS;
}

void online_rivals_protect(size_t index)
{
	rivals[index].protected_until = rivals_clock + RIVALS_PROTECTED_MS;
}

legacy_u8 online_rival_driving(legacy_u8 index)
{
	return index < online_cars.count && !online_cars.cars[index].hidden &&
		   rivals[index].crash == CRASH_EVENT_NONE;
}

legacy_u8 online_rival_lap(legacy_u8 index)
{
	return rivals[index].lap;
}

legacy_u8 online_rivals_next(legacy_u8 index, legacy_s8 direction)
{
	legacy_u8 candidate = index;
	for (size_t tried = 0; tried < online_cars.count; tried++) {
		candidate = (legacy_u8)((candidate + online_cars.count + (size_t)(legacy_s16)direction) %
								online_cars.count);
		if (online_rival_driving(candidate)) {
			return candidate;
		}
	}
	return index;
}

static void rivals_collision_pose(const struct CARSTATE *car, struct VECTOR pose[2])
{
	pose[0].x = position_to_word(car->car_position.lx);
	pose[0].y = position_to_word(car->car_position.ly);
	pose[0].z = position_to_word(car->car_position.lz);
	pose[1].x = car->car_rotate.z;
	pose[1].y = car->car_rotate.y;
	pose[1].z = car->car_rotate.x;
}

/* Only the car that runs into the other one loses speed. */
static legacy_u8 rivals_is_ahead(const struct CARSTATE *car, const struct VECTOR *position,
								 const struct VECTOR *other)
{
	legacy_s16 heading = LEGACY_S16_WRAP_NEGATE(car->car_rotate.x);
	legacy_s16 x = LEGACY_S16_WRAP_SUB(other->x, position->x);
	legacy_s16 z = LEGACY_S16_WRAP_SUB(other->z, position->z);
	return multiply_and_scale(sin_fast((legacy_u16)heading), x) +
			   multiply_and_scale(cos_fast((legacy_u16)heading), z) >
		   0;
}

/* Returns nonzero if the other car blocks the way of this one. */
static legacy_u8 rivals_blocks(struct CARSTATE *car, struct SIMD *simd, struct VECTOR *pose,
							   const struct CARSTATE *other, const struct SIMD *other_simd)
{
	struct VECTOR other_pose[2];
	struct VECTOR present_pose[2];
	struct SIMD other_shape = *other_simd;
	rivals_collision_pose(other, other_pose);
	if (!car_collision_boxes_overlap(simd->collide_points, pose, other_shape.collide_points,
									 other_pose) ||
		!rivals_is_ahead(car, pose, other_pose)) {
		return 0;
	}
	rivals_collision_pose(car, present_pose);
	if (car_collision_boxes_overlap(simd->collide_points, present_pose, other_shape.collide_points,
									other_pose)) {
		/* The delay of the network can put one car inside the other. They go
		 * through each other instead of staying stuck. */
		return 0;
	}
	if (car->car_collision_latch == CAR_COLLISION_LATCH_CLEAR) {
		struct CARSTATE hit = *other;
		(void)resolve_car_collision_speeds(car, &hit);
	}
	return 1;
}

static void rivals_player_blocked(void)
{
	if (!rivals_before(rivals_clock, player_blocked_at + RIVALS_BLOCKED_PAUSE_MS)) {
		player_blocked_since = rivals_clock;
	}
	player_blocked_at = rivals_clock;
	if (!rivals_before(rivals_clock, player_blocked_since + RIVALS_BLOCKED_MS)) {
		online_rivals_protect_player();
	}
}

legacy_s16 online_rivals_collide(struct CARSTATE *car, struct SIMD *simd, struct VECTOR *pose,
								 legacy_s16 car_index)
{
	legacy_u8 is_bot = car_index == OPPONENT_CAR_INDEX;
	size_t own_index = is_bot ? online_bots_current() : online_cars.count;
	legacy_u32 protected_until =
		is_bot ? rivals[own_index].protected_until : player_protected_until;
	if (!rivals_collisions || car->car_crashBmpFlag != CRASH_EVENT_NONE ||
		rivals_before(rivals_clock, protected_until)) {
		return 0;
	}
	for (size_t index = 0; index < online_cars.count; index++) {
		if (index != own_index && online_rival_driving((legacy_u8)index) &&
			!rivals_before(rivals_clock, rivals[index].protected_until) &&
			rivals_blocks(car, simd, pose, &online_cars.cars[index].pose.state,
						  &online_cars.cars[index].pose.simd)) {
			if (!is_bot) {
				player_touched = (legacy_u8)(online_cars.cars[index].slot + 1U);
				rivals_player_blocked();
			}
			return 1;
		}
	}
	return is_bot && !online_state.watching &&
		   online_bots_player()->car_crashBmpFlag == CRASH_EVENT_NONE &&
		   !rivals_before(rivals_clock, player_protected_until) &&
		   rivals_blocks(car, simd, pose, online_bots_player(), &simd_player);
}
