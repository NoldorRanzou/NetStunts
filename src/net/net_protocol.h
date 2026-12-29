#ifndef STUNTS_NET_PROTOCOL_H
#define STUNTS_NET_PROTOCOL_H

#include "../restunts/c/legacy.h"
#include "net_cars.h"
#include "net_files.h"
#include "net_game.h"
#include "net_pose.h"
#include <stddef.h>
#include <string>
#include <vector>

/* Every number travels as little-endian bytes of a fixed width, and every text
 * as a length byte plus printable ASCII. No structure is copied as it sits in
 * memory, so different platforms understand each other. Raise the version
 * whenever a message changes. */
static const legacy_u32 NET_PROTOCOL_MAGIC = 0x4C4E5453UL; /* "STNL" */
static const legacy_u16 NET_PROTOCOL_VERSION = 7U;

static const legacy_u8 NET_CHANNEL_RACE = 0U;
static const legacy_u8 NET_CHANNEL_LOBBY = 1U;
static const legacy_u8 NET_CHANNEL_COUNT = 2U;

static const legacy_u8 NET_MAX_PLAYERS = 8U;
static const legacy_u8 NET_HOST_SLOT = 0U;
static const size_t NET_MAX_TEXT_LENGTH = 24U;
static const size_t NET_MAX_CHAT_LENGTH = 80U;
static const legacy_u8 NET_MAX_SPECTATORS = 8U;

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
	/* Client to host: the files are here, and later, the car is on the grid. */
	NET_MESSAGE_READY = 7,
	NET_MESSAGE_RESULT = 8,
	/* Both directions. */
	NET_MESSAGE_FILE_REQUEST = 9,
	NET_MESSAGE_FILE_BLOCK = 10,
	/* Client to host, which repeats it to the others: one car, many times each
	 * second. The only message of the race channel, where some get lost. */
	NET_MESSAGE_POSE = 11,
	/* A line for everybody. The host adds who wrote it, or leaves the name empty
	 * when the room itself speaks. */
	NET_MESSAGE_CHAT = 12,
};

enum NetRefusal {
	NET_REFUSAL_VERSION = 1,
	NET_REFUSAL_FULL = 2,
	NET_REFUSAL_BANNED = 3,
	/* Sent also to somebody who is already inside, and must leave. */
	NET_REFUSAL_KICKED = 4,
	NET_REFUSAL_PASSWORD = 5,
	NET_REFUSAL_PING = 6,
};

enum NetPhase {
	NET_PHASE_WAITING = 0,
	/* If the host chose the track, it is already the winner and a vote for it
	 * only means that the player is ready. */
	NET_PHASE_VOTING = 1,
	NET_PHASE_DRAW = 2,
	NET_PHASE_LOADING = 3,
	/* Every player opens the track and waits there for the others. */
	NET_PHASE_GRID = 4,
	NET_PHASE_RACING = 5,
	NET_PHASE_RESULTS = 6,
	/* The end of a cup. */
	NET_PHASE_PODIUM = 7,
	NET_PHASE_COUNT = 8,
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
	/* The mode that it votes for, or NET_VOTE_NONE. */
	legacy_u8 mode_vote;
	/* It wants the same race again. */
	bool rematch;
	/* Milliseconds that a message takes to go to the host and return. Zero for the
	 * host itself and for the bots. */
	legacy_u16 ping;
	/* For a bot, a value of NET_STUNTS_LEVEL. */
	legacy_u8 level;
	/* False for somebody who entered during a race, and watches it. */
	bool racing;
	bool ready;
	/* The computer of the host drives it. */
	bool bot;
	legacy_u8 outcome;
	/* Finish time with penalties, in simulation frames, or zero. In a time
	 * trial, the best one so far. */
	legacy_u32 time;
	legacy_u16 points;
	/* How far the car went, as in its positions. */
	legacy_u32 progress;

	NetPlayer()
		: slot(0), vote(NET_VOTE_NONE), mode_vote(NET_VOTE_NONE), rematch(false), ping(0),
		  level(NET_STUNTS_EASY), racing(false), ready(false), bot(false),
		  outcome(NET_OUTCOME_NONE), time(0), points(0), progress(0)
	{
	}
};

