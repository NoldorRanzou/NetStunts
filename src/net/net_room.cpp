#include "net_room.h"
#include <algorithm>

namespace
{

const legacy_u32 MS_PER_SECOND = 1000U;
const legacy_u32 MS_PER_MINUTE = 60000U;
const legacy_u16 POINTS[NET_MAX_PLAYERS] = {10, 8, 6, 5, 4, 3, 2, 1};
const size_t RECENT_TRACKS = 3U;
/* The mark of the last one who asks for a rematch stays on the screen a moment. */
const legacy_u32 REMATCH_MS = 1000U;
/* Smaller changes are not worth a message. */
const legacy_u32 PING_STEP = 5U;
/* The first place always belongs to the host. */
const legacy_char *const BOT_NAMES[NET_MAX_PLAYERS] = {
	"",		   "Bot Bernie", "Bot Otto", "Bot Joe",
	"Bot Cherry", "Bot Helen",	"Bot Skid", "Bot Rusty"};
/* All of them come with every copy of Stunts, and have at least four colors. */
const legacy_char *const BOT_CARS[NET_MAX_PLAYERS] = {"COUN", "PMIN", "FGTO", "LM02",
													  "JAGU", "VETT", "AUDI", "ANSX"};
const legacy_u8 BOT_COLORS = 4U;

bool ranks_before(const NetPlayer &left, const NetPlayer &right)
{
	if (left.time != 0 || right.time != 0) {
		return left.time != 0 && (right.time == 0 || left.time < right.time);
	}
	bool left_out = left.outcome == NET_OUTCOME_OUT;
	bool right_out = right.outcome == NET_OUTCOME_OUT;
	if (left_out != right_out) {
		return right_out;
	}
	return left.progress > right.progress;
}

bool has_more_points(const NetPlayer &left, const NetPlayer &right)
{
	return left.points > right.points;
}

} // namespace

std::string net_track_title(const NetFileKey &track)
{
	return net_clean_text(track.name.substr(0, track.name.find('.')));
}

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

std::vector<NetPlayer> net_points_ranking(const NetRoom &room)
{
	std::vector<NetPlayer> result = room.players;
	std::stable_sort(result.begin(), result.end(), has_more_points);
	return result;
}

