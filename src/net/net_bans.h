#ifndef STUNTS_NET_BANS_H
#define STUNTS_NET_BANS_H

#include "../restunts/c/legacy.h"
#include <map>
#include <string>
#include <vector>

/* Somebody who was kicked cannot return during this time. */
static const legacy_u32 NET_KICK_MS = 5U * 60U * 1000U;

struct NetBan {
	std::string address;
	/* The name that this player had. It does not have to be the same later. */
	std::string name;
};

/* The addresses that cannot enter the rooms of this computer. A text file keeps
 * them, one in each line, so it can also be edited by hand. */
class NetBans
{
	public:
	void load(const std::string &file_path);
	/* Returns false if that address was already there. */
	bool add(const std::string &address, const std::string &name);
	/* The address, or the number of the ban in the list, counted from one.
	 * Returns the address, or an empty text if there is no such ban. */
	std::string remove(const std::string &which);
	bool contains(const std::string &address) const;
	const std::vector<NetBan> &list() const
	{
		return bans;
	}
	/* Kicks are forgotten after a while, and when the program closes. */
	void kick(const std::string &address, legacy_u32 now);
	bool kicked(const std::string &address, legacy_u32 now) const;

	private:
	std::string path;
	std::vector<NetBan> bans;
	std::map<std::string, legacy_u32> kicks;

	void save() const;
};

/* Four numbers up to 255, separated by dots. */
bool net_address_valid(const std::string &text);

#endif
