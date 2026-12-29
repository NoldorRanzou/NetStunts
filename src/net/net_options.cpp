#include "net_options.h"
#include "net_protocol.h"
#include <string.h>

namespace
{

const legacy_char DEFAULT_PLAYER_NAME[] = "Player";
const legacy_char DEFAULT_ROOM_NAME[] = "NetStunts";
const legacy_u32 DECIMAL_BASE = 10U;

bool parse_port(const std::string &text, legacy_u16 *port)
{
	if (text.empty()) {
		return false;
	}
	legacy_u32 value = 0;
	for (size_t index = 0; index < text.size(); ++index) {
		if (text[index] < '0' || text[index] > '9') {
			return false;
		}
		value = value * DECIMAL_BASE + static_cast<legacy_u32>(text[index] - '0');
		if (value > NET_PORT_MAX) {
			return false;
		}
	}
	if (value < NET_PORT_MIN) {
		return false;
	}
	*port = static_cast<legacy_u16>(value);
	return true;
}

/* Without the folder. */
std::string file_name(const std::string &path)
{
	size_t separator = path.find_last_of("/\\");
	return separator == std::string::npos ? path : path.substr(separator + 1U);
}

bool is_online_option(const std::string &option)
{
	static const legacy_char *const options[] = {"-host",  "-dedicated", "-connect", "-name",
												 "-room",  "-track",	 "-password", "-video",
												 "-audio", "-command"};
	for (size_t index = 0; index < sizeof(options) / sizeof(options[0]); ++index) {
		if (option == options[index]) {
			return true;
		}
	}
	return false;
}

bool apply_option(const std::string &option, const std::string &value, NetOptions *options,
				  std::string *error)
{
	if (option == "-host" || option == "-dedicated" || option == "-connect") {
		/* A dedicated server can also say that it is a host, in the same port. */
		NetMode wanted = option == "-connect" ? NET_MODE_CLIENT : NET_MODE_HOST;
		if (options->mode != NET_MODE_OFFLINE &&
			(options->mode != wanted || option == "-connect")) {
			*error = "Use only one -host, -dedicated or -connect option.";
			return false;
		}
		if (option != "-connect") {
			legacy_u16 other_port = options->mode == NET_MODE_HOST ? options->port : 0;
			options->mode = NET_MODE_HOST;
			options->dedicated = options->dedicated || option == "-dedicated";
			if (!net_options_set_port(value, options)) {
				*error =
					option + " needs a port from 1 to 65535, for example: " + option + " 27001";
				return false;
			}
			if (other_port != 0 && other_port != options->port) {
				*error = "The ports of -host and -dedicated must be the same.";
				return false;
			}
			return true;
		}
		options->mode = NET_MODE_CLIENT;
		if (!net_options_set_address(value, options)) {
			*error = "-connect needs an address and a port, for example: "
					 "-connect 192.168.1.10:27001";
			return false;
		}
		return true;
	}
	if (option == "-video" || option == "-audio") {
		if (value != "0" && value != "1") {
			*error = option + " needs 0 or 1 after it.";
			return false;
		}
		(option == "-video" ? options->video : options->audio) = value == "1";
		return true;
	}
	if (option == "-command") {
		options->commands.push_back(value);
		return true;
	}
	if (option == "-track") {
		options->track = file_name(value);
		return true;
	}
	std::string text = net_clean_text(value);
	if (text.empty()) {
		*error = option + " needs a text with letters or numbers.";
		return false;
	}
	if (option == "-name") {
		options->name = text;
	} else if (option == "-password") {
		options->password = text;
	} else {
		options->room = text;
	}
	return true;
}

} // namespace

bool net_options_set_port(const std::string &text, NetOptions *options)
{
	return parse_port(text, &options->port);
}

bool net_options_set_address(const std::string &text, NetOptions *options)
{
	size_t separator = text.rfind(':');
	if (separator == std::string::npos || separator == 0) {
		return false;
	}
	options->address = text.substr(0, separator);
	return options->address.find(':') == std::string::npos &&
		   parse_port(text.substr(separator + 1), &options->port);
}

void net_options_complete(NetOptions *options)
{
	options->name = net_clean_text(options->name);
	options->room = net_clean_text(options->room);
	if (options->name.empty()) {
		options->name = DEFAULT_PLAYER_NAME;
	}
	if (options->room.empty()) {
		options->room = DEFAULT_ROOM_NAME;
	}
}

bool net_options_parse(legacy_int *argc, legacy_char **argv, NetOptions *options,
					   std::string *error)
{
	legacy_int kept = 1;
	for (legacy_int index = 1; index < *argc; ++index) {
		std::string option = argv[index];
		if (option == "-spectate") {
			options->spectate = true;
			continue;
		}
		if (option == "-nukemnet") {
			options->nukemnet = true;
			continue;
		}
		if (!is_online_option(option)) {
			argv[kept++] = argv[index];
			continue;
		}
		if (index + 1 >= *argc) {
			*error = option + " needs a value after it.";
			return false;
		}
		if (!apply_option(option, argv[++index], options, error)) {
			return false;
		}
	}
	if (kept < *argc) {
		argv[kept] = NULL;
		*argc = kept;
	}
	if (options->mode == NET_MODE_OFFLINE && options->dedicated) {
		options->mode = NET_MODE_HOST;
		options->port = NET_DEFAULT_PORT;
	}
	if (options->mode != NET_MODE_HOST &&
		(!options->room.empty() || !options->track.empty() || !options->commands.empty())) {
		*error = "-room, -track and -command are for a room that you create, so they need -host.";
		return false;
	}
	/* NukemNet shows that option to everybody. */
	if (options->mode == NET_MODE_HOST && options->spectate && !options->nukemnet) {
		*error = "-spectate is to watch the room of somebody else, so it needs -connect.";
		return false;
	}
	net_options_complete(options);
	return true;
}
