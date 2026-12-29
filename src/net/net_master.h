#ifndef STUNTS_NET_MASTER_H
#define STUNTS_NET_MASTER_H

#include "net_rooms.h"
#include <vector>

/* The master server: it knows the open rooms, and takes no part in the games. */
class NetMaster
{
	public:
	NetMaster();
	~NetMaster();

	bool open(legacy_u16 port);
	/* Wait for messages up to this long, and answer them. */
	void update(legacy_u32 wait_ms);
	size_t room_count() const
	{
		return rooms.size();
	}
	/* The rooms that opened or closed since the last call. */
	std::vector<std::string> take_log();

	private:
	struct Room {
		ENetAddress address;
		legacy_u32 heard_at;
		NetRoomInfo info;
	};
	ENetSocket socket;
	std::vector<Room> rooms;
	std::vector<std::string> log;
	legacy_u32 secret[2];

	legacy_u32 token_of(const ENetAddress &address) const;
	size_t find(const ENetAddress &address) const;
	bool add(const ENetAddress &from, const NetRoomInfo &info);
	void remove(size_t index, const legacy_char *what);
	void write(const legacy_char *what, const Room &room);
	void receive(const ENetAddress &from, NetRoomsPacket *packet);
	void send_list(const ENetAddress &to, legacy_u32 nonce, size_t first);
};

#endif
