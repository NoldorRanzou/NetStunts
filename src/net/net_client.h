#ifndef STUNTS_NET_CLIENT_H
#define STUNTS_NET_CLIENT_H

#include "net_session.h"
#include <deque>
#include <map>
#include <string>

static const size_t NET_VISIBLE_MESSAGES = 5U;

/* What the C interface and the lobby screen share. */
struct NetClient {
	NetSession session;
	std::vector<NetFileKey> tracks;
	std::vector<NetFileKey> car_files;
	std::map<std::string, std::string> car_names;
	/* The last things that happened, newest at the end. */
	std::deque<std::string> messages;
	/* Those that the screen of the race has not shown yet. */
	std::deque<std::string> notices;

	explicit NetClient(const std::string &download_directory) : session(download_directory)
	{
	}
};

/* NULL while the game is offline. */
NetClient *net_client();
/* Create or join a room. The game is that of an own room. On failure, error explains why. */
bool net_client_open(const NetOptions &options, const NET_STUNTS_GAME &game, std::string *error);

#endif
