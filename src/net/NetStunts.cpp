#include "NetStunts.h"
#include "net_client.h"
#include "net_options.h"
#include <stdio.h>

namespace
{

const legacy_char TITLE_PREFIX[] = "Stunts Online - ";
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

bool net_client_open(const NetOptions &options, std::string *error)
{
	net_stunts_stop();
	if (enet_initialize() != 0) {
		*error = "Cannot start the network.";
		return false;
	}
	client = new NetClient(DOWNLOAD_DIRECTORY);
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
	if (options.mode != NET_MODE_OFFLINE && !net_client_open(options, &error)) {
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

legacy_int net_stunts_racing(void)
{
	return client != NULL && client->session.racing(client->session.race().id);
}

legacy_int net_stunts_get_race(struct NET_STUNTS_RACE *race)
{
	if (!net_stunts_racing()) {
		return 0;
	}
	NetSession &session = client->session;
	const NetRace &source = session.race();
	const NetCarChoice &car = session.view().player(session.local_slot())->car;
	race->id = source.id;
	race->rules = source.rules;
	race->frame_rate = source.frame_rate;
	race->material = car.material;
	race->transmission = car.transmission;
	race->grid_place = source.grid_place(session.local_slot());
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

void net_stunts_finish_race(legacy_u16 id, legacy_int finished, legacy_u32 time)
{
	if (client != NULL) {
		client->session.finish_race(id, finished != 0, time);
	}
}
