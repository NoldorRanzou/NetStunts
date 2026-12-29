#ifndef STUNTS_NET_OPTIONS_H
#define STUNTS_NET_OPTIONS_H

#include "../restunts/c/legacy.h"
#include <string>
#include <vector>

/* The usual port of a room. The list of rooms has its own, NET_MASTER_PORT. */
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
	std::string password;
	/* The host chooses this track for the first race. */
	std::string track;
	/* A room that other computers cannot see, to play alone. */
	bool local;
	/* A room without a player on this computer. */
	bool dedicated;
	/* Whether a dedicated server opens a window and plays its sound. */
	bool video;
	bool audio;
	/* Enter only to watch. */
	bool spectate;
	/* Commands of the host, which run when the room is ready. */
	std::vector<std::string> commands;
	/* NukemNet opened the room, and the public list says so. */
	bool nukemnet;

	NetOptions()
		: mode(NET_MODE_OFFLINE), port(0), local(false), dedicated(false), video(false),
		  audio(false), spectate(false), nukemnet(false)
	{
	}
};

/* Read a port or an address with a port. The options keep the result. */
bool net_options_set_port(const std::string &text, NetOptions *options);
bool net_options_set_address(const std::string &text, NetOptions *options);
/* Clean the names, and complete those that are empty. */
void net_options_complete(NetOptions *options);

/* Read the online options and remove them from the argument vector, so the
 * game never sees them. If the options already are those of a dedicated server,
 * it opens a room even without arguments. On failure, error explains what to correct. */
bool net_options_parse(legacy_int *argc, legacy_char **argv, NetOptions *options,
					   std::string *error);

#endif
