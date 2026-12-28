#include "net_room.h"
#include <algorithm>

namespace
{

const legacy_u32 MS_PER_SECOND = 1000U;
const legacy_u16 POINTS[NET_MAX_PLAYERS] = {10, 8, 6, 5, 4, 3, 2, 1};
const size_t RECENT_TRACKS = 3U;
const legacy_char *const TEST_DRIVER_NAMES[NET_MAX_PLAYERS] = {
	"Test 1", "Test 2", "Test 3", "Test 4", "Test 5", "Test 6", "Test 7", "Test 8"};
/* All of them come with every copy of Stunts, and have at least four colors. */
const legacy_char *const TEST_DRIVER_CARS[NET_MAX_PLAYERS] = {"COUN", "PMIN", "FGTO", "LM02",
															  "JAGU", "VETT", "AUDI", "ANSX"};
const legacy_u8 TEST_DRIVER_COLORS = 4U;

bool ranks_before(const NetPlayer &left, const NetPlayer &right)
{
	bool left_finished = left.outcome == NET_OUTCOME_FINISHED;
	bool right_finished = right.outcome == NET_OUTCOME_FINISHED;
	if (left_finished != right_finished) {
		return left_finished;
	}
	return left_finished && left.time < right.time;
}

std::string track_title(const NetFileKey &track)
{
	return net_clean_text(track.name.substr(0, track.name.find('.')));
}

} // namespace

std::vector<NetPlayer> net_ranking(const NetRoom &room)
{
	std::vector<NetPlayer> result;
	for (size_t index = 0; index < room.players.size(); ++index) {
		if (room.players[index].racing) {
			result.push_back(room.players[index]);
		}
	}
	std::stable_sort(result.begin(), result.end(), ranks_before);
	return result;
}

NetRoomHost::NetRoomHost(legacy_u32 seed, const NetRoomTimes &phase_times)
	: times(phase_times), test_drivers(false), is_test_driver(), random(seed), last_update(0),
	  phase_started(0), phase_length(0), changed(true)
{
}

void NetRoomHost::set_tracks(const std::vector<NetFileKey> &available)
{
	tracks = available;
}

void NetRoomHost::set_race_settings(legacy_u16 rules, legacy_u8 frame_rate)
{
	current_race.rules = rules;
	current_race.frame_rate = frame_rate;
}

bool NetRoomHost::take_change()
{
	bool result = changed;
	changed = false;
	return result;
}

legacy_u8 NetRoomHost::join(const std::string &name)
{
	legacy_u8 slot = 0;
	while (slot < NET_MAX_PLAYERS && current.player(slot) != NULL) {
		++slot;
	}
	/* The last invented player gives its place to a real one. */
	for (legacy_u8 last = NET_MAX_PLAYERS; slot == NET_MAX_PLAYERS && last > 0; --last) {
		if (is_test_driver[last - 1U]) {
			slot = static_cast<legacy_u8>(last - 1U);
			leave(slot);
			break;
		}
	}
	if (slot == NET_MAX_PLAYERS) {
		return NET_NO_SLOT;
	}
	NetPlayer player;
	player.slot = slot;
	player.name = name;
	size_t position = 0;
	while (position < current.players.size() && current.players[position].slot < slot) {
		++position;
	}
	current.players.insert(current.players.begin() +
							   static_cast<std::vector<NetPlayer>::difference_type>(position),
						   player);
	car_files[slot].clear();
	changed = true;
	return slot;
}

void NetRoomHost::leave(legacy_u8 slot)
{
	for (size_t index = 0; index < current.players.size(); ++index) {
		if (current.players[index].slot == slot) {
			current.players.erase(current.players.begin() +
								  static_cast<std::vector<NetPlayer>::difference_type>(index));
			car_files[slot].clear();
			is_test_driver[slot] = false;
			changed = true;
			return;
		}
	}
}

