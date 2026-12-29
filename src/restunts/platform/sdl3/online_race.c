#include <SDL3/SDL.h>
#include "../../c/audio/audio_control.h"
#include "../../c/camera.h"
#include "../../c/car/car_audio.h"
#include "../../c/crash_state.h"
#include "../../c/extended/extended_checkpoint.h"
#include "../../c/extended/extended_highscore_ui.h"
#include "../../c/extended/extended_replay_ui.h"
#include "../../c/game_input.h"
#include "../../c/keyboard.h"
#include "../../c/gamestate.h"
#include "../../c/math/math.h"
#include "../../c/online_cars.h"
#include "../../c/online_state.h"
#include "../../c/race/race_stats.h"
#include "../../../net/net_table.h"
#include "online.h"
#include "online_race.h"

/* Time to see what happened before the car returns to the track, another
 * attempt starts or the camera goes to another car. */
#define RACE_RETURN_SECONDS 3U
#define RACE_RETRY_SECONDS 2U
#define RACE_WATCH_SECONDS 3U
#define RACE_CAMERA_DISTANCE 450
#define RACE_CAMERA_HEIGHT 270
#define RACE_POSITION_SHIFT 6U

#define RACE_MS_PER_SECOND 1000
/* The keys of a recorded race move this far, and to its beginning. */
#define RACE_SEEK_MS 10000
#define RACE_SEEK_START_MS (-(legacy_s32)LEGACY_S32_MAX)

enum RACE_CHANGE { RACE_CHANGE_NONE, RACE_CHANGE_RETRY, RACE_CHANGE_RETURN, RACE_CHANGE_WATCH };

static struct NET_STUNTS_RACE online_race;
static legacy_u8 on_grid;
static legacy_u8 own_slot;
/* Steps since the start, and since the end of the drive or of the watched car. */
static legacy_u32 step_count;
static legacy_u32 ended_steps;
static legacy_u8 life;
static legacy_u8 laps_done;
static legacy_u8 watched_crash;
static legacy_s8 own_camera;
static legacy_s8 own_dashboard;
static enum RACE_CHANGE next_change;
static legacy_u32 finish_time;
/* A recorded race went to another moment. */
static legacy_u8 jumped;

static legacy_u32 race_steps(legacy_u32 seconds)
{
	return seconds * (legacy_u16)framespersec;
}

static legacy_u8 race_returns_cars(void)
{
	return online_race.game.mode == NET_STUNTS_LAPS || online_race.game.mode == NET_STUNTS_CUP;
}

static legacy_u8 race_total_laps(void)
{
	return race_returns_cars() && online_race.game.laps != 0 ? online_race.game.laps : 1U;
}

/* Another car, or another place: the camera must not travel to it. */
static void race_place_camera(void)
{
	const struct CARSTATE *car = &state.playerstate;
	legacy_u16 heading = (legacy_u16)LEGACY_S16_WRAP_NEGATE(car->car_rotate.x);
	struct VECTOR *camera = &state.game_follow_camera_position[PLAYER_CAR_INDEX];
	camera->x = (legacy_s16)((car->car_position.lx >> RACE_POSITION_SHIFT) -
							 multiply_and_scale(RACE_CAMERA_DISTANCE, sin_fast(heading)));
	camera->y = (legacy_s16)((car->car_position.ly >> RACE_POSITION_SHIFT) + RACE_CAMERA_HEIGHT);
	camera->z = (legacy_s16)((car->car_position.lz >> RACE_POSITION_SHIFT) -
							 multiply_and_scale(RACE_CAMERA_DISTANCE, cos_fast(heading)));
	state.game_player_camera_previous = *camera;
	state.game_particles_active = 0;
	SDL_zeroa(state.game_particle_forward_speed);
	/* The engine starts again with the next step. */
	audio_player_car_flags = CAR_SOUND_NONE;
	online_state.view++;
}

/* The state of the player becomes a copy of the car being watched, so that the
 * cameras, the dashboard and the sound follow it as usual. */
