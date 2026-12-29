#include <stdlib.h>
#include <string.h>
/* Before externs.h, which renames functions that system headers declare. */
#include <SDL3/SDL.h>
#include "../../c/car/car_model.h"
#include "../../c/car/car_speed.h"
#include "../../c/audio/audio_control.h"
#include "../../c/driving_rules.h"
#include "../../c/extended/extended_file.h"
#include "../../c/extended/extended_menu_runtime.h"
#include "../../c/extended/extended_replay_runtime.h"
#include "../../c/extended/extended_track.h"
#include "../../c/externs.h"
#include "../../c/fatal.h"
#include "../../c/fileio_internal.h"
#include "../../c/game_input.h"
#include "../../c/gamestate.h"
#include "../../c/keyboard.h"
#include "../../c/memmgr.h"
#include "../../c/online_cars.h"
#include "../../c/online_state.h"
#include "../../c/owoot/owoot.h"
#include "../../c/physics/physics_internal.h"
#include "../../c/platform.h"
#include "../../c/race/race.h"
#include "../../c/race/race_route.h"
#include "../../c/replay/multi_replay_capture.h"
#include "../../c/replay/replay.h"
#include "../../c/resource.h"
#include "../../c/startup_internal.h"
#include "../../c/track/track_objects.h"
#include "../../c/ui/ui_dialog.h"
#include "../../../net/NetStunts.h"
#include "../../../net/net_lobby.h"
#include "../../../net/net_table.h"
#include "online.h"
#include "online_race.h"
#include "sdl3.h"
#include "touch.h"

#define ONLINE_WINDOW_TITLE "NetStunts"
#define ONLINE_LOBBY_DELAY_MS 5U
#define ONLINE_HIDDEN_DELAY_MS 10U
#define ONLINE_CAR_CAPACITY 256U
#define ONLINE_CAR_NAME_SIZE 32U
#define ONLINE_READ_CHUNK 0x4000U
#define ONLINE_MAX_FILE_BYTES 0x400000L
#define ONLINE_RULE_COUNT 7U
#define ONLINE_OPTION_COUNT (ONLINE_RULE_COUNT + 1U)
/* Replaces a received car that this game cannot load. */
#define ONLINE_SPARE_CAR "COUN"

static legacy_u8 choosing_car;

static void online_update(void)
{
	net_stunts_update();
	online_state.stop = !net_stunts_showing_race();
	if (choosing_car && !net_stunts_can_choose_car()) {
		/* The vote is over: close the car menu, as the Escape key does. */
		choosing_car = false;
		sdl3_input_queue_key(KEY_ESCAPE);
	}
	/* Take the title only when there is a window that can show it. */
	SDL_Window *window = sdl3_video_window();
	if (window != NULL) {
		const legacy_char *title = net_stunts_changed_title();
		if (title != NULL) {
			SDL_SetWindowTitle(window, title);
		}
	}
}

/* Read a complete file, or return NULL. The caller frees the result. */
static legacy_u8 *online_read_file(const legacy_s8 *path, legacy_u32 *size)
{
	legacy_u16 handle = dos_file_open(path, DOS_FILE_OPEN_EXISTING);
	if (handle == 0) {
		return NULL;
	}
	legacy_s32 length = -1;
	if (dos_file_seek(handle, 0, DOS_FILE_SEEK_END) == 0) {
		length = dos_file_tell(handle);
	}
	legacy_u8 *bytes = NULL;
	if (length > 0 && length <= ONLINE_MAX_FILE_BYTES &&
		dos_file_seek(handle, 0, DOS_FILE_SEEK_BEGIN) == 0) {
		bytes = malloc((size_t)length);
	}
	for (legacy_s32 offset = 0; bytes != NULL && offset < length;) {
		legacy_s32 left = length - offset;
		legacy_u16 count =
			(legacy_u16)(left < (legacy_s32)ONLINE_READ_CHUNK ? left
															  : (legacy_s32)ONLINE_READ_CHUNK);
		if (dos_file_read(handle, bytes + offset, count) != count) {
			free(bytes);
			bytes = NULL;
		}
		offset += count;
	}
	dos_file_close(handle);
	*size = (legacy_u32)length;
	return bytes;
}

