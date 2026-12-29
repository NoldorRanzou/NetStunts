#include "net_bans.h"
#include "net_protocol.h"
#include <stdlib.h>
#include <fstream>
#include <sstream>

namespace
{

const size_t ADDRESS_NUMBERS = 4U;
const size_t NUMBER_DIGITS = 3U;
const legacy_u32 DECIMAL_BASE = 10U;

} // namespace

bool net_address_valid(const std::string &text)
{
	std::istringstream stream(text + ".");
	std::string part;
	size_t count = 0;
	while (std::getline(stream, part, '.')) {
		if (part.empty() || part.size() > NUMBER_DIGITS ||
			part.find_first_not_of("0123456789") != std::string::npos ||
			strtoul(part.c_str(), NULL, DECIMAL_BASE) > LEGACY_U8_MAX) {
			return false;
		}
		++count;
	}
	return count == ADDRESS_NUMBERS;
}

void NetBans::load(const std::string &file_path)
{
	path = file_path;
	bans.clear();
	std::ifstream file(path.c_str());
	std::string line;
	while (std::getline(file, line)) {
		std::istringstream words(line);
		NetBan ban;
		std::string name;
		words >> ban.address;
		std::getline(words, name);
		ban.name = net_clean_text(name);
		if (net_address_valid(ban.address) && !contains(ban.address)) {
			bans.push_back(ban);
		}
	}
}

void NetBans::save() const
{
	if (path.empty()) {
		return;
	}
	std::ofstream file(path.c_str());
	for (size_t index = 0; index < bans.size(); ++index) {
		file << bans[index].address << ' ' << bans[index].name << '\n';
	}
}

bool NetBans::add(const std::string &address, const std::string &name)
{
	if (contains(address)) {
		return false;
	}
	NetBan ban;
	ban.address = address;
	ban.name = name;
	bans.push_back(ban);
	save();
	return true;
}

std::string NetBans::remove(const std::string &which)
{
	for (size_t index = 0; index < bans.size(); ++index) {
		std::ostringstream number;
		number << index + 1U;
		if (which == bans[index].address || which == number.str()) {
			std::string address = bans[index].address;
			bans.erase(bans.begin() + static_cast<std::vector<NetBan>::difference_type>(index));
			kicks.erase(address);
			save();
			return address;
		}
	}
	return std::string();
}

bool NetBans::contains(const std::string &address) const
{
	for (size_t index = 0; index < bans.size(); ++index) {
		if (bans[index].address == address) {
			return true;
		}
	}
	return false;
}

void NetBans::kick(const std::string &address, legacy_u32 now)
{
	kicks[address] = now;
}

bool NetBans::kicked(const std::string &address, legacy_u32 now) const
{
	std::map<std::string, legacy_u32>::const_iterator found = kicks.find(address);
	return found != kicks.end() && now - found->second < NET_KICK_MS;
}
