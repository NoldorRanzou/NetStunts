#include <stdlib.h>
#include <string.h>
#include "../../c/crash_state.h"
#include "../../c/math/math.h"
#include "../../c/track/track_objects.h"
#include "online_race.h"

#define ROUTE_ORDER_UNKNOWN LEGACY_U16_MAX
/* The part of the progress inside a piece of the track. */
#define ROUTE_PIECE_UNITS 1024U
#define ROUTE_PIECE_DISTANCE_SHIFT 1U
#define ROUTE_POSITION_SHIFT 6U
#define ROUTE_POINT_VECTORS 4U

#define ROUTE_PLACE_SECONDS 1U
/* A car that is about to crash is not in a good place. */
#define ROUTE_PLACE_MARGIN_SECONDS 1U
#define ROUTE_FLAT_ANGLE 16
#define ROUTE_HEADING_LIMIT ANGLE_EIGHTH_TURN
/* Crashes this close to the last one count as another attempt at the same spot. */
#define ROUTE_SAME_SPOT_UNITS (3U * ROUTE_PIECE_UNITS)
/* What init_carstate_from_simd adds to the height. */
#define ROUTE_BODY_HEIGHT 512L

static legacy_u16 *route_order;
static legacy_u16 route_order_count;
static legacy_u16 route_length;
static struct ROUTE_PLACES player_places;

/* Number the pieces along the track. Both sides of a fork get the same numbers. */
void online_route_begin(void)
{
	legacy_u16 count = track_pieces_counter > 0 ? (legacy_u16)track_pieces_counter : 1U;
	route_order = malloc(count * sizeof(*route_order));
	legacy_s16 *pending = malloc(count * sizeof(*pending));
	route_order_count = 0;
	route_length = 1U;
	if (route_order != NULL && pending != NULL) {
		route_order_count = count;
		for (legacy_u16 index = 0; index < count; index++) {
			route_order[index] = ROUTE_ORDER_UNKNOWN;
		}
		legacy_u16 pending_count = 0;
		legacy_s16 piece = 0;
		legacy_u16 order = 0;
		while (1) {
			while (piece >= 0 && piece < count && route_order[piece] == ROUTE_ORDER_UNKNOWN) {
				route_order[piece] = order++;
				if (order > route_length) {
					route_length = order;
				}
				if (track_alternate_route_links[piece] != TRACK_ROUTE_LINK_NONE) {
					pending[pending_count++] = piece;
				}
				piece = track_primary_route_links[piece];
			}
			if (pending_count == 0) {
				break;
			}
			legacy_s16 fork = pending[--pending_count];
			piece = track_alternate_route_links[fork];
			order = (legacy_u16)(route_order[fork] + 1U);
		}
	}
	free(pending);
}

void online_route_end(void)
{
	free(route_order);
	route_order = NULL;
	route_order_count = 0;
}

legacy_u32 online_route_progress(const struct CARSTATE *car, legacy_s16 piece, legacy_u32 laps)
{
	legacy_u32 order = 0;
	legacy_u32 inside = 0;
	if (piece >= 0 && piece < route_order_count && route_order[piece] != ROUTE_ORDER_UNKNOWN) {
		order = route_order[piece];
		legacy_s16 next = track_primary_route_links[piece];
		if (next >= 0 && next < route_order_count) {
			struct VECTOR points[ROUTE_POINT_VECTORS];
			(void)get_track_route_point(next, points, ROUTE_POINT_FIRST, 0);
			legacy_s16 x =
				(legacy_s16)(points[0].x - (car->car_position.lx >> ROUTE_POSITION_SHIFT));
			legacy_s16 z =
				(legacy_s16)(points[0].z - (car->car_position.lz >> ROUTE_POSITION_SHIFT));
			legacy_u32 distance = (legacy_u16)polarRadius2D(x, z) >> ROUTE_PIECE_DISTANCE_SHIFT;
			inside = distance < ROUTE_PIECE_UNITS ? ROUTE_PIECE_UNITS - 1U - distance : 0;
		}
	}
	return ((laps + (legacy_u8)car->car_lap_count) * route_length + order) * ROUTE_PIECE_UNITS +
		   inside;
}

static void route_add_place(struct ROUTE_PLACES *places, const struct CARSTATE *car,
							legacy_u32 step)
{
	if (places->count == ROUTE_PLACE_COUNT) {
		/* The start of the lap is always safe, so the second one goes away. */
		memmove(places->places + 1, places->places + 2,
				(ROUTE_PLACE_COUNT - 2U) * sizeof(*places->places));
		places->count--;
	}
	struct ROUTE_PLACE *place = &places->places[places->count++];
	place->car = *car;
	place->step = step;
	place->confirmed_route = state.game_player_confirmed_route;
	place->previous_route = state.game_player_previous_route;
	place->minimum_column = state.game_startcol;
	place->maximum_column = state.game_startcol2;
	place->minimum_row = state.game_startrow;
	place->maximum_row = state.game_startrow2;
}

static legacy_u8 route_angle_below(legacy_s16 angle, legacy_s16 limit)
{
	legacy_u16 turn = (legacy_u16)angle & ANGLE_MASK;
	return turn < limit || turn > ANGLE_FULL_TURN - limit;
}

