#ifndef RESTUNTS_SDL3_ONLINE_H
#define RESTUNTS_SDL3_ONLINE_H

#include "../../c/legacy.h"

/* Connect the game to a session that net_stunts_start already opened. Does
 * nothing if the game is offline. */
void sdl3_online_install(void);

/* online_server.c: choose where a dedicated server draws and sounds, before the
 * window opens, and obey its console. */
void online_server_prepare(void);
void online_server_update(void);

/* online_data.c: the files of the original game. Without other instructions they
 * are in the current directory, or in "stunts", next to the program. */
legacy_int online_data_is_here(void);
const legacy_char *online_data_directory(void);
/* Tell the player what to do without them. */
void online_data_explain(void);

#endif
