#ifndef STUNTS_NET_ROOM_H
#define STUNTS_NET_ROOM_H

#include "net_protocol.h"
#include <random>
#include <string>
#include <vector>

static const size_t NET_MIN_RACE_PLAYERS = 2U;

/* How long each phase lasts, in milliseconds. Tests use shorter ones. */
struct NetRoomTimes {
	legacy_u32 voting;
	/* When nobody is left to vote, only this much remains to change a vote. */
	legacy_u32 voted;
	legacy_u32 draw;
	/* The draw waits this much more for cars that are still on their way. */
	legacy_u32 upload;
	legacy_u32 loading;
	/* Below the ten minutes that the game can record. */
	legacy_u32 race;
	/* For the others, since the first player finishes. */
	legacy_u32 finish;
	legacy_u32 results;

	NetRoomTimes()
		: voting(30000U), voted(3000U), draw(6000U), upload(30000U), loading(60000U), race(540000U),
		  finish(60000U), results(15000U)
	{
	}
};

/* The rules of the room, which only the host applies: who is inside, votes,
 * draw, start and end of each race, and points. It knows nothing about the
 * network, and receives the time in milliseconds. */
class NetRoomHost
{
	public:
	NetRoomHost(legacy_u32 seed, const NetRoomTimes &phase_times);

	void set_tracks(const std::vector<NetFileKey> &available);
	void set_race_settings(legacy_u16 rules, legacy_u8 frame_rate);

	/* Returns the slot, or NET_NO_SLOT when the room is full. */
	legacy_u8 join(const std::string &name);
	void leave(legacy_u8 slot);
	/* Keep the free places filled with invented players, who vote at random and
	 * stay parked at the start. They give their place to real players. */
	void use_test_drivers(bool use);
	void choose(legacy_u8 slot, const NetCarChoice &car, const std::vector<NetFileKey> &files,
				legacy_u8 vote);
	void ready(legacy_u8 slot, legacy_u16 race_id);
	void finish(legacy_u8 slot, legacy_u16 race_id, legacy_u8 outcome, legacy_u32 time);
	/* The store says which files have already reached the host. */
	void update(legacy_u32 now, NetFileStore *store);

	const NetRoom &room() const
	{
		return current;
	}
	/* Valid from the loading phase on. */
	const NetRace &race() const
	{
		return current_race;
	}
	/* True once after each change that the players must know. */
	bool take_change();

	private:
	NetRoomTimes times;
	NetRoom current;
	NetRace current_race;
	std::vector<NetFileKey> tracks;
	/* The tracks behind the proposals of the room. */
	std::vector<NetFileKey> proposed;
	std::vector<std::string> recent;
	std::vector<NetFileKey> car_files[NET_MAX_PLAYERS];
	bool test_drivers;
	/* True for each place taken by an invented player. */
	bool is_test_driver[NET_MAX_PLAYERS];
	std::mt19937 random;
	legacy_u32 last_update;
	legacy_u32 phase_started;
	/* Zero when the phase has no limit. */
	legacy_u32 phase_length;
	bool changed;

	size_t pick(size_t count);
	legacy_u32 elapsed() const;
	void set_phase(legacy_u8 phase, legacy_u32 length);
	void shorten(legacy_u32 left);
	void begin_waiting_or_voting();
	void begin_voting();
	void begin_draw();
	void begin_loading();
	void begin_results();
	void remove_racer(NetPlayer *player);
	void fill_with_test_drivers();
	void drive_test_drivers();
	size_t count_racers(bool unfinished_only) const;
	bool everybody_ready() const;
	bool everybody_voted() const;
	bool files_present(legacy_u8 slot, NetFileStore *store) const;
};

/* Players of a race from first to last: finishers by time, then the rest. */
std::vector<NetPlayer> net_ranking(const NetRoom &room);

#endif