static void race_copy_watched_car(void)
{
	if (online_state.watched >= online_cars.count) {
		return;
	}
	const struct ONLINE_CAR *watched = &online_cars.cars[online_state.watched];
	state.playerstate = watched->pose.state;
	state.playerstate.car_previous_position = watched->previous.car_position;
	if (state.playerstate.car_currpm > simd_player.max_rpm) {
		state.playerstate.car_currpm = simd_player.max_rpm;
	}
	state.game_player_route_indicator = ROUTE_INDICATOR_NONE;
	legacy_u8 crash = (legacy_u8)state.playerstate.car_crashBmpFlag;
	if (crash == CRASH_EVENT_COLLISION || crash == CRASH_EVENT_WATER) {
		state.playerstate.car_sound_flags &= (legacy_s8)~CAR_SOUND_ENGINE_ACTIVE_FLAG;
		if (crash != watched_crash) {
			state.game_pEndFrame = state.game_frame;
			if (audio_car_state_ready != 0) {
				audio_play_crash_and_stop_engine(audio_player_engine_channel);
			}
		}
	}
	watched_crash = crash;
}

static void race_watch(legacy_u8 index)
{
	online_state.watched = index;
	watched_crash = CRASH_EVENT_NONE;
	ended_steps = 0;
	race_copy_watched_car();
	race_place_camera();
}

static void race_begin_watching(void)
{
	if (online_cars.count == 0) {
		return;
	}
	legacy_u8 index = online_rivals_next((legacy_u8)(online_cars.count - 1U), 1);
	if (!online_state.held && !online_rival_driving(index)) {
		/* Nobody is left: the race is about to close. */
		return;
	}
	online_state.watching = 1;
	/* The instruments of somebody else's car would only cover the view. */
	dashb_toggle = 0;
	if (cameramode == CAMERA_MODE_COCKPIT) {
		cameramode = CAMERA_MODE_FOLLOW;
	}
	race_watch(index);
}

static void race_retry(void)
{
	init_game_state(GAMESTATE_INIT_RESET_CHECKPOINTS);
	if (!extended_replay_ui_restart()) {
		elapsed_time2 = 0;
		gameconfig.game_recordedframes = 0;
		state.game_frame = 0;
	}
	state.game_inputmode = GAME_INPUT_MODE_ACTIVE;
	life++;
	ended_steps = 0;
	race_place_camera();
}

static void race_return_to_track(void)
{
	online_route_recover(step_count);
	state.game_end_event = 0;
	state.game_frame_in_sec = 0;
	state.game_frames_per_sec = 1;
	life++;
	ended_steps = 0;
	online_rivals_protect_player();
	race_place_camera();
}

static void online_race_update(void)
{
	if (!on_grid) {
		on_grid = 1;
		/* A long race goes on without the question about the replay's length. */
		replay_overflow_acknowledged_word = LEGACY_S16_FROM_BITS(
			LEGACY_U16_REPLACE_LOW_BYTE(replay_overflow_acknowledged_word, 1U));
		online_route_begin_lap(step_count);
		if (online_race.watching) {
			race_begin_watching();
		}
		net_stunts_wait_on_grid();
	}
	legacy_s32 clock;
	if (online_state.held && net_stunts_race_clock(&clock) && clock >= 0) {
		online_state.held = 0;
		online_rivals_start();
		state.game_inputmode = GAME_INPUT_MODE_ACTIVE;
	}
	enum RACE_CHANGE change = next_change;
	next_change = RACE_CHANGE_NONE;
	switch (change) {
		case RACE_CHANGE_RETRY:
			race_retry();
			break;
		case RACE_CHANGE_RETURN:
			race_return_to_track();
			break;
		case RACE_CHANGE_WATCH:
			race_begin_watching();
			break;
		default:
			break;
	}
	struct ONLINE_HUD_PLAYER player;
	SDL_zero(player);
	player.lap = (legacy_u8)(laps_done + 1U);
	player.event = (legacy_u8)state.game_end_event;
	player.time = finish_time;
	if (race_returns_cars() && player.event != CRASH_EVENT_FINISH) {
		legacy_u32 left = race_steps(RACE_RETURN_SECONDS) + (legacy_u16)framespersec - 1U;
		player.seconds_to_return =
			(legacy_u8)((left > ended_steps ? left - ended_steps : 1U) / (legacy_u16)framespersec);
	}
	online_hud_update(&player);
	online_server_update();
}

/* The first step after the car crashed or finished. */
static void race_report_end(void)
{
	legacy_u8 finished = state.game_end_event == CRASH_EVENT_FINISH;
	finish_time = 0;
	if (finished) {
		finish_time = extended_highscore_player_finish((legacy_u16)gState_total_finish_time);
	}
	legacy_u8 tries_again = online_race.game.mode == NET_STUNTS_TIME_TRIAL || race_returns_cars();
	if (finished || !tries_again) {
		net_stunts_finish_race(own_slot, finished, finish_time);
	}
}

