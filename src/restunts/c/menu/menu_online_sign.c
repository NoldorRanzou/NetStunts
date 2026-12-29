#include "menu_online_sign.h"
#include "../externs.h"
#include "../shape2d/shape2d.h"
#include "../ui/ui_dialog.h"
#include "../video/video_color.h"

#define SIGN_LEFT 256
#define SIGN_TOP 73
#define SIGN_WIDTH 55
#define SIGN_HEIGHT 31
#define SIGN_EDGE_SIZE 1
#define SIGN_BORDER_SIZE 2
#define SIGN_VIOLET 170
#define SIGN_WHITE 15
#define SIGN_TEXT_LEFT (SIGN_LEFT + 8)
#define SIGN_TEXT_TOP (SIGN_TOP + 11)
#define SIGN_POLE_LEFT 280
#define SIGN_POLE_HEIGHT 14

/* The frame of the selected button leaves some grass around the sign. */
const struct BUTTON_AREA menu_online_button = {SIGN_LEFT - 3, SIGN_LEFT + SIGN_WIDTH + 2,
											   SIGN_TOP - 3, SIGN_TOP + SIGN_HEIGHT + 2};

/* The same metal as the other poles, from left to right. */
static const legacy_u8 sign_pole_colors[] = {17, 17, 7, 8, 26, 8, 28};

/* clang-format off */
/* The word in the lettering of the other signs. */
static const legacy_char *const sign_text[] = {
	"..XXXX...........XX...X................",
	".X....X...........X....................",
	"X......X..........X....................",
	"X......X.XX.XX....X..XX..XX.XX....XXXX.",
	"X......X..XX..X...X...X...XX..X..X....X",
	"X......X..X...X...X...X...X...X..XXXXXX",
	"X......X..X...X...X...X...X...X..X.....",
	".X....X...X...X...X...X...X...X..X....X",
	"..XXXX...XXX.XXX.XXX.XXX.XXX.XXX..XXXX.",
};
/* clang-format on */

static void menu_online_sign_box(legacy_s16 inset, legacy_s16 color)
{
	sprite_fill_rect(SIGN_LEFT + inset, SIGN_TOP + inset, SIGN_WIDTH - 2 * inset,
					 SIGN_HEIGHT - 2 * inset, color);
}

void menu_online_sign_draw(void)
{
	for (legacy_u16 column = 0; column < sizeof(sign_pole_colors); column++) {
		sprite_fill_rect((legacy_s16)(SIGN_POLE_LEFT + column), SIGN_TOP + SIGN_HEIGHT, 1,
						 SIGN_POLE_HEIGHT, sign_pole_colors[column]);
	}
	menu_online_sign_box(0, SIGN_VIOLET);
	menu_online_sign_box(SIGN_EDGE_SIZE, SIGN_WHITE);
	menu_online_sign_box(SIGN_BORDER_SIZE, SIGN_VIOLET);
	for (legacy_u16 row = 0; row < sizeof(sign_text) / sizeof(sign_text[0]); row++) {
		for (legacy_u16 column = 0; sign_text[row][column] != 0; column++) {
			if (sign_text[row][column] == 'X') {
				sprite_fill_rect((legacy_s16)(SIGN_TEXT_LEFT + column),
								 (legacy_s16)(SIGN_TEXT_TOP + row), 1, 1, SIGN_WHITE);
			}
		}
	}
}

enum MENU_OPPONENT_CHOICE menu_online_ask_opponent(void)
{
	static legacy_s8 question[] =
		"Who do you want to race against?]}[ One opponent, as in the original ]"
		"[ Up to 7 bots, with laps or a cup ]";
	legacy_u16 choice =
		show_dialog(DIALOG_TYPE_MENU, DIALOG_SAVE_BACKGROUND, question, DIALOG_AUTO_POSITION,
					DIALOG_AUTO_POSITION, VIDEO_UI_COLOR(dialog_border_color), 0, 0);
	switch (choice) {
		case 0:
			return MENU_OPPONENT_CLASSIC;
		case 1:
			return MENU_OPPONENT_BOTS;
		default:
			return MENU_OPPONENT_BACK;
	}
}
