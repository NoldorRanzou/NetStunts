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
	/* The same, when there is nothing to draw. */
	legacy_u32 picked;
	/* The draw waits this much more for cars that are still on their way. */
	legacy_u32 upload;
	legacy_u32 loading;
	/* For opening the track, which takes longer on a slow computer. */
	legacy_u32 grid;
	/* From the moment when everybody is on the grid until the start. */
	legacy_u32 countdown;
	/* Below the ten minutes that the game can record. */
	legacy_u32 race;
	/* For the others, since the first player finishes. */
	legacy_u32 finish;
	legacy_u32 results;
	legacy_u32 podium;

	NetRoomTimes()
		: voting(30000U), voted(3000U), draw(6000U), picked(1U), upload(30000U), loading(60000U),
		  grid(30000U), countdown(4000U), race(540000U), finish(60000U), results(15000U),
		  podium(20000U)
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
	/* Changes the next race. Another mode also starts the points again. */
	void set_game(const NET_STUNTS_GAME &game);
	/* A dedicated server has no player of its own, and its bots only drive
	 * against somebody. */
	void set_dedicated();
	/* The cars that fit, with the bots. Nobody leaves because of a lower limit,
	 * but nobody else enters. */
	void set_max_players(legacy_u8 count)
	{
		max_players = count;
	}
	legacy_u8 player_limit() const
	{
		return max_players;
	}
	void set_spectators(const std::vector<std::string> &names);
	/* The next race is on this track, without a vote. Returns its title, or an
	 * empty text if there is no such track. */
	std::string pick_track(const std::string &name);
	/* The file after the next track of the list, or a random one if the players
	 * vote. There must be some track. */
	std::string following_track();
	/* Go on without waiting for the time of this phase. */
	void hurry();
	/* End the race with the results so far. Returns false without a race. */
	bool end_race();
	const std::vector<NetFileKey> &track_list() const
	{
		return tracks;
	}

	/* Returns the slot, or NET_NO_SLOT when the room is full. */
	legacy_u8 join(const std::string &name);
	void leave(legacy_u8 slot);
	/* The computer of the host drives this place. */
	bool is_bot(legacy_u8 slot) const
	{
		const NetPlayer *player = current.player(slot);
		return player != NULL && player->bot;
	}
	void choose(legacy_u8 slot, const NetCarChoice &car, const std::vector<NetFileKey> &files,
				legacy_u8 vote, legacy_u8 mode_vote = NET_VOTE_NONE, bool rematch = false);
	/* Only for a bot, until the level of all of them changes. */
	void set_bot_level(legacy_u8 slot, legacy_u8 level);
	void set_ping(legacy_u8 slot, legacy_u32 ping);
	void ready(legacy_u8 slot, legacy_u16 race_id);
	/* In a time trial, a player can finish many times. */
	void finish(legacy_u8 slot, legacy_u16 race_id, legacy_u8 outcome, legacy_u32 time);
	void advance(legacy_u8 slot, legacy_u32 progress);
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
	/* The track that the host chose, until its race is drawn, and the last one
	 * that was driven. */
	NetFileKey picked;
	std::string last_track;
	bool dedicated;
	legacy_u8 max_players;
	std::vector<NetFileKey> car_files[NET_MAX_PLAYERS];
	/* What each player chose, even if the room does not admit it now. */
	NetCarChoice wanted_cars[NET_MAX_PLAYERS];
	std::vector<NetFileKey> wanted_files[NET_MAX_PLAYERS];
	legacy_u8 bot_levels[NET_MAX_PLAYERS];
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
	/* Give the player the car that it wants, or one that the room admits. */
	void admit_car(NetPlayer *player);
	void draw_mode();
	size_t count_rematch() const;
	void remove_racer(NetPlayer *player);
	void insert(const NetPlayer &player);
	void change_bots();
	void update_bots();
	void clear_points();
	size_t count_people() const;
	NetFileKey next_pick() const;
	NetFileKey track_after(const std::string &name) const;
	void propose(const NetFileKey &track);
	size_t count_winners() const;
	bool race_decided() const;
	size_t count_racers(bool unfinished_only) const;
	/* Go on when everybody is ready, and later without those who are not. */
	void wait_until_ready(bool expired, legacy_u8 next, legacy_u32 length);
	bool everybody_ready() const;
	bool everybody_voted() const;
	bool files_present(legacy_u8 slot, NetFileStore *store) const;
};

/* Players of a race from first to last: those with a time, and then the rest by
 * the distance that they covered. */
std::vector<NetPlayer> net_ranking(const NetRoom &room);
/* The name of a track without its extension. */
std::string net_track_title(const NetFileKey &track);
/* All players, by their points. */
std::vector<NetPlayer> net_points_ranking(const NetRoom &room);

#endif