void NetRoomHost::use_test_drivers(bool use)
{
	test_drivers = use;
	/* The host starts last, with all the other cars in view. */
	current_race.first_slot = use ? 1U : 0U;
}

void NetRoomHost::fill_with_test_drivers()
{
	while (test_drivers && current.players.size() < NET_MAX_PLAYERS) {
		legacy_u8 slot = join("Test");
		NetPlayer *player = current.player(slot);
		player->name = TEST_DRIVER_NAMES[slot];
		player->car.id = TEST_DRIVER_CARS[slot];
		player->car.material = slot % TEST_DRIVER_COLORS;
		is_test_driver[slot] = true;
	}
}

void NetRoomHost::drive_test_drivers()
{
	for (legacy_u8 slot = 0; slot < NET_MAX_PLAYERS; ++slot) {
		if (is_test_driver[slot]) {
			NetPlayer *player = current.player(slot);
			if (current.phase == NET_PHASE_VOTING && player->vote == NET_VOTE_NONE) {
				player->vote = NET_VOTE_RANDOM;
				changed = true;
			}
			ready(slot, current.race_id);
			finish(slot, current.race_id, NET_OUTCOME_OUT, 0);
		}
	}
}

void NetRoomHost::choose(legacy_u8 slot, const NetCarChoice &car,
						 const std::vector<NetFileKey> &files, legacy_u8 vote)
{
	NetPlayer *player = current.player(slot);
	if (player == NULL) {
		return;
	}
	/* The car is fixed while its race is being prepared and driven. */
	bool in_race = player->racing && current.phase != NET_PHASE_RESULTS;
	bool files_match = true;
	for (size_t index = 0; index < files.size(); ++index) {
		files_match = files_match && net_file_car_id(files[index]) == car.id;
	}
	if (!in_race && files_match) {
		player->car = car;
		car_files[slot] = files;
		changed = true;
	}
	if (current.phase == NET_PHASE_VOTING && player->vote != vote &&
		(vote == NET_VOTE_RANDOM || vote < current.proposals.size())) {
		player->vote = vote;
		changed = true;
	}
}

void NetRoomHost::ready(legacy_u8 slot, legacy_u16 race_id)
{
	NetPlayer *player = current.player(slot);
	if (player != NULL && player->racing && !player->ready && current.phase == NET_PHASE_LOADING &&
		race_id == current.race_id) {
		player->ready = true;
		changed = true;
	}
}

void NetRoomHost::finish(legacy_u8 slot, legacy_u16 race_id, legacy_u8 outcome, legacy_u32 time)
{
	NetPlayer *player = current.player(slot);
	if (player == NULL || !player->racing || player->outcome != NET_OUTCOME_NONE ||
		current.phase != NET_PHASE_RACING || race_id != current.race_id ||
		outcome == NET_OUTCOME_NONE) {
		return;
	}
	player->outcome = outcome;
	player->time = outcome == NET_OUTCOME_FINISHED ? time : 0;
	if (outcome == NET_OUTCOME_FINISHED) {
		shorten(times.finish);
	}
	changed = true;
}

