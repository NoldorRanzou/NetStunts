#include "NetStunts.h"
#include "net_client.h"
#include "net_console.h"
#include "net_options.h"
#include "net_settings.h"
#include "net_update.h"
#include <stdio.h>
#include <sstream>

namespace
{

const legacy_u32 MS_PER_SECOND = 1000U;
const legacy_char TITLE_PREFIX[] = "NetStunts " NETSTUNTS_VERSION " - ";
/* Inside the directory with the game data. */
const legacy_char DOWNLOAD_DIRECTORY[] = "online";
/* The options and the events of a dedicated server, in the same place. */
const legacy_char SERVER_CONFIG[] = "server.cfg";
const legacy_char SERVER_LOG[] = "server.log";
const legacy_char COMMAND_MARK = '/';

NetClient *client;
std::string window_title;
bool server_program;

bool is_dedicated()
{
	return client != NULL && client->session.options().dedicated;
}

void show_message(const std::string &line)
{
	client->messages.push_back(line);
	++client->message_count;
	if (client->messages.size() > NET_KEPT_MESSAGES) {
		client->messages.pop_front();
	}
}

void take_messages()
{
	std::vector<NetLogLine> lines = client->session.take_log();
	for (size_t index = 0; index < lines.size(); ++index) {
		const std::string &line = lines[index].text;
		if (is_dedicated()) {
			net_console_write(line);
		} else {
			printf("[net] %s\n", line.c_str());
		}
		if (lines[index].detail) {
			continue;
		}
		show_message(line);
		client->notices.push_back(line);
		if (client->notices.size() > NET_PENDING_NOTICES) {
			client->notices.pop_front();
		}
	}
	if (!lines.empty()) {
		fflush(stdout);
	}
}

/* What the public list of rooms says about this one. */
NetRoomInfo room_info()
{
	const NetSession &session = client->session;
	const NetRoom &room = session.view();
	NetRoomInfo info;
	info.version = NET_PROTOCOL_VERSION;
	info.mode = room.game.mode;
	info.name = session.room();
	if (session.options().nukemnet) {
		info.source = NET_SOURCE_NUKEMNET;
	} else if (is_dedicated()) {
		info.source = NET_SOURCE_DEDICATED;
	}
	for (size_t index = 0; index < room.players.size(); ++index) {
		++(room.players[index].bot ? info.bots : info.players);
	}
	info.max_players = session.player_limit();
	info.spectators = static_cast<legacy_u8>(room.spectators.size());
	info.has_password = session.has_password();
	info.playing = room.phase >= NET_PHASE_LOADING && room.phase <= NET_PHASE_RACING;
	if (room.winner < room.proposals.size()) {
		info.track = room.proposals[room.winner];
	}
	return info;
}

void update_announcer()
{
	if (!client->prepared || client->session.host_rules() == NULL ||
		client->session.options().local) {
		return;
	}
	client->announcer.update(room_info(), client->commands.in_list, enet_time_get());
	std::string news = client->announcer.take_news();
	if (!news.empty()) {
		net_stunts_report(news.c_str());
	}
}

/* The players of the internet need it to enter. */
void update_port()
{
	const NetOptions &options = client->session.options();
	if (!client->prepared || client->session.host_rules() == NULL || options.local) {
		return;
	}
	if (client->commands.open_port != client->port_opener.is_open()) {
		if (client->commands.open_port) {
			client->port_opener.open(options.port);
		} else {
			client->port_opener.close();
		}
	}
	std::string news = client->port_opener.take_news();
	if (!news.empty()) {
		net_stunts_report(news.c_str());
	}
}

void write_answers(const std::vector<std::string> &lines)
{
	for (size_t index = 0; index < lines.size(); ++index) {
		net_console_write(lines[index]);
	}
}

void read_console()
{
	std::string line;
	while (net_console_read(&line)) {
		std::vector<std::string> answer = client->commands.run(line);
		/* What the command did goes before what it says. */
		take_messages();
		write_answers(answer);
	}
}

/* A command of the options of the program. */
void run_own_command(const std::string &line)
{
	std::vector<std::string> answer = client->commands.run(line);
	for (size_t index = 0; index < answer.size(); ++index) {
		net_stunts_report(answer[index].c_str());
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
	NetSettings settings = net_settings_load();
	if (!options.local) {
		client->session.set_max_players(settings.max_players);
	}
	if (!client->session.open(options, error)) {
		net_stunts_stop();
		return false;
	}
	if (!options.track.empty()) {
		NET_STUNTS_GAME picking = game;
		picking.host_picks = 1U;
		client->session.set_game(picking);
		client->first_track = options.track;
	}
	client->session.set_recording(settings.record);
	client->commands.in_list = settings.listed;
	client->commands.open_port = settings.open_port;
	if (options.mode == NET_MODE_HOST && !options.local) {
		client->announcer.open(client->session.network(), settings.master);
	}
	if (options.dedicated) {
		net_console_open();
		net_console_log_to(SERVER_LOG);
		client->commands.votes_allowed = true;
	}
	take_messages();
	return true;
}

bool net_client_replay(const std::string &file, std::string *error)
{
	net_stunts_stop();
	NetRecording recording;
	if (!net_recording_load(file, &recording)) {
		*error = "That file is damaged.";
		return false;
	}
	if (enet_initialize() != 0) {
		*error = "Cannot start the network.";
		return false;
	}
	client = new NetClient(DOWNLOAD_DIRECTORY);
	client->session.open_replay(recording);
	return true;
}

void net_client_say(const std::string &text)
{
	if (client == NULL || text.empty()) {
		return;
	}
	if (text[0] != COMMAND_MARK) {
		client->session.say(text);
		return;
	}
	if (client->session.host_rules() == NULL) {
		show_message("Only the host can use commands.");
		return;
	}
	std::vector<std::string> answer = client->commands.run(text.substr(1U));
	for (size_t index = 0; index < answer.size(); ++index) {
		show_message(answer[index]);
	}
}

void net_stunts_set_server_program(void)
{
	server_program = true;
}

legacy_int net_stunts_start(legacy_int *argc, legacy_char **argv)
{
	NetOptions options;
	options.dedicated = server_program;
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
	if (client == NULL) {
		return;
	}
	client->session.update();
	client->votes.update(enet_time_get());
	update_announcer();
	update_port();
	take_messages();
	if (is_dedicated()) {
		read_console();
	}
}

void net_stunts_tracks_ready(void)
{
	NET_STUNTS_REPLAY replay;
	if (net_stunts_get_replay(&replay)) {
		client->session.start_replay();
		return;
	}
	if (client == NULL || client->session.host_rules() == NULL) {
		return;
	}
	if (is_dedicated()) {
		write_answers(client->commands.run_file(SERVER_CONFIG));
		std::ostringstream text;
		text << client->tracks.size() << " tracks. Write HELP to see the commands.";
		net_console_write(text.str());
	}
	const std::vector<std::string> &commands = client->session.options().commands;
	for (size_t index = 0; index < commands.size(); ++index) {
		run_own_command(commands[index]);
	}
	if (!client->first_track.empty()) {
		run_own_command("TRACK " + client->first_track);
		client->first_track.clear();
	}
	client->prepared = true;
	take_messages();
}

legacy_int net_stunts_dedicated(void)
{
	return is_dedicated();
}

legacy_int net_stunts_wants_video(void)
{
	return !is_dedicated() || client->session.options().video;
}

legacy_int net_stunts_wants_audio(void)
{
	return !is_dedicated() || client->session.options().audio;
}

legacy_int net_stunts_next_request(struct NET_STUNTS_REQUEST *request)
{
	return client != NULL && client->commands.take_request(request);
}

void net_stunts_say(const legacy_char *text)
{
	net_client_say(text);
}

void net_stunts_report(const legacy_char *text)
{
	if (is_dedicated()) {
		net_console_write(text);
	} else if (client != NULL) {
		show_message(text);
	}
}

void net_stunts_get_view(struct NET_STUNTS_VIEW *view)
{
	NetSettings settings = net_settings_load();
	view->names = settings.names;
	view->map = settings.map;
}

void net_stunts_set_view(const struct NET_STUNTS_VIEW *view)
{
	NetSettings settings = net_settings_load();
	settings.names = view->names != 0;
	settings.map = view->map != 0;
	net_settings_save(settings);
}

legacy_int net_stunts_supervise(legacy_int *result)
{
	return net_update_supervise(result);
}

void net_stunts_start_updates(void)
{
	net_update_start(net_settings_load().updates);
}

legacy_int net_stunts_install_update(void)
{
	return client == NULL && net_update_install();
}

legacy_int net_stunts_update_server(legacy_int *result)
{
	if (!is_dedicated()) {
		return 0;
	}
	std::string line = net_update_take_news();
	if (!line.empty()) {
		net_console_write(line);
	}
	const std::vector<NetPerson> people = client->session.people();
	bool empty = true;
	for (size_t index = 0; index < people.size(); ++index) {
		empty = empty && people[index].bot;
	}
	*result = NET_UPDATE_RESTART;
	return net_update_server(empty, enet_time_get());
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

void net_stunts_add_car_color(const legacy_char *id, legacy_u8 red, legacy_u8 green, legacy_u8 blue)
{
	if (client != NULL) {
		client->car_colors[id].push_back(static_cast<legacy_u32>(red) << LEGACY_WORD_BITS |
										 static_cast<legacy_u32>(green) << LEGACY_BYTE_BITS | blue);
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
		legacy_u8 rule = client->session.view().game.cars;
		if (!net_cars_allow(rule, car.id)) {
			show_message(std::string("This room only admits these cars: ") + net_cars_name(rule) +
						 ". You drive another one while it does.");
		}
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
	return client != NULL ? client->session.clock() : enet_time_get();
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

legacy_int net_stunts_gap(legacy_u8 ahead, legacy_u8 behind, legacy_u32 *gap)
{
	return client != NULL &&
		   client->session.gaps().behind(ahead, behind, client->session.clock(), gap);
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
	const NetPlayer *self = session.view().player(session.local_slot());
	NetCarChoice car;
	if (self != NULL) {
		car = self->car;
	}
	race->id = source.id;
	race->rules = source.rules;
	race->frame_rate = source.frame_rate;
	race->material = car.material;
	race->transmission = car.transmission;
	race->grid_place = self != NULL ? source.grid_place(self->slot) : 0;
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
			rival.level = player.level;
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

legacy_int net_stunts_get_replay(struct NET_STUNTS_REPLAY *replay)
{
	return client != NULL && client->session.replay_state(replay);
}

void net_stunts_seek_replay(legacy_s32 change)
{
	if (client != NULL) {
		client->session.seek_replay(change);
	}
}

void net_stunts_change_replay_speed(legacy_s8 direction)
{
	if (client != NULL) {
		client->session.change_replay_speed(direction);
	}
}

void net_stunts_pause_replay(void)
{
	if (client != NULL) {
		client->session.pause_replay();
	}
}
