#ifndef STUNTS_NET_COMMANDS_H
#define STUNTS_NET_COMMANDS_H

#include "NetStunts.h"
#include "net_session.h"
#include <deque>
#include <string>
#include <vector>

/* The commands of the host of a room, written in the console of a dedicated
 * server, in its options file, or in the room after a slash. */
class NetCommands
{
	public:
	explicit NetCommands(NetSession *room_session);

	/* Returns what to answer, one text for each line. */
	std::vector<std::string> run(const std::string &line);
	/* A file with one command in each line. Creates it if it does not exist. */
	std::vector<std::string> run_file(const std::string &path);
	/* What only the rest of the program can do. Returns false if there is
	 * nothing. */
	bool take_request(NET_STUNTS_REQUEST *request);
	/* Whether the players can vote with the messages that they write. */
	bool votes_allowed;
	/* Whether the room is in the public list of rooms. */
	bool in_list;
	/* Whether the router should let the players of the internet reach it. */
	bool open_port;
	/* The file of run_file, for the command that reads it again. */
	std::string config_path;

	private:
	typedef std::vector<std::string> Words;
	struct Command {
		const legacy_char *name;
		const legacy_char *arguments;
		const legacy_char *help;
		void (NetCommands::*run)(const Words &words);
	};
	static const Command COMMANDS[];
	static const size_t COMMAND_COUNT;

	NetSession *session;
	std::vector<std::string> answer;
	std::deque<NET_STUNTS_REQUEST> requests;

	void say(const std::string &line);
	void ask(NET_STUNTS_REQUEST_TYPE type, legacy_u8 slot = 0);
	/* Everything after the command. */
	static std::string rest(const Words &words, size_t first = 1U);
	bool read_number(const Words &words, legacy_u32 least, legacy_u32 most, legacy_u32 *number);
	bool read_switch(const Words &words, bool *on);
	bool find_person(const std::string &text, NetPerson *person);
	void expel(const Words &words, bool forever);
	void change_game(const NET_STUNTS_GAME &game, const std::string &text);

	void help(const Words &words);
	void status(const Words &words);
	void players(const Words &words);
	void speak(const Words &words);
	void kick(const Words &words);
	void ban(const Words &words);
	void unban(const Words &words);
	void ban_list(const Words &words);
	void mode(const Words &words);
	void track(const Words &words);
	void tracks(const Words &words);
	void track_vote(const Words &words);
	void laps(const Words &words);
	void time_limit(const Words &words);
	void collisions(const Words &words);
	void bots(const Words &words);
	void bot_level(const Words &words);
	void cars(const Words &words);
	void mode_vote(const Words &words);
	void start(const Words &words);
	void end_race(const Words &words);
	void votes(const Words &words);
	void max_ping(const Words &words);
	void max_players(const Words &words);
	void max_spectators(const Words &words);
	void password(const Words &words);
	void room(const Words &words);
	void list(const Words &words);
	void upnp(const Words &words);
	void show(const Words &words);
	void hide(const Words &words);
	void sound(const Words &words);
	void camera(const Words &words);
	void updates(const Words &words);
	void config(const Words &words);
	void quit(const Words &words);
};

/* The name of a game as the commands write it. */
const legacy_char *net_mode_word(legacy_u8 mode);

#endif
