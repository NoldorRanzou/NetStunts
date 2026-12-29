#include "net_gaps.h"
#include <algorithm>

namespace
{

/* A piece of the track counts 1024. */
const legacy_u32 LEAST_STEP = 32U;
const legacy_u32 LONGEST_STEP = 4096U;
/* At the finish line a car can seem to be a lap ahead for a moment. */
const legacy_u32 JUMP_MS = 1500U;

} // namespace

void NetGaps::reset()
{
	std::fill(trips, trips + NET_MAX_PLAYERS, Trip());
}

void NetGaps::add(legacy_u8 slot, legacy_u32 progress, legacy_u32 now)
{
	Trip &trip = trips[slot];
	Passage passage = {progress, now};
	if (trip.passages.empty()) {
		trip.passages.push_back(passage);
		return;
	}
	legacy_u32 last = trip.passages.back().progress;
	if (progress <= last + LONGEST_STEP) {
		trip.jumped = false;
		if (progress < last + LEAST_STEP) {
			return;
		}
	} else if (!trip.jumped) {
		trip.jumped = true;
		trip.jumped_at = now;
		return;
	} else if (now - trip.jumped_at < JUMP_MS) {
		return;
	}
	trip.jumped = false;
	trip.passages.push_back(passage);
}

bool NetGaps::behind(legacy_u8 ahead, legacy_u8 slot, legacy_u32 now, legacy_u32 *gap) const
{
	if (ahead >= NET_MAX_PLAYERS || slot >= NET_MAX_PLAYERS) {
		return false;
	}
	const std::vector<Passage> &leader = trips[ahead].passages;
	const std::vector<Passage> &follower = trips[slot].passages;
	if (follower.empty() || leader.empty() ||
		leader.back().progress < follower.back().progress) {
		return false;
	}
	legacy_u32 place = follower.back().progress;
	size_t first = 0;
	size_t last = leader.size() - 1U;
	while (first < last) {
		size_t middle = (first + last) / 2U;
		if (leader[middle].progress < place) {
			first = middle + 1U;
		} else {
			last = middle;
		}
	}
	legacy_u32 time = leader[first].time;
	if (first > 0) {
		const Passage &before = leader[first - 1U];
		legacy_f64 part = static_cast<legacy_f64>(place - before.progress) /
						  static_cast<legacy_f64>(leader[first].progress - before.progress);
		time = before.time +
			   static_cast<legacy_u32>(part * static_cast<legacy_f64>(time - before.time));
	}
	*gap = now - time;
	return true;
}
