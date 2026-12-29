#ifndef STUNTS_NET_ROOMS_H
#define STUNTS_NET_ROOMS_H

#include "../restunts/c/legacy.h"
#include <enet/enet.h>
#include <stddef.h>
#include <string>
#include <vector>

/* Messages about rooms, between the game and the master server. They are single
 * datagrams, outside the connections of ENet:
 *
 * - A host sends a heartbeat to the master server from the port of its room. The
 *   first answer has a token, which the host must repeat. This way nobody can
 *   announce a room in the name of another address.
 * - The list of rooms asks the master server, and then each room.
 *
 * Questions are padded so that no answer is longer than its question, which
 * makes them useless to flood somebody else. */

static const legacy_u16 NET_MASTER_PORT = 27200U;
static const legacy_u32 NET_HEARTBEAT_MS = 10000U;
/* The master server forgets the rooms that say nothing for this long. */
static const legacy_u32 NET_ROOM_TIMEOUT_MS = 35000U;
static const size_t NET_ROOMS_PACKET_SIZE = 1200U;
static const size_t NET_ROOM_PING_SIZE = 200U;

enum NetRoomsPacketType {
	/* Host to master: token and room. */
	NET_MASTER_HEARTBEAT = 1,
	/* Master to host: token, and whether the room is in the list. */
	NET_MASTER_ACK = 2,
	/* Host to master: token. */
	NET_MASTER_GOODBYE = 3,
	/* List to master: number to recognize the answer, and first room. */
	NET_MASTER_QUERY = 4,
	/* Master to list: that number, rooms in all, first one, and the rooms. */
	NET_SERVER_LIST = 5,
	/* List to host, and its answer with the room. */
	NET_ROOM_PING = 6,
	NET_ROOM_PONG = 7,
};

enum NetRoomSource {
	NET_SOURCE_GAME = 0,
	NET_SOURCE_DEDICATED = 1,
	NET_SOURCE_NUKEMNET = 2,
};

/* What the list shows of a room. */
struct NetRoomInfo {
	/* The version of the protocol between players. */
	legacy_u16 version;
	legacy_u8 mode;
	legacy_u8 source;
	legacy_u8 players;
	legacy_u8 bots;
	legacy_u8 max_players;
	legacy_u8 spectators;
	/* A race is in progress. */
	bool playing;
	bool has_password;
	std::string name;
	/* The track of the race, or an empty text. */
	std::string track;

	NetRoomInfo()
		: version(0), mode(0), source(NET_SOURCE_GAME), players(0), bots(0), max_players(0),
		  spectators(0), playing(false), has_password(false)
	{
	}
};

/* One datagram, to write it or to read it in the same order. */
class NetRoomsPacket
{
	public:
	/* Start one to send. */
	explicit NetRoomsPacket(NetRoomsPacketType type);
	/* Read a received one. */
	NetRoomsPacket(const legacy_u8 *data, size_t size);

	/* Zero if it is not one of ours. */
	legacy_u8 type() const
	{
		return packet_type;
	}
	size_t size() const
	{
		return bytes.size();
	}
	/* False after reading something that was not there. */
	bool ok() const
	{
		return valid;
	}
	void put(legacy_u32 value, size_t width);
	void put_text(const std::string &text);
	void put_info(const NetRoomInfo &info);
	/* Fill up with zeros. */
	void pad(size_t size);
	legacy_u32 get(size_t width);
	std::string get_text();
	NetRoomInfo get_info();
	void send(ENetSocket socket, const ENetAddress &address) const;

	private:
	std::vector<legacy_u8> bytes;
	size_t position;
	legacy_u8 packet_type;
	bool valid;
};

/* Look for the number of a computer without waiting for the answer. */
class NetResolver
{
	public:
	NetResolver();
	~NetResolver();
	/* A name or a number, with a port after a colon if it is not the usual one. */
	void start(const std::string &address);
	/* Returns true once it is known. */
	bool ready(ENetAddress *address) const;
	/* It has no answer, and will not have it. */
	bool failed() const;

	private:
	struct Search;
	Search *search;

	NetResolver(const NetResolver &);
	NetResolver &operator=(const NetResolver &);
	void forget();
};

/* A number that others cannot guess. */
legacy_u32 net_random_number();

#endif