static const legacy_char *online_file_name(const legacy_s8 *path)
{
	const legacy_char *name = (const legacy_char *)path;
	for (const legacy_char *cursor = name; *cursor != 0; cursor++) {
		if (*cursor == '/' || *cursor == '\\') {
			name = cursor + 1;
		}
	}
	return name;
}

/* Load a track and prepare its route. Returns zero if it cannot be driven. */
static legacy_u8 online_load_track(const legacy_char *name, const legacy_s8 *path)
{
	const legacy_char *extension = strrchr(name, '.');
	if (extension != NULL && SDL_strcasecmp(extension, ".cstrk") == 0) {
		if (extended_file_load_track(path) != 0) {
			return false;
		}
	} else {
		extended_track_unload();
		extended_track_clear_name();
		extended_replay_runtime_clear();
		if (file_read_nofatal(path, track_element_map) == NULL) {
			return false;
		}
		size_t length = extension != NULL ? (size_t)(extension - name) : strlen(name);
		if (length >= sizeof(gameconfig.game_trackname)) {
			length = sizeof(gameconfig.game_trackname) - 1U;
		}
		memset(gameconfig.game_trackname, 0, sizeof(gameconfig.game_trackname));
		memcpy(gameconfig.game_trackname, name, length);
	}
	return track_setup() == 0;
}

/* Every copy of the game has this track, which also starts as an empty field
 * for the editor, so it is not worth a race. */
static legacy_u8 online_is_default_track(const legacy_char *name)
{
	return SDL_strcasecmp(name, "default.trk") == 0;
}

static void online_offer_tracks(void)
{
	static const legacy_char *const patterns[] = {"*.trk", "*.cstrk"};
	for (size_t pattern = 0; pattern < SDL_arraysize(patterns); pattern++) {
		const legacy_s8 *path = file_find((const legacy_s8 *)patterns[pattern]);
		while (path != NULL) {
			const legacy_char *name = online_file_name(path);
			legacy_u32 size;
			legacy_u8 *bytes = online_is_default_track(name) ? NULL : online_read_file(path, &size);
			if (bytes != NULL && online_load_track(name, path)) {
				net_stunts_add_track(name, (const legacy_char *)path, bytes, size);
			}
			free(bytes);
			path = file_find_next();
		}
	}
}

static void online_name_cars(void)
{
	static legacy_s8 ids[ONLINE_CAR_CAPACITY][FILE_CAR_ID_BUFFER_SIZE];
	legacy_u16 count = file_find_car_ids(ids, ONLINE_CAR_CAPACITY);
	for (legacy_u16 index = 0; index < count; index++) {
		legacy_s8 resource_name[] = "car????";
		memcpy(resource_name + sizeof("car") - 1U, ids[index], FILE_CAR_ID_LENGTH);
		void far *resource = file_load_resfile(resource_name);
		legacy_char name[ONLINE_CAR_NAME_SIZE];
		SDL_strlcpy(name, (const legacy_char *)locate_shape_alt(resource, "gnam"), sizeof(name));
		unload_resource(resource);
		net_stunts_add_car_name((const legacy_char *)ids[index], name);
		online_colors_add(ids[index]);
	}
}

/* Offer the files of the chosen car. The module ignores those of the cars that
 * every copy of the game has. */
