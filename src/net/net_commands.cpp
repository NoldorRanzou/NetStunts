#include "net_commands.h"
#include "net_settings.h"
#include "net_update.h"
#include <stdlib.h>
#include <fstream>
#include <sstream>

namespace
{

/* In the order of NET_STUNTS_MODE. */
const legacy_char *const MODE_WORDS[NET_STUNTS_MODE_COUNT] = {"CLASSIC", "TIMETRIAL", "LAPS",
															  "CUP"};
/* In the order of NET_STUNTS_LEVEL. */
const legacy_char *const LEVEL_WORDS[NET_STUNTS_LEVEL_COUNT] = {"EASY", "MEDIUM", "HARD"};
const legacy_u32 MAX_PING_LIMIT = 5000U;
const legacy_u32 MIN_PING_LIMIT = 50U;
const size_t TRACKS_PER_LINE = 5U;
const size_t MAX_NUMBER_LENGTH = 6U;
const legacy_u32 DECIMAL_BASE = 10U;
const size_t HELP_WIDTH = 24U;
const legacy_char CONFIG_COMMENT = '#';
/* The first options file. All its lines are comments, except the title. */
const legacy_char CONFIG_START[] =
	"# Options of the dedicated server of NetStunts: one command in each line.\n"
	"# They run when the server opens, and again with CONFIG RELOAD.\n"
	"# Remove the # of a line to use it. HELP in the console explains them all.\n"
	"#ROOM My server\n"
	"#PASSWORD secret\n"
	"#MODE CUP\n"
	"#LAPS 3\n"
	"#TIMELIMIT 5\n"
	"#COLLISIONS ON\n"
	"#BOTS 3\n"
	"#BOTLEVEL MEDIUM\n"
	"#CARS ANY\n"
	"#MODEVOTE OFF\n"
	"#TRACKVOTE ON\n"
	"#VOTES ON\n"
	"#MAXPLAYERS 8\n"
	"#MAXPING 400\n"
	"#MAXSPEC 8\n"
	"#LIST ON\n"
	"#UPNP ON\n"
	"#UPDATES ON\n";

std::string number_text(legacy_u32 value)
{
	std::ostringstream stream;
	stream << value;
	return stream.str();
}

std::string switch_text(bool on)
{
	return on ? "on" : "off";
}

bool parse_number(const std::string &text, legacy_u32 *number)
{
	if (text.empty() || text.size() > MAX_NUMBER_LENGTH ||
		text.find_first_not_of("0123456789") != std::string::npos) {
		return false;
	}
	*number = static_cast<legacy_u32>(strtoul(text.c_str(), NULL, DECIMAL_BASE));
	return true;
}

} // namespace

const legacy_char *net_mode_word(legacy_u8 mode)
{
	return MODE_WORDS[mode];
}

