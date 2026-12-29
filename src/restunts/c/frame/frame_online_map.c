#include "frame_render_private.h"
#include "../hires/widescreen.h"
#include "../online_state.h"
#include "../shape2d/shape2d.h"
#include "../video/video_color.h"

#define ONLINE_MAP_RIGHT 314
#define ONLINE_MAP_TOP 3
#define ONLINE_MAP_BLACK 0
/* Half of the size of the square of a car, without its center. */
#define ONLINE_MAP_CAR_RADIUS 1

static void frame_online_draw_square(legacy_s16 x, legacy_s16 y, legacy_s16 radius,
									 legacy_s16 color)
{
	legacy_s16 size = (legacy_s16)(2 * radius + 1);
	sprite_fill_rect_clipped((legacy_s16)(x - radius), (legacy_s16)(y - radius), size, size, color);
}

legacy_s16 frame_online_draw_map(void)
{
	if (!online_state.show_map || online_map.width == 0) {
		return 0;
	}
	legacy_s16 left = (legacy_s16)(ONLINE_MAP_RIGHT - online_map.width);
	legacy_s16 top = (legacy_s16)(roofbmpheight + ONLINE_MAP_TOP);
	legacy_s16 white = VIDEO_UI_COLOR(dialog_fnt_colour);
	widescreen_overlay_begin(WIDESCREEN_OVERLAY_RIGHT);
	for (legacy_s16 row = 0; row < online_map.height; row++) {
		const legacy_u8 *pixels = online_map.pixels[row];
		for (legacy_s16 start = 0; start < online_map.width;) {
			legacy_s16 end = (legacy_s16)(start + 1);
			while (end < online_map.width && pixels[end] == pixels[start]) {
				end++;
			}
			if (pixels[start] != ONLINE_MAP_EMPTY) {
				sprite_fill_rect_clipped(
					(legacy_s16)(left + start), (legacy_s16)(top + row), (legacy_s16)(end - start),
					1, pixels[start] == ONLINE_MAP_ROAD ? white : ONLINE_MAP_BLACK);
			}
			start = end;
		}
	}
	for (legacy_u8 index = 0; index < online_map.car_count; index++) {
		const struct ONLINE_MAP_CAR *car = &online_map.cars[index];
		legacy_s16 x = (legacy_s16)(left + car->x);
		legacy_s16 y = (legacy_s16)(top + car->y);
		legacy_s16 radius = ONLINE_MAP_CAR_RADIUS + 1;
		if (car->own) {
			frame_online_draw_square(x, y, (legacy_s16)(radius + 1), ONLINE_MAP_BLACK);
		}
		frame_online_draw_square(x, y, radius, car->own ? white : ONLINE_MAP_BLACK);
		frame_online_draw_square(x, y, ONLINE_MAP_CAR_RADIUS, car->color);
	}
	widescreen_overlay_end();
	/* The square of a car can be a little outside. */
	struct RECTANGLE bounds;
	bounds.left = (legacy_s16)(left - ONLINE_MAP_TOP);
	bounds.right = ONLINE_MAP_RIGHT + ONLINE_MAP_TOP;
	bounds.top = (legacy_s16)(top - ONLINE_MAP_TOP);
	bounds.bottom = (legacy_s16)(top + online_map.height + ONLINE_MAP_TOP);
	rect_union(&rect_ingame_text, &bounds, &rect_ingame_text);
	return (legacy_s16)(online_map.height + ONLINE_MAP_TOP);
}