void NetRoomHost::update(legacy_u32 now, NetFileStore *store)
{
	last_update = now;
	/* Their places change only between races. */
	if (current.phase == NET_PHASE_WAITING || current.phase == NET_PHASE_VOTING) {
		fill_with_test_drivers();
	}
	drive_test_drivers();
	bool expired = phase_length != 0 && elapsed() >= phase_length;
	bool enough = current.players.size() >= NET_MIN_RACE_PLAYERS;
	switch (current.phase) {
		case NET_PHASE_WAITING:
			if (enough && !tracks.empty()) {
				begin_voting();
			}
			break;
		case NET_PHASE_VOTING:
			if (!enough) {
				begin_waiting_or_voting();
			} else if (expired) {
				begin_draw();
			} else if (everybody_voted()) {
				shorten(times.voted);
			}
			break;
		case NET_PHASE_DRAW: {
			bool all_present = true;
			for (size_t index = 0; index < current.players.size(); ++index) {
				NetPlayer &player = current.players[index];
				if (player.racing && !files_present(player.slot, store)) {
					all_present = false;
					if (elapsed() >= times.draw + times.upload) {
						remove_racer(&player);
					}
				}
			}
			if (!enough || count_racers(false) == 0) {
				begin_waiting_or_voting();
			} else if (expired && all_present) {
				begin_loading();
			}
			break;
		}
		case NET_PHASE_LOADING:
			for (size_t index = 0; expired && index < current.players.size(); ++index) {
				if (!current.players[index].ready) {
					remove_racer(&current.players[index]);
				}
			}
			if (!enough || count_racers(false) == 0) {
				begin_waiting_or_voting();
			} else if (everybody_ready()) {
				set_phase(NET_PHASE_RACING, times.race);
			}
			break;
		case NET_PHASE_RACING:
			if (count_racers(false) == 0) {
				begin_waiting_or_voting();
			} else if (expired || count_racers(true) == 0) {
				begin_results();
			}
			break;
		case NET_PHASE_RESULTS:
			if (expired) {
				begin_waiting_or_voting();
			}
			break;
		default:
			break;
	}
	legacy_u32 left = 0;
	if (phase_length > elapsed()) {
		left = (phase_length - elapsed() + MS_PER_SECOND - 1U) / MS_PER_SECOND;
	}
	/* Each player counts down alone, so the passing of time is not a change. */
	current.seconds_left = static_cast<legacy_u16>(left);
}

size_t NetRoomHost::pick(size_t count)
{
	return std::uniform_int_distribution<size_t>(0, count - 1U)(random);
}

legacy_u32 NetRoomHost::elapsed() const
{
	return last_update - phase_started;
}

void NetRoomHost::set_phase(legacy_u8 phase, legacy_u32 length)
{
	current.phase = phase;
	phase_started = last_update;
	phase_length = length;
	changed = true;
}

void NetRoomHost::shorten(legacy_u32 left)
{
	if (phase_length > elapsed() + left) {
		phase_length = elapsed() + left;
		changed = true;
	}
}

void NetRoomHost::begin_waiting_or_voting()
{
	for (size_t index = 0; index < current.players.size(); ++index) {
		remove_racer(&current.players[index]);
		current.players[index].vote = NET_VOTE_NONE;
	}
	current.proposals.clear();
	current.winner = NET_VOTE_NONE;
	current.winner_slot = NET_NO_SLOT;
	if (current.players.size() >= NET_MIN_RACE_PLAYERS && !tracks.empty()) {
		begin_voting();
	} else {
		set_phase(NET_PHASE_WAITING, 0);
	}
}

void NetRoomHost::begin_voting()
{
	/* Tracks of the last races take part only if there are not enough others. */
	std::vector<NetFileKey> fresh;
	std::vector<NetFileKey> repeated;
	for (size_t index = 0; index < tracks.size(); ++index) {
		bool is_recent =
			std::find(recent.begin(), recent.end(), tracks[index].name) != recent.end();
		(is_recent ? repeated : fresh).push_back(tracks[index]);
	}
	proposed.clear();
	current.proposals.clear();
	while (proposed.size() < NET_PROPOSAL_COUNT && !(fresh.empty() && repeated.empty())) {
		std::vector<NetFileKey> &source = fresh.empty() ? repeated : fresh;
		size_t chosen = pick(source.size());
		proposed.push_back(source[chosen]);
		current.proposals.push_back(track_title(source[chosen]));
		source.erase(source.begin() +
					 static_cast<std::vector<NetFileKey>::difference_type>(chosen));
	}
	set_phase(NET_PHASE_VOTING, times.voting);
}