const NetCommands::Command NetCommands::COMMANDS[] = {
	{"HELP", "", "Shows this list", &NetCommands::help},
	{"STATUS", "", "The room, the race and the options", &NetCommands::status},
	{"PLAYERS", "", "Who is in the room, with number, address and ping", &NetCommands::players},
	{"SAY", "text", "Writes to everybody", &NetCommands::speak},
	{"KICK", "n|name", "Takes somebody out for 5 minutes", &NetCommands::kick},
	{"BAN", "n|name|ip", "Closes the door for that address, forever", &NetCommands::ban},
	{"UNBAN", "n|ip", "Opens it again. The number is that of BANLIST", &NetCommands::unban},
	{"BANLIST", "", "The addresses that cannot enter", &NetCommands::ban_list},
	{"MODE", "name", "CLASSIC, TIMETRIAL, LAPS or CUP", &NetCommands::mode},
	{"TRACK", "name|n|NEXT", "The track of the next race, without a vote", &NetCommands::track},
	{"TRACKS", "", "The tracks of this room", &NetCommands::tracks},
	{"TRACKVOTE", "ON|OFF", "The players vote for the track, or TRACK chooses it",
	 &NetCommands::track_vote},
	{"LAPS", "1-9", "Laps of a race, in LAPS and CUP", &NetCommands::laps},
	{"TIMELIMIT", "1-9", "Minutes of a time trial", &NetCommands::time_limit},
	{"COLLISIONS", "ON|OFF", "Whether the cars push each other", &NetCommands::collisions},
	{"BOTS", "0-7", "Places that bots fill until players take them", &NetCommands::bots},
	{"BOTLEVEL", "level [n]", "EASY, MEDIUM or HARD, for all the bots or only one",
	 &NetCommands::bot_level},
	{"CARS", "rule", "ANY, RACE, SPORT, RALLY, or one for everybody: COUN, P962...",
	 &NetCommands::cars},
	{"MODEVOTE", "ON|OFF", "The players also vote for the mode of each race",
	 &NetCommands::mode_vote},
	{"START", "", "Goes on without waiting for the others", &NetCommands::start},
	{"ENDRACE", "", "Ends the race with the results so far", &NetCommands::end_race},
	{"VOTES", "ON|OFF", "The players can vote with !help", &NetCommands::votes},
	{"MAXPLAYERS", "2-8", "How many cars fit, with the bots", &NetCommands::max_players},
	{"MAXPING", "ms|0", "Slower connections must leave. 0 = no limit", &NetCommands::max_ping},
	{"MAXSPEC", "0-8", "How many people can watch", &NetCommands::max_spectators},
	{"PASSWORD", "text|OFF", "Only those who know it can enter", &NetCommands::password},
	{"ROOM", "name", "The name of the room", &NetCommands::room},
	{"LIST", "ON|OFF", "Whether the public list shows this room", &NetCommands::list},
	{"UPNP", "ON|OFF", "Asks the router to open the port of the room", &NetCommands::upnp},
	{"SHOW", "", "Shows the window, if the server has one", &NetCommands::show},
	{"HIDE", "", "Hides it. The race goes on", &NetCommands::hide},
	{"SOUND", "ON|OFF", "The sound of the server", &NetCommands::sound},
	{"CAMERA", "n|AUTO", "Follows a player, or the best action", &NetCommands::camera},
	{"UPDATES", "ON|OFF", "Installs new versions while nobody is here", &NetCommands::updates},
	{"CONFIG", "RELOAD", "Reads the options file again", &NetCommands::config},
	{"QUIT", "", "Closes the room and the program", &NetCommands::quit},
};
const size_t NetCommands::COMMAND_COUNT = sizeof(COMMANDS) / sizeof(COMMANDS[0]);

NetCommands::NetCommands(NetSession *room_session)
	: votes_allowed(false), in_list(true), open_port(true), session(room_session)
{
}

std::vector<std::string> NetCommands::run(const std::string &line)
{
	answer.clear();
	std::istringstream stream(line);
	Words words;
	std::string word;
	while (stream >> word) {
		words.push_back(word);
	}
	if (words.empty() || session->host_rules() == NULL) {
		return answer;
	}
	words[0] = net_uppercase(words[0]);
	for (size_t index = 0; index < COMMAND_COUNT; ++index) {
		if (words[0] == COMMANDS[index].name) {
			(this->*COMMANDS[index].run)(words);
			return answer;
		}
	}
	say("There is no command " + words[0] + ". HELP shows them all.");
	return answer;
}

std::vector<std::string> NetCommands::run_file(const std::string &path)
{
	config_path = path;
	std::vector<std::string> answers;
	std::ifstream file(path.c_str());
	if (!file) {
		std::ofstream(path.c_str()) << CONFIG_START;
		return answers;
	}
	std::string line;
	while (std::getline(file, line)) {
		if (line.empty() || line[0] == CONFIG_COMMENT) {
			continue;
		}
		std::istringstream stream(line);
		std::string command;
		stream >> command;
		if (net_uppercase(command) == "CONFIG") {
			/* A file that reads itself would never end. */
			continue;
		}
		std::vector<std::string> lines = run(line);
		answers.insert(answers.end(), lines.begin(), lines.end());
	}
	return answers;
}

bool NetCommands::take_request(NET_STUNTS_REQUEST *request)
{
	if (requests.empty()) {
		return false;
	}
	*request = requests.front();
	requests.pop_front();
	return true;
}

void NetCommands::say(const std::string &line)
{
	answer.push_back(line);
}

void NetCommands::ask(NET_STUNTS_REQUEST_TYPE type, legacy_u8 slot)
{
	NET_STUNTS_REQUEST request;
	request.type = type;
	request.slot = slot;
	requests.push_back(request);
}