static void race_step_ended(void)
{
	legacy_u8 finished = state.game_end_event == CRASH_EVENT_FINISH;
	if (ended_steps == 0) {
		race_report_end();
	}
	ended_steps++;
	if (online_race.game.mode == NET_STUNTS_TIME_TRIAL) {
		if (ended_steps == race_steps(RACE_RETRY_SECONDS)) {
			next_change = RACE_CHANGE_RETRY;
		}
	} else if (race_returns_cars() && !finished) {
		if (ended_steps == race_steps(RACE_RETURN_SECONDS)) {
			next_change = RACE_CHANGE_RETURN;
		}
	} else if (ended_steps >= race_steps(RACE_WATCH_SECONDS)) {
		next_change = RACE_CHANGE_WATCH;
	}
}

static void race_step_watching(void)
{
	legacy_s32 clock;
	if (net_stunts_race_clock(&clock)) {
		legacy_s32 steps = clock / RACE_MS_PER_SECOND * framespersec +
						   clock % RACE_MS_PER_SECOND * framespersec / RACE_MS_PER_SECOND;
		online_state.watched_time =
			(legacy_s16)SDL_clamp(steps, 0, (legacy_s32)LEGACY_S16_MAX);
	}
	race_copy_watched_car();
	if (online_director_active()) {
		legacy_u8 best = online_director_step();
		if (best != online_state.watched) {
			race_watch(best);
		}
		return;
	}
	if (online_rival_driving(online_state.watched)) {
		ended_steps = 0;
		return;
	}
	ended_steps++;
	if (ended_steps >= race_steps(RACE_WATCH_SECONDS) && !race_returns_cars()) {
		legacy_u8 index = online_rivals_next(online_state.watched, 1);
		if (index != online_state.watched) {
			race_watch(index);
		}
	} else if (ended_steps > race_steps(RACE_RETURN_SECONDS + 1U)) {
		/* This one did not come back: it finished or left. */
		legacy_u8 index = online_rivals_next(online_state.watched, 1);
		if (index != online_state.watched) {
			race_watch(index);
		}
	}
}

static void online_race_step(void)
{
	step_count++;
	if (!online_state.watching) {
		if (state.game_end_event != 0 && state.game_end_event != CRASH_EVENT_EXIT) {
			race_step_ended();
		} else {
			online_route_remember(step_count);
		}
		online_rivals_send(own_slot, &state.playerstate, step_count, life,
						   (legacy_u8)(laps_done + 1U),
						   online_route_progress(&state.playerstate,
												 state.game_player_confirmed_route, laps_done));
	}
	online_bots_step(step_count);
	if (jumped) {
		online_rivals_jump();
	}
	online_rivals_step();
	if (jumped) {
		jumped = 0;
		race_watch(online_state.watched);
	}
	if (online_state.watching) {
		race_step_watching();
	}
}

static legacy_s16 online_race_next_lap(legacy_s16 car_index)
{
	if (car_index != PLAYER_CAR_INDEX) {
		return online_bots_next_lap(race_total_laps(), step_count);
	}
	if (laps_done + 1U >= race_total_laps()) {
		return 0;
	}
	laps_done++;
	state.playerstate.car_lap_count = 0;
	extended_checkpoint_restart(car_index);
	online_route_begin_lap(step_count);
	if (laps_done + 1U == race_total_laps()) {
		online_hud_notice("Last lap!");
	}
	return 1;
}

legacy_u8 online_race_follow(legacy_u8 slot)
{
	for (size_t index = 0; online_state.watching && index < online_cars.count; index++) {
		if (online_cars.cars[index].slot == slot && online_rival_driving((legacy_u8)index)) {
			online_director_set(0);
			race_watch((legacy_u8)index);
			return 1;
		}
	}
	return 0;
}

static legacy_s16 race_handle_replay_key(legacy_s16 key)
{
	switch (key) {
		case KEY_SPACE:
			net_stunts_pause_replay();
			return 1;
		case KEY_UP:
			net_stunts_seek_replay(RACE_SEEK_MS);
			jumped = 1;
			return 1;
		case KEY_DOWN:
			net_stunts_seek_replay(-RACE_SEEK_MS);
			jumped = 1;
			return 1;
		case KEY_HOME:
			net_stunts_seek_replay(RACE_SEEK_START_MS);
			jumped = 1;
			return 1;
		case 'f':
		case 'F':
			net_stunts_change_replay_speed(1);
			return 1;
		case 's':
		case 'S':
			net_stunts_change_replay_speed(-1);
			return 1;
		case KEY_RIGHT:
			return online_state.handle_key('t');
		case KEY_LEFT:
			return online_state.handle_key('T');
		case 'y':
		case 'Y':
			/* Nobody is there to read it. */
			return 1;
		default:
			return 0;
	}
}

