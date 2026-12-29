#ifndef STUNTS_NET_UPDATE_H
#define STUNTS_NET_UPDATE_H

#include "../restunts/c/legacy.h"
#include <string>

/* Automatic updates, only for Windows. When the program starts, it asks GitHub
 * for the latest release. A newer one is downloaded behind the game, and takes
 * its place while the player is in the menus and outside the rooms. A dedicated
 * server asks again every few hours, and changes while nobody is there.
 *
 * A build without a repository, see NETSTUNTS_REPOSITORY in cmake/net.cmake,
 * never looks for anything. */

/* The arguments open the new version later. The program is the one that owns a
 * room, and lives inside net_update_supervise. */
void net_update_start(bool enabled);
void net_update_set_enabled(bool enabled);
/* Install the new version if it is ready, and open it. Returns true if this
 * program must end now. */
bool net_update_install();
/* A dedicated server also calls this one all the time. */
bool net_update_server(bool empty, legacy_u32 now);
/* What to show to the player, or an empty text. */
std::string net_update_text();
/* Lines for the console, one each time, or an empty text. */
std::string net_update_take_news();

/* A dedicated server calls this before anything else. It starts the program
 * again as another process, which has the room, and waits for it. That one can
 * be replaced, while the window or the task that opened the server stays the
 * same. Returns false in that other process, and where there are no updates.
 * Otherwise the program must end with that result. */
bool net_update_supervise(legacy_int *result);
/* The result of the process with the room when there is a new version. */
extern const legacy_int NET_UPDATE_RESTART;

#endif