std::string NetCommands::rest(const Words &words, size_t first)
{
	std::string text;
	for (size_t index = first; index < words.size(); ++index) {
		text += (index != first ? " " : "") + words[index];
	}
	return text;
}

bool NetCommands::read_number(const Words &words, legacy_u32 least, legacy_u32 most,
							  legacy_u32 *number)
{
	if (words.size() == 2U && parse_number(words[1], number) && *number >= least &&
		*number <= most) {
		return true;
	}
	say(words[0] + " needs a number from " + number_text(least) + " to " + number_text(most) + ".");
	return false;
}

bool NetCommands::read_switch(const Words &words, bool *on)
{
	std::string word = words.size() == 2U ? net_uppercase(words[1]) : "";
	*on = word == "ON" || word == "1";
	if (*on || word == "OFF" || word == "0") {
		return true;
	}
	say(words[0] + " needs ON or OFF.");
	return false;
}

/* A number, or a name that only one of them has. */
bool NetCommands::find_person(const std::string &text, NetPerson *person)
{
	std::vector<NetPerson> people = session->people();
	legacy_u32 number;
	bool is_number = parse_number(text, &number);
	size_t matches = 0;
	for (size_t index = 0; index < people.size(); ++index) {
		if (is_number ? people[index].number == number
					  : net_uppercase(people[index].name) == net_uppercase(text)) {
			*person = people[index];
			++matches;
		}
	}
	if (matches != 1U) {
		say(matches == 0 ? "Nobody here is \"" + text + "\". PLAYERS shows the numbers."
						 : "Several players have that name. Use the number that PLAYERS shows.");
	}
	return matches == 1U;
}

void NetCommands::help(const Words &)
{
	for (size_t index = 0; index < COMMAND_COUNT; ++index) {
		std::string line = COMMANDS[index].name;
		line += std::string(" ") + COMMANDS[index].arguments;
		line.resize(line.size() < HELP_WIDTH ? HELP_WIDTH : line.size(), ' ');
		say(line + COMMANDS[index].help);
	}
}

void NetCommands::status(const Words &)
{
	const NetRoom &room = session->view();
	static const legacy_char *const phases[NET_PHASE_COUNT] = {
		"waiting for players", "choosing the track", "drawing the track", "loading",
		"on the grid",		   "racing",			 "results",			  "podium"};
	say(session->status());
	std::string race = std::string("Now: ") + phases[room.phase];
	if (room.winner < room.proposals.size()) {
		race += ", " + room.proposals[room.winner];
	}
	if (session->seconds_left() != 0) {
		race += ", " + number_text(session->seconds_left()) + " s left";
	}
	say(race);
	const NET_STUNTS_GAME &game = room.game;
	say("Mode " + std::string(MODE_WORDS[game.mode]) + ", laps " + number_text(game.laps) +
		", time limit " + number_text(game.minutes) + " min, collisions " +
		switch_text(game.collisions != 0) + ", bots " + number_text(game.bots) + " " +
		LEVEL_WORDS[game.bot_level] + ", cars " + net_cars_word(game.cars) + ", mode vote " +
		switch_text(game.mode_vote != 0));
	say("Track vote " + switch_text(game.host_picks == 0) + ", player votes " +
		switch_text(votes_allowed) + ", public list " + switch_text(in_list) + ", UPnP " +
		switch_text(open_port) + ", password " + switch_text(session->has_password()) +
		", players up to " + number_text(session->player_limit()) + ", spectators " +
		number_text(static_cast<legacy_u32>(room.spectators.size())) + "/" +
		number_text(session->spectator_limit()));
}

void NetCommands::players(const Words &)
{
	std::vector<NetPerson> people = session->people();
	if (people.empty()) {
		say("The room is empty.");
	}
	for (size_t index = 0; index < people.size(); ++index) {
		const NetPerson &person = people[index];
		std::string line = number_text(person.number) + "  " + person.name;
		if (person.bot) {
			line += "  (bot)";
		} else if (person.address.empty()) {
			line += "  (host)";
		} else {
			line += "  " + person.address + "  " + number_text(person.ping) + " ms";
		}
		say(line + (person.spectator ? "  (watching)" : ""));
	}
}

