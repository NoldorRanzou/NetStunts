#ifndef STUNTS_NET_LOBBY_H
#define STUNTS_NET_LOBBY_H

#include "../restunts/c/legacy.h"
#include <SDL3/SDL.h>

/* The screen of the room, between races. It draws over the whole window. */

#ifdef __cplusplus
extern "C" {
#endif

enum NET_LOBBY_ACTION {
	NET_LOBBY_STAY,
	NET_LOBBY_CHOOSE_CAR,
	NET_LOBBY_RACE,
	NET_LOBBY_LEAVE,
};

void net_lobby_open(SDL_Window *window, SDL_Renderer *renderer);
/* Returns nonzero if the game must not see this event. */
legacy_u8 net_lobby_event(const SDL_Event *event);
/* Draw once and say what the player wants. */
enum NET_LOBBY_ACTION net_lobby_frame(void);
void net_lobby_close(void);

#ifdef __cplusplus
}
#endif

#endif
