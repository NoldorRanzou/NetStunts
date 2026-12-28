#ifndef STUNTS_NET_PROTOCOL_H
#define STUNTS_NET_PROTOCOL_H

#include "../restunts/c/legacy.h"
#include <stddef.h>
#include <string>
#include <vector>

/* Every number travels as little-endian bytes of a fixed width, and every text
 * as a length byte plus printable ASCII. No structure is copied as it sits in
 * memory, so different platforms understand each other. Raise the version
 * whenever a message changes. */
static const legacy_u32 NET_PROTOCOL_MAGIC = 0x4C4E5453UL; /* "STNL" */
static const legacy_u16 NET_PROTOCOL_VERSION = 1U;

static const legacy_u8 NET_CHANNEL_RACE = 0U;
static const legacy_u8 NET_CHANNEL_LOBBY = 1U;
static const legacy_u8 NET_CHANNEL_COUNT = 2U;

static const legacy_u8 NET_MAX_PLAYERS = 8U;
static const legacy_u8 NET_HOST_SLOT = 0U;
static const size_t NET_MAX_TEXT_LENGTH = 24U;

enum NetMessageType {
	NET_MESSAGE_HELLO = 1,
	NET_MESSAGE_WELCOME = 2,
	NET_MESSAGE_REFUSED = 3,
	NET_MESSAGE_PLAYER_JOINED = 4,
	NET_MESSAGE_PLAYER_LEFT = 5,
};

enum NetRefusal {
	NET_REFUSAL_VERSION = 1,
	NET_REFUSAL_FULL = 2,
};

struct NetPlayer {
	legacy_u8 slot;
	std::string name;
};

/* One structure for all lobby messages; each type uses the fields it needs. */
struct NetMessage {
	legacy_u8 type;
	legacy_u16 version;
	legacy_u8 slot;
	legacy_u8 refusal;
	std::string text;
	std::vector<NetPlayer> players;

	NetMessage() : type(0), version(NET_PROTOCOL_VERSION), slot(0), refusal(0)
	{
	}
};

typedef std::vector<legacy_u8> NetBytes;

NetBytes net_message_encode(const NetMessage &message);
/* Accept only complete, well-formed messages with nothing left over. A HELLO
 * from another version decodes with just its version, to allow a clear reply. */
bool net_message_decode(const legacy_u8 *data, size_t size, NetMessage *message);

/* Keep printable ASCII, replace the rest, trim spaces and limit the length. */
std::string net_clean_text(const std::string &text);

#endif
