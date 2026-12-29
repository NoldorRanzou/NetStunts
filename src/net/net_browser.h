#ifndef STUNTS_NET_BROWSER_H
#define STUNTS_NET_BROWSER_H

#include "net_rooms.h"
#include <vector>

struct NetFoundRoom {
	ENetAddress address;
	NetRoomInfo info;
	/* In milliseconds, once the room itself answers. */
	bool answered;
	legacy_u32 ping;
	legacy_u32 asked_at;
	legacy_u32 nonce;
	legacy_u32 attempts;
	/* The last list of the master server has it. */
	bool listed;
};

/* The public list of rooms. */
class NetBrowser
{
	public:
	NetBrowser();
	~NetBrowser();

	/* Ask the master server now, and again from time to time. */
	void open(const std::string &master);
	void close();
	bool is_open() const
	{
		return socket != ENET_SOCKET_NULL;
	}
	void refresh();
	void update(legacy_u32 now);
	/* Those that answer first, by their players and their ping. */
	const std::vector<NetFoundRoom> &rooms() const
	{
		return found;
	}
	/* What happens with the master server, for the player. */
	std::string status() const;

	private:
	enum State { STATE_SEARCHING, STATE_ASKING, STATE_ANSWERED, STATE_SILENT };

	ENetSocket socket;
	NetResolver resolver;
	ENetAddress master;
	std::string master_name;
	State state;
	legacy_u32 nonce;
	legacy_u32 asked_at;
	legacy_u32 attempts;
	std::vector<NetFoundRoom> found;

	void ask_master(size_t first, legacy_u32 now);
	void ask_rooms(legacy_u32 now);
	void receive(legacy_u32 now);
	void read_list(NetRoomsPacket *packet, legacy_u32 now);
	void read_pong(NetRoomsPacket *packet, const ENetAddress &from, legacy_u32 now);
	void sort();
};

/* Four numbers and the port. */
std::string net_address_text(const ENetAddress &address);

#endif