struct NetRoom {
	legacy_u8 phase;
	/* Zero when the phase has no time limit. */
	legacy_u16 seconds_left;
	legacy_u16 race_id;
	/* While racing: milliseconds since the start, negative before it. */
	legacy_s32 race_clock;
	NET_STUNTS_GAME game;
	/* Races of this cup that have already been drawn, or zero. */
	legacy_u8 cup_race;
	std::vector<std::string> proposals;
	/* From the draw on: the track, and the player whose vote was drawn. */
	legacy_u8 winner;
	legacy_u8 winner_slot;
	/* The players asked for the same race again, and this is it. */
	bool rematch;
	/* The names of those who only watch. */
	std::vector<std::string> spectators;
	/* In slot order. */
	std::vector<NetPlayer> players;

	NetRoom()
		: phase(NET_PHASE_WAITING), seconds_left(0), race_id(0), race_clock(0), game(),
		  cup_race(0), winner(NET_VOTE_NONE), winner_slot(NET_NO_SLOT), rematch(false)
	{
	}
	const NetPlayer *player(legacy_u8 slot) const;
	NetPlayer *player(legacy_u8 slot);
	bool track_picked() const
	{
		return phase == NET_PHASE_VOTING && winner != NET_VOTE_NONE;
	}
	/* True while the players can vote for the mode. A cup goes on until its end. */
	bool mode_open() const
	{
		return phase == NET_PHASE_VOTING && game.mode_vote != 0 && cup_race == 0 && !rematch;
	}
	/* True while they can ask for the same race again. */
	bool rematch_open() const
	{
		return phase == NET_PHASE_PODIUM ||
			   (phase == NET_PHASE_RESULTS && game.mode != NET_STUNTS_CUP);
	}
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
	NET_STUNTS_GAME game;
	NetFileKey track;
	std::vector<NetRaceCar> cars;

	NetRace() : id(0), rules(0), frame_rate(0), first_slot(0), game()
	{
	}
	/* Place at the start, counted from zero. The cars of a time trial do not
	 * touch, so all of them start from the same place. */
	legacy_u8 grid_place(legacy_u8 slot) const
	{
		if (game.mode == NET_STUNTS_TIME_TRIAL) {
			return 0;
		}
		return static_cast<legacy_u8>((slot + NET_MAX_PLAYERS - first_slot) % NET_MAX_PLAYERS);
	}
};

/* One structure for all messages; each type uses the fields it needs. */
struct NetMessage {
	legacy_u8 type;
	legacy_u16 version;
	/* Without a slot, it belongs to somebody who only watches. */
	legacy_u8 slot;
	legacy_u8 refusal;
	std::string text;
	std::string password;
	std::string chat;
	NetRoom room;
	NetCarChoice car;
	legacy_u8 vote;
	legacy_u8 mode_vote;
	bool rematch;
	NetRace race;
	std::vector<NetFileKey> files;
	legacy_u8 outcome;
	legacy_u32 time;
	NetFileKey file;
	legacy_u32 offset;
	NetBytes block;
	NET_STUNTS_POSE pose;

	NetMessage()
		: type(0), version(NET_PROTOCOL_VERSION), slot(0), refusal(0), vote(NET_VOTE_NONE),
		  mode_vote(NET_VOTE_NONE), rematch(false), outcome(NET_OUTCOME_NONE), time(0), offset(0),
		  pose()
	{
	}
};

NetBytes net_message_encode(const NetMessage &message);
/* Accept only complete, well-formed messages with nothing left over. A HELLO
 * from another version decodes with just its version, to allow a clear reply. */
bool net_message_decode(const legacy_u8 *data, size_t size, NetMessage *message);

std::string net_uppercase(const std::string &text);
/* In the order of NET_STUNTS_MODE. */
extern const legacy_char *const NET_MODE_NAMES[NET_STUNTS_MODE_COUNT];

/* Frames of the simulation as minutes, seconds and hundredths. */
std::string net_time_text(legacy_u32 frames, legacy_u8 frame_rate);

/* Keep printable ASCII, replace the rest, trim spaces and limit the length. */
std::string net_clean_text(const std::string &text, size_t limit = NET_MAX_TEXT_LENGTH);

#endif