void NetRoomHost::begin_draw()
{
	std::vector<NetPlayer *> racers;
	for (size_t index = 0; index < current.players.size(); ++index) {
		NetPlayer &player = current.players[index];
		player.racing = !player.car.id.empty();
		if (player.racing) {
			if (player.vote == NET_VOTE_NONE) {
				player.vote = NET_VOTE_RANDOM;
			}
			racers.push_back(&player);
		}
	}
	if (racers.empty()) {
		begin_waiting_or_voting();
		return;
	}
	/* Drawing one ballot gives each track a chance equal to its votes. */
	const NetPlayer &lucky = *racers[pick(racers.size())];
	current.winner_slot = lucky.slot;
	current.winner =
		lucky.vote == NET_VOTE_RANDOM ? static_cast<legacy_u8>(pick(proposed.size())) : lucky.vote;
	recent.push_back(proposed[current.winner].name);
	if (recent.size() > RECENT_TRACKS) {
		recent.erase(recent.begin());
	}
	++current.race_id;
	set_phase(NET_PHASE_DRAW, times.draw);
}

void NetRoomHost::begin_loading()
{
	current_race.id = current.race_id;
	current_race.track = proposed[current.winner];
	current_race.cars.clear();
	for (size_t index = 0; index < current.players.size(); ++index) {
		const NetPlayer &player = current.players[index];
		for (size_t file = 0; player.racing && file < car_files[player.slot].size(); ++file) {
			const NetFileKey &key = car_files[player.slot][file];
			std::vector<NetRaceCar> &cars = current_race.cars;
			size_t position = 0;
			while (position < cars.size() && !(cars[position].file == key)) {
				++position;
			}
			if (position == cars.size()) {
				cars.push_back(NetRaceCar());
				cars.back().file = key;
			}
			cars[position].drivers |= static_cast<legacy_u8>(1U << player.slot);
		}
	}
	set_phase(NET_PHASE_LOADING, times.loading);
}

void NetRoomHost::begin_results()
{
	for (size_t index = 0; index < current.players.size(); ++index) {
		NetPlayer &player = current.players[index];
		if (player.racing && player.outcome == NET_OUTCOME_NONE) {
			player.outcome = NET_OUTCOME_OUT;
		}
	}
	std::vector<NetPlayer> ranking = net_ranking(current);
	for (size_t index = 0; index < ranking.size(); ++index) {
		if (ranking[index].outcome == NET_OUTCOME_FINISHED) {
			NetPlayer *player = current.player(ranking[index].slot);
			player->points = static_cast<legacy_u16>(player->points + POINTS[index]);
		}
	}
	set_phase(NET_PHASE_RESULTS, times.results);
}

void NetRoomHost::remove_racer(NetPlayer *player)
{
	changed = changed || player->racing;
	player->racing = false;
	player->ready = false;
	player->outcome = NET_OUTCOME_NONE;
	player->time = 0;
}

size_t NetRoomHost::count_racers(bool unfinished_only) const
{
	size_t count = 0;
	for (size_t index = 0; index < current.players.size(); ++index) {
		const NetPlayer &player = current.players[index];
		if (player.racing && (!unfinished_only || player.outcome == NET_OUTCOME_NONE)) {
			++count;
		}
	}
	return count;
}

bool NetRoomHost::everybody_ready() const
{
	for (size_t index = 0; index < current.players.size(); ++index) {
		if (current.players[index].racing && !current.players[index].ready) {
			return false;
		}
	}
	return true;
}

bool NetRoomHost::everybody_voted() const
{
	for (size_t index = 0; index < current.players.size(); ++index) {
		if (current.players[index].vote == NET_VOTE_NONE) {
			return false;
		}
	}
	return true;
}

bool NetRoomHost::files_present(legacy_u8 slot, NetFileStore *store) const
{
	for (size_t index = 0; index < car_files[slot].size(); ++index) {
		if (!store->find(car_files[slot][index])) {
			return false;
		}
	}
	return true;
}
