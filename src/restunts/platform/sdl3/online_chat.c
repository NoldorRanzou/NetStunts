#include <SDL3/SDL.h>
#include "../../c/online_state.h"
#include "../../../net/NetStunts.h"
#include "../../../net/net_table.h"
#include "online_race.h"
#include "sdl3.h"

/* Writing to the room during a race. The car goes on, and the arrows still
 * drive it. */

#define CHAT_TEXT_FIRST ' '
#define CHAT_TEXT_LAST '~'

static legacy_char chat_text[NET_STUNTS_CHAT_SIZE];
static legacy_u8 chat_writing;

static void chat_show(void)
{
	SDL_snprintf((legacy_char *)online_hud.input, sizeof(online_hud.input), "Say: %s_", chat_text);
}

static void chat_close(void)
{
	chat_writing = 0;
	online_hud.input[0] = 0;
	sdl3_platform_set_event_hook(online_race_event);
	SDL_StopTextInput(sdl3_video_window());
}

static legacy_u8 chat_key(SDL_Keycode key)
{
	size_t length = SDL_strlen(chat_text);
	switch (key) {
		case SDLK_RETURN:
		case SDLK_KP_ENTER:
			if (chat_text[0] != 0) {
				net_stunts_say(chat_text);
			}
			chat_close();
			return 1;
		case SDLK_ESCAPE:
			chat_close();
			return 1;
		case SDLK_BACKSPACE:
			if (length != 0) {
				chat_text[length - 1U] = 0;
			}
			chat_show();
			return 1;
		case SDLK_UP:
		case SDLK_DOWN:
		case SDLK_LEFT:
		case SDLK_RIGHT:
			return 0;
		default:
			return 1;
	}
}

static legacy_u8 chat_event(const SDL_Event *event)
{
	if (event->type == SDL_EVENT_KEY_DOWN) {
		return chat_key(event->key.key);
	}
	/* Its key may have been down since before. */
	if (net_table_event(event)) {
		return 1;
	}
	if (event->type != SDL_EVENT_TEXT_INPUT) {
		/* The game still has to know what was released. */
		return 0;
	}
	size_t length = SDL_strlen(chat_text);
	for (const legacy_char *letter = event->text.text;
		 *letter != 0 && length + 1U < sizeof(chat_text); letter++) {
		if (*letter >= CHAT_TEXT_FIRST && *letter <= CHAT_TEXT_LAST) {
			chat_text[length++] = *letter;
			chat_text[length] = 0;
		}
	}
	chat_show();
	return 1;
}

void online_chat_open(void)
{
	if (chat_writing || !SDL_StartTextInput(sdl3_video_window())) {
		return;
	}
	chat_writing = 1;
	chat_text[0] = 0;
	sdl3_platform_set_event_hook(chat_event);
	chat_show();
}

void online_chat_end(void)
{
	if (chat_writing) {
		chat_close();
	}
}