void NetCommands::speak(const Words &words)
{
	std::string text = rest(words);
	if (text.empty()) {
		say("SAY needs a text.");
	} else {
		session->announce("[Host] " + text);
	}
}

void NetCommands::expel(const Words &words, bool forever)
{
	NetPerson person;
	std::string who = rest(words);
	if (who.empty()) {
		say(words[0] + " needs a number or a name. PLAYERS shows them.");
		return;
	}
	if (forever && net_address_valid(who)) {
		person.address = who;
		person.name = "";
	} else if (!find_person(who, &person)) {
		return;
	}
	if (person.address.empty()) {
		say(person.name + " cannot be taken out" +
			(person.bot ? ". BOTS changes how many there are." : ", because it is the host."));
		return;
	}
	if (forever) {
		say(person.address + (session->bans().add(person.address, person.name)
								  ? " can no longer enter."
								  : " was already banned."));
	} else {
		session->bans().kick(person.address, enet_time_get());
	}
	/* Everybody else with the same address leaves too. */
	std::vector<NetPerson> people = session->people();
	for (size_t index = 0; index < people.size(); ++index) {
		if (forever ? people[index].address == person.address
					: people[index].number == person.number) {
			session->announce(people[index].name + (forever ? " was banned." : " was kicked."));
			session->expel(people[index].number, forever ? NET_REFUSAL_BANNED : NET_REFUSAL_KICKED);
		}
	}
}

void NetCommands::kick(const Words &words)
{
	expel(words, false);
}

void NetCommands::ban(const Words &words)
{
	expel(words, true);
}

void NetCommands::unban(const Words &words)
{
	std::string address = session->bans().remove(rest(words));
	say(address.empty() ? "There is no such ban. BANLIST shows them."
						: address + " can enter again.");
}

void NetCommands::ban_list(const Words &)
{
	const std::vector<NetBan> &bans = session->bans().list();
	if (bans.empty()) {
		say("Nobody is banned.");
	}
	for (size_t index = 0; index < bans.size(); ++index) {
		say(number_text(static_cast<legacy_u32>(index + 1U)) + "  " + bans[index].address + "  " +
			bans[index].name);
	}
}

void NetCommands::change_game(const NET_STUNTS_GAME &game, const std::string &text)
{
	legacy_u8 phase = session->view().phase;
	session->set_game(game);
	bool now = phase == NET_PHASE_WAITING || phase == NET_PHASE_VOTING;
	session->announce(text + (now ? "." : ", from the next race on."));
}

void NetCommands::mode(const Words &words)
{
	std::string wanted = net_uppercase(rest(words));
	for (legacy_u8 index = 0; index < NET_STUNTS_MODE_COUNT; ++index) {
		if (wanted == MODE_WORDS[index]) {
			NET_STUNTS_GAME game = session->view().game;
			game.mode = index;
			change_game(game, "The game is now " + wanted);
			return;
		}
	}
	say("MODE needs CLASSIC, TIMETRIAL, LAPS or CUP.");
}

void NetCommands::track(const Words &words)
{
	const std::vector<NetFileKey> &list = session->host_rules()->track_list();
	std::string wanted = rest(words);
	legacy_u32 number;
	if (list.empty()) {
		say("This room has no tracks.");
		return;
	}
	if (net_uppercase(wanted) == "NEXT") {
		wanted = session->host_rules()->following_track();
	} else if (parse_number(wanted, &number) && number >= 1U && number <= list.size()) {
		wanted = list[number - 1U].name;
	}
	std::string title = session->host_rules()->pick_track(wanted);
	if (title.empty()) {
		say("There is no track \"" + wanted + "\". TRACKS shows them.");
	} else {
		session->announce("The next race is on " + title + ".");
	}
}

void NetCommands::tracks(const Words &)
{
	const std::vector<NetFileKey> &list = session->host_rules()->track_list();
	std::string line;
	for (size_t index = 0; index < list.size(); ++index) {
		line += number_text(static_cast<legacy_u32>(index + 1U)) + " " +
				net_track_title(list[index]) + "   ";
		if ((index + 1U) % TRACKS_PER_LINE == 0 || index + 1U == list.size()) {
			say(line);
			line.clear();
		}
	}
	if (list.empty()) {
		say("This room has no tracks.");
	}
}

