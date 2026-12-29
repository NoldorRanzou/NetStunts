#include <SDL3/SDL.h>
#include "../../c/externs.h"
#include "../../c/fileio_internal.h"
#include "../../c/memmgr.h"
#include "../../c/replay/multi_replay_capture.h"
#include "../../c/resource.h"
#include "../../c/shape3d/shape3d_pipeline_internal.h"
#include "online_race.h"
#include "sdl3.h"

/* The polygons of a model have this many corners. */
#define COLORS_POLYGON_VERTICES 3U
#define COLORS_MAX_POLYGON_VERTICES 10U
#define COLORS_MATERIAL_COUNT 256U
#define COLORS_HEADER_SIZE 2U

static legacy_f64 colors_area(const struct SHAPE3D *shape, const legacy_u8 *indices,
							  legacy_u16 count)
{
	legacy_f64 x = 0;
	legacy_f64 y = 0;
	legacy_f64 z = 0;
	struct VECTOR last;
	if (indices[count - 1U] >= shape->shape3d_numverts) {
		return 0;
	}
	shape3d_vertex_read(shape, indices[count - 1U], &last);
	for (legacy_u16 index = 0; index < count; index++) {
		struct VECTOR next;
		if (indices[index] >= shape->shape3d_numverts) {
			return 0;
		}
		shape3d_vertex_read(shape, indices[index], &next);
		x += (legacy_f64)last.y * next.z - (legacy_f64)last.z * next.y;
		y += (legacy_f64)last.z * next.x - (legacy_f64)last.x * next.z;
		z += (legacy_f64)last.x * next.y - (legacy_f64)last.y * next.x;
		last = next;
	}
	return SDL_sqrt(x * x + y * y + z * z);
}

/* Add the area of each material that this paint uses, only for the parts that
 * other paints show in another color if there are any. */
static legacy_u8 colors_measure(const struct SHAPE3D *shape, legacy_u16 paint, legacy_u8 only_paint,
								legacy_f64 areas[COLORS_MATERIAL_COUNT])
{
	const legacy_u8 *primitive = shape->shape3d_primitives;
	legacy_u16 paints = shape->shape3d_numpaints;
	legacy_u8 found = 0;
	for (legacy_u16 index = 0; index < shape->shape3d_numprimitives; index++) {
		legacy_u8 type = primitive[0];
		if (type == 0 || type >= SHAPE3D_PRIMITIVE_TYPE_COUNT) {
			break;
		}
		legacy_u16 count = primidxcounttab[type];
		const legacy_u8 *materials = primitive + COLORS_HEADER_SIZE;
		legacy_u8 changes = 0;
		for (legacy_u16 other = 1; other < paints; other++) {
			changes |= materials[other] != materials[0];
		}
		if (count >= COLORS_POLYGON_VERTICES && count <= COLORS_MAX_POLYGON_VERTICES &&
			primtypetab[type] == RENDER_PRIMITIVE_POLYGON && (changes || !only_paint)) {
			areas[materials[paint]] += colors_area(shape, materials + paints, count);
			found = 1;
		}
		primitive = materials + paints + count;
	}
	return found;
}

legacy_u16 online_colors_count(legacy_s8 far *model)
{
	legacy_s8 far *resource = locate_shape_nofatal(model, (const legacy_s8 *)"car0");
	if (resource == NULL) {
		return 0;
	}
	struct SHAPE3D shape;
	shape3d_init_shape(resource, &shape);
	return shape.shape3d_numpaints;
}

legacy_u8 online_colors_paint(legacy_s8 far *model, legacy_u16 paint)
{
	legacy_s8 far *resource = locate_shape_nofatal(model, (const legacy_s8 *)"car0");
	if (resource == NULL) {
		return 0;
	}
	struct SHAPE3D shape;
	shape3d_init_shape(resource, &shape);
	if (paint >= shape.shape3d_numpaints) {
		paint = 0;
	}
	legacy_f64 areas[COLORS_MATERIAL_COUNT] = {0};
	if (!colors_measure(&shape, paint, 1U, areas)) {
		(void)colors_measure(&shape, paint, 0, areas);
	}
	legacy_u16 largest = 0;
	for (legacy_u16 material = 1; material < COLORS_MATERIAL_COUNT; material++) {
		if (areas[material] > areas[largest]) {
			largest = material;
		}
	}
	return (legacy_u8)shape3d_material_value(material_clrlist_ptr, largest);
}

legacy_s8 far *online_colors_load(const legacy_s8 *id)
{
	if (!multi_replay_car_available(id)) {
		return NULL;
	}
	legacy_s8 name[] = "st????";
	memcpy(name + sizeof("st") - 1U, id, FILE_CAR_ID_LENGTH);
	return file_load_3dres(name);
}

void online_colors_add(const legacy_s8 *id)
{
	legacy_s8 far *model = online_colors_load(id);
	if (model == NULL) {
		return;
	}
	legacy_u16 count = online_colors_count(model);
	for (legacy_u16 paint = 0; paint < count; paint++) {
		legacy_u8 red;
		legacy_u8 green;
		legacy_u8 blue;
		sdl3_video_palette_color(online_colors_paint(model, paint), &red, &green, &blue);
		net_stunts_add_car_color((const legacy_char *)id, red, green, blue);
	}
	mmgr_release(model);
}
