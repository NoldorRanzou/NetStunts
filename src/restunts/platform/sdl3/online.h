#ifndef RESTUNTS_SDL3_ONLINE_H
#define RESTUNTS_SDL3_ONLINE_H

/* Connect the game to a session that net_stunts_start already opened. Does
 * nothing if the game is offline. */
void sdl3_online_install(void);

/* online_server.c: choose where a dedicated server draws and sounds, before the
 * window opens, and obey its console. */
void online_server_prepare(void);
void online_server_update(void);

#endif