static void online_choose_car(void)
{
	static const legacy_char *const files[] = {
		"car%s.res",  "car%s.pre",	"st%s.p3s",	  "st%s.3sh",	"st%s.h3d",
		"stda%s.pvs", "stda%s.vsh", "stda%s.xvs", "stda%s.pes", "stda%s.esh",
		"stdb%s.pvs", "stdb%s.vsh", "stdb%s.xvs", "stdb%s.pes", "stdb%s.esh"};
	static const legacy_char archive_extension[] = ".zip/";
	legacy_char id[FILE_CAR_ID_BUFFER_SIZE] = {0};
	memcpy(id, gameconfig.game_playercarid, FILE_CAR_ID_LENGTH);
	SDL_strupr(id);
	legacy_u8 archive_added = false;
	for (size_t index = 0; index < SDL_arraysize(files); index++) {
		legacy_char name[DOS_FILENAME_LENGTH];
		legacy_s8 path[FILE_CAR_PATH_SIZE];
		SDL_snprintf(name, sizeof(name), files[index], id);
		if (!file_car_resolve((const legacy_s8 *)name, path)) {
			continue;
		}
		legacy_char *member = SDL_strcasestr((legacy_char *)path, archive_extension);
		if (member != NULL) {
			if (archive_added) {
				continue;
			}
			archive_added = true;
			/* Send the archive itself instead of one of its members. */
			member[sizeof(archive_extension) - 2U] = 0;
		}
		legacy_u32 size;
		legacy_u8 *bytes = online_read_file(path, &size);
		if (bytes != NULL) {
			net_stunts_add_car_file(online_file_name(path), (const legacy_char *)path, bytes, size);
		}
		free(bytes);
	}
	net_stunts_choose_car(id, (legacy_u8)gameconfig.game_playermaterial,
						  (legacy_u8)(gameconfig.game_playertransmission != TRANSMISSION_MANUAL));
}

static void online_run_car_menu(void)
{
	choosing_car = true;
	idle_expired = 0;
	check_input();
	show_waiting();
	run_car_menu(gameconfig.game_playercarid, &gameconfig.game_playermaterial,
				 &gameconfig.game_playertransmission, 0);
	choosing_car = false;
	online_choose_car();
}

/* The switches of the command line are the only way to change these rules. */
static void online_apply_rules(legacy_u16 rules)
{
	static const struct {
		legacy_u16 rule;
		const legacy_char *on;
		const legacy_char *off;
	} switches[ONLINE_RULE_COUNT] = {
		{DRIVING_RULE_POWER_GEAR, "--pg:on", "--pg:off"},
		{DRIVING_RULE_LEGACY_COLLISION, "--lc:on", "--lc:off"},
		{DRIVING_RULE_LEFT_CORNER_BIAS, "--lcb:on", "--lcb:off"},
		{DRIVING_RULE_DUAL_WAY_SWITCHING, "--dws:on", "--dws:off"},
		{DRIVING_RULE_CHICANE_FAST_GRASS, "--cfg:on", "--cfg:off"},
		{DRIVING_RULE_AMIGA_GRASS, "--amigagrass", ""},
		{DRIVING_RULE_OWOOT, "--owoot:on", "--owoot:off"},
	};
	legacy_s8 *options[ONLINE_OPTION_COUNT] = {(legacy_s8 *)""};
	for (size_t index = 0; index < ONLINE_RULE_COUNT; index++) {
		options[index + 1U] =
			(legacy_s8 *)((rules & switches[index].rule) != 0 ? switches[index].on
															  : switches[index].off);
	}
	configure_powergear_bug(ONLINE_OPTION_COUNT, options);
	configure_legacy_collision(ONLINE_OPTION_COUNT, options);
	configure_left_corner_bias(ONLINE_OPTION_COUNT, options);
	configure_dual_way_switching(ONLINE_OPTION_COUNT, options);
	configure_chicane_fast_grass(ONLINE_OPTION_COUNT, options);
	configure_amiga_grass(ONLINE_OPTION_COUNT, options);
	configure_owoot(ONLINE_OPTION_COUNT, options);
}

/* The player whose car files are being loaded. */
static legacy_u8 online_file_slot;

static legacy_u8 online_file_exists(const legacy_s8 *path)
{
	legacy_u16 handle = dos_file_open(path, DOS_FILE_OPEN_EXISTING);
	if (handle == 0) {
		return false;
	}
	dos_file_close(handle);
	return true;
}

