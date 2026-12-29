#ifndef STUNTS_NET_CLIENT_H
#define STUNTS_NET_CLIENT_H

#include "net_announcer.h"
#include "net_commands.h"
#include "net_session.h"
#include "net_upnp.h"
#include "net_votes.h"
#include <deque>
#include <map>
#include <string>

/* Lines that wait for the race, and lines that the room can show again. */
static const size_t NET_PENDING_NOTICES = 5U;
static const size_t NET_KEPT_MESSAGES = 60U;

/* What the C interface and the lobby screen share. */
struct NetClient {
	NetSession session;
	/* These two only work for the host. */
	NetCommands commands;
	NetVotes votes;
	NetAnnouncer announcer;
	NetPortOpener port_opener;
	std::vector<NetFileKey> tracks;
	/* What -track asked for, until the tracks are there. */
	std::string first_track;
	/* The room has its tracks and its options, so others can know about it. */
	bool prepared;
	std::vector<NetFileKey> car_files;
	std::map<std::string, std::string> car_names;
	/* The color of each paint of a car, as red, green and blue. */
	std::map<std::string, std::vector<legacy_u32>> car_colors;
	/* The last things that happened, newest at the end. */
	std::deque<std::string> messages;
	/* Those that the screen of the race has not shown yet. */
	std::deque<std::string> notices;

	/* Counts the messages, to know when there is a new one. */
	legacy_u32 message_count;

	explicit NetClient(const std::string &download_directory)
		: session(download_directory), commands(&session), votes(&session, &commands),
		  prepared(false), message_count(0)
	{
	}
};

/* Send a line to the room. The host can also write commands after a slash. */
void net_client_say(const std::string &text);

/* NULL while the game is offline. */
NetClient *net_client();
/* Create or join a room. The game is that of an own room. On failure, error explains why. */
bool net_client_open(const NetOptions &options, const NET_STUNTS_GAME &game, std::string *error);
/* Show a recorded race. */
bool net_client_replay(const std::string &file, std::string *error);

#endif
