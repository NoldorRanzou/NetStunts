#include "net_events.h"
#include <string.h>
#include <sstream>

namespace
{

/* The values of CRASH_EVENT in the game. */
const legacy_u8 CRASH_COLLISION = 1U;
const legacy_u8 CRASH_WATER = 2U;
const legacy_u32 LEADER_MS = 1500U;
/* The same two cars often touch many times in a row. */
const legacy_u32 TOUCH_MS = 3000U;

} // namespace

NetRaceEvents::NetRaceEvents()
{
	begin(NetRace());
}

void NetRaceEvents::begin(const NetRace &race)
{
	memset(cars, 0, sizeof(cars));
	game = race.game;
	frame_rate = race.frame_rate;
	fastest_lap = 0;
	leader = NET_NO_SLOT;
	candidate = NET_NO_SLOT;
	candidate_since = 0;
	lines.clear();
}

void NetRaceEvents::lap_done(const NetPlayer &player, Car *car, const NET_STUNTS_POSE &pose)
{
	legacy_u32 length = pose.tick - car->lap_started;
	std::ostringstream text;
	text << player.name << " completed lap " << static_cast<legacy_u32>(car->lap) << " of "
		 << static_cast<legacy_u32>(game.laps) << " in " << net_time_text(length, frame_rate);
	if (fastest_lap == 0 || length < fastest_lap) {
		text << (fastest_lap == 0 ? "" : ", the fastest one");
		fastest_lap = length;
	}
	lines.push_back(text.str() + ".");
	car->lap_started = pose.tick;
}

void NetRaceEvents::pose(const NetPlayer &player, const NetRoom &room, const NET_STUNTS_POSE &pose,
						 legacy_u32 now)
{
	Car &car = cars[player.slot];
	if (car.known && static_cast<legacy_s32>(pose.tick - car.tick) <= 0) {
		/* It arrived late, after a newer one. */
		return;
	}
	if (pose.crash != car.crash && pose.crash == CRASH_COLLISION) {
		lines.push_back(player.name + " crashed.");
	} else if (pose.crash != car.crash && pose.crash == CRASH_WATER) {
		lines.push_back(player.name + " fell into the water.");
	}
	bool has_laps = game.mode == NET_STUNTS_LAPS || game.mode == NET_STUNTS_CUP;
	if (car.known && pose.life != car.life) {
		lines.push_back(player.name + (has_laps ? " returned to the track." : " starts again."));
	}
	if (has_laps && car.known && pose.lap == car.lap + 1U) {
		lap_done(player, &car, pose);
	}
	if (pose.touched != 0 && (pose.touched != car.touched || now - car.touched_at >= TOUCH_MS)) {
		const NetPlayer *other = room.player(static_cast<legacy_u8>(pose.touched - 1U));
		if (other != NULL) {
			lines.push_back(player.name + " hit " + other->name + ".");
		}
	}
	if (pose.touched != 0) {
		car.touched = pose.touched;
		car.touched_at = now;
	}
	car.known = true;
	car.life = pose.life;
	car.lap = pose.lap;
	car.crash = pose.crash;
	car.tick = pose.tick;
}

void NetRaceEvents::ranking(const std::vector<NetPlayer> &players, legacy_u32 now)
{
	/* On the grid, nobody is ahead yet. */
	if (players.size() < 2U || (players[0].progress == 0 && players[0].time == 0)) {
		return;
	}
	legacy_u8 first = players[0].slot;
	if (first == leader) {
		candidate = NET_NO_SLOT;
	} else if (first != candidate) {
		candidate = first;
		candidate_since = now;
	} else if (now - candidate_since >= LEADER_MS) {
		leader = first;
		lines.push_back(players[0].name + " takes the lead.");
	}
}

std::vector<std::string> NetRaceEvents::take()
{
	std::vector<std::string> result;
	result.swap(lines);
	return result;
}