/* Find a file of a received car, which can also be inside its archive. */
static legacy_u16 online_find_car_file(const legacy_s8 *filename,
									   legacy_s8 path[FILE_CAR_PATH_SIZE])
{
	legacy_char name[NET_STUNTS_NAME_SIZE];
	legacy_char source[NET_STUNTS_PATH_SIZE];
	for (legacy_u32 index = 0; net_stunts_rival_file(online_file_slot, index, name, source);
		 index++) {
		const legacy_char *extension = strrchr(name, '.');
		if (SDL_strcasecmp(name, (const legacy_char *)filename) == 0) {
			SDL_strlcpy((legacy_char *)path, source, FILE_CAR_PATH_SIZE);
		} else if (extension != NULL && SDL_strcasecmp(extension, ".zip") == 0) {
			SDL_snprintf((legacy_char *)path, FILE_CAR_PATH_SIZE, "%s/%s", source,
						 (const legacy_char *)filename);
		} else {
			continue;
		}
		if (online_file_exists(path)) {
			return true;
		}
	}
	return false;
}

static void online_select_car_files(const struct ONLINE_CAR *car)
{
	legacy_char name[NET_STUNTS_NAME_SIZE];
	legacy_char path[NET_STUNTS_PATH_SIZE];
	/* The cars of the original game are already installed. */
	legacy_u8 received =
		car != NULL && !car->uses_spare && net_stunts_rival_file(car->slot, 0, name, path);
	online_file_slot = received ? car->slot : 0;
	file_car_set_finder(received ? online_find_car_file : NULL);
}

/* Read the measures of the car, after making sure that it has what the game
 * takes for granted. A damaged file of another player must not close the game. */
static legacy_u8 online_load_car(struct ONLINE_CAR *car, const struct NET_STUNTS_RIVAL *rival)
{
	static const legacy_char *const shapes[] = {"car0", "car1", "car2"};
	if (!multi_replay_car_available(car->pose.id)) {
		return false;
	}
	legacy_s8 name[] = "car????";
	memcpy(name + sizeof("car") - 1U, car->pose.id, FILE_CAR_ID_LENGTH);
	void far *resource = file_load_resfile(name);
	const legacy_u8 far *simd = (const legacy_u8 far *)locate_shape_nofatal(resource, "simd");
	legacy_u8 complete = simd != NULL && simd_decode(&car->pose.simd, simd) != 0;
	car->pose.simd.aerorestable = NULL;
	if (complete && rival->bot) {
		online_bots_add(online_cars.count, resource, rival);
	}
	unload_resource(resource);

	legacy_s8 model_name[] = "st????";
	memcpy(model_name + sizeof("st") - 1U, car->pose.id, FILE_CAR_ID_LENGTH);
	legacy_s8 far *model = file_load_3dres(model_name);
	for (size_t index = 0; index < SDL_arraysize(shapes); index++) {
		complete =
			complete && locate_shape_nofatal(model, (const legacy_s8 *)shapes[index]) != NULL;
	}
	if (complete) {
		car->color = online_colors_paint(model, rival->material);
	}
	mmgr_release(model);
	return complete;
}

/* Put the cars of the other players on their places. */
static void online_prepare_cars(void)
{
	struct NET_STUNTS_RIVAL rivals[NET_STUNTS_MAX_RIVALS];
	legacy_u32 count = net_stunts_get_rivals(rivals);
	online_cars.count = 0;
	online_cars.select_files = online_select_car_files;
	legacy_s8 far *own_model = online_colors_load(gameconfig.game_playercarid);
	if (own_model != NULL) {
		online_cars.player_color =
			online_colors_paint(own_model, (legacy_u8)gameconfig.game_playermaterial);
		mmgr_release(own_model);
	}
	for (legacy_u32 index = 0; index < count; index++) {
		struct ONLINE_CAR *car = &online_cars.cars[online_cars.count];
		SDL_zerop(car);
		car->slot = rivals[index].slot;
		car->pose.material = (legacy_s8)rivals[index].material;
		SDL_strlcpy((legacy_char *)car->name, rivals[index].name, sizeof(car->name));
		memcpy(car->pose.id, rivals[index].car_id, FILE_CAR_ID_LENGTH);
		online_select_car_files(car);
		legacy_u8 loaded = online_load_car(car, &rivals[index]);
		if (!loaded) {
			/* A slot without files uses the installed cars. */
			SDL_Log("The car %s of %s cannot be loaded", rivals[index].car_id, rivals[index].name);
			online_select_car_files(NULL);
			memcpy(car->pose.id, ONLINE_SPARE_CAR, FILE_CAR_ID_LENGTH);
			car->uses_spare = true;
			loaded = online_load_car(car, &rivals[index]);
		}
		online_select_car_files(NULL);
		if (loaded) {
			init_car_on_grid(&car->pose.state, &car->pose.simd,
							 rivals[index].transmission != 0 ? TRANSMISSION_AUTOMATIC
															 : TRANSMISSION_MANUAL,
							 rivals[index].grid_place);
			online_cars.count++;
		}
	}
}

