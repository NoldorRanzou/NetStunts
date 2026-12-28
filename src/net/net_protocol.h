#ifndef STUNTS_NET_PROTOCOL_H
#define STUNTS_NET_PROTOCOL_H

#include "../restunts/c/legacy.h"
#include "net_files.h"
#include <stddef.h>
#include <string>
#include <vector>

/* Every number travels as little-endian bytes of a fixed width, and every text
 * as a length byte plus printable ASCII. No structure is copied as it sits in
 * memory, so different platforms understand each other. Raise the version
 * whenever a message changes. */
static const legacy_u32 NET_PROTOCOL_MAGIC = 0x4C4E5453UL; /* "STNL" */
static const legacy_u16 NET_PROTOCOL_VERSION = 3U;

static const legacy_u8 NET_CHANNEL_RACE = 0U;
static const legacy_u8 NET_CHANNEL_LOBBY = 1U;
static const legacy_u8 NET_CHANNEL_COUNT = 2U;

static const legacy_u8 NET_MAX_PLAYERS = 8U;
static const legacy_u8 NET_HOST_SLOT = 0U;
static const size_t NET_MAX_TEXT_LENGTH = 24U;

static const size_t NET_PROPOSAL_COUNT = 3U;
/* Votes below the number of proposals choose one of them. */
static const legacy_u8 NET_VOTE_RANDOM = 3U;
static const legacy_u8 NET_VOTE_NONE = 255U;
static const legacy_u8 NET_NO_SLOT = 255U;
static const size_t NET_MAX_CAR_FILES = 8U;
static const size_t NET_FILE_BLOCK_SIZE = 2048U;

enum NetMessageType {
	NET_MESSAGE_HELLO = 1,
	NET_MESSAGE_WELCOME = 2,
	NET_MESSAGE_REFUSED = 3,
	/* Host to clients: the whole room, whenever something changes. */
	NET_MESSAGE_ROOM = 4,
	/* Client to host: car and vote. */
	NET_MESSAGE_CHOICE = 5,
	/* Host to clients: get these files and prepare this race. */
	NET_MESSAGE_LOAD = 6,
	/* Client to host. */
	NET_MESSAGE_READY = 7,
	NET_MESSAGE_RESULT = 8,
	/* Both directions. */
	NET_MESSAGE_FILE_REQUEST = 9,
	NET_MESSAGE_FILE_BLOCK = 10,
};

enum NetRefusal {
	NET_REFUSAL_VERSION = 1,
	NET_REFUSAL_FULL = 2,
};

enum NetPhase {
	NET_PHASE_WAITING = 0,
	NET_PHASE_VOTING = 1,
	NET_PHASE_DRAW = 2,
	NET_PHASE_LOADING = 3,
	NET_PHASE_RACING = 4,
	NET_PHASE_RESULTS = 5,
	NET_PHASE_COUNT = 6,
};

enum NetOutcome {
	NET_OUTCOME_NONE = 0,
	NET_OUTCOME_FINISHED = 1,
	NET_OUTCOME_OUT = 2,
	NET_OUTCOME_COUNT = 3,
};

struct NetCarChoice {
	/* Empty until the player chooses. */
	std::string id;
	legacy_u8 material;
	legacy_u8 transmission;

	NetCarChoice() : material(0), transmission(0)
	{
	}
};

struct NetPlayer {
	legacy_u8 slot;
	std::string name;
	NetCarChoice car;
	legacy_u8 vote;
	/* False for somebody who entered during a race and waits for the next. */
	bool racing;
	bool ready;
	legacy_u8 outcome;
	/* Finish time with penalties, in simulation frames. */
	legacy_u32 time;
	legacy_u16 points;

	NetPlayer()
		: slot(0), vote(NET_VOTE_NONE), racing(false), ready(false), outcome(NET_OUTCOME_NONE),
		  time(0), points(0)
	{
	}
};

struct NetRoom {
	legacy_u8 phase;
	/* Zero when the phase has no time limit. */
	legacy_u16 seconds_left;
	legacy_u16 race_id;
	std::vector<std::string> proposals;
	/* From the draw on: the track, and the player whose vote was drawn. */
	legacy_u8 winner;
	legacy_u8 winner_slot;
	/* In slot order. */
	std::vector<NetPlayer> players;

	NetRoom()
		: phase(NET_PHASE_WAITING), seconds_left(0), race_id(0), winner(NET_VOTE_NONE),
		  winner_slot(NET_NO_SLOT)
	{
	}
	const NetPlayer *player(legacy_u8 slot) const;
	NetPlayer *player(legacy_u8 slot);
};

/* A file of an added car, and who drives that car: one bit for each slot. */
struct NetRaceCar {
	NetFileKey file;
	legacy_u8 drivers;

	NetRaceCar() : drivers(0)
	{
	}
	bool driven_by(legacy_u8 slot) const
	{
		return (drivers >> slot & 1U) != 0;
	}
};

/* Everything that must be equal in all computers of a race. */
struct NetRace {
	legacy_u16 id;
	legacy_u16 rules;
	legacy_u8 frame_rate;
	/* The slot that starts first. The others follow it in order. */
	legacy_u8 first_slot;
	NetFileKey track;
	std::vector<NetRaceCar> cars;

	NetRace() : id(0), rules(0), frame_rate(0), first_slot(0)
	{
	}
	/* Place at the start, counted from zero. */
	legacy_u8 grid_place(legacy_u8 slot) const
	{
		return static_cast<legacy_u8>((slot + NET_MAX_PLAYERS - first_slot) % NET_MAX_PLAYERS);
	}
};

/* One structure for all lobby messages; each type uses the fields it needs. */
struct NetMessage {
	legacy_u8 type;
	legacy_u16 version;
	legacy_u8 slot;
	legacy_u8 refusal;
	std::string text;
	NetRoom room;
	NetCarChoice car;
	legacy_u8 vote;
	NetRace race;
	std::vector<NetFileKey> files;
	legacy_u8 outcome;
	legacy_u32 time;
	NetFileKey file;
	legacy_u32 offset;
	NetBytes block;

	NetMessage()
		: type(0), version(NET_PROTOCOL_VERSION), slot(0), refusal(0), vote(NET_VOTE_NONE),
		  outcome(NET_OUTCOME_NONE), time(0), offset(0)
	{
	}
};

NetBytes net_message_encode(const NetMessage &message);
/* Accept only complete, well-formed messages with nothing left over. A HELLO
 * from another version decodes with just its version, to allow a clear reply. */
bool net_message_decode(const legacy_u8 *data, size_t size, NetMessage *message);

/* Keep printable ASCII, replace the rest, trim spaces and limit the length. */
std::string net_clean_text(const std::string &text);

#endif
