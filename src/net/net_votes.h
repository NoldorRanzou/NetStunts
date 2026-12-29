#ifndef STUNTS_NET_VOTES_H
#define STUNTS_NET_VOTES_H

#include "net_commands.h"
#include <map>
#include <set>
#include <string>

/* The votes that the players start by writing, for example, !kick NAME. More
 * than half of the players must agree. */
class NetVotes
{
	public:
	NetVotes(NetSession *room_session, NetCommands *host_commands);

	/* The time is in milliseconds. */
	void update(legacy_u32 now);

	private:
	NetSession *session;
	NetCommands *commands;
	/* The command to run if the vote passes, or empty without a vote. */
	std::string command;
	std::string question;
	/* The player to kick, whose number can change hands during the vote. */
	std::string target;
	legacy_u32 target_number;
	legacy_u32 started_at;
	std::set<legacy_u32> agree;
	std::set<legacy_u32> disagree;
	/* When each player started its last vote. */
	std::map<legacy_u32, legacy_u32> last_votes;

	void request(const NetRequest &request, legacy_u32 now);
	/* Returns false if it is not something to vote for. */
	bool propose(const std::string &word, const std::string &rest);
	void count(legacy_u32 now);
	void end(const std::string &text);
};

#endif
