#include <SDL3/SDL.h>
#include "../../c/camera.h"
#include "../../c/crash_state.h"
#include "../../c/externs.h"
#include "../../c/online_cars.h"
#include "../../c/online_state.h"
#include "online_race.h"

/* The camera of somebody who watches the whole race: it goes where there is
 * something to see. */

/* A car stays on the screen at least this long, and at most twice as long
 * while something better happens. */
#define DIRECTOR_SHORT_SECONDS 7U
#define DIRECTOR_LONG_SECONDS 14U
/* After a crash or a finish, to see how it ends. */
#define DIRECTOR_END_SECONDS 3U
/* Points of interest of each car. */
#define DIRECTOR_LEADER_POINTS 30
#define DIRECTOR_LAST_LAP_POINTS 60
#define DIRECTOR_DUEL_POINTS 100
#define DIRECTOR_NEW_POINTS 25
/* Two cars this close, in track units, have a duel. A cell measures 1024. */
#define DIRECTOR_DUEL_DISTANCE 1024

static const legacy_s8 director_cameras[] = {CAMERA_MODE_FOLLOW, CAMERA_MODE_TRACKSIDE,
											 CAMERA_MODE_CUSTOM};

static legacy_u8 automatic;
static legacy_u8 total_laps;
static legacy_u32 shown_steps;
static legacy_u32 ended_steps;
static size_t camera_index;
static legacy_s8 own_camera;

void online_director_begin(legacy_u8 laps)
{
	total_laps = laps;
	shown_steps = 0;
	ended_steps = 0;
	camera_index = 0;
	own_camera = cameramode;
}

void online_director_set(legacy_u8 on)
{
	automatic = on;
	own_camera = cameramode;
	shown_steps = 0;
}

legacy_u8 online_director_active(void)
{
	return automatic;
}

static legacy_s32 director_nearest(size_t index)
{
	legacy_s32 nearest = LEGACY_S32_MAX;
	for (size_t other = 0; other < online_cars.count; other++) {
		if (other != index && online_rival_driving((legacy_u8)other)) {
			legacy_s32 distance = online_bots_distance(&online_cars.cars[index].pose.state,
													   &online_cars.cars[other].pose.state);
			nearest = distance < nearest ? distance : nearest;
		}
	}
	return nearest;
}

static legacy_s32 director_points(size_t index, legacy_u8 leader)
{
	legacy_s32 points = index != online_state.watched ? DIRECTOR_NEW_POINTS : 0;
	legacy_s32 nearest = director_nearest(index);
	if (nearest < DIRECTOR_DUEL_DISTANCE) {
		points += DIRECTOR_DUEL_POINTS -
				  DIRECTOR_DUEL_POINTS / 2 * nearest / DIRECTOR_DUEL_DISTANCE;
	}
	if (online_cars.cars[index].slot == leader) {
		points += DIRECTOR_LEADER_POINTS;
		if (total_laps > 1U && online_rival_lap((legacy_u8)index) == total_laps) {
			points += DIRECTOR_LAST_LAP_POINTS;
		}
	}
	return points;
}

static legacy_u8 director_leader(void)
{
	struct NET_STUNTS_STANDING standings[NET_STUNTS_MAX_CARS];
	legacy_u32 count = net_stunts_get_standings(standings);
	for (legacy_u32 index = 0; index < count; index++) {
		if (standings[index].driving) {
			return standings[index].slot;
		}
	}
	return NET_STUNTS_MAX_CARS;
}

static legacy_u8 director_choose(void)
{
	legacy_u8 best = online_state.watched;
	legacy_u8 leader = director_leader();
	legacy_s32 most = -1;
	for (size_t index = 0; index < online_cars.count; index++) {
		if (online_rival_driving((legacy_u8)index)) {
			legacy_s32 points = director_points(index, leader);
			if (points > most) {
				most = points;
				best = (legacy_u8)index;
			}
		}
	}
	return best;
}

legacy_u8 online_director_step(void)
{
	legacy_u32 rate = (legacy_u16)framespersec;
	shown_steps++;
	ended_steps = online_rival_driving(online_state.watched) ? 0 : ended_steps + 1U;
	if (ended_steps < rate * DIRECTOR_END_SECONDS &&
		(ended_steps != 0 || shown_steps < rate * DIRECTOR_SHORT_SECONDS)) {
		return online_state.watched;
	}
	legacy_u8 best = director_choose();
	if (best == online_state.watched && shown_steps < rate * DIRECTOR_LONG_SECONDS) {
		return best;
	}
	shown_steps = 0;
	ended_steps = 0;
	/* Somebody who chose another camera keeps it. */
	if (cameramode == own_camera) {
		camera_index = (camera_index + 1U) % SDL_arraysize(director_cameras);
		camera_select_mode(director_cameras[camera_index]);
		own_camera = cameramode;
	}
	return best;
}