void NetCommands::track_vote(const Words &words)
{
	bool on;
	if (read_switch(words, &on)) {
		NET_STUNTS_GAME game = session->view().game;
		game.host_picks = on ? 0U : 1U;
		change_game(game, on ? "The players vote for the track" : "The host chooses the track");
	}
}

void NetCommands::laps(const Words &words)
{
	legacy_u32 number;
	if (read_number(words, 1U, NET_STUNTS_MAX_LAPS, &number)) {
		NET_STUNTS_GAME game = session->view().game;
		game.laps = static_cast<legacy_u8>(number);
		change_game(game, "Laps: " + number_text(number));
	}
}

void NetCommands::time_limit(const Words &words)
{
	legacy_u32 number;
	if (read_number(words, 1U, NET_STUNTS_MAX_MINUTES, &number)) {
		NET_STUNTS_GAME game = session->view().game;
		game.minutes = static_cast<legacy_u8>(number);
		change_game(game, "Minutes of a time trial: " + number_text(number));
	}
}

void NetCommands::collisions(const Words &words)
{
	bool on;
	if (read_switch(words, &on)) {
		NET_STUNTS_GAME game = session->view().game;
		game.collisions = on ? 1U : 0U;
		change_game(game, on ? "The cars push each other" : "The cars do not touch");
	}
}

void NetCommands::bots(const Words &words)
{
	legacy_u32 number;
	if (read_number(words, 0, NET_STUNTS_MAX_BOTS, &number)) {
		NET_STUNTS_GAME game = session->view().game;
		game.bots = static_cast<legacy_u8>(number);
		change_game(game, "Bots: " + number_text(number));
	}
}

void NetCommands::bot_level(const Words &words)
{
	std::string wanted = words.size() >= 2U ? net_uppercase(words[1]) : "";
	legacy_u8 level = 0;
	while (level < NET_STUNTS_LEVEL_COUNT && wanted != LEVEL_WORDS[level]) {
		++level;
	}
	if (level == NET_STUNTS_LEVEL_COUNT) {
		say("BOTLEVEL needs EASY, MEDIUM or HARD.");
		return;
	}
	if (words.size() == 2U) {
		NET_STUNTS_GAME game = session->view().game;
		/* Also those that had another one. */
		for (legacy_u8 slot = 0; slot < NET_MAX_PLAYERS; ++slot) {
			session->host_rules()->set_bot_level(slot, level);
		}
		game.bot_level = level;
		change_game(game, "The bots are now " + wanted);
		return;
	}
	NetPerson person;
	if (find_person(rest(words, 2U), &person)) {
		if (person.bot) {
			session->host_rules()->set_bot_level(static_cast<legacy_u8>(person.number - 1U),
												 level);
			session->announce(person.name + " is now " + wanted + ".");
		} else {
			say(person.name + " is not a bot.");
		}
	}
}

void NetCommands::cars(const Words &words)
{
	std::string wanted = net_uppercase(rest(words));
	for (legacy_u8 rule = 0; rule < NET_CARS_RULE_COUNT; ++rule) {
		if (wanted == net_cars_word(rule)) {
			NET_STUNTS_GAME game = session->view().game;
			game.cars = rule;
			change_game(game, std::string("Cars: ") + net_cars_name(rule));
			return;
		}
	}
	say("CARS needs ANY, RACE, SPORT, RALLY or one of these cars:");
	std::string line;
	for (legacy_u8 rule = 1U + NET_CARS_CLASS_COUNT; rule < NET_CARS_RULE_COUNT; ++rule) {
		line += std::string(net_cars_word(rule)) + " ";
	}
	say(line);
}

void NetCommands::mode_vote(const Words &words)
{
	bool on;
	if (read_switch(words, &on)) {
		NET_STUNTS_GAME game = session->view().game;
		game.mode_vote = on ? 1U : 0U;
		change_game(game, on ? "The players vote for the mode" : "The host chooses the mode");
	}
}

void NetCommands::start(const Words &)
{
	legacy_u8 phase = session->view().phase;
	if (phase == NET_PHASE_WAITING) {
		say("There must be two players, or bots.");
	} else if (phase == NET_PHASE_RACING) {
		say("The race has already started.");
	} else {
		session->host_rules()->hurry();
	}
}

