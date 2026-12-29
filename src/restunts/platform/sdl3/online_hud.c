#include <SDL3/SDL.h>
#include "../../c/crash_state.h"
#include "../../c/online_cars.h"
#include "../../c/online_state.h"
#include "online_race.h"

#define HUD_UPDATE_MS 50U
#define HUD_NOTICE_MS 5000U
#define HUD_GO_MS 1000
#define HUD_COUNT_FROM 3
#define HUD_MS_PER_SECOND 1000
#define HUD_SECONDS_PER_MINUTE 60U
#define HUD_HUNDREDTHS 100U
#define HUD_TIME_SIZE 16U

static struct NET_STUNTS_RACE hud_race;
static legacy_u32 hud_updated_at;
static legacy_u32 notice_times[ONLINE_HUD_NOTICES];

void online_hud_begin(const struct NET_STUNTS_RACE *race)
{
	hud_race = *race;
	hud_updated_at = net_stunts_clock() - HUD_UPDATE_MS;
	SDL_zero(online_hud);
	/* What happened before belongs to another race. */
	legacy_char old[NET_STUNTS_NOTICE_SIZE];
	while (net_stunts_next_notice(old)) {
	}
	if (race->watching) {
		online_hud_notice("You drive in the next race");
	}
}

static void hud_print(legacy_s8 *text, SDL_PRINTF_FORMAT_STRING const legacy_char *format, ...)
	SDL_PRINTF_VARARG_FUNC(2);

static void hud_print(legacy_s8 *text, const legacy_char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	SDL_vsnprintf((legacy_char *)text, ONLINE_HUD_TEXT_SIZE, format, arguments);
	va_end(arguments);
}

static void hud_remove_notice(void)
{
	for (size_t index = 0; index + 1U < ONLINE_HUD_NOTICES; index++) {
		SDL_memcpy(online_hud.notices[index], online_hud.notices[index + 1U], ONLINE_HUD_TEXT_SIZE);
		notice_times[index] = notice_times[index + 1U];
	}
	online_hud.notices[ONLINE_HUD_NOTICES - 1U][0] = 0;
}

void online_hud_notice(const legacy_char *text)
{
	size_t index = 0;
	while (index < ONLINE_HUD_NOTICES && online_hud.notices[index][0] != 0) {
		index++;
	}
	if (index == ONLINE_HUD_NOTICES) {
		hud_remove_notice();
		index--;
	}
	hud_print(online_hud.notices[index], "%s", text);
	notice_times[index] = net_stunts_clock();
}

static void hud_update_notices(void)
{
	legacy_char text[NET_STUNTS_NOTICE_SIZE];
	while (net_stunts_next_notice(text)) {
		online_hud_notice(text);
	}
	while (online_hud.notices[0][0] != 0 &&
		   net_stunts_clock() - notice_times[0] >= HUD_NOTICE_MS) {
		hud_remove_notice();
	}
}

static void hud_format_time(legacy_char *text, legacy_u32 frames)
{
	legacy_u32 rate = (legacy_u16)framespersec;
	legacy_u32 seconds = frames / rate;
	SDL_snprintf(text, HUD_TIME_SIZE, "%lu:%02lu.%02lu",
				 (unsigned long)(seconds / HUD_SECONDS_PER_MINUTE),
				 (unsigned long)(seconds % HUD_SECONDS_PER_MINUTE),
				 (unsigned long)(frames % rate * HUD_HUNDREDTHS / rate));
}

/* Returns how many cars are still driving. */
static legacy_u32 hud_update_standings(void)
{
	struct NET_STUNTS_STANDING standings[NET_STUNTS_MAX_CARS];
	legacy_u32 count = net_stunts_get_standings(standings);
	legacy_u8 timed = hud_race.game.mode == NET_STUNTS_TIME_TRIAL;
	legacy_char time[HUD_TIME_SIZE];
	legacy_u32 driving = 0;
	online_hud.left[0][0] = 0;
	online_hud.right[1][0] = 0;
	for (legacy_u32 index = 0; index < count; index++) {
		driving += standings[index].driving != 0;
		/* Without a time there is no place yet. */
		if (!standings[index].own || (timed && standings[index].time == 0)) {
			continue;
		}
		hud_print(online_hud.left[0], "%lu/%lu", (unsigned long)(index + 1U), (unsigned long)count);
		if (timed) {
			hud_format_time(time, standings[index].time);
			hud_print(online_hud.right[1], "Best %s", time);
		}
	}
	if (online_state.watching && !timed) {
		hud_print(online_hud.left[0], "%lu driving", (unsigned long)driving);
	}
	return driving;
}

static void hud_update_title(const struct ONLINE_HUD_PLAYER *player)
{
	legacy_s32 clock = 0;
	legacy_int running = net_stunts_race_clock(&clock);
	legacy_char time[HUD_TIME_SIZE];
	online_hud.title[0] = 0;
	if (!running) {
		hud_print(online_hud.title, "Waiting for the other players");
	} else if (clock < 0) {
		legacy_s32 seconds = (HUD_MS_PER_SECOND - 1 - clock) / HUD_MS_PER_SECOND;
		if (seconds > HUD_COUNT_FROM) {
			hud_print(online_hud.title, "Get ready");
		} else {
			hud_print(online_hud.title, "%d", (legacy_int)seconds);
		}
	} else if (clock < HUD_GO_MS) {
		hud_print(online_hud.title, "GO!");
	} else if (online_state.watching) {
		return;
	} else if (player->event == CRASH_EVENT_FINISH) {
		hud_format_time(time, player->time);
		hud_print(online_hud.title, "Finished in %s", time);
	} else if (player->event != CRASH_EVENT_NONE && player->seconds_to_return != 0) {
		hud_print(online_hud.title, "Back on the track in %u", player->seconds_to_return);
	} else if (player->event != CRASH_EVENT_NONE) {
		hud_print(online_hud.title, "You are out of the race");
	}
}

void online_hud_update(const struct ONLINE_HUD_PLAYER *player)
{
	legacy_u32 now = net_stunts_clock();
	if (now - hud_updated_at < HUD_UPDATE_MS) {
		return;
	}
	hud_updated_at = now;
	hud_update_notices();
	hud_update_title(player);
	legacy_u32 driving = hud_update_standings();

	online_hud.left[1][0] = 0;
	if (!online_state.watching && hud_race.game.laps > 1U &&
		(hud_race.game.mode == NET_STUNTS_LAPS || hud_race.game.mode == NET_STUNTS_CUP)) {
		hud_print(online_hud.left[1], "Lap %u/%u", player->lap, hud_race.game.laps);
	}
	online_hud.right[0][0] = 0;
	legacy_s32 clock;
	if (hud_race.game.mode == NET_STUNTS_TIME_TRIAL && net_stunts_race_clock(&clock) &&
		clock >= 0) {
		legacy_u32 seconds = (net_stunts_race_time_left() + HUD_MS_PER_SECOND - 1U) /
							 HUD_MS_PER_SECOND;
		hud_print(online_hud.right[0], "%lu:%02lu left",
				  (unsigned long)(seconds / HUD_SECONDS_PER_MINUTE),
				  (unsigned long)(seconds % HUD_SECONDS_PER_MINUTE));
	}
	online_hud.subtitle[0] = 0;
	if (online_state.watching && online_state.watched < online_cars.count) {
		hud_print(online_hud.subtitle, "Watching %s%s",
				  (const legacy_char *)online_cars.cars[online_state.watched].name,
				  driving > 1U ? " (T: next)" : "");
	}
}
