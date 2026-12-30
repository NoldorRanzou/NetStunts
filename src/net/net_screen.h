#ifndef STUNTS_NET_SCREEN_H
#define STUNTS_NET_SCREEN_H

#include "net_game.h"
#include "net_protocol.h"
#include "net_settings.h"
#include "imgui.h"
#include <SDL3/SDL.h>
#include <string>

/* What the screens of the online mode share: the style, and the parts that
 * appear in more than one. */

static const legacy_f32 SCREEN_FONT_SIZE = 16.0F;
static const legacy_f32 SCREEN_TITLE_SIZE = 28.0F;
static const legacy_f32 SCREEN_MARGIN = 20.0F;
static const legacy_f32 SCREEN_BUTTON_HEIGHT = 36.0F;

static const ImVec4 SCREEN_BUTTON(0.15F, 0.23F, 0.42F, 1.0F);
static const ImVec4 SCREEN_CHOSEN(0.72F, 0.42F, 0.05F, 1.0F);
static const ImVec4 SCREEN_HIGHLIGHT(1.0F, 0.80F, 0.25F, 1.0F);
static const ImVec4 SCREEN_DIM(0.60F, 0.65F, 0.75F, 1.0F);
static const ImVec4 SCREEN_PROBLEM(1.0F, 0.45F, 0.40F, 1.0F);


/* The options of this player, which the file keeps. */
NetSettings &screen_settings();

/* Start a frame, without a window. Returns the scale. */
legacy_f32 screen_new_frame();
/* Put what the frame has over what the window already has. */
void screen_draw_over();
/* The same with one window that fills the screen. */
legacy_f32 screen_begin();
void screen_end();

std::string screen_number(legacy_u32 value);
bool screen_has_laps(legacy_u8 mode);
/* A key that does something, unless the player is writing. */
bool screen_shortcut(ImGuiKey key);
/* In the order of NET_STUNTS_LEVEL. */
extern const legacy_char *const SCREEN_LEVELS[NET_STUNTS_LEVEL_COUNT];
/* The options of the races of a room, and how many cars fit if there is a limit.
 * Returns true if something changed. */
bool screen_draw_game(NET_STUNTS_GAME *game, legacy_u8 *max_players);
/* A line with a name and a text to edit. */
void screen_draw_field(const legacy_char *label, std::string *value, size_t limit,
					   ImGuiInputTextFlags flags = 0);
/* The text alone. With a controller it is a button that opens a keyboard on the
 * screen. Returns true if the text is ready: after Enter, or that keyboard. */
bool screen_draw_text(const legacy_char *id, const legacy_char *hint, std::string *value,
					  size_t limit, ImGuiInputTextFlags flags = 0);
/* The last thing that the player used is a controller. */
bool screen_uses_controller();
/* A button as wide as the window. */
bool screen_draw_button(const legacy_char *label, legacy_f32 scale);

/* The menu, which can join and create rooms. */
void menu_close();

#endif
