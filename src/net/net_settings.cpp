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
const legacy_char TEST_CARS[] = "test-cars";
const legacy_char ENABLED[] = "1";
const legacy_char DISABLED[] = "0";

} // namespace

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
		} else if (key == TEST_CARS) {
			settings.test_drivers = value == ENABLED;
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
		 << TEST_CARS << '=' << (settings.test_drivers ? ENABLED : DISABLED) << '\n';
}