static void online_run_race(const struct NET_STUNTS_RACE *race)
{
	const struct GAMEINFO own_config = gameconfig;
	const legacy_u16 own_rules = driving_rules_current();
	const legacy_u16 own_frame_rate = configured_frame_rate;

	/* Somebody who only watches may not have chosen a car. */
	memcpy(gameconfig.game_playercarid, race->car_id[0] != 0 ? race->car_id : ONLINE_SPARE_CAR,
		   FILE_CAR_ID_LENGTH);
	gameconfig.game_playermaterial = (legacy_s8)race->material;
	gameconfig.game_playertransmission =
		race->transmission != 0 ? TRANSMISSION_AUTOMATIC : TRANSMISSION_MANUAL;
	gameconfig.game_opponenttype = 0;
	gameconfig.game_opponentcarid[0] = NO_OPPONENT_CAR_ID;
	online_apply_rules(race->rules);
	/* Only these two rates exist, and the physics depends on the rate. */
	configured_frame_rate =
		race->frame_rate == GAME_FRAME_RATE_LOW ? GAME_FRAME_RATE_LOW : GAME_FRAME_RATE_NORMAL;
	idle_expired = 0;
	check_input();
	waitflag = STARTUP_WAITING_MESSAGE_Y;
	if (is_audioloaded != 0) {
		/* The race needs the memory of the music of the menu. */
		audio_unload();
	}
	if (online_load_track(race->track_name, (const legacy_s8 *)race->track_path)) {
		cvxptr = mmgr_alloc_resbytes("cvx", sizeof(struct GAMESTATE) * GAMESTATE_CHECKPOINT_COUNT);
		online_state.racing = true;
		online_state.grid_place = race->grid_place;
		init_game_state(GAMESTATE_INIT_RESET_CHECKPOINTS);
		online_prepare_cars();
		online_race_begin(race);
		gameconfig.game_recordedframes = 0;
		extended_menu_begin_track_recording();
		show_waiting();
		net_table_open(sdl3_video_window(), sdl3_video_renderer());
		sdl3_video_set_frame_overlay(net_table_draw);
		sdl3_platform_set_event_hook(online_race_event);
		run_game();
		sdl3_platform_set_event_hook(NULL);
		sdl3_video_set_frame_overlay(NULL);
		net_table_close();
		online_state.racing = false;
		online_race_end();
		online_cars.count = 0;
		mmgr_release(cvxptr);
	}
	/* Only a player who closed the race before its end leaves it. */
	net_stunts_leave_race();

	extended_replay_runtime_clear();
	gameconfig = own_config;
	configured_frame_rate = own_frame_rate;
	online_apply_rules(own_rules);
}

/* Nothing is lost if the program closes here to open its new version. */
static void online_idle(void)
{
	if (net_stunts_install_update()) {
		call_exitlist2();
	}
}

/* The room of a server that nobody sees, until there is a race. */
static enum NET_LOBBY_ACTION online_wait_hidden(void)
{
	while (online_state.hidden && !net_stunts_showing_race()) {
		sdl3_platform_delay(ONLINE_HIDDEN_DELAY_MS);
		sdl3_platform_pump();
		online_server_update();
	}
	return NET_LOBBY_RACE;
}

/* Show a screen of the online mode until the player decides something. */
static enum NET_LOBBY_ACTION online_run_screen(enum NET_LOBBY_ACTION (*draw_frame)(void))
{
	enum NET_LOBBY_ACTION action;
	if (online_state.hidden) {
		return online_wait_hidden();
	}
	SDL_Renderer *renderer = sdl3_video_begin_overlay();
	net_lobby_open(sdl3_video_window(), renderer);
	sdl3_platform_set_event_hook(net_lobby_event);
	do {
		sdl3_platform_delay(ONLINE_LOBBY_DELAY_MS);
		sdl3_platform_pump();
		online_server_update();
		if (!net_stunts_online()) {
			online_idle();
		}
		action = online_state.hidden ? NET_LOBBY_RACE : draw_frame();
	} while (action == NET_LOBBY_STAY);
	sdl3_platform_set_event_hook(NULL);
	net_lobby_close();
	sdl3_video_end_overlay();
	return action;
}

