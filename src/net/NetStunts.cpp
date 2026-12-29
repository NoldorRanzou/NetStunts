#include "NetStunts.h"
#include "net_client.h"
#include "net_options.h"
#include "net_settings.h"
#include <stdio.h>

namespace
{

const legacy_u32 MS_PER_SECOND = 1000U;
const legacy_char TITLE_PREFIX[] = "NetStunts - ";
/* Inside the directory with the game data. */
const legacy_char DOWNLOAD_DIRECTORY[] = "online";

NetClient *client;
std::string window_title;

void take_messages()
{
	std::vector<std::string> lines = client->session.take_log();
	for (size_t index = 0; index < lines.size(); ++index) {
		printf("[net] %s\n", lines[index].c_str());
		client->messages.push_back(lines[index]);
		if (client->messages.size() > NET_VISIBLE_MESSAGES) {
			client->messages.pop_front();
		}
		client->notices.push_back(lines[index]);
		if (client->notices.size() > NET_VISIBLE_MESSAGES) {
			client->notices.pop_front();
		}
	}
	if (!lines.empty()) {
		fflush(stdout);
	}
}

legacy_int fail(const std::string &error)
{
	fprintf(stderr, "%s\n", error.c_str());
	return 0;
}

/* Copy a text with its end mark. False if it does not fit. */
bool copy_text(const std::string &text, legacy_char *destination, size_t size)
{
	if (text.size() >= size) {
		return false;
	}
	text.copy(destination, text.size());
	destination[text.size()] = 0;
	return true;
}

} // namespace

NetClient *net_client()
{
	return client;
}

bool net_client_open(const NetOptions &options, const NET_STUNTS_GAME &game, std::string *error)
{
	net_stunts_stop();
	if (enet_initialize() != 0) {
		*error = "Cannot start the network.";
		return false;
	}
	client = new NetClient(DOWNLOAD_DIRECTORY);
	client->session.set_game(game);
	if (!client->session.open(options, error)) {
		net_stunts_stop();
		return false;
	}
	take_messages();
	return true;
}

legacy_int net_stunts_start(legacy_int *argc, legacy_char **argv)
{
	NetOptions options;
	std::string error;
	if (!net_options_parse(argc, argv, &options, &error)) {
		return fail(error);
	}
	if (options.mode != NET_MODE_OFFLINE &&
		!net_client_open(options, net_settings_load().game, &error)) {
		return fail(error);
	}
	return 1;
}

void net_stunts_update(void)
{
	if (client != NULL) {
		client->session.update();
		take_messages();
	}
}

const legacy_char *net_stunts_changed_title(void)
{
	if (client == NULL) {
		return NULL;
	}
	std::string title = TITLE_PREFIX + client->session.status();
	if (title == window_title) {
		return NULL;
	}
	window_title.swap(title);
	return window_title.c_str();
}

void net_stunts_stop(void)
{
	if (client != NULL) {
		delete client;
		client = NULL;
		enet_deinitialize();
	}
}

legacy_int net_stunts_online(void)
{
	return client != NULL;
}

void net_stunts_add_track(const legacy_char *name, const legacy_char *path, const legacy_u8 *bytes,
						  legacy_u32 size)
{
	NetFileKey key;
	if (client != NULL &&
		client->session.store().add(name, path, NetBytes(bytes, bytes + size), &key)) {
		client->tracks.push_back(key);
		client->session.set_tracks(client->tracks);
	}
}

void net_stunts_add_car_name(const legacy_char *id, const legacy_char *name)
{
	if (client != NULL) {
		client->car_names[id] = net_clean_text(name);
	}
}

void net_stunts_set_race_settings(legacy_u16 rules, legacy_u8 frame_rate)
{
	if (client != NULL) {
		client->session.set_race_settings(rules, frame_rate);
	}
}

void net_stunts_add_car_file(const legacy_char *name, const legacy_char *path,
							 const legacy_u8 *bytes, legacy_u32 size)
{
	NetFileKey key;
	if (client != NULL && client->car_files.size() < NET_MAX_CAR_FILES &&
		client->session.store().add(name, path, NetBytes(bytes, bytes + size), &key)) {
		client->car_files.push_back(key);
	}
}

void net_stunts_choose_car(const legacy_char *id, legacy_u8 material, legacy_u8 transmission)
{
	if (client != NULL) {
		NetCarChoice car;
		car.id = id;
		car.material = material;
		car.transmission = transmission;
		client->session.choose_car(car, client->car_files);
		client->car_files.clear();
	}
}

legacy_int net_stunts_can_choose_car(void)
{
	if (client == NULL) {
		return 0;
	}
	const NetRoom &room = client->session.view();
	const NetPlayer *player = room.player(client->session.local_slot());
	return player == NULL || !player->racing || room.phase == NET_PHASE_RESULTS;
}

legacy_int net_stunts_showing_race(void)
{
	return client != NULL && client->session.showing(client->session.race().id);
}

legacy_int net_stunts_racing(void)
{
	return client != NULL && client->session.racing(client->session.race().id);
}

