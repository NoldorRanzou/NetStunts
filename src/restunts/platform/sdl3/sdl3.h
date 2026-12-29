#ifndef RESTUNTS_SDL3_H
#define RESTUNTS_SDL3_H

#include <SDL3/SDL.h>
#include "../../c/legacy.h"
#include "../../c/video/video_frame.h"
#include "video_game.h"

#define SDL3_SCREEN_WIDTH 320
#define SDL3_SCREEN_HEIGHT 200

extern legacy_s32 sdl3_batch_mode;

legacy_int sdl3_enter_data_directory(const legacy_char *directory);
void sdl3_platform_pump(void);
/* Run a short, non-blocking update on every pump, including inside menus. */
void sdl3_platform_set_network_update(void (*update)(void));
/* Offer every event first to a screen that is not the game's own. It returns
 * nonzero to keep the event for itself. NULL ends the arrangement. */
void sdl3_platform_set_event_hook(legacy_u8 (*hook)(const SDL_Event *event));
void sdl3_platform_delay(legacy_u32 milliseconds);
#ifdef __EMSCRIPTEN__
void sdl3_browser_yield_if_due(void);
#endif
void sdl3_platform_shutdown(void);
void sdl3_timer_pump(void);
void sdl3_timer_rebase(void);
void sdl3_video_reset_renderer(void);
legacy_s32 sdl3_timer_callbacks_suspended(void);
void sdl3_audio_update(void);
void sdl3_audio_set_music_muted(legacy_s32 muted);
void sdl3_input_shutdown(void);
void sdl3_video_shutdown(void);
void sdl3_video_redraw(void);
void sdl3_video_screenshot(void);
void sdl3_video_toggle_fullscreen(void);
void sdl3_video_refresh(void);
/* A zero duration closes the full-output planning overlay. */
void sdl3_video_planning_progress(legacy_u32 elapsed_ms, legacy_u32 duration_ms);
SDL_Window *sdl3_video_window(void);
/* What the window says while there is no room. The build adds the version. */
#ifndef SDL3_WINDOW_TITLE
#define SDL3_WINDOW_TITLE "NetStunts"
#endif

/* A color of the palette that the game uses now. */
void sdl3_video_palette_color(legacy_u8 index, legacy_u8 *red, legacy_u8 *green, legacy_u8 *blue);
/* Lend the whole window to another screen, in window pixels. Meanwhile the
 * game's own frames stay hidden. */
SDL_Renderer *sdl3_video_begin_overlay(void);
void sdl3_video_end_overlay(void);
/* NULL if frames go to the window without one. */
SDL_Renderer *sdl3_video_renderer(void);
/* Something to draw over each frame, just before it appears, or NULL. */
void sdl3_video_set_frame_overlay(void (*draw)(SDL_Renderer *renderer));
void sdl3_video_window_to_game(legacy_f32 window_x, legacy_f32 window_y, legacy_f32 *x,
							   legacy_f32 *y);
void sdl3_video_game_to_window(legacy_f32 x, legacy_f32 y, legacy_f32 *window_x,
							   legacy_f32 *window_y);

#endif
