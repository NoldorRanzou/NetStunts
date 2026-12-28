#ifndef STUNTS_NET_SETTINGS_H
#define STUNTS_NET_SETTINGS_H

#include "../restunts/c/legacy.h"
#include <stddef.h>
#include <string>

static const size_t NET_SETTINGS_PORT_LENGTH = 5U;
static const size_t NET_SETTINGS_ADDRESS_LENGTH = 63U;
/* Enough for any of the texts and its end mark. */
static const size_t NET_SETTINGS_TEXT_SIZE = 64U;

/* What the online screen remembers from one day to the next. */
struct NetSettings {
	std::string name;
	std::string room;
	std::string port;
	std::string address;
	bool test_drivers;

	NetSettings() : test_drivers(false)
	{
	}
};

/* A text file inside the directory of the game data. A missing or damaged file
 * gives the usual values, and a failure to write only forgets them. */
NetSettings net_settings_load();
void net_settings_save(const NetSettings &settings);

#endif