void net_stunts_wait_on_grid(void)
{
	if (client != NULL) {
		client->session.wait_on_grid();
	}
}

legacy_int net_stunts_race_clock(legacy_s32 *clock)
{
	return client != NULL && client->session.race_clock(clock);
}

legacy_u32 net_stunts_race_time_left(void)
{
	return client != NULL ? client->session.seconds_left() * MS_PER_SECOND : 0;
}

void net_stunts_send_pose(legacy_u8 slot, const struct NET_STUNTS_POSE *pose)
{
	if (client != NULL) {
		client->session.send_pose(slot, *pose);
	}
}

legacy_u8 net_stunts_own_slot(void)
{
	return client != NULL ? client->session.local_slot() : 0;
}

legacy_u32 net_stunts_clock(void)
{
	return enet_time_get();
}

legacy_int net_stunts_rival_pose(legacy_u8 slot, legacy_u32 clock, struct NET_STUNTS_POSE *pose)
{
	return client != NULL && client->session.pose(slot, clock, pose);
}

legacy_u32 net_stunts_get_standings(struct NET_STUNTS_STANDING standings[NET_STUNTS_MAX_CARS])
{
	if (client == NULL) {
		return 0;
	}
	std::vector<NetPlayer> ranking = client->session.ranking();
	legacy_u32 count = 0;
	for (size_t index = 0; index < ranking.size() && count < NET_STUNTS_MAX_CARS; ++index) {
		NET_STUNTS_STANDING &standing = standings[count];
		const NetPlayer &player = ranking[index];
		standing.slot = player.slot;
		standing.driving = player.outcome == NET_OUTCOME_NONE;
		standing.own = player.slot == client->session.local_slot();
		standing.time = player.time;
		if (copy_text(player.name, standing.name, sizeof(standing.name))) {
			++count;
		}
	}
	return count;
}

legacy_int net_stunts_next_notice(legacy_char notice[NET_STUNTS_NOTICE_SIZE])
{
	while (client != NULL && !client->notices.empty()) {
		std::string text = client->notices.front();
		client->notices.pop_front();
		if (copy_text(text, notice, NET_STUNTS_NOTICE_SIZE)) {
			return 1;
		}
	}
	return 0;
}

legacy_int net_stunts_get_race(struct NET_STUNTS_RACE *race)
{
	if (!net_stunts_showing_race()) {
		return 0;
	}
	NetSession &session = client->session;
	client->notices.clear();
	const NetRace &source = session.race();
	const NetCarChoice &car = session.view().player(session.local_slot())->car;
	race->id = source.id;
	race->rules = source.rules;
	race->frame_rate = source.frame_rate;
	race->material = car.material;
	race->transmission = car.transmission;
	race->grid_place = source.grid_place(session.local_slot());
	race->watching = !session.racing(source.id);
	race->game = source.game;
	return copy_text(car.id, race->car_id, sizeof(race->car_id)) &&
		   copy_text(source.track.name, race->track_name, sizeof(race->track_name)) &&
		   copy_text(session.store().path(source.track), race->track_path,
					 sizeof(race->track_path));
}

legacy_u32 net_stunts_get_rivals(struct NET_STUNTS_RIVAL rivals[NET_STUNTS_MAX_RIVALS])
{
	legacy_u32 count = 0;
	if (client == NULL) {
		return count;
	}
	const std::vector<NetPlayer> &players = client->session.players();
	for (size_t index = 0; index < players.size() && count < NET_STUNTS_MAX_RIVALS; ++index) {
		const NetPlayer &player = players[index];
		NET_STUNTS_RIVAL &rival = rivals[count];
		if (player.racing && player.slot != client->session.local_slot() &&
			copy_text(player.car.id, rival.car_id, sizeof(rival.car_id)) &&
			copy_text(player.name, rival.name, sizeof(rival.name))) {
			rival.slot = player.slot;
			rival.grid_place = client->session.race().grid_place(player.slot);
			rival.material = player.car.material;
			rival.transmission = player.car.transmission;
			rival.bot = client->session.is_bot(player.slot);
			++count;
		}
	}
	return count;
}

legacy_int net_stunts_rival_file(legacy_u8 slot, legacy_u32 index,
								 legacy_char name[NET_STUNTS_NAME_SIZE],
								 legacy_char path[NET_STUNTS_PATH_SIZE])
{
	if (client == NULL) {
		return 0;
	}
	const std::vector<NetRaceCar> &cars = client->session.race().cars;
	for (size_t car = 0; car < cars.size(); ++car) {
		if (cars[car].driven_by(slot) && index-- == 0) {
			return copy_text(cars[car].file.name, name, NET_STUNTS_NAME_SIZE) &&
				   copy_text(client->session.store().path(cars[car].file), path,
							 NET_STUNTS_PATH_SIZE);
		}
	}
	return 0;
}

void net_stunts_finish_race(legacy_u8 slot, legacy_int finished, legacy_u32 time)
{
	if (client != NULL) {
		client->session.finish_race(slot, finished != 0, time);
	}
}

void net_stunts_leave_race(void)
{
	if (client != NULL) {
		client->session.leave_race();
	}
}
