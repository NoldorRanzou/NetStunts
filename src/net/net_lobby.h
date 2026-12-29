#ifndef STUNTS_NET_LOBBY_H
#define STUNTS_NET_LOBBY_H

#include "../restunts/c/legacy.h"
#include <SDL3/SDL.h>

/* The screens to enter a room and to wait in it between races. They draw over
 * the whole window. */

#ifdef __cplusplus
extern "C" {
#endif

enum NET_LOBBY_ACTION {
	NET_LOBBY_STAY,
	NET_LOBBY_CHOOSE_CAR,
	NET_LOBBY_RACE,
	NET_LOBBY_LEAVE,
	NET_LOBBY_ENTER,
};

void net_lobby_open(SDL_Window *window, SDL_Renderer *renderer);
/* Returns nonzero if the game must not see this event. */
legacy_u8 net_lobby_event(const SDL_Event *event);
/* Draw the room once and say what the player wants. */
enum NET_LOBBY_ACTION net_lobby_frame(void);
/* Draw once the screen that creates or joins a room. The answer is to stay, to
 * enter the room that is now open, or to leave. */
enum NET_LOBBY_ACTION net_lobby_menu_frame(void);
void net_lobby_close(void);
/* Open a room that only this computer sees, with the bots of the last time.
 * Returns zero if it cannot be opened. */
legacy_u8 net_lobby_play_alone(void);
/* A problem that the menu shows when it opens again. */
void net_lobby_tell(const legacy_char *problem);

#ifdef __cplusplus
}
#endif

#endif