static void online_run_room(void)
{
	sdl3_platform_set_network_update(online_update);
	online_name_cars();
	online_offer_tracks();
	net_stunts_set_race_settings(driving_rules_current(), (legacy_u8)configured_frame_rate);
	if (!net_stunts_dedicated()) {
		online_choose_car();
	}
	net_stunts_tracks_ready();
	/* Somebody without a car wants to see the best of each race. */
	online_director_set(net_stunts_own_slot() >= NET_STUNTS_MAX_CARS);
	enum NET_LOBBY_ACTION action;
	do {
		struct NET_STUNTS_RACE race;
		action = online_run_screen(net_lobby_frame);
		if (action == NET_LOBBY_CHOOSE_CAR) {
			online_run_car_menu();
		} else if (action == NET_LOBBY_RACE && net_stunts_get_race(&race)) {
			online_run_race(&race);
		}
	} while (action != NET_LOBBY_LEAVE);
	if (net_stunts_dedicated()) {
		net_stunts_stop();
		call_exitlist2();
	}
	net_stunts_stop();
	sdl3_platform_set_network_update(NULL);
	SDL_SetWindowTitle(sdl3_video_window(), ONLINE_WINDOW_TITLE);
}

/* A race that was kept in a file. */
static void online_run_replay(void)
{
	struct NET_STUNTS_RACE race;
	sdl3_platform_set_network_update(online_update);
	online_name_cars();
	online_offer_tracks();
	net_stunts_tracks_ready();
	if (net_stunts_get_race(&race)) {
		online_director_set(1);
		online_run_race(&race);
	} else {
		net_lobby_tell("The track of that race is not on this computer.");
	}
	net_stunts_stop();
	sdl3_platform_set_network_update(NULL);
	SDL_SetWindowTitle(sdl3_video_window(), ONLINE_WINDOW_TITLE);
}

static void online_run(void)
{
	struct NET_STUNTS_REPLAY replay;
	if (net_stunts_get_replay(&replay)) {
		online_run_replay();
	} else {
		online_run_room();
	}
}

/* The room closes, and the main menu opens again. */
static void online_run_bots(void)
{
	legacy_s8 own_track[sizeof(gameconfig.game_trackname)];
	memcpy(own_track, gameconfig.game_trackname, sizeof(own_track));
	if (net_lobby_play_alone()) {
		online_run_room();
	}
	memcpy(gameconfig.game_trackname, own_track, sizeof(own_track));
	check_input();
}

/* Leaving a room returns to the screen that opens rooms. */
static void online_run_menu(void)
{
	/* The menu restores the track itself, but not its name. */
	legacy_s8 own_track[sizeof(gameconfig.game_trackname)];
	memcpy(own_track, gameconfig.game_trackname, sizeof(own_track));
	while (net_stunts_online() || online_run_screen(net_lobby_menu_frame) == NET_LOBBY_ENTER) {
		online_run();
	}
	if (online_state.starts_in_room) {
		/* The main menu has not been open yet, and starts with its own track. */
		online_state.starts_in_room = false;
		strcpy(gameconfig.game_trackname, "DEFAULT");
		extended_track_unload();
		extended_track_clear_name();
	} else {
		memcpy(gameconfig.game_trackname, own_track, sizeof(own_track));
	}
	check_input();
}

void sdl3_online_install(void)
{
	online_state.run_menu = online_run_menu;
	online_state.run_bots = online_run_bots;
	online_state.idle = online_idle;
	online_state.starts_in_room = net_stunts_online() != 0;
	online_server_prepare();
	if (online_state.starts_in_room) {
		/* The room must answer while the game loads. */
		sdl3_platform_set_network_update(online_update);
	}
}
