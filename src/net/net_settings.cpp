#include "net_settings.h"
#include "net_options.h"
#include "net_protocol.h"
#include <fstream>
#include <sstream>

namespace
{

const legacy_char SETTINGS_FILE[] = "online.cfg";
const legacy_char NAME[] = "name";
const legacy_char ROOM[] = "room";
const legacy_char PORT[] = "port";
const legacy_char ADDRESS[] = "address";
const legacy_char MASTER[] = "master";
const legacy_char LISTED[] = "public";
const legacy_char OPEN_PORT[] = "upnp";
const legacy_char UPDATES[] = "updates";
const legacy_char SHOW_NAMES[] = "names";
const legacy_char SHOW_MAP[] = "map";
const legacy_char RECORD[] = "record";
const legacy_char MAX_PLAYERS[] = "maxplayers";
const legacy_char TABLE_KEY[] = "tablekey";
const legacy_char TABLE_BUTTON[] = "tablebutton";
const legacy_char USUAL_TABLE_KEY[] = "Tab";
/* Left of the directions, which has no other use in a room. */
const legacy_char USUAL_TABLE_BUTTON[] = "dpleft";
const legacy_char USUAL_MASTER[] = "bdbros.ddns.net";
const legacy_char OFF[] = "0";
const legacy_u8 USUAL_LAPS = 3U;
const legacy_u8 USUAL_MINUTES = 5U;

/* The numbers of the game, with the values that each one can have. */
struct GameNumber {
	const legacy_char *key;
	legacy_u8 NET_STUNTS_GAME::*field;
	legacy_u32 least;
	legacy_u32 most;
};
const GameNumber GAME_NUMBERS[] = {
	{"mode", &NET_STUNTS_GAME::mode, 0, NET_STUNTS_MODE_COUNT - 1U},
	{"collisions", &NET_STUNTS_GAME::collisions, 0, 1U},
	{"laps", &NET_STUNTS_GAME::laps, 1U, NET_STUNTS_MAX_LAPS},
	{"minutes", &NET_STUNTS_GAME::minutes, 1U, NET_STUNTS_MAX_MINUTES},
	{"bots", &NET_STUNTS_GAME::bots, 0, NET_STUNTS_MAX_BOTS},
	{"hostpicks", &NET_STUNTS_GAME::host_picks, 0, 1U},
	{"botlevel", &NET_STUNTS_GAME::bot_level, 0, NET_STUNTS_LEVEL_COUNT - 1U},
	{"cars", &NET_STUNTS_GAME::cars, 0, NET_CARS_RULE_COUNT - 1U},
	{"modevote", &NET_STUNTS_GAME::mode_vote, 0, 1U},
};
const size_t GAME_NUMBER_COUNT = sizeof(GAME_NUMBERS) / sizeof(GAME_NUMBERS[0]);

/* Anything else leaves the number as it was. */
void read_number(const std::string &value, legacy_u32 least, legacy_u32 most, legacy_u8 *number)
{
	legacy_u32 parsed;
	if (std::istringstream(value) >> parsed && parsed >= least && parsed <= most) {
		*number = static_cast<legacy_u8>(parsed);
	}
}

void read_game_number(const std::string &key, const std::string &value, NET_STUNTS_GAME *game)
{
	for (size_t index = 0; index < GAME_NUMBER_COUNT; ++index) {
		const GameNumber &number = GAME_NUMBERS[index];
		if (key == number.key) {
			read_number(value, number.least, number.most, &(game->*number.field));
		}
	}
}

} // namespace

NetSettings::NetSettings()
	: game(), max_players(NET_MAX_PLAYERS), master(USUAL_MASTER), listed(true), open_port(true),
	  updates(true), names(true), map(true), table_key(USUAL_TABLE_KEY),
	  table_button(USUAL_TABLE_BUTTON), record(true)
{
	game.mode = NET_STUNTS_CLASSIC;
	game.collisions = 1U;
	game.laps = USUAL_LAPS;
	game.minutes = USUAL_MINUTES;
	game.bot_level = NET_STUNTS_MEDIUM;
}

NetSettings net_settings_load()
{
	NetSettings settings;
	std::ostringstream port;
	port << NET_DEFAULT_PORT;
	settings.port = port.str();
	std::ifstream file(SETTINGS_FILE);
	std::string line;
	while (std::getline(file, line)) {
		size_t separator = line.find('=');
		if (separator == std::string::npos) {
			continue;
		}
		std::string key = line.substr(0, separator);
		std::string value = net_clean_text(line.substr(separator + 1U));
		if (key == NAME) {
			settings.name = value;
		} else if (key == ROOM) {
			settings.room = value;
		} else if (key == PORT) {
			settings.port = value.substr(0, NET_SETTINGS_PORT_LENGTH);
		} else if (key == ADDRESS) {
			/* Longer than the texts that travel. */
			settings.address = line.substr(separator + 1U, NET_SETTINGS_ADDRESS_LENGTH);
		} else if (key == MASTER) {
			settings.master = line.substr(separator + 1U, NET_SETTINGS_ADDRESS_LENGTH);
		} else if (key == LISTED) {
			settings.listed = value != OFF;
		} else if (key == OPEN_PORT) {
			settings.open_port = value != OFF;
		} else if (key == UPDATES) {
			settings.updates = value != OFF;
		} else if (key == SHOW_NAMES) {
			settings.names = value != OFF;
		} else if (key == SHOW_MAP) {
			settings.map = value != OFF;
		} else if (key == TABLE_KEY) {
			settings.table_key = value;
		} else if (key == TABLE_BUTTON) {
			settings.table_button = value;
		} else if (key == RECORD) {
			settings.record = value != OFF;
		} else if (key == MAX_PLAYERS) {
			read_number(value, NET_STUNTS_MIN_PLAYERS, NET_MAX_PLAYERS, &settings.max_players);
		} else {
			read_game_number(key, value, &settings.game);
		}
	}
	return settings;
}

void net_settings_save(const NetSettings &settings)
{
	std::ofstream file(SETTINGS_FILE);
	file << NAME << '=' << settings.name << '\n'
		 << ROOM << '=' << settings.room << '\n'
		 << PORT << '=' << settings.port << '\n'
		 << ADDRESS << '=' << settings.address << '\n'
		 << MASTER << '=' << settings.master << '\n'
		 << LISTED << '=' << settings.listed << '\n'
		 << OPEN_PORT << '=' << settings.open_port << '\n'
		 << UPDATES << '=' << settings.updates << '\n'
		 << SHOW_NAMES << '=' << settings.names << '\n'
		 << SHOW_MAP << '=' << settings.map << '\n'
		 << TABLE_KEY << '=' << settings.table_key << '\n'
		 << TABLE_BUTTON << '=' << settings.table_button << '\n'
		 << RECORD << '=' << settings.record << '\n'
		 << MAX_PLAYERS << '=' << static_cast<legacy_u32>(settings.max_players) << '\n';
	for (size_t index = 0; index < GAME_NUMBER_COUNT; ++index) {
		legacy_u32 value = settings.game.*GAME_NUMBERS[index].field;
		file << GAME_NUMBERS[index].key << '=' << value << '\n';
	}
}
