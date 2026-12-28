#include "net_options.h"
#include "net_protocol.h"
#include <string.h>

namespace
{

const legacy_char DEFAULT_PLAYER_NAME[] = "Player";
const legacy_char DEFAULT_ROOM_NAME[] = "Stunts Online";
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

bool apply_option(const std::string &option, const std::string &value, NetOptions *options,
				  std::string *error)
{
	if (option == "-host" || option == "-connect") {
		if (options->mode != NET_MODE_OFFLINE) {
			*error = "Use only one -host or -connect option.";
			return false;
		}
		if (option == "-host") {
			options->mode = NET_MODE_HOST;
			if (!net_options_set_port(value, options)) {
				*error = "-host needs a port from 1 to 65535, for example: -host 27001";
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
	std::string text = net_clean_text(value);
	if (text.empty()) {
		*error = option + " needs a text with letters or numbers.";
		return false;
	}
	if (option == "-name") {
		options->name = text;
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
		if (option == "-dedicated" || option == "-track") {
			*error = option + " is not available in this version yet.";
			return false;
		}
		if (option != "-host" && option != "-connect" && option != "-name" && option != "-room") {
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
	if (options->mode != NET_MODE_HOST && !options->room.empty()) {
		*error = "-room names a room that you create, so it needs -host.";
		return false;
	}
	net_options_complete(options);
	return true;
}
