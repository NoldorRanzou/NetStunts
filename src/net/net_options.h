#ifndef STUNTS_NET_OPTIONS_H
#define STUNTS_NET_OPTIONS_H

#include "../restunts/c/legacy.h"
#include <string>

/* The master server owns port 27000, so rooms normally use the next one. */
static const legacy_u16 NET_DEFAULT_PORT = 27001U;
static const legacy_u32 NET_PORT_MIN = 1U;
static const legacy_u32 NET_PORT_MAX = LEGACY_U16_MAX;

enum NetMode {
	NET_MODE_OFFLINE,
	NET_MODE_HOST,
	NET_MODE_CLIENT,
};

struct NetOptions {
	NetMode mode;
	legacy_u16 port;
	std::string address;
	std::string name;
	std::string room;
	/* Fill the free places of an own room with invented players. */
	bool test_drivers;

	NetOptions() : mode(NET_MODE_OFFLINE), port(0), test_drivers(false)
	{
	}
};

/* Read a port or an address with a port. The options keep the result. */
bool net_options_set_port(const std::string &text, NetOptions *options);
bool net_options_set_address(const std::string &text, NetOptions *options);
/* Clean the names, and complete those that are empty. */
void net_options_complete(NetOptions *options);

/* Read the online options and remove them from the argument vector, so the
 * game never sees them. On failure, error explains what to correct. */
bool net_options_parse(legacy_int *argc, legacy_char **argv, NetOptions *options,
					   std::string *error);

#endif