void NetCommands::end_race(const Words &)
{
	if (session->host_rules()->end_race()) {
		session->announce("The host ended the race.");
	} else {
		say("There is no race now.");
	}
}

void NetCommands::votes(const Words &words)
{
	bool on;
	if (read_switch(words, &on)) {
		votes_allowed = on;
		session->announce(on ? "Players can vote. Write !help" : "Players can no longer vote.");
	}
}

void NetCommands::max_ping(const Words &words)
{
	legacy_u32 number;
	if (words.size() == 2U && (words[1] == "0" || net_uppercase(words[1]) == "OFF")) {
		session->set_max_ping(0);
		say("Any connection can enter.");
	} else if (read_number(words, MIN_PING_LIMIT, MAX_PING_LIMIT, &number)) {
		session->set_max_ping(number);
		say("Connections slower than " + number_text(number) + " ms must leave after 10 s.");
	}
}

void NetCommands::max_players(const Words &words)
{
	legacy_u32 number;
	if (read_number(words, NET_STUNTS_MIN_PLAYERS, NET_MAX_PLAYERS, &number)) {
		session->set_max_players(static_cast<legacy_u8>(number));
		say("Players: up to " + number_text(number) + ", with the bots. Nobody has to leave.");
	}
}

void NetCommands::max_spectators(const Words &words)
{
	legacy_u32 number;
	if (read_number(words, 0, NET_MAX_SPECTATORS, &number)) {
		session->set_max_spectators(static_cast<legacy_u8>(number));
		say("Spectators: up to " + number_text(number) + ".");
	}
}

void NetCommands::password(const Words &words)
{
	std::string text = net_clean_text(rest(words));
	bool off = text.empty() || net_uppercase(text) == "OFF";
	session->set_password(off ? "" : text);
	say(off ? "Everybody can enter." : "Only those who know the password can enter.");
}

void NetCommands::room(const Words &words)
{
	std::string name = rest(words);
	if (name.empty()) {
		say("ROOM needs a name.");
		return;
	}
	session->set_room_name(name);
	say("The room is now \"" + session->room() + "\".");
}

void NetCommands::list(const Words &words)
{
	bool on;
	if (read_switch(words, &on)) {
		in_list = on;
		say(on ? "The public list shows this room." : "The public list does not show this room.");
	}
}

void NetCommands::upnp(const Words &words)
{
	bool on;
	if (read_switch(words, &on)) {
		open_port = on;
		say(on ? "The router will open the port of the room, if it can."
			   : "The router is not asked to open the port.");
	}
}

void NetCommands::show(const Words &)
{
	ask(NET_STUNTS_REQUEST_SHOW);
}

void NetCommands::hide(const Words &)
{
	ask(NET_STUNTS_REQUEST_HIDE);
}

void NetCommands::sound(const Words &words)
{
	bool on;
	if (read_switch(words, &on)) {
		ask(on ? NET_STUNTS_REQUEST_SOUND_ON : NET_STUNTS_REQUEST_SOUND_OFF);
	}
}

void NetCommands::camera(const Words &words)
{
	std::string who = rest(words);
	NetPerson person;
	if (who.empty() || net_uppercase(who) == "AUTO") {
		ask(NET_STUNTS_REQUEST_CAMERA_AUTO);
	} else if (find_person(who, &person)) {
		if (person.spectator) {
			say(person.name + " only watches.");
		} else {
			ask(NET_STUNTS_REQUEST_CAMERA_PLAYER, static_cast<legacy_u8>(person.number - 1U));
		}
	}
}

void NetCommands::updates(const Words &words)
{
	bool on;
	if (read_switch(words, &on)) {
		NetSettings settings = net_settings_load();
		settings.updates = on;
		net_settings_save(settings);
		net_update_set_enabled(on);
		say("Automatic updates are " + switch_text(on) + ".");
	}
}

void NetCommands::config(const Words &words)
{
	if (net_uppercase(rest(words)) != "RELOAD" || config_path.empty()) {
		say(config_path.empty() ? "Only a dedicated server has an options file."
								: "Write CONFIG RELOAD.");
		return;
	}
	std::vector<std::string> lines = run_file(config_path);
	lines.push_back("Read " + config_path + " again.");
	answer = lines;
}

void NetCommands::quit(const Words &)
{
	ask(NET_STUNTS_REQUEST_QUIT);
}
