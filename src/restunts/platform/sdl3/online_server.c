#include <stdlib.h>
#include <SDL3/SDL.h>
#include "../../c/audio/audio_internal.h"
#include "../../c/audio/audio_control.h"
#include "../../c/fatal.h"
#include "../../c/online_cars.h"
#include "../../c/online_state.h"
#include "../../../net/NetStunts.h"
#include "online.h"
#include "online_race.h"
#include "sdl3.h"

/* A dedicated server runs the same game, with or without a window. */

static const legacy_char online_no_driver[] = "dummy";

void online_server_prepare(void)
{
	if (!net_stunts_wants_video()) {
		/* The game still draws its menus, in memory. */
		SDL_SetHint(SDL_HINT_VIDEO_DRIVER, online_no_driver);
		online_state.hidden = 1;
	}
	if (!net_stunts_wants_audio()) {
		SDL_SetHint(SDL_HINT_AUDIO_DRIVER, online_no_driver);
	}
	if (net_stunts_dedicated()) {
		/* Nobody touches this computer, and it must not go to sleep. */
		SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0");
		online_director_set(1);
	}
}

static void server_show(legacy_u8 shown)
{
	if (!net_stunts_wants_video()) {
		net_stunts_report("This server has no window. Open it with -video 1.");
		return;
	}
	online_state.hidden = !shown;
	if (shown) {
		SDL_ShowWindow(sdl3_video_window());
	} else {
		SDL_HideWindow(sdl3_video_window());
	}
	net_stunts_report(shown ? "The window is open." : "The window is hidden.");
}

static void server_sound(legacy_u8 on)
{
	if (!net_stunts_wants_audio()) {
		net_stunts_report("This server has no sound. Open it with -audio 1.");
		return;
	}
	if ((audio_effects_enabled == AUDIO_STATE_ENABLED) != (on != 0)) {
		(void)audio_toggle_effects();
	}
	if ((audio_music_enabled == AUDIO_STATE_ENABLED) != (on != 0)) {
		(void)audio_toggle_music();
	}
	net_stunts_report(on ? "The sound is on." : "The sound is off.");
}

static void server_camera(const struct NET_STUNTS_REQUEST *request)
{
	if (request->type == NET_STUNTS_REQUEST_CAMERA_AUTO) {
		online_director_set(1);
		net_stunts_report("The camera is automatic.");
	} else if (online_race_follow(request->slot)) {
		net_stunts_report("The camera follows that player. CAMERA AUTO leaves it.");
	} else {
		net_stunts_report("That player is not driving now.");
	}
}

void online_server_update(void)
{
	legacy_int result;
	if (net_stunts_update_server(&result)) {
		net_stunts_stop();
		exit(result);
	}
	struct NET_STUNTS_REQUEST request;
	while (net_stunts_next_request(&request)) {
		switch (request.type) {
			case NET_STUNTS_REQUEST_SHOW:
			case NET_STUNTS_REQUEST_HIDE:
				server_show(request.type == NET_STUNTS_REQUEST_SHOW);
				break;
			case NET_STUNTS_REQUEST_SOUND_ON:
			case NET_STUNTS_REQUEST_SOUND_OFF:
				server_sound(request.type == NET_STUNTS_REQUEST_SOUND_ON);
				break;
			case NET_STUNTS_REQUEST_CAMERA_AUTO:
			case NET_STUNTS_REQUEST_CAMERA_PLAYER:
				server_camera(&request);
				break;
			case NET_STUNTS_REQUEST_QUIT:
				net_stunts_report("Closing the room.");
				net_stunts_stop();
				call_exitlist2();
				break;
			default:
				break;
		}
	}
}