static legacy_u8 route_place_is_good(const struct CARSTATE *car)
{
	if (car->car_route_index == ROUTE_INDEX_NONE || car->car_velocity_heading_offset != 0 ||
		!route_angle_below(car->car_route_heading_error, ROUTE_HEADING_LIMIT) ||
		!route_angle_below(car->car_rotate.y, ROUTE_FLAT_ANGLE) ||
		!route_angle_below(car->car_rotate.z, ROUTE_FLAT_ANGLE)) {
		return 0;
	}
	for (legacy_u16 wheel = 0; wheel < CARSTATE_WHEEL_COUNT; wheel++) {
		if (car->car_surfaceWhl[wheel] < CAR_SURFACE_PAVED ||
			car->car_surfaceWhl[wheel] > CAR_SURFACE_ICE) {
			return 0;
		}
	}
	return 1;
}

void online_route_reset(struct ROUTE_PLACES *places, const struct CARSTATE *car, legacy_u32 step)
{
	places->count = 0;
	places->attempts = 0;
	places->last_crash = 0;
	route_add_place(places, car, step);
}

void online_route_keep(struct ROUTE_PLACES *places, const struct CARSTATE *car, legacy_u32 step)
{
	legacy_u32 interval = (legacy_u32)(legacy_u16)framespersec * ROUTE_PLACE_SECONDS;
	if (step - places->places[places->count - 1U].step >= interval && route_place_is_good(car)) {
		route_add_place(places, car, step);
	}
}

const struct CARSTATE *online_route_place(const struct ROUTE_PLACES *places)
{
	return &places->places[places->count - 1U].car;
}

void online_route_restore(struct ROUTE_PLACES *places, struct CARSTATE *car, struct SIMD *simd,
						  legacy_u32 progress, legacy_u32 step)
{
	legacy_u32 distance = progress > places->last_crash ? progress - places->last_crash
														: places->last_crash - progress;
	places->attempts =
		distance < ROUTE_SAME_SPOT_UNITS ? (legacy_u16)(places->attempts + 1U) : 0;
	places->last_crash = progress;
	legacy_u32 margin = (legacy_u32)(legacy_u16)framespersec * ROUTE_PLACE_MARGIN_SECONDS;
	while (places->count > 1U && step - places->places[places->count - 1U].step < margin) {
		places->count--;
	}
	/* A ramp that needs speed asks for a longer approach on each attempt. */
	for (legacy_u16 extra = 0; extra < places->attempts && places->count > 1U; extra++) {
		places->count--;
	}
	const struct CARSTATE *place = online_route_place(places);
	/* Nothing of the crash can remain, not even what a new car does not set. */
	*car = *place;
	init_carstate_from_simd(car, simd, place->car_transmission, place->car_position.lx,
							place->car_position.ly - ROUTE_BODY_HEIGHT, place->car_position.lz,
							place->car_rotate.x);
	/* That puts the wheels a little under the car, which only works on the ground: an
	 * elevated road, seen from below, is something to crash into. */
	memcpy(car->car_wheel_contact_positions, place->car_wheel_contact_positions,
		   sizeof(car->car_wheel_contact_positions));
	memcpy(car->car_body_corner_positions, place->car_body_corner_positions,
		   sizeof(car->car_body_corner_positions));
	memcpy(car->car_suspension_deflection, place->car_suspension_deflection,
		   sizeof(car->car_suspension_deflection));
	memcpy(car->car_surfaceWhl, place->car_surfaceWhl, sizeof(car->car_surfaceWhl));
	car->car_previous_position = car->car_position;
	car->car_route_index = place->car_route_index;
	car->car_route_point_index = place->car_route_point_index;
	car->car_route_target = place->car_route_target;
	car->car_route_first_edge = place->car_route_first_edge;
	car->car_route_second_edge = place->car_route_second_edge;
	car->car_route_has_reverse_path = place->car_route_has_reverse_path;
	car->car_lap_count = place->car_lap_count;
	/* From now on the car is there again, however long ago that was. */
	places->places[places->count - 1U].step = step;
}

void online_route_begin_lap(legacy_u32 step)
{
	online_route_reset(&player_places, &state.playerstate, step);
}

void online_route_remember(legacy_u32 step)
{
	if (state.game_player_route_status == ROUTE_TRACKING_NORMAL) {
		online_route_keep(&player_places, &state.playerstate, step);
	}
}

void online_route_recover(legacy_u32 step)
{
	online_route_restore(
		&player_places, &state.playerstate, &simd_player,
		online_route_progress(&state.playerstate, state.game_player_confirmed_route, 0), step);
	const struct ROUTE_PLACE *place = &player_places.places[player_places.count - 1U];
	state.game_player_confirmed_route = place->confirmed_route;
	state.game_player_previous_route = place->previous_route;
	state.game_startcol = place->minimum_column;
	state.game_startcol2 = place->maximum_column;
	state.game_startrow = place->minimum_row;
	state.game_startrow2 = place->maximum_row;
	state.game_player_route_status = ROUTE_TRACKING_NORMAL;
	state.game_route_confirmation_count = ROUTE_CONFIRMATION_NONE;
}
