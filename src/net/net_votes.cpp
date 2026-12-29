#include "net_votes.h"
#include <sstream>

namespace
{

const legacy_u32 VOTE_MS = 30000U;
const legacy_u32 VOTE_AGAIN_MS = 60000U;

std::string number_text(legacy_u32 value)
{
	std::ostringstream stream;
	stream << value;
	return stream.str();
}

} // namespace

NetVotes::NetVotes(NetSession *room_session, NetCommands *host_commands)
	: session(room_session), commands(host_commands), target_number(0), started_at(0)
{
}

void NetVotes::update(legacy_u32 now)
{
	std::vector<NetRequest> requests = session->take_requests();
	for (size_t index = 0; index < requests.size(); ++index) {
		if (commands->votes_allowed) {
			request(requests[index], now);
		}
	}
	if (!command.empty()) {
		count(now);
	}
}

bool NetVotes::propose(const std::string &word, const std::string &rest)
{
	if (word == "END") {
		command = "ENDRACE";
		question = "End this race?";
		return true;
	}
	if (rest.empty()) {
		return false;
	}
	std::string argument = net_uppercase(rest);
	if (word == "MODE") {
		for (legacy_u8 mode = 0; mode < NET_STUNTS_MODE_COUNT; ++mode) {
			if (argument == net_mode_word(mode)) {
				command = "MODE " + argument;
				question = "Change the game to " + argument + "?";
				return true;
			}
		}
	} else if (word == "TRACK") {
		const std::vector<NetFileKey> &tracks = session->host_rules()->track_list();
		for (size_t index = 0; index < tracks.size(); ++index) {
			if (argument == net_track_title(tracks[index])) {
				command = "TRACK " + tracks[index].name;
				question = "Next race on " + argument + "?";
				return true;
			}
		}
	} else if (word == "KICK") {
		std::vector<NetPerson> people = session->people();
		for (size_t index = 0; index < people.size(); ++index) {
			const NetPerson &person = people[index];
			if ((net_uppercase(person.name) == argument || number_text(person.number) == rest) &&
				!person.address.empty()) {
				command = "KICK " + number_text(person.number);
				question = "Kick " + person.name + "?";
				target = person.name;
				target_number = person.number;
				return true;
			}
		}
	}
	return false;
}

void NetVotes::request(const NetRequest &request, legacy_u32 now)
{
	std::istringstream stream(request.text);
	std::string word;
	std::string rest;
	stream >> word;
	std::getline(stream, rest);
	rest = net_clean_text(rest, NET_MAX_CHAT_LENGTH);
	word = net_uppercase(word);
	bool yes = word == "YES" || word == "Y";
	if (yes || word == "NO" || word == "N") {
		if (request.number <= NET_MAX_PLAYERS && !command.empty()) {
			(yes ? disagree : agree).erase(request.number);
			(yes ? agree : disagree).insert(request.number);
		}
		return;
	}
	if (word == "HELP") {
		session->announce("Votes: !kick NAME, !mode CLASSIC|TIMETRIAL|LAPS|CUP, !track NAME, !end");
		return;
	}
	if (!command.empty() || request.number > NET_MAX_PLAYERS) {
		return;
	}
	std::map<legacy_u32, legacy_u32>::const_iterator last = last_votes.find(request.number);
	if (last != last_votes.end() && now - last->second < VOTE_AGAIN_MS) {
		session->announce(request.name + " must wait a minute to start another vote.");
		return;
	}
	if (!propose(word, rest)) {
		session->announce("That vote is not possible. !help shows how to write them.");
		return;
	}
	last_votes[request.number] = now;
	started_at = now;
	agree.insert(request.number);
	session->announce(question + " Write !yes or !no");
}

void NetVotes::count(legacy_u32 now)
{
	std::vector<NetPerson> people = session->people();
	size_t voters = 0;
	size_t in_favor = 0;
	size_t against = 0;
	bool target_here = target.empty();
	for (size_t index = 0; index < people.size(); ++index) {
		target_here = target_here || (people[index].number == target_number &&
									  people[index].name == target);
		if (!people[index].bot && !people[index].spectator) {
			++voters;
			in_favor += agree.count(people[index].number);
			against += disagree.count(people[index].number);
		}
	}
	if (target_here && in_favor * 2U > voters) {
		std::string passed = command;
		end("The vote passed.");
		commands->run(passed);
	} else if (!target_here || against * 2U >= voters || now - started_at >= VOTE_MS) {
		end("The vote did not pass.");
	}
}

void NetVotes::end(const std::string &text)
{
	session->announce(text);
	command.clear();
	target.clear();
	agree.clear();
	disagree.clear();
}