legacy_u8 online_race_event(const SDL_Event *event)
{
	struct NET_STUNTS_REPLAY replay;
	if (net_table_event(event)) {
		return 1;
	}
	if (event->type != SDL_EVENT_GAMEPAD_BUTTON_DOWN || !online_state.watching) {
		return 0;
	}
	if (net_stunts_get_replay(&replay)) {
		switch (event->gbutton.button) {
			case SDL_GAMEPAD_BUTTON_SOUTH:
				return race_handle_replay_key(KEY_SPACE) != 0;
			case SDL_GAMEPAD_BUTTON_DPAD_UP:
				return race_handle_replay_key(KEY_UP) != 0;
			case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
				return race_handle_replay_key(KEY_DOWN) != 0;
			default:
				break;
		}
	}
	switch (event->gbutton.button) {
		case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
			(void)online_state.handle_key('t');
			return 1;
		case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
			(void)online_state.handle_key('T');
			return 1;
		default:
			return 0;
	}
}

/* The choice stays for the next races. */
static void race_change_view(legacy_u8 *shown, const legacy_char *on, const legacy_char *off)
{
	*shown = !*shown;
	struct NET_STUNTS_VIEW view = {online_state.show_names, online_state.show_map};
	net_stunts_set_view(&view);
	online_hud_notice(*shown ? on : off);
}

static legacy_s16 online_race_handle_key(legacy_s16 key)
{
	struct NET_STUNTS_REPLAY replay;
	if (net_stunts_get_replay(&replay) && race_handle_replay_key(key) != 0) {
		return 1;
	}
	switch (key) {
		case KEY_ESCAPE:
			/* The bots of a server live in this screen. */
			return net_stunts_dedicated() != 0;
		case 'n':
		case 'N':
			race_change_view(&online_state.show_names, "Names on", "Names off");
			return 1;
		case 'g':
		case 'G':
			race_change_view(&online_state.show_map, "Map on", "Map off");
			return 1;
		case 'y':
		case 'Y':
			online_chat_open();
			return 1;
		case 'v':
		case 'V':
			if (online_state.watching) {
				online_director_set(!online_director_active());
				online_hud_notice(online_director_active() ? "Automatic camera" : "Manual camera");
			}
			return 1;
		case 't':
		case 'T':
			if (online_state.watching && online_cars.count != 0) {
				legacy_u8 index = online_rivals_next(online_state.watched, key == 'T' ? -1 : 1);
				online_director_set(0);
				if (index != online_state.watched) {
					race_watch(index);
				}
			}
			return 1;
		case 'r':
		case 'R':
			/* For a car that is stuck, or that lost its way. */
			if (!online_state.watching && !online_state.held && race_returns_cars() &&
				state.game_end_event == 0) {
				next_change = RACE_CHANGE_RETURN;
			}
			return 1;
		default:
			return 0;
	}
}

void online_race_begin(const struct NET_STUNTS_RACE *race)
{
	online_race = *race;
	on_grid = 0;
	own_slot = net_stunts_own_slot();
	step_count = 0;
	ended_steps = 0;
	life = 0;
	laps_done = 0;
	finish_time = 0;
	jumped = 0;
	online_state.watched_time = 0;
	next_change = RACE_CHANGE_NONE;
	own_camera = cameramode;
	own_dashboard = dashb_toggle;
	online_state.held = 1;
	online_state.watching = 0;
	online_state.watched = 0;
	struct NET_STUNTS_VIEW view;
	net_stunts_get_view(&view);
	online_state.show_names = view.names;
	online_state.show_map = view.map;
	online_state.update = online_race_update;
	online_state.step = online_race_step;
	online_state.handle_key = online_race_handle_key;
	online_state.next_lap = online_race_next_lap;
	online_state.collide = online_rivals_collide;
	online_route_begin();
	online_bots_begin(&race->game);
	online_rivals_begin();
	online_hud_begin(race);
	online_map_begin();
	online_director_begin(race_total_laps());
}

void online_race_end(void)
{
	cameramode = own_camera;
	dashb_toggle = own_dashboard;
	online_state.watching = 0;
	online_state.held = 0;
	online_chat_end();
	online_bots_end();
	online_route_end();
	SDL_zero(online_hud);
}
