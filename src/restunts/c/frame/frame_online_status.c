#include "frame_render_private.h"
#include "../hires/widescreen.h"
#include "../online_state.h"
#include "../ui/ui_text.h"
#include "../video/video_color.h"

/* Rows below the roof of the car. The clock of the race uses the first one. */
#define ONLINE_STATUS_SIDE_Y 3
#define ONLINE_STATUS_SUBTITLE_Y 15
#define ONLINE_STATUS_NOTICES_Y 25
#define ONLINE_STATUS_TITLE_Y 58
#define ONLINE_STATUS_INPUT_Y 70
/* Somebody who watches has a list of cars on the left and no dashboard, so what
 * is in the center goes to the bottom of the screen or below the list. */
#define ONLINE_STATUS_WATCHING_TITLE_Y 106
#define ONLINE_STATUS_WATCHING_INPUT_Y 118
#define ONLINE_STATUS_WATCHING_NOTICES_Y 150
#define ONLINE_STATUS_WATCHING_SUBTITLE_Y 179
#define ONLINE_STATUS_LINE_HEIGHT 9
#define ONLINE_STATUS_MARGIN 6
#define ONLINE_STATUS_SCREEN_WIDTH 320

enum ONLINE_STATUS_ALIGNMENT { ONLINE_STATUS_LEFT, ONLINE_STATUS_CENTER, ONLINE_STATUS_RIGHT };

/* A long line shows its end, where the player is writing. */
static const legacy_s8 *frame_online_visible_input(void)
{
	legacy_s8 *text = online_hud.input;
	while (font_text_width(text) > ONLINE_STATUS_SCREEN_WIDTH - 2 * ONLINE_STATUS_MARGIN) {
		text++;
	}
	return text;
}

static void frame_online_draw_text(const legacy_s8 *source, legacy_s16 y,
								   enum ONLINE_STATUS_ALIGNMENT alignment)
{
	if (source[0] == 0) {
		return;
	}
	legacy_s8 text[ONLINE_HUD_TEXT_SIZE];
	size_t length = strlen(source);
	memcpy(text, source, length + 1U);
	/* Long names must not reach outside the screen. */
	while (font_text_width(text) > ONLINE_STATUS_SCREEN_WIDTH - 2 * ONLINE_STATUS_MARGIN) {
		text[--length] = 0;
	}
	enum WIDESCREEN_OVERLAY overlay = WIDESCREEN_OVERLAY_CENTER;
	legacy_s16 x = font_centered_text_x(text);
	if (alignment == ONLINE_STATUS_LEFT) {
		overlay = WIDESCREEN_OVERLAY_LEFT;
		x = ONLINE_STATUS_MARGIN;
	} else if (alignment == ONLINE_STATUS_RIGHT) {
		overlay = WIDESCREEN_OVERLAY_RIGHT;
		x = (legacy_s16)(ONLINE_STATUS_SCREEN_WIDTH - ONLINE_STATUS_MARGIN - font_text_width(text));
	}
	widescreen_overlay_begin(overlay);
	struct RECTANGLE *bounds = intro_draw_text(text, x, (legacy_s16)(roofbmpheight + y),
											   VIDEO_UI_COLOR(dialog_fnt_colour), 0);
	widescreen_overlay_end();
	rect_union(&rect_ingame_text, bounds, &rect_ingame_text);
}

void frame_online_draw_status(void)
{
	legacy_u8 watching = online_state.watching;
	legacy_s16 map_rows = frame_online_draw_map();
	for (legacy_u16 line = 0; line < ONLINE_HUD_SIDE_LINES; line++) {
		legacy_s16 y = (legacy_s16)(ONLINE_STATUS_SIDE_Y + line * ONLINE_STATUS_LINE_HEIGHT);
		frame_online_draw_text(online_hud.left[line], y, ONLINE_STATUS_LEFT);
		frame_online_draw_text(online_hud.right[line], (legacy_s16)(y + map_rows),
							   ONLINE_STATUS_RIGHT);
	}
	frame_online_draw_text(online_hud.subtitle,
						   watching ? ONLINE_STATUS_WATCHING_SUBTITLE_Y
									: ONLINE_STATUS_SUBTITLE_Y,
						   ONLINE_STATUS_CENTER);
	legacy_s16 notices = watching ? ONLINE_STATUS_WATCHING_NOTICES_Y : ONLINE_STATUS_NOTICES_Y;
	for (legacy_u16 line = 0; line < ONLINE_HUD_NOTICES; line++) {
		frame_online_draw_text(online_hud.notices[line],
							   (legacy_s16)(notices + line * ONLINE_STATUS_LINE_HEIGHT),
							   ONLINE_STATUS_CENTER);
	}
	frame_online_draw_text(online_hud.title,
						   watching ? ONLINE_STATUS_WATCHING_TITLE_Y : ONLINE_STATUS_TITLE_Y,
						   ONLINE_STATUS_CENTER);
	frame_online_draw_text(frame_online_visible_input(),
						   watching ? ONLINE_STATUS_WATCHING_INPUT_Y : ONLINE_STATUS_INPUT_Y,
						   ONLINE_STATUS_CENTER);
}
