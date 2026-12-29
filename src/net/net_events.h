#ifndef STUNTS_NET_EVENTS_H
#define STUNTS_NET_EVENTS_H

#include "net_protocol.h"
#include <string>
#include <vector>

/* Tells in words what happens on the track, for the console of a dedicated
 * server. It only looks at the positions that the players send. */
class NetRaceEvents
{
	public:
	NetRaceEvents();

	void begin(const NetRace &race);
	/* The newest position of a car. */
	void pose(const NetPlayer &player, const NetRoom &room, const NET_STUNTS_POSE &pose,
			  legacy_u32 now);
	/* The cars from first to last at this moment. */
	void ranking(const std::vector<NetPlayer> &players, legacy_u32 now);
	/* Everything since the last call. */
	std::vector<std::string> take();

	private:
	struct Car {
		bool known;
		legacy_u8 life;
		legacy_u8 lap;
		legacy_u8 crash;
		legacy_u8 touched;
		legacy_u32 tick;
		legacy_u32 lap_started;
		legacy_u32 touched_at;
	};
	Car cars[NET_MAX_PLAYERS];
	NET_STUNTS_GAME game;
	legacy_u8 frame_rate;
	legacy_u32 fastest_lap;
	legacy_u8 leader;
	/* Somebody new must stay ahead for a while before it counts. */
	legacy_u8 candidate;
	legacy_u32 candidate_since;
	std::vector<std::string> lines;

	void lap_done(const NetPlayer &player, Car *car, const NET_STUNTS_POSE &pose);
};

#endif
