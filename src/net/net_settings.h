#ifndef STUNTS_NET_SETTINGS_H
#define STUNTS_NET_SETTINGS_H

#include "../restunts/c/legacy.h"
#include "net_game.h"
#include <stddef.h>
#include <string>

static const size_t NET_SETTINGS_PORT_LENGTH = 5U;
static const size_t NET_SETTINGS_ADDRESS_LENGTH = 63U;
/* Enough for any text of the online screens and its end mark. */
static const size_t NET_SETTINGS_TEXT_SIZE = 96U;

/* What the online screen remembers from one day to the next. */
struct NetSettings {
	std::string name;
	std::string room;
	std::string port;
	std::string address;
	NET_STUNTS_GAME game;
	/* How many cars fit in the own rooms, with the bots. */
	legacy_u8 max_players;
	/* Where the public list of rooms is. Only the file can change it. */
	std::string master;
	/* Show the own rooms in that list. */
	bool listed;
	/* Ask the router to open the port of the own rooms. */
	bool open_port;
	/* Look for new versions of the program. */
	bool updates;
	/* What the race shows: the names over the cars, and the map. */
	bool names;
	bool map;
	/* What opens the table of the race, with the names that SDL gives to them. */
	std::string table_key;
	std::string table_button;
	/* Keep each race in a file, to watch it again. */
	bool record;

	NetSettings();
};

/* A text file inside the directory of the game data. A missing or damaged file
 * gives the usual values, and a failure to write only forgets them. */
NetSettings net_settings_load();
void net_settings_save(const NetSettings &settings);

#endif