NetRoomHost::NetRoomHost(legacy_u32 seed, const NetRoomTimes &phase_times)
	: times(phase_times), dedicated(false), max_players(NET_MAX_PLAYERS), random(seed),
	  last_update(0), phase_started(0), phase_length(0), changed(true)
{
	std::fill(bot_levels, bot_levels + NET_MAX_PLAYERS, current.game.bot_level);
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

void NetRoomHost::set_game(const NET_STUNTS_GAME &game)
{
	bool other_choice = game.host_picks != current.game.host_picks;
	if (game.mode != current.game.mode) {
		clear_points();
	}
	if (game.bot_level != current.game.bot_level) {
		std::fill(bot_levels, bot_levels + NET_MAX_PLAYERS, game.bot_level);
	}
	current.game = game;
	changed = true;
	if (other_choice && current.phase == NET_PHASE_VOTING) {
		begin_waiting_or_voting();
	}
	for (size_t index = 0; index < current.players.size(); ++index) {
		NetPlayer &player = current.players[index];
		player.level = bot_levels[player.slot];
		if (current.phase == NET_PHASE_WAITING || current.phase == NET_PHASE_VOTING) {
			admit_car(&player);
		}
	}
}

void NetRoomHost::set_dedicated()
{
	dedicated = true;
}

void NetRoomHost::set_spectators(const std::vector<std::string> &names)
{
	changed = changed || current.spectators != names;
	current.spectators = names;
}

void NetRoomHost::set_bot_level(legacy_u8 slot, legacy_u8 level)
{
	NetPlayer *player = current.player(slot);
	if (player != NULL && player->bot && level < NET_STUNTS_LEVEL_COUNT) {
		bot_levels[slot] = level;
		player->level = level;
		changed = true;
	}
}

void NetRoomHost::set_ping(legacy_u8 slot, legacy_u32 ping)
{
	NetPlayer *player = current.player(slot);
	if (player == NULL) {
		return;
	}
	/* Zero means that it is the host. */
	ping = std::min<legacy_u32>(std::max<legacy_u32>(ping, 1U), LEGACY_U16_MAX);
	legacy_u32 difference = ping > player->ping ? ping - player->ping : player->ping - ping;
	if (player->ping == 0 || difference >= PING_STEP) {
		player->ping = static_cast<legacy_u16>(ping);
		changed = true;
	}
}

void NetRoomHost::admit_car(NetPlayer *player)
{
	const NetCarChoice &wanted = wanted_cars[player->slot];
	if (wanted.id.empty()) {
		return;
	}
	player->car = wanted;
	car_files[player->slot] = wanted_files[player->slot];
	if (!net_cars_allow(current.game.cars, wanted.id)) {
		player->car.id = net_cars_instead(current.game.cars, player->slot);
		player->car.material = static_cast<legacy_u8>(player->car.material % BOT_COLORS);
		car_files[player->slot].clear();
	}
	changed = true;
}

std::string NetRoomHost::pick_track(const std::string &name)
{
	std::string wanted = net_uppercase(name);
	for (size_t index = 0; index < tracks.size(); ++index) {
		if (wanted == tracks[index].name || wanted == net_track_title(tracks[index])) {
			picked = tracks[index];
			if (current.phase == NET_PHASE_VOTING) {
				begin_waiting_or_voting();
			}
			return net_track_title(tracks[index]);
		}
	}
	return std::string();
}

void NetRoomHost::hurry()
{
	/* The next update sees that the time is over. */
	if (phase_length != 0 && current.phase != NET_PHASE_RACING) {
		phase_length = 1U;
		changed = true;
	}
}

bool NetRoomHost::end_race()
{
	if (current.phase != NET_PHASE_RACING) {
		return false;
	}
	begin_results();
	return true;
}

void NetRoomHost::clear_points()
{
	current.cup_race = 0;
	for (size_t index = 0; index < current.players.size(); ++index) {
		current.players[index].points = 0;
	}
	changed = true;
}

bool NetRoomHost::take_change()
{
	bool result = changed;
	changed = false;
	return result;
}

legacy_u8 NetRoomHost::join(const std::string &name)
{
	if (count_people() >= max_players) {
		return NET_NO_SLOT;
	}
	legacy_u8 slot = current.players.size() < max_players ? 0U : NET_MAX_PLAYERS;
	while (slot < NET_MAX_PLAYERS && current.player(slot) != NULL) {
		++slot;
	}
	/* The last bot gives its place to a player. */
	for (legacy_u8 last = NET_MAX_PLAYERS; slot == NET_MAX_PLAYERS && last > 0; --last) {
		if (is_bot(static_cast<legacy_u8>(last - 1U))) {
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
	insert(player);
	return slot;
}

void NetRoomHost::insert(const NetPlayer &player)
{
	size_t position = 0;
	while (position < current.players.size() && current.players[position].slot < player.slot) {
		++position;
	}
	current.players.insert(current.players.begin() +
							   static_cast<std::vector<NetPlayer>::difference_type>(position),
						   player);
	car_files[player.slot].clear();
	wanted_cars[player.slot] = player.car;
	wanted_files[player.slot].clear();
	admit_car(current.player(player.slot));
	changed = true;
}

void NetRoomHost::leave(legacy_u8 slot)
{
	for (size_t index = 0; index < current.players.size(); ++index) {
		if (current.players[index].slot == slot) {
			current.players.erase(current.players.begin() +
								  static_cast<std::vector<NetPlayer>::difference_type>(index));
			car_files[slot].clear();
			changed = true;
			return;
		}
	}
}

size_t NetRoomHost::count_people() const
{
	size_t people = 0;
	for (size_t index = 0; index < current.players.size(); ++index) {
		people += current.players[index].bot ? 0U : 1U;
	}
	return people;
}

/* Each player after the first one replaces one bot. Bots take the last places, so
 * those who arrive get the first ones. */
void NetRoomHost::change_bots()
{
	size_t people = count_people();
	size_t bots_and_host = current.game.bots + 1U;
	size_t cars = std::min<size_t>(bots_and_host, max_players);
	size_t wanted = people != 0 && cars > people ? cars - people : 0;
	size_t count = current.players.size() - people;
	for (legacy_u8 slot = 1; slot < NET_MAX_PLAYERS && count > wanted; ++slot) {
		if (is_bot(slot)) {
			leave(slot);
			--count;
		}
	}
	for (legacy_u8 slot = NET_MAX_PLAYERS - 1U; slot > 0 && count < wanted; --slot) {
		if (current.player(slot) != NULL) {
			continue;
		}
		NetPlayer bot;
		bot.bot = true;
		bot.slot = slot;
		bot.name = BOT_NAMES[slot];
		bot.car.id = BOT_CARS[slot];
		bot.car.material = slot % BOT_COLORS;
		bot.car.transmission = 1U;
		bot.level = bot_levels[slot];
		insert(bot);
		++count;
	}
}

void NetRoomHost::update_bots()
{
	for (size_t index = 0; index < current.players.size(); ++index) {
		NetPlayer &player = current.players[index];
		if (!player.bot) {
			continue;
		}
		if (current.phase == NET_PHASE_VOTING && player.vote == NET_VOTE_NONE) {
			player.vote = current.track_picked() ? 0U : NET_VOTE_RANDOM;
			changed = true;
		}
		ready(player.slot, current.race_id);
	}
}

void NetRoomHost::choose(legacy_u8 slot, const NetCarChoice &car,
						 const std::vector<NetFileKey> &files, legacy_u8 vote,
						 legacy_u8 mode_vote, bool rematch)
{
	NetPlayer *player = current.player(slot);
	if (player == NULL) {
		return;
	}
	/* The car is fixed while its race is being prepared and driven. */
	bool in_race = player->racing && current.phase != NET_PHASE_RESULTS &&
				   current.phase != NET_PHASE_PODIUM;
	bool files_match = true;
	for (size_t index = 0; index < files.size(); ++index) {
		files_match = files_match && net_file_car_id(files[index]) == car.id;
	}
	if (files_match) {
		wanted_cars[slot] = car;
		wanted_files[slot] = files;
		if (!in_race) {
			admit_car(player);
		}
	}
	if (current.mode_open() && mode_vote < NET_STUNTS_MODE_COUNT &&
		player->mode_vote != mode_vote) {
		player->mode_vote = mode_vote;
		changed = true;
	}
	if (current.rematch_open() && player->rematch != rematch) {
		player->rematch = rematch;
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
	if (player != NULL && player->racing && !player->ready &&
		(current.phase == NET_PHASE_LOADING || current.phase == NET_PHASE_GRID) &&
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
	bool finished = outcome == NET_OUTCOME_FINISHED && time != 0;
	if (current_race.game.mode == NET_STUNTS_TIME_TRIAL) {
		if (finished && (player->time == 0 || time < player->time)) {
			player->time = time;
			changed = true;
		}
		if (outcome == NET_OUTCOME_OUT) {
			player->outcome = outcome;
			changed = true;
		}
		return;
	}
	player->outcome = finished ? NET_OUTCOME_FINISHED : NET_OUTCOME_OUT;
	player->time = finished ? time : 0;
	if (finished) {
		shorten(times.finish);
	}
	changed = true;
}

void NetRoomHost::advance(legacy_u8 slot, legacy_u32 progress)
{
	NetPlayer *player = current.player(slot);
	if (player != NULL && player->racing) {
		player->progress = progress;
	}
}

/* A time includes penalties, so somebody who took a short cut only counts when
 * the clock of the race reaches that time. */
size_t NetRoomHost::count_winners() const
{
	legacy_u32 rate = current_race.frame_rate != 0 ? current_race.frame_rate : 1U;
	size_t count = 0;
	for (size_t index = 0; index < current.players.size(); ++index) {
		const NetPlayer &player = current.players[index];
		if (player.racing && player.outcome == NET_OUTCOME_FINISHED &&
			player.time * MS_PER_SECOND / rate + times.countdown <= elapsed()) {
			++count;
		}
	}
	return count;
}

bool NetRoomHost::race_decided() const
{
	legacy_u8 mode = current_race.game.mode;
	return count_racers(true) == 0 || ((mode == NET_STUNTS_CLASSIC || mode == NET_STUNTS_LAPS) &&
									   count_winners() >= NET_STUNTS_WINNERS);
}

void NetRoomHost::update(legacy_u32 now, NetFileStore *store)
{
	last_update = now;
	if (dedicated && current.phase != NET_PHASE_WAITING && count_people() == 0) {
		/* The bots leave with the last player. */
		begin_waiting_or_voting();
		change_bots();
		begin_waiting_or_voting();
	}
	/* Their places change only between races. */
	if (current.phase == NET_PHASE_WAITING || current.phase == NET_PHASE_VOTING) {
		change_bots();
	}
	update_bots();
	bool expired = phase_length != 0 && elapsed() >= phase_length;
	bool enough = current.players.size() >= NET_MIN_RACE_PLAYERS;
	if (current.rematch_open() && count_people() != 0 && count_rematch() == count_people()) {
		shorten(REMATCH_MS);
	}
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
			wait_until_ready(expired, NET_PHASE_GRID, times.grid);
			break;
		case NET_PHASE_GRID:
			wait_until_ready(expired, NET_PHASE_RACING,
							 times.countdown + (current_race.game.mode == NET_STUNTS_TIME_TRIAL
													? current_race.game.minutes * MS_PER_MINUTE
													: times.race));
			break;
		case NET_PHASE_RACING:
			if (count_racers(false) == 0) {
				begin_waiting_or_voting();
			} else if (expired || race_decided()) {
				begin_results();
			}
			break;
		case NET_PHASE_RESULTS:
			if (expired && current.game.mode == NET_STUNTS_CUP &&
				current.cup_race >= NET_STUNTS_CUP_RACES) {
				set_phase(NET_PHASE_PODIUM, times.podium);
			} else if (expired) {
				begin_waiting_or_voting();
			}
			break;
		case NET_PHASE_PODIUM:
			if (expired) {
				clear_points();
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
	current.race_clock = 0;
	if (current.phase == NET_PHASE_RACING) {
		current.race_clock =
			static_cast<legacy_s32>(elapsed()) - static_cast<legacy_s32>(times.countdown);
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
	/* More than half of the people want the same race again. */
	bool rematch = current.rematch_open() && count_rematch() * 2U > count_people();
	for (size_t index = 0; rematch && index < tracks.size(); ++index) {
		if (tracks[index].name == last_track) {
			picked = tracks[index];
		}
	}
	current.rematch = rematch && !picked.name.empty();
	for (size_t index = 0; index < current.players.size(); ++index) {
		NetPlayer &player = current.players[index];
		remove_racer(&player);
		/* Asking for it is also being ready. */
		player.vote = current.rematch && player.rematch ? 0U : NET_VOTE_NONE;
		player.mode_vote = NET_VOTE_NONE;
		player.rematch = false;
		admit_car(&player);
	}
	current.proposals.clear();
	current.winner = NET_VOTE_NONE;
	current.winner_slot = NET_NO_SLOT;
	if (current.players.size() >= NET_MIN_RACE_PLAYERS && !tracks.empty()) {
		begin_voting();
	} else {
		/* A cup needs somebody to win against. */
		if (current.cup_race != 0) {
			clear_points();
		}
		set_phase(NET_PHASE_WAITING, 0);
	}
}

/* The track that the host chose, or else the one after the last one. */
NetFileKey NetRoomHost::next_pick() const
{
	if (!picked.name.empty()) {
		return picked;
	}
	return track_after(last_track);
}

NetFileKey NetRoomHost::track_after(const std::string &name) const
{
	for (size_t index = 0; index < tracks.size(); ++index) {
		if (tracks[index].name == name) {
			return tracks[(index + 1U) % tracks.size()];
		}
	}
	return tracks[0];
}

std::string NetRoomHost::following_track()
{
	return current.game.host_picks != 0 ? track_after(next_pick().name).name
										: tracks[pick(tracks.size())].name;
}

void NetRoomHost::propose(const NetFileKey &track)
{
	proposed.push_back(track);
	current.proposals.push_back(net_track_title(track));
}

void NetRoomHost::begin_voting()
{
	if (current.game.host_picks != 0 || !picked.name.empty()) {
		proposed.clear();
		current.proposals.clear();
		propose(next_pick());
		current.winner = 0;
		set_phase(NET_PHASE_VOTING, times.voting);
		return;
	}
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
		propose(source[chosen]);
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
	bool drawn = !current.track_picked();
	if (drawn) {
		/* Drawing one ballot gives each track a chance equal to its votes. */
		const NetPlayer &lucky = *racers[pick(racers.size())];
		current.winner_slot = lucky.slot;
		current.winner = lucky.vote == NET_VOTE_RANDOM
							 ? static_cast<legacy_u8>(pick(proposed.size()))
							 : lucky.vote;
	}
	draw_mode();
	picked = NetFileKey();
	last_track = proposed[current.winner].name;
	recent.push_back(proposed[current.winner].name);
	if (recent.size() > RECENT_TRACKS) {
		recent.erase(recent.begin());
	}
	++current.race_id;
	if (current.game.mode == NET_STUNTS_CUP) {
		++current.cup_race;
	}
	set_phase(NET_PHASE_DRAW, drawn ? times.draw : times.picked);
}

/* The mode with the most votes, or one of them if there are several. */
void NetRoomHost::draw_mode()
{
	if (!current.mode_open()) {
		return;
	}
	size_t votes[NET_STUNTS_MODE_COUNT] = {0};
	size_t most = 0;
	for (size_t index = 0; index < current.players.size(); ++index) {
		legacy_u8 vote = current.players[index].mode_vote;
		if (vote < NET_STUNTS_MODE_COUNT) {
			most = std::max(most, ++votes[vote]);
		}
	}
	std::vector<legacy_u8> modes;
	for (legacy_u8 mode = 0; most != 0 && mode < NET_STUNTS_MODE_COUNT; ++mode) {
		if (votes[mode] == most) {
			modes.push_back(mode);
		}
	}
	legacy_u8 mode = modes.empty() ? current.game.mode : modes[pick(modes.size())];
	if (mode != current.game.mode) {
		current.game.mode = mode;
		clear_points();
	}
}

size_t NetRoomHost::count_rematch() const
{
	size_t count = 0;
	for (size_t index = 0; index < current.players.size(); ++index) {
		count += current.players[index].rematch && !current.players[index].bot ? 1U : 0U;
	}
	return count;
}

void NetRoomHost::begin_loading()
{
	current_race.id = current.race_id;
	current_race.game = current.game;
	/* The host starts behind its bots, with all of them in view. */
	current_race.first_slot = current.game.bots != 0 ? 1U : 0U;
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
		if (player.racing && player.outcome != NET_OUTCOME_FINISHED) {
			player.outcome = player.time != 0 ? NET_OUTCOME_FINISHED : NET_OUTCOME_OUT;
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
	player->progress = 0;
}

void NetRoomHost::wait_until_ready(bool expired, legacy_u8 next, legacy_u32 length)
{
	for (size_t index = 0; expired && index < current.players.size(); ++index) {
		if (!current.players[index].ready) {
			remove_racer(&current.players[index]);
		}
	}
	if (current.players.size() < NET_MIN_RACE_PLAYERS || count_racers(false) == 0) {
		begin_waiting_or_voting();
	} else if (everybody_ready()) {
		for (size_t index = 0; index < current.players.size(); ++index) {
			current.players[index].ready = false;
		}
		set_phase(next, length);
	}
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
