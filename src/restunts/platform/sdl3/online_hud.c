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
/* Of a recorded race. */
#define HUD_USUAL_SPEED 100U
#define HUD_TIME_SIZE 16U
/* Letters that fit in a line, for a font that does not have a fixed width. */
#define HUD_LINE_LENGTH 38U
#define HUD_NAME_LENGTH 14
/* The list of cars starts below the clock and the name of the one on the screen. */
#define HUD_LIST_LINE 2U
/* The time between two cars changes too fast to read it otherwise. */
#define HUD_GAP_MS 500U
#define HUD_GAP_TENTH_MS 100U
#define HUD_TENTHS 10U
#define HUD_AHEAD_LINE 0U
#define HUD_BEHIND_LINE 1U

static struct NET_STUNTS_RACE hud_race;
static legacy_u32 hud_updated_at;
static legacy_u32 hud_gaps_at;
/* How far each car is from the leader or from the player. */
static legacy_char hud_gaps[NET_STUNTS_MAX_CARS][HUD_TIME_SIZE];
static legacy_u32 notice_times[ONLINE_HUD_NOTICES];

/* The texts go on while a recorded race is paused. */
static legacy_u32 hud_clock(void)
{
	return (legacy_u32)SDL_GetTicks();
}

void online_hud_begin(const struct NET_STUNTS_RACE *race)
{
	hud_race = *race;
	hud_updated_at = hud_clock() - HUD_UPDATE_MS;
	hud_gaps_at = hud_clock() - HUD_GAP_MS;
	SDL_zeroa(hud_gaps);
	SDL_zero(online_hud);
	/* What happened before belongs to another race. */
	legacy_char old[NET_STUNTS_NOTICE_SIZE];
	while (net_stunts_next_notice(old)) {
	}
	if (race->watching && net_stunts_own_slot() < NET_STUNTS_MAX_CARS) {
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

static void hud_add_notice(const legacy_char *text)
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
	notice_times[index] = hud_clock();
}

/* A long text continues in another line, after a space if there is one. */
void online_hud_notice(const legacy_char *text)
{
	legacy_char line[ONLINE_HUD_TEXT_SIZE];
	while (SDL_strlen(text) > HUD_LINE_LENGTH) {
		size_t length = HUD_LINE_LENGTH;
		while (length > HUD_LINE_LENGTH / 2U && text[length] != ' ') {
			length--;
		}
		SDL_strlcpy(line, text, length + 1U);
		hud_add_notice(line);
		text += length;
		text += *text == ' ';
	}
	hud_add_notice(text);
}

static void hud_update_notices(void)
{
	legacy_char text[NET_STUNTS_NOTICE_SIZE];
	while (net_stunts_next_notice(text)) {
		online_hud_notice(text);
	}
	while (online_hud.notices[0][0] != 0 &&
		   hud_clock() - notice_times[0] >= HUD_NOTICE_MS) {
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

static legacy_u8 hud_has_laps(void)
{
	return hud_race.game.mode == NET_STUNTS_LAPS || hud_race.game.mode == NET_STUNTS_CUP;
}

static legacy_u8 hud_lap_of(legacy_u8 slot)
{
	for (size_t index = 0; index < online_cars.count; index++) {
		if (online_cars.cars[index].slot == slot && online_rival_lap((legacy_u8)index) != 0) {
			return online_rival_lap((legacy_u8)index);
		}
	}
	return 1U;
}

/* The time between the player and the cars around it, or between the leader and
 * the others for somebody who watches. */
static void hud_update_gaps(const struct NET_STUNTS_STANDING *standings, legacy_u32 count)
{
	legacy_u32 now = hud_clock();
	if (now - hud_gaps_at < HUD_GAP_MS) {
		return;
	}
	hud_gaps_at = now;
	legacy_u32 reference = 0;
	for (legacy_u32 index = 0; index < count; index++) {
		if (!online_state.watching && standings[index].own) {
			reference = index;
		}
	}
	for (legacy_u32 index = 0; index < count; index++) {
		legacy_char *text = hud_gaps[standings[index].slot];
		legacy_u8 ahead = index < reference;
		legacy_u32 gap;
		text[0] = 0;
		if (index != reference &&
			net_stunts_gap(standings[ahead ? index : reference].slot,
						   standings[ahead ? reference : index].slot, &gap)) {
			legacy_u32 tenths = gap / HUD_GAP_TENTH_MS;
			SDL_snprintf(text, HUD_TIME_SIZE, "%c%lu.%lu", ahead ? '-' : '+',
						 (unsigned long)(tenths / HUD_TENTHS),
						 (unsigned long)(tenths % HUD_TENTHS));
		}
	}
}

/* The nearest cars that still drive, before and after the player. */
static void hud_show_neighbors(const struct NET_STUNTS_STANDING *standings, legacy_u32 count,
							   legacy_u32 own)
{
	legacy_u32 ahead = own;
	while (ahead > 0 && !standings[ahead - 1U].driving) {
		ahead--;
	}
	legacy_u32 behind = own + 1U;
	while (behind < count && !standings[behind].driving) {
		behind++;
	}
	if (ahead > 0) {
		const struct NET_STUNTS_STANDING *car = &standings[ahead - 1U];
		hud_print(online_hud.right[HUD_AHEAD_LINE], "%lu %.*s %s", (unsigned long)ahead,
				  HUD_NAME_LENGTH, car->name, hud_gaps[car->slot]);
	}
	if (behind < count) {
		const struct NET_STUNTS_STANDING *car = &standings[behind];
		hud_print(online_hud.right[HUD_BEHIND_LINE], "%lu %.*s %s", (unsigned long)(behind + 1U),
				  HUD_NAME_LENGTH, car->name, hud_gaps[car->slot]);
	}
}

/* All the cars, for somebody who has none. */
static void hud_list_cars(const struct NET_STUNTS_STANDING *standings, legacy_u32 count)
{
	legacy_char time[HUD_TIME_SIZE];
	for (legacy_u32 index = 0; index + HUD_LIST_LINE < ONLINE_HUD_SIDE_LINES; index++) {
		legacy_s8 *line = online_hud.left[index + HUD_LIST_LINE];
		line[0] = 0;
		if (index >= count) {
			continue;
		}
		const struct NET_STUNTS_STANDING *car = &standings[index];
		if (car->time != 0) {
			hud_format_time(time, car->time);
		} else if (!car->driving) {
			SDL_strlcpy(time, "out", sizeof(time));
		} else if (hud_gaps[car->slot][0] != 0) {
			SDL_strlcpy(time, hud_gaps[car->slot], sizeof(time));
		} else if (hud_race.game.laps > 1U && hud_has_laps()) {
			SDL_snprintf(time, sizeof(time), "lap %u", hud_lap_of(car->slot));
		} else {
			time[0] = 0;
		}
		hud_print(line, "%lu %.*s %s", (unsigned long)(index + 1U),
				  HUD_NAME_LENGTH, car->name, time);
	}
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
	online_hud.right[0][0] = 0;
	online_hud.right[1][0] = 0;
	if (!timed) {
		hud_update_gaps(standings, count);
	}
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
		} else if (standings[index].driving && !online_state.watching) {
			hud_show_neighbors(standings, count, index);
		}
	}
	if (net_stunts_own_slot() >= NET_STUNTS_MAX_CARS) {
		hud_list_cars(standings, count);
	} else if (online_state.watching && !timed) {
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
		struct NET_STUNTS_REPLAY replay;
		if (net_stunts_get_replay(&replay) && replay.speed == 0) {
			hud_print(online_hud.title, "Paused");
		}
	} else if (player->event == CRASH_EVENT_FINISH) {
		hud_format_time(time, player->time);
		hud_print(online_hud.title, "Finished in %s", time);
	} else if (player->event != CRASH_EVENT_NONE && player->seconds_to_return != 0) {
		hud_print(online_hud.title, "Back on the track in %u", player->seconds_to_return);
	} else if (player->event != CRASH_EVENT_NONE) {
		hud_print(online_hud.title, "You are out of the race");
	}
}

/* Which car, and which moment of a recorded race. */
static void hud_update_watched(legacy_u32 driving)
{
	struct NET_STUNTS_REPLAY replay;
	const legacy_char *name = (const legacy_char *)online_cars.cars[online_state.watched].name;
	if (!net_stunts_get_replay(&replay)) {
		hud_print(online_hud.subtitle, "Watching %s%s", name,
				  driving > 1U && !net_stunts_dedicated() ? " (T: next)" : "");
		return;
	}
	legacy_u32 now = replay.position / HUD_MS_PER_SECOND;
	legacy_u32 length = replay.length / HUD_MS_PER_SECOND;
	legacy_char speed[HUD_TIME_SIZE] = "";
	if (replay.speed != 0 && replay.speed != HUD_USUAL_SPEED) {
		SDL_snprintf(speed, sizeof(speed), "  x%g", (legacy_f64)replay.speed / HUD_USUAL_SPEED);
	}
	hud_print(online_hud.subtitle, "%s  %lu:%02lu / %lu:%02lu%s", name,
			  (unsigned long)(now / HUD_SECONDS_PER_MINUTE),
			  (unsigned long)(now % HUD_SECONDS_PER_MINUTE),
			  (unsigned long)(length / HUD_SECONDS_PER_MINUTE),
			  (unsigned long)(length % HUD_SECONDS_PER_MINUTE), speed);
}

void online_hud_update(const struct ONLINE_HUD_PLAYER *player)
{
	legacy_u32 now = hud_clock();
	if (now - hud_updated_at < HUD_UPDATE_MS) {
		return;
	}
	hud_updated_at = now;
	hud_update_notices();
	online_map_update();
	hud_update_title(player);
	legacy_u32 driving = hud_update_standings();

	if (net_stunts_own_slot() < NET_STUNTS_MAX_CARS) {
		online_hud.left[1][0] = 0;
	}
	if (!online_state.watching && hud_race.game.laps > 1U && hud_has_laps()) {
		hud_print(online_hud.left[1], "Lap %u/%u", player->lap, hud_race.game.laps);
	}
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
		hud_update_watched(driving);
	}
}
