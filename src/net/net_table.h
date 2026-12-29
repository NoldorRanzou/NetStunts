#ifndef STUNTS_NET_TABLE_H
#define STUNTS_NET_TABLE_H

#include "../restunts/c/legacy.h"
#include <SDL3/SDL.h>

/* The table over the race, with everybody who is in the room. It shows while
 * the player holds a key or a button, which the options can change. */

#ifdef __cplusplus
/* The part of the options that chooses them. */
void table_draw_options();
/* Returns true if the player was choosing one, and this event is the answer. */
bool table_choose_event(const SDL_Event *event);

extern "C" {
#endif

/* Call them around a race. Nothing else can use the online screens then. */
void net_table_open(SDL_Window *window, SDL_Renderer *renderer);
void net_table_close(void);
/* Returns nonzero if the game must not see this event. */
legacy_u8 net_table_event(const SDL_Event *event);
/* Draw it, if the player wants it, over a frame that is not on the window yet. */
void net_table_draw(SDL_Renderer *renderer);

#ifdef __cplusplus
}
#endif

#endif
