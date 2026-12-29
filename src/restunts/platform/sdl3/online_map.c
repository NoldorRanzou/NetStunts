#include <SDL3/SDL.h>
#include "../../c/online_cars.h"
#include "../../c/online_state.h"
#include "../../c/track/track_objects.h"
#include "online_race.h"

/* Free pixels around the road, for its border and the squares of the cars. */
#define MAP_MARGIN 2
/* The pixels of the original screen are 6/5 as tall as wide. */
#define MAP_ASPECT_WIDTH 6
#define MAP_ASPECT_HEIGHT 5
#define MAP_POSITION_SHIFT 6U
#define MAP_POINT_VECTORS 4U
#define MAP_MAX_POINTS 32

/* Where the track is, in track units, and how much of it fits in the map. */
static legacy_s32 map_left, map_top, map_size;

static legacy_s32 map_x(legacy_s32 x)
{
	return MAP_MARGIN + (x - map_left) * (legacy_s32)(ONLINE_MAP_HEIGHT - 1U - 2U * MAP_MARGIN) *
							MAP_ASPECT_WIDTH / (map_size * MAP_ASPECT_HEIGHT);
}

/* The north is at the top, where the positions are larger. */
static legacy_s32 map_y(legacy_s32 z)
{
	return MAP_MARGIN +
		   (map_top - z) * (legacy_s32)(ONLINE_MAP_HEIGHT - 1U - 2U * MAP_MARGIN) / map_size;
}

static void map_draw_line(const struct VECTOR *from, const struct VECTOR *to)
{
	legacy_s32 x = map_x(from->x);
	legacy_s32 y = map_y(from->z);
	legacy_s32 distance_x = map_x(to->x) - x;
	legacy_s32 distance_y = map_y(to->z) - y;
	legacy_s32 steps = SDL_max(SDL_abs(distance_x), SDL_abs(distance_y));
	for (legacy_s32 step = 0; step <= steps; step++) {
		legacy_s32 column = x + (steps != 0 ? distance_x * step / steps : 0);
		legacy_s32 row = y + (steps != 0 ? distance_y * step / steps : 0);
		if (column >= 0 && column < (legacy_s32)ONLINE_MAP_WIDTH && row >= 0 &&
			row < (legacy_s32)ONLINE_MAP_HEIGHT) {
			online_map.pixels[row][column] = ONLINE_MAP_ROAD;
		}
	}
}

/* Call something for the center of the road at each point of a piece. Returns
 * the last one. */
static struct VECTOR map_visit_piece(legacy_s16 piece,
									 void (*visit)(const struct VECTOR *from,
												   const struct VECTOR *to))
{
	struct VECTOR points[MAP_POINT_VECTORS];
	struct VECTOR last;
	legacy_s16 ended = get_track_route_point(piece, points, ROUTE_POINT_FIRST, 0);
	last = points[0];
	visit(&last, &last);
	for (legacy_s16 point = 1; !ended && point < MAP_MAX_POINTS; point++) {
		ended = get_track_route_point(piece, points, point, 0);
		visit(&last, &points[0]);
		last = points[0];
	}
	return last;
}

static legacy_s32 map_right, map_bottom;

static void map_measure(const struct VECTOR *from, const struct VECTOR *to)
{
	(void)from;
	map_left = SDL_min(map_left, to->x);
	map_right = SDL_max(map_right, to->x);
	map_top = SDL_max(map_top, to->z);
	map_bottom = SDL_min(map_bottom, to->z);
}

static void map_draw_link(const struct VECTOR *end, legacy_s16 next)
{
	if (next >= 0 && next < track_pieces_counter) {
		struct VECTOR points[MAP_POINT_VECTORS];
		(void)get_track_route_point(next, points, ROUTE_POINT_FIRST, 0);
		map_draw_line(end, &points[0]);
	}
}

/* A dark edge, so that the road can be seen over the sky and the snow. */
static void map_draw_border(void)
{
	for (legacy_s32 row = 0; row < online_map.height; row++) {
		for (legacy_s32 column = 0; column < online_map.width; column++) {
			if (online_map.pixels[row][column] != ONLINE_MAP_EMPTY) {
				continue;
			}
			for (legacy_s32 near_row = SDL_max(row - 1, 0);
				 near_row <= SDL_min(row + 1, online_map.height - 1); near_row++) {
				for (legacy_s32 near_column = SDL_max(column - 1, 0);
					 near_column <= SDL_min(column + 1, online_map.width - 1); near_column++) {
					if (online_map.pixels[near_row][near_column] == ONLINE_MAP_ROAD) {
						online_map.pixels[row][column] = ONLINE_MAP_BORDER;
					}
				}
			}
		}
	}
}

void online_map_begin(void)
{
	SDL_zero(online_map);
	map_left = map_bottom = LEGACY_S32_MAX;
	map_right = map_top = -(legacy_s32)LEGACY_S32_MAX;
	for (legacy_s16 piece = 0; piece < track_pieces_counter; piece++) {
		(void)map_visit_piece(piece, map_measure);
	}
	if (map_right <= map_left && map_top <= map_bottom) {
		return;
	}
	map_size = SDL_max(map_right - map_left, map_top - map_bottom);
	online_map.width = (legacy_u8)SDL_min(map_x(map_right) + MAP_MARGIN + 1,
										  (legacy_s32)ONLINE_MAP_WIDTH);
	online_map.height = (legacy_u8)SDL_min(map_y(map_bottom) + MAP_MARGIN + 1,
										   (legacy_s32)ONLINE_MAP_HEIGHT);
	for (legacy_s16 piece = 0; piece < track_pieces_counter; piece++) {
		struct VECTOR end = map_visit_piece(piece, map_draw_line);
		map_draw_link(&end, track_primary_route_links[piece]);
		map_draw_link(&end, track_alternate_route_links[piece]);
	}
	map_draw_border();
}

static void map_add_car(const struct CARSTATE *car, legacy_u8 color, legacy_u8 own)
{
	struct ONLINE_MAP_CAR *place = &online_map.cars[online_map.car_count];
	legacy_s32 x = map_x(car->car_position.lx >> MAP_POSITION_SHIFT);
	legacy_s32 y = map_y(car->car_position.lz >> MAP_POSITION_SHIFT);
	/* A car that leaves the track stays at the edge. */
	place->x = (legacy_s16)SDL_clamp(x, 0, online_map.width - 1);
	place->y = (legacy_s16)SDL_clamp(y, 0, online_map.height - 1);
	place->color = color;
	place->own = own;
	online_map.car_count++;
}

void online_map_update(void)
{
	online_map.car_count = 0;
	if (online_map.width == 0) {
		return;
	}
	for (size_t index = 0; index < online_cars.count; index++) {
		const struct ONLINE_CAR *car = &online_cars.cars[index];
		if (!car->hidden && (!online_state.watching || index != online_state.watched)) {
			map_add_car(&car->pose.state, car->color, 0);
		}
	}
	legacy_u8 color = online_cars.player_color;
	if (online_state.watching && online_state.watched < online_cars.count) {
		color = online_cars.cars[online_state.watched].color;
	}
	map_add_car(&state.playerstate, color, 1U);
}
