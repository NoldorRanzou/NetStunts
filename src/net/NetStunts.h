#ifndef STUNTS_NET_STUNTS_H
#define STUNTS_NET_STUNTS_H

#include "../restunts/c/legacy.h"

/* The only door between the C game and the C++ online module. Call all of it
 * from the main thread. */

#ifdef __cplusplus
extern "C" {
#endif

/* Take the online options out of the arguments and open or join a room if they
 * ask for it. Returns zero after printing the reason when that is impossible. */
legacy_int net_stunts_start(legacy_int *argc, legacy_char **argv);
/* Exchange pending messages without waiting. Safe to call at any moment. */
void net_stunts_update(void);
/* The window title for the current situation, or NULL if it has not changed
 * since the last call or the game is offline. */
const legacy_char *net_stunts_changed_title(void);
/* Say goodbye and close. Does nothing if the game is offline. */
void net_stunts_stop(void);

#ifdef __cplusplus
}
#endif

#endif
