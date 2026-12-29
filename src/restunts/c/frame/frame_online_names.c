#include "frame_render_private.h"
#include "../hires/widescreen.h"
#include "../online_cars.h"
#include "../online_state.h"
#include "../ui/ui_text.h"
#include "../video/video_color.h"

/* Farther away, a name would be larger than its car. */
#define ONLINE_NAME_MAX_DEPTH 5120
/* Space between the roof of the car and the text above it. */
#define ONLINE_NAME_ROOF_CLEARANCE 10
#define ONLINE_NAME_LINE_HEIGHT 9
/* In a crowd, the names of the farthest cars are left out. */
#define ONLINE_NAME_MAX_RAISED_LINES 2
#define ONLINE_NAME_SCREEN_WIDTH 320
/* Lines at the top of the view that belong to the elapsed time. */
#define ONLINE_NAME_CLOCK_HEIGHT 15

struct ONLINE_NAME_LABEL {
	const struct ONLINE_CAR *car;
	legacy_s16 depth;
	/* Center of the text and its top line. */
	struct POINT2D position;
	legacy_s16 width;
};

/* Find where the name goes. Returns zero if the car is not in view. */
static legacy_s16 frame_online_place_name(struct ONLINE_NAME_LABEL *label,
										  const struct ONLINE_CAR *car,
										  const struct CARSTATE *carstate,
										  const struct FRAME_CAMERA *camera,
										  const struct RECTANGLE *cliprect)
{
	struct VECTOR offset;
	offset.x = frame_relative_position(carstate->car_position.lx, camera->position.x);
	offset.y = LEGACY_S16_WRAP_ADD(
		frame_relative_position(carstate->car_position.ly, camera->position.y),
		LEGACY_S16_WRAP_ADD(car->pose.simd.car_height, ONLINE_NAME_ROOF_CLEARANCE));
	offset.z = frame_relative_position(carstate->car_position.lz, camera->position.z);
	struct VECTOR view;
	mat_mul_vector(&offset, &mat_temp, &view);
	if (view.z <= 0 || view.z > ONLINE_NAME_MAX_DEPTH) {
		return 0;
	}
	vector_to_point(&view, &label->position);
	label->position.py = LEGACY_S16_WRAP_SUB(label->position.py, ONLINE_NAME_LINE_HEIGHT);
	/* The roof of a close car can be above the view. */
	if (label->position.py < cliprect->top + ONLINE_NAME_CLOCK_HEIGHT) {
		label->position.py = (legacy_s16)(cliprect->top + ONLINE_NAME_CLOCK_HEIGHT);
	}
	label->car = car;
	label->depth = view.z;
	label->width = font_text_width(car->name);
	return 1;
}

static legacy_s16 frame_online_names_overlap(const struct ONLINE_NAME_LABEL *first,
											 const struct ONLINE_NAME_LABEL *second)
{
	legacy_s32 distance_x = (legacy_s32)first->position.px - second->position.px;
	legacy_s32 distance_y = (legacy_s32)first->position.py - second->position.py;
	return labs(distance_x) * 2 < (legacy_s32)first->width + second->width &&
		   labs(distance_y) < ONLINE_NAME_LINE_HEIGHT;
}

static void frame_online_draw_name(const struct ONLINE_NAME_LABEL *label,
								   const struct RECTANGLE *cliprect)
{
	/* A wide scene has more columns than the artwork of the game. */
	legacy_s16 margin = (legacy_s16)((widescreen_logical_width() - ONLINE_NAME_SCREEN_WIDTH) / 2);
	legacy_s16 left = (legacy_s16)(label->position.px - label->width / 2 - margin);
	enum WIDESCREEN_OVERLAY overlay = WIDESCREEN_OVERLAY_CENTER;
	if (left < 0) {
		overlay = WIDESCREEN_OVERLAY_LEFT;
		left = (legacy_s16)(left + margin);
	} else if (left + label->width >= ONLINE_NAME_SCREEN_WIDTH) {
		overlay = WIDESCREEN_OVERLAY_RIGHT;
		left = (legacy_s16)(left - margin);
	}
	if (left < 0 || left + label->width >= ONLINE_NAME_SCREEN_WIDTH ||
		label->position.py < cliprect->top + ONLINE_NAME_CLOCK_HEIGHT ||
		label->position.py + ONLINE_NAME_LINE_HEIGHT > cliprect->bottom) {
		return;
	}
	legacy_s8 name[ONLINE_CARS_NAME_SIZE];
	memcpy(name, label->car->name, sizeof(name));
	widescreen_overlay_begin(overlay);
	struct RECTANGLE *bounds =
		intro_draw_text(name, left, label->position.py, VIDEO_UI_COLOR(dialog_fnt_colour), 0);
	widescreen_overlay_end();
	if (slow_video_mgmt_copy != 0) {
		rect_union(&frame_player_car_rect, bounds, &frame_player_car_rect);
	}
}

void frame_online_draw_names(const struct FRAME_CAMERA *camera, const struct RECTANGLE *cliprect)
{
	if (!online_state.show_names || multi_replay_is_active() || !frame_multi_replay_has_cars()) {
		return;
	}
	/* From near to far, so the closest names keep their place. */
	struct ONLINE_NAME_LABEL labels[ONLINE_CARS_CAPACITY];
	size_t count = 0;
	for (size_t index = 0; index < online_cars.count; index++) {
		struct ONLINE_NAME_LABEL label;
		if (!frame_multi_replay_car_drawn(index) ||
			!frame_online_place_name(&label, &online_cars.cars[index],
									 &frame_online_car(index)->state, camera, cliprect)) {
			continue;
		}
		size_t position = count++;
		while (position > 0 && labels[position - 1U].depth > label.depth) {
			labels[position] = labels[position - 1U];
			position--;
		}
		labels[position] = label;
	}
	size_t placed = 0;
	for (size_t index = 0; index < count; index++) {
		struct ONLINE_NAME_LABEL label = labels[index];
		legacy_s16 lines = 0;
		/* Names that would cover a closer one go above it. */
		for (size_t other = 0; other < placed && lines <= ONLINE_NAME_MAX_RAISED_LINES;) {
			if (frame_online_names_overlap(&label, &labels[other])) {
				label.position.py =
					LEGACY_S16_WRAP_SUB(labels[other].position.py, ONLINE_NAME_LINE_HEIGHT);
				lines++;
				other = 0;
			} else {
				other++;
			}
		}
		if (lines <= ONLINE_NAME_MAX_RAISED_LINES) {
			labels[placed++] = label;
			frame_online_draw_name(&label, cliprect);
		}
	}
}
