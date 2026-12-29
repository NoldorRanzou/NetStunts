#include "net_test.h"
#include <string.h>
#include <algorithm>

legacy_int net_test_failures;

namespace
{

bool parse(std::vector<std::string> words, NetOptions *options, std::string *error,
		   std::vector<std::string> *left = NULL)
{
	words.insert(words.begin(), "game");
	std::vector<legacy_char *> argv;
	for (size_t index = 0; index < words.size(); ++index) {
		argv.push_back(&words[index][0]);
	}
	argv.push_back(NULL);
	legacy_int argc = static_cast<legacy_int>(words.size());
	bool result = net_options_parse(&argc, &argv[0], options, error);
	if (result && left != NULL) {
		left->assign(argv.begin() + 1, argv.begin() + argc);
		CHECK(argv[argc] == NULL);
	}
	return result;
}

void test_options()
{
	std::string error;
	std::vector<std::string> left;
	NetOptions host;
	CHECK(parse({"--nointro", "-host", "27001", "-room", "Mi sala", "/ns"}, &host, &error, &left));
	CHECK(host.mode == NET_MODE_HOST && host.port == 27001 && host.room == "Mi sala");
	CHECK(host.name == "Player");
	CHECK(left == std::vector<std::string>({"--nointro", "/ns"}));

	NetOptions client;
	CHECK(parse({"-connect", "example.com:65535", "-name",
				 " Pe\xC3\xB1"
				 "a "},
				&client, &error));
	CHECK(client.mode == NET_MODE_CLIENT && client.port == 65535);
	CHECK(client.address == "example.com" && client.name == "Pe?a");

	NetOptions server;
	CHECK(parse({"-dedicated", "27005", "-video", "1", "-track", "C:\\a b\\Joes.trk", "-password",
				 "abc"},
				&server, &error, &left));
	CHECK(server.mode == NET_MODE_HOST && server.dedicated && server.port == 27005 && left.empty());
	CHECK(server.video && !server.audio && server.track == "Joes.trk" && server.password == "abc");
	NetOptions usual_server;
	usual_server.dedicated = true;
	CHECK(parse({}, &usual_server, &error) && usual_server.mode == NET_MODE_HOST &&
		  usual_server.port == NET_DEFAULT_PORT);

	NetOptions offline;
	CHECK(parse({"--fps:on"}, &offline, &error, &left) && offline.mode == NET_MODE_OFFLINE);
	CHECK(left.size() == 1);

	const std::vector<std::vector<std::string>> wrong = {
		{"-host"},
		{"-host", "0"},
		{"-host", "65536"},
		{"-host", "4294994297"},
		{"-host", "27a"},
		{"-host", ""},
		{"-connect", "example.com"},
		{"-connect", ":27001"},
		{"-connect", "a:b:1"},
		{"-connect", "a:"},
		{"-host", "1", "-connect", "a:1"},
		{"-name", "  "},
		{"-room", "x"},
		{"-track", "a.trk"},
		{"-dedicated", "0"},
		{"-dedicated", "1", "-host", "2"},
		{"-host", "1", "-video", "2"},
		{"-host", "1", "-spectate"},
		{"-connect", "a:1", "-track", "a.trk"},
	};
	for (size_t index = 0; index < wrong.size(); ++index) {
		NetOptions options;
		error.clear();
		CHECK(!parse(wrong[index], &options, &error) && !error.empty());
	}
}

NET_STUNTS_GAME game_of(legacy_u8 mode, legacy_u8 bots)
{
	NET_STUNTS_GAME game = NET_STUNTS_GAME();
	game.mode = mode;
	game.bots = bots;
	game.laps = 3;
	game.minutes = 2;
	return game;
}

/* Every shortened copy of a message and every trailing byte is an error. */
NetMessage check_message(const NetMessage &message)
{
	NetBytes bytes = net_message_encode(message);
	NetMessage read;
	for (size_t size = 0; size < bytes.size(); ++size) {
		CHECK(!net_message_decode(&bytes[0], size, &read));
	}
	bytes.push_back(0);
	CHECK(!net_message_decode(&bytes[0], bytes.size(), &read));
	CHECK(net_message_decode(&bytes[0], bytes.size() - 1U, &read));
	return read;
}

void test_protocol()
{
	NetMessage welcome;
	welcome.type = NET_MESSAGE_WELCOME;
	welcome.slot = 3;
	welcome.text = "Room";
	NetMessage read = check_message(welcome);
	CHECK(read.slot == 3 && read.text == "Room");
	NetBytes bytes;

	NetMessage room;
	room.type = NET_MESSAGE_ROOM;
	room.room.phase = NET_PHASE_DRAW;
	room.room.seconds_left = 300;
	room.room.race_id = 7;
	room.room.proposals = {"ONE", "TWO"};
	room.room.winner = 1;
	room.room.winner_slot = 3;
	NetPlayer player;
	player.name = "Ana";
	room.room.players.push_back(player);
	player.slot = 3;
	player.name = "Beto";
	player.car.id = "COUN";
	player.car.material = 2;
	player.vote = NET_VOTE_RANDOM;
	player.racing = true;
	player.outcome = NET_OUTCOME_FINISHED;
	player.time = 70000;
	player.points = 10;
	player.mode_vote = NET_STUNTS_CUP;
	player.rematch = true;
	player.level = NET_STUNTS_HARD;
	player.ping = 300;
	room.room.rematch = true;
	room.room.game.cars = NET_CARS_RULE_COUNT - 1U;
	room.room.game.bot_level = NET_STUNTS_HARD;
	room.room.game.mode_vote = 1U;
	room.room.players.push_back(player);
	read = check_message(room);
	const NetPlayer *beto = read.room.player(3);
	CHECK(beto != NULL && beto->name == "Beto" && beto->car.id == "COUN" && beto->racing &&
		  !beto->ready && beto->time == 70000 && beto->points == 10 && beto->car.material == 2);
	CHECK(read.room.winner == 1 && read.room.seconds_left == 300 && read.room.race_id == 7 &&
		  read.room.proposals[1] == "TWO" && read.room.player(1) == NULL);
	CHECK(beto != NULL && beto->mode_vote == NET_STUNTS_CUP && beto->rematch &&
		  beto->level == NET_STUNTS_HARD && beto->ping == 300);
	CHECK(read.room.rematch && read.room.game.cars == NET_CARS_RULE_COUNT - 1U &&
		  read.room.game.bot_level == NET_STUNTS_HARD && read.room.game.mode_vote == 1U);
	room.room.players[0].slot = 3;
	bytes = net_message_encode(room);
	CHECK(!net_message_decode(&bytes[0], bytes.size(), &read));

	NetMessage load;
	load.type = NET_MESSAGE_LOAD;
	load.race.id = 9;
	load.race.rules = 5;
	load.race.frame_rate = 20;
	load.race.first_slot = 3;
	load.race.game = game_of(NET_STUNTS_LAPS, 2);
	load.race.track = file_key("MY TRACK.CSTRK", 5000);
	load.race.cars.push_back(NetRaceCar());
	load.race.cars[0].file = file_key("CARZZZZ.RES", 10);
	load.race.cars[0].drivers = 0x81U;
	read = check_message(load);
	CHECK(read.race.cars.size() == 1U && read.race.cars[0].file == load.race.cars[0].file &&
		  read.race.cars[0].driven_by(0) && !read.race.cars[0].driven_by(1) &&
		  read.race.cars[0].driven_by(7));
	CHECK(read.race.game.mode == NET_STUNTS_LAPS && read.race.game.laps == 3);
	CHECK(read.race.track == load.race.track && read.race.id == 9 && read.race.rules == 5 &&
		  read.race.frame_rate == 20 && read.race.grid_place(3) == 0 &&
		  read.race.grid_place(2) == 7);
	load.race.track = file_key("CARZZZZ.RES", 10);
	bytes = net_message_encode(load);
	CHECK(!net_message_decode(&bytes[0], bytes.size(), &read));

	NetMessage position;
	position.type = NET_MESSAGE_POSE;
	position.slot = 5;
	position.pose.tick = 70000;
	position.pose.position[2] = -5;
	position.pose.rotation[1] = -300;
	position.pose.suspension[3] = -7;
	position.pose.rpm = 9000;
	position.pose.progress = 80000;
	read = check_message(position);
	CHECK(read.slot == 5 && read.pose.tick == 70000 && read.pose.position[2] == -5 &&
		  read.pose.rotation[1] == -300 && read.pose.suspension[3] == -7 &&
		  read.pose.rpm == 9000 && read.pose.progress == 80000);

	const legacy_u8 expected_hello[] = {1, 'S', 'T', 'N', 'L', 7, 0, 2, 'Y', 'o', 0, 1};
	NetMessage hello;
	hello.type = NET_MESSAGE_HELLO;
	hello.text = "Yo";
	hello.slot = NET_NO_SLOT;
	bytes = net_message_encode(hello);
	CHECK(bytes.size() == sizeof(expected_hello) &&
		  memcmp(&bytes[0], expected_hello, sizeof(expected_hello)) == 0);

	const legacy_u8 bad_slot[] = {NET_MESSAGE_WELCOME, NET_MAX_PLAYERS, 1, 'R'};
	CHECK(!net_message_decode(bad_slot, sizeof(bad_slot), &read));
	const legacy_u8 control_text[] = {NET_MESSAGE_WELCOME, 1, 1, '\n'};
	CHECK(!net_message_decode(control_text, sizeof(control_text), &read));
	CHECK(net_clean_text(std::string(100, 'x')).size() == NET_MAX_TEXT_LENGTH);
}

void test_room()
{
	std::string error;
	NetSession host(DOWNLOADS);
	CHECK(host.open(options_for(NET_MODE_HOST, "Host"), &error));
	NetSession second_host(DOWNLOADS);
	CHECK(!second_host.open(options_for(NET_MODE_HOST, "Other"), &error) && !error.empty());

	std::vector<std::unique_ptr<NetSession>> clients;
	for (legacy_u8 index = 0; index < NET_MAX_PLAYERS; ++index) {
		clients.emplace_back(new NetSession(DOWNLOADS));
	}
	Sessions all(1, &host);
	for (legacy_u8 index = 0; index + 1 < NET_MAX_PLAYERS; ++index) {
		NetSession &client = *clients[index];
		all.push_back(&client);
		CHECK(client.open(options_for(NET_MODE_CLIENT, std::string("C") + char('1' + index)),
						  &error));
		CHECK(run_until(all, [&]() { return client.state() == NET_SESSION_JOINED; }));
		CHECK(client.local_slot() == index + 1 && client.room() == "Prueba");
	}
	/* The first client must have heard about everyone who came later. */
	CHECK(run_until(all, [&]() { return clients[0]->players().size() == NET_MAX_PLAYERS; }));
	CHECK(host.players().size() == NET_MAX_PLAYERS && host.players()[7].name == "C7");
	CHECK(clients[0]->players()[7].name == "C7" && clients[6]->players()[0].name == "Host");

	/* The ninth player gets a clear answer and does not insist. */
	NetSession &ninth = *clients[NET_MAX_PLAYERS - 1];
	all.push_back(&ninth);
	CHECK(ninth.open(options_for(NET_MODE_CLIENT, "C8"), &error));
	CHECK(run_until(all, [&]() { return ninth.state() == NET_SESSION_REFUSED; }));
	CHECK(host.players().size() == NET_MAX_PLAYERS);

	/* A place that someone leaves is announced and can be used again. */
	clients[2]->close();
	CHECK(run_until(
		all, [&]() { return host.players().size() == 7 && clients[0]->players().size() == 7; }));
	ninth.close();
	CHECK(ninth.open(options_for(NET_MODE_CLIENT, "C8"), &error));
	CHECK(run_until(all, [&]() { return ninth.state() == NET_SESSION_JOINED; }));
	CHECK(ninth.local_slot() == 3);

	/* When the host leaves, clients wait; when it returns, they come back alone. */
	host.close();
	CHECK(run_until(all, [&]() { return clients[0]->state() == NET_SESSION_WAITING_RETRY; }));
	CHECK(clients[0]->players().empty());
	CHECK(host.open(options_for(NET_MODE_HOST, "Host"), &error));
	CHECK(run_until(all, [&]() { return host.players().size() == NET_MAX_PLAYERS; }, 12000U));
}

NetBytes contents(size_t size, legacy_u32 seed)
{
	NetBytes bytes(size);
	for (size_t index = 0; index < size; ++index) {
		seed = seed * 1103515245U + 12345U;
		bytes[index] = static_cast<legacy_u8>(seed >> 16U);
	}
	return bytes;
}

void test_files()
{
	const legacy_char *const good[] = {"A TRACK.TRK", "MAH_BOI!.TRK", "X.CSTRK",  "CARZZZZ.RES",
									   "STZZZZ.3SH",  "STDAZZZZ.VSH", "ZZZZ.ZIP", "STDADA.P3S"};
	const legacy_char *const bad[] = {
		"../A.TRK", "A/B.TRK",	   "C:A.TRK",	  "A\\B.TRK", "CON.TRK",	 "COM1.CSTRK",
		"A.EXE",	"A.TRK.EXE",   ".TRK",		  "a.TRK",	  "CARCOUN.RES", "STDACOUN.VSH",
		"COUN.ZIP", "CARMCMU.RES", "CARZZZZ.EXE", "GAME.RES", "ZZZZ.",		 "ZZZZ"};
	for (size_t index = 0; index < sizeof(good) / sizeof(good[0]); ++index) {
		NetFileKey key = file_key(good[index], NET_CLASSIC_TRACK_SIZE);
		CHECK(net_file_is_track(key) != net_file_is_car(key));
	}
	for (size_t index = 0; index < sizeof(bad) / sizeof(bad[0]); ++index) {
		NetFileKey key = file_key(bad[index], NET_CLASSIC_TRACK_SIZE);
		CHECK(!net_file_is_track(key) && !net_file_is_car(key));
	}
	CHECK(!net_file_is_track(file_key("A.TRK", NET_CLASSIC_TRACK_SIZE + 1U)));
	CHECK(!net_file_is_track(file_key("A.CSTRK", NET_MAX_FILE_SIZE + 1U)));
	CHECK(net_file_is_original_track(file_key("SKIDS.TRK", NET_CLASSIC_TRACK_SIZE)) &&
		  !net_file_is_original_track(file_key("SKIDS2.TRK", NET_CLASSIC_TRACK_SIZE)));
	const legacy_u8 check_text[] = "123456789";
	CHECK(net_crc32(check_text, 9) == 0xCBF43926U);

	/* A file saved by one store is found by the next; a damaged one is not. */
	NetFileKey key;
	NetBytes bytes = contents(5000, 1);
	NetFileStore source(DOWNLOADS);
	CHECK(source.add("saved.cstrk", "elsewhere", bytes, &key) && key.name == "SAVED.CSTRK");
	NetFileStore first(DOWNLOADS);
	CHECK(first.save(key, bytes));
	NetFileStore second(DOWNLOADS);
	CHECK(second.find(key) && *second.find(key) == bytes);
	FILE *file = fopen(second.path(key).c_str(), "r+b");
	CHECK(file != NULL);
	if (file != NULL) {
		fputc(bytes[0] ^ 1, file);
		fclose(file);
	}
	NetFileStore third(DOWNLOADS);
	CHECK(!third.find(key) && third.path(key).empty());
	bytes[0] ^= 1;
	CHECK(!third.save(key, bytes));
}

std::vector<NetFileKey> tracks_named(const std::vector<std::string> &names)
{
	std::vector<NetFileKey> tracks;
	for (size_t index = 0; index < names.size(); ++index) {
		tracks.push_back(file_key(names[index] + ".TRK", NET_CLASSIC_TRACK_SIZE));
	}
	return tracks;
}

/* The rules alone, with an invented clock. */
void test_room_rules()
{
	const std::vector<NetFileKey> no_files;
	NetRoomTimes times;
	NetFileStore store(DOWNLOADS);
	NetCarChoice car;
	car.id = "COUN";
	legacy_u32 wins[2] = {0, 0};
	for (legacy_u32 seed = 0; seed < 400U; ++seed) {
		NetRoomHost room(seed, times);
		room.set_tracks(tracks_named({"A", "B", "C", "D", "E", "F"}));
		legacy_u32 now = 1000;
		CHECK(room.join("Host") == 0);
		room.choose(0, car, no_files, NET_VOTE_NONE);
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_WAITING);
		for (legacy_u8 slot = 1; slot < 4U; ++slot) {
			CHECK(room.join("P") == slot);
			room.choose(slot, car, no_files, NET_VOTE_NONE);
		}
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_VOTING && room.room().proposals.size() == 3);
		CHECK(room.room().seconds_left == 30);
		/* Three votes against one must win about three times out of four. */
		for (legacy_u8 slot = 0; slot < 4U; ++slot) {
			room.choose(slot, car, no_files, slot == 0 ? 1 : 0);
		}
		room.update(now, &store);
		now += times.voted;
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_DRAW && room.room().winner < 2U);
		CHECK(room.room().player(room.room().winner_slot)->vote == room.room().winner);
		++wins[room.room().winner & 1U];
		if (seed != 0) {
			continue;
		}
		std::string played = room.room().proposals[room.room().winner];

		/* Someone who enters now waits, and one who does not load is left out. */
		CHECK(room.join("Late") == 4);
		room.choose(4, car, no_files, NET_VOTE_NONE);
		now += times.draw;
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_LOADING && room.race().track.name == played + ".TRK");
		legacy_u16 id = room.race().id;
		room.ready(0, id);
		room.ready(1, id);
		room.ready(2, static_cast<legacy_u16>(id + 1U));
		room.ready(3, id);
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_LOADING);
		now += times.loading;
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_GRID && !room.room().player(0)->ready);
		room.ready(0, id);
		room.ready(1, id);
		room.ready(3, id);
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_RACING);
		CHECK(!room.room().player(2)->racing && !room.room().player(4)->racing);

		/* The first finisher starts the final countdown. */
		room.finish(1, id, NET_OUTCOME_FINISHED, 900);
		room.finish(1, id, NET_OUTCOME_FINISHED, 1);
		room.finish(2, id, NET_OUTCOME_FINISHED, 1);
		room.finish(3, id, NET_OUTCOME_FINISHED, 800);
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_RACING && room.room().seconds_left == 60);
		now += times.finish;
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_RESULTS);
		std::vector<NetPlayer> ranking = net_ranking(room.room());
		CHECK(ranking.size() == 3 && ranking[0].slot == 3 && ranking[1].slot == 1 &&
			  ranking[2].slot == 0 && ranking[2].outcome == NET_OUTCOME_OUT);
		CHECK(room.room().player(3)->points == 10 && room.room().player(1)->points == 8 &&
			  room.room().player(0)->points == 0);

		/* Back to a vote without the track just played, and keeping points. */
		now += times.results;
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_VOTING && room.room().player(3)->points == 10);
		const std::vector<std::string> &proposals = room.room().proposals;
		CHECK(std::find(proposals.begin(), proposals.end(), played) == proposals.end());
		CHECK(room.room().player(0)->vote == NET_VOTE_NONE);
		for (legacy_u8 slot = 1; slot < 5U; ++slot) {
			room.leave(slot);
		}
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_WAITING && room.room().players.size() == 1);
	}
	CHECK(wins[0] > 260U && wins[0] < 340U);
}

/* Advance a room from its vote to its race, with everybody ready. */
void start_race(NetRoomHost *room, NetFileStore *store, const NetRoomTimes &times, legacy_u32 *now)
{
	const legacy_u32 steps[] = {0, times.voting, times.draw, 0, 0};
	for (size_t step = 0; step < sizeof(steps) / sizeof(steps[0]); ++step) {
		*now += steps[step];
		room->update(*now, store);
		for (legacy_u8 slot = 0; slot < NET_MAX_PLAYERS; ++slot) {
			room->ready(slot, room->room().race_id);
		}
	}
	room->update(*now, store);
	CHECK(room->room().phase == NET_PHASE_RACING);
	CHECK(room->room().race_clock == -static_cast<legacy_s32>(times.countdown));
}

/* One player can race alone against bots, which give their places to others. */
void test_bots()
{
	const std::vector<NetFileKey> no_files;
	NetRoomTimes times;
	NetFileStore store(DOWNLOADS);
	NetRoomHost room(1, times);
	room.set_tracks(tracks_named({"A", "B"}));
	room.set_game(game_of(NET_STUNTS_CLASSIC, 7));
	NetCarChoice car;
	car.id = "VETT";
	legacy_u32 now = 1000;
	CHECK(room.join("Host") == 0);
	room.choose(0, car, no_files, NET_VOTE_NONE);
	room.update(now, &store);
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_VOTING && room.room().players.size() == NET_MAX_PLAYERS);
	CHECK(room.room().player(0)->vote == NET_VOTE_NONE && !room.is_bot(0) && room.is_bot(7));

	/* A player takes the place of one of them. */
	CHECK(room.join("Real") == 7 && room.room().players.size() == NET_MAX_PLAYERS);
	room.choose(7, car, no_files, NET_VOTE_RANDOM);
	start_race(&room, &store, times, &now);
	legacy_u16 id = room.race().id;
	CHECK(room.room().player(6)->racing && !room.is_bot(7) && room.race().grid_place(0) == 7);
	room.finish(0, id, NET_OUTCOME_FINISHED, 100);
	room.finish(7, id, NET_OUTCOME_OUT, 0);
	for (legacy_u8 slot = 1; slot < 7U; ++slot) {
		room.advance(slot, slot);
		room.finish(slot, id, NET_OUTCOME_OUT, 0);
	}
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_RESULTS && room.room().player(0)->points == 10 &&
		  room.room().player(1)->points == 0);
	CHECK(net_ranking(room.room())[1].slot == 6 && net_ranking(room.room())[7].slot == 7);

	/* With fewer bots, the others leave before the next race. */
	room.set_game(game_of(NET_STUNTS_CLASSIC, 3));
	now += times.results;
	room.update(now, &store);
	room.update(now, &store);
	CHECK(room.room().players.size() == 4 && room.room().player(7) != NULL);
}

/* What the players ask for between two races, and the cars that a room admits. */
void test_choices()
{
	const std::vector<NetFileKey> no_files;
	NetRoomTimes times;
	NetFileStore store(DOWNLOADS);
	NetRoomHost room(1, times);
	room.set_tracks(tracks_named({"A", "B", "C", "D"}));
	NET_STUNTS_GAME game = game_of(NET_STUNTS_CLASSIC, 4);
	game.mode_vote = 1U;
	game.bot_level = NET_STUNTS_HARD;
	room.set_game(game);
	NetCarChoice car;
	car.id = "VETT";
	legacy_u32 now = 1000;
	for (legacy_u8 slot = 0; slot < 3U; ++slot) {
		CHECK(room.join("P") == slot);
		room.choose(slot, car, no_files, NET_VOTE_NONE);
	}
	room.update(now, &store);
	room.update(now, &store);
	CHECK(room.room().mode_open() && room.room().player(7)->level == NET_STUNTS_HARD);
	room.set_bot_level(7, NET_STUNTS_EASY);
	room.set_bot_level(0, NET_STUNTS_HARD);
	CHECK(room.room().player(7)->level == NET_STUNTS_EASY &&
		  room.room().player(6)->level == NET_STUNTS_HARD &&
		  room.room().player(0)->level != NET_STUNTS_HARD);

	/* The cars return when the room admits all of them again. */
	for (legacy_u8 rule = 0; rule < NET_CARS_RULE_COUNT; ++rule) {
		game.cars = rule;
		room.set_game(game);
		for (size_t index = 0; index < room.room().players.size(); ++index) {
			CHECK(net_cars_allow(rule, room.room().players[index].car.id));
		}
	}
	CHECK(room.room().player(7)->level == NET_STUNTS_EASY);
	game.cars = NET_CARS_ANY;
	room.set_game(game);
	CHECK(room.room().player(1)->car.id == "VETT");
	CHECK(!net_cars_allow(1, "ZZZZ") && net_cars_allow(NET_CARS_ANY, "ZZZZ"));

	/* Two votes for a mode against one. */
	room.choose(0, car, no_files, 0, NET_STUNTS_LAPS);
	room.choose(1, car, no_files, 0, NET_STUNTS_LAPS);
	room.choose(2, car, no_files, 0, NET_STUNTS_TIME_TRIAL);
	start_race(&room, &store, times, &now);
	CHECK(room.race().game.mode == NET_STUNTS_LAPS);
	std::string track = room.race().track.name;
	for (legacy_u8 slot = 0; slot < NET_MAX_PLAYERS; ++slot) {
		room.finish(slot, room.race().id, NET_OUTCOME_FINISHED, 100U + slot);
	}
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_RESULTS && room.room().rematch_open());

	/* More than half want the same race, which needs no other vote. */
	room.choose(0, car, no_files, 0, NET_VOTE_NONE, true);
	room.choose(1, car, no_files, 0, NET_VOTE_NONE, true);
	now += times.results;
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_VOTING && room.room().rematch &&
		  room.room().track_picked() && !room.room().mode_open());
	CHECK(room.room().player(0)->vote == 0 && room.room().player(2)->vote == NET_VOTE_NONE &&
		  !room.room().player(0)->rematch);
	start_race(&room, &store, times, &now);
	CHECK(room.race().track.name == track && room.race().game.mode == NET_STUNTS_LAPS);
	for (legacy_u8 slot = 0; slot < NET_MAX_PLAYERS; ++slot) {
		room.finish(slot, room.race().id, NET_OUTCOME_FINISHED, 100U + slot);
	}
	room.update(now, &store);

	/* One of three is not enough. */
	room.choose(0, car, no_files, 0, NET_VOTE_NONE, true);
	now += times.results;
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_VOTING && !room.room().rematch &&
		  !room.room().track_picked());

	room.set_ping(1, 80);
	room.set_ping(1, 82);
	CHECK(room.room().player(1)->ping == 80 && room.room().player(0)->ping == 0);
	room.set_ping(1, 90);
	CHECK(room.room().player(1)->ping == 90);
}

void test_gaps()
{
	NetGaps gaps;
	gaps.reset();
	legacy_u32 gap = 0;
	CHECK(!gaps.behind(0, 1, 0, &gap));
	/* Both at the same speed, and the second one starts two seconds later. */
	for (legacy_u32 time = 0; time <= 10000U; time += 50U) {
		gaps.add(0, 1000U + time, time);
		gaps.add(1, time < 2000U ? 1000U : time - 1000U, time);
	}
	CHECK(gaps.behind(0, 1, 10000U, &gap) && gap >= 1900U && gap <= 2100U);
	CHECK(!gaps.behind(1, 0, 10000U, &gap));
	/* A lap that appears and disappears does not count. */
	gaps.add(1, 90000U, 10050U);
	gaps.add(1, 9100U, 10100U);
	CHECK(gaps.behind(0, 1, 10100U, &gap) && gap >= 1900U && gap <= 2100U);
	gaps.add(1, 90000U, 10200U);
	gaps.add(1, 90100U, 12000U);
	CHECK(gaps.behind(1, 0, 12000U, &gap));
}

/* The names of a room never repeat, not even those of the bots. */
void test_names()
{
	std::string error;
	NetSession host(DOWNLOADS);
	CHECK(host.open(options_for(NET_MODE_HOST, "Ana"), &error));
	NetSession first(DOWNLOADS);
	NetSession second(DOWNLOADS);
	Sessions all = {&host, &first};
	CHECK(first.open(options_for(NET_MODE_CLIENT, "ana"), &error));
	CHECK(run_until(all, [&]() { return first.state() == NET_SESSION_JOINED; }));
	all.push_back(&second);
	CHECK(second.open(options_for(NET_MODE_CLIENT, "Ana"), &error));
	CHECK(run_until(all, [&]() { return second.state() == NET_SESSION_JOINED; }));
	CHECK(host.players().size() == 3 && host.players()[1].name == "PLAYER2" &&
		  host.players()[2].name == "PLAYER3");
	CHECK(second.options().name == "PLAYER3");
	CHECK(run_until(all, [&]() { return second.players()[1].ping != 0; }));
	CHECK(second.players()[0].ping == 0);
}

void test_modes()
{
	const std::vector<NetFileKey> no_files;
	NetRoomTimes times;
	NetFileStore store(DOWNLOADS);
	NetRoomHost room(1, times);
	room.set_race_settings(0, 20);
	room.set_tracks(tracks_named({"A", "B"}));
	NetCarChoice car;
	car.id = "VETT";
	for (legacy_u8 slot = 0; slot < 5U; ++slot) {
		CHECK(room.join("P") == slot);
		room.choose(slot, car, no_files, NET_VOTE_NONE);
	}
	legacy_u32 now = 1000;

	/* Three finishers end a classic race, but a penalty has to pass first. */
	room.set_game(game_of(NET_STUNTS_CLASSIC, 0));
	start_race(&room, &store, times, &now);
	legacy_u16 id = room.race().id;
	now += times.countdown + 1000U;
	room.update(now, &store);
	room.finish(0, id, NET_OUTCOME_FINISHED, 20);
	room.finish(1, id, NET_OUTCOME_FINISHED, 19);
	room.finish(2, id, NET_OUTCOME_FINISHED, 60);
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_RACING && room.room().race_clock == 1000);
	now += 2000U;
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_RESULTS && net_ranking(room.room())[0].slot == 1);

	/* A time trial keeps the best lap, also of somebody who left. */
	now += times.results;
	room.set_game(game_of(NET_STUNTS_TIME_TRIAL, 0));
	CHECK(room.room().player(1)->points == 0);
	room.update(now, &store);
	start_race(&room, &store, times, &now);
	id = room.race().id;
	CHECK(room.race().grid_place(4) == 0 && room.room().seconds_left == 124);
	room.finish(0, id, NET_OUTCOME_FINISHED, 900);
	room.finish(1, id, NET_OUTCOME_FINISHED, 800);
	room.finish(1, id, NET_OUTCOME_FINISHED, 700);
	room.finish(1, id, NET_OUTCOME_FINISHED, 1000);
	room.finish(1, id, NET_OUTCOME_OUT, 0);
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_RACING && room.room().player(1)->time == 700);
	now += times.countdown + 120000U;
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_RESULTS && net_ranking(room.room())[0].slot == 1);
	CHECK(room.room().player(1)->points == 10 && room.room().player(0)->points == 8 &&
		  room.room().player(2)->outcome == NET_OUTCOME_OUT);

	/* A cup adds the points of its races and ends with a podium. */
	room.set_game(game_of(NET_STUNTS_CUP, 0));
	for (legacy_u32 race = 1; race <= NET_STUNTS_CUP_RACES; ++race) {
		now += times.results;
		room.update(now, &store);
		start_race(&room, &store, times, &now);
		CHECK(room.room().cup_race == race);
		id = room.race().id;
		for (legacy_u8 slot = 0; slot < 5U; ++slot) {
			room.finish(slot, id, NET_OUTCOME_FINISHED, 100U - slot);
		}
		room.update(now, &store);
		CHECK(room.room().phase == NET_PHASE_RESULTS);
	}
	CHECK(net_points_ranking(room.room())[0].slot == 4 && room.room().player(4)->points == 40);
	now += times.results;
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_PODIUM);
	now += times.podium;
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_VOTING && room.room().cup_race == 0 &&
		  room.room().player(4)->points == 0);
}

NET_STUNTS_POSE pose_at(legacy_u32 tick)
{
	NET_STUNTS_POSE pose = NET_STUNTS_POSE();
	pose.tick = tick;
	pose.position[0] = static_cast<legacy_s32>(tick) * 1000;
	/* Turns through zero. */
	pose.rotation[0] = static_cast<legacy_s16>((1000U + tick * 10U) % 1024U);
	pose.progress = tick;
	return pose;
}

/* Packets that arrive late, out of order or never must still give a movement
 * without jumps. */
void test_motion()
{
	const legacy_u32 start = 0xFFFFF000U;
	NetMotion motion;
	motion.reset(20);
	NET_STUNTS_POSE pose;
	CHECK(!motion.sample(start, &pose));
	std::mt19937 random(5);
	std::vector<std::pair<legacy_u32, legacy_u32>> arrivals;
	for (legacy_u32 tick = 0; tick < 200U; ++tick) {
		if (random() % 20U != 0) {
			arrivals.push_back(std::make_pair(tick * 50U + 80U + random() % 60U, tick));
		}
	}
	std::sort(arrivals.begin(), arrivals.end());
	size_t next = 0;
	legacy_s32 previous = 0;
	for (legacy_u32 now = 0; now < 9000U; now += 10U) {
		for (; next < arrivals.size() && arrivals[next].first <= now; ++next) {
			motion.add(pose_at(arrivals[next].second), start + now);
		}
		if (!motion.sample(start + now, &pose) || now < 1000U) {
			previous = pose.position[0];
			continue;
		}
		legacy_s32 step = pose.position[0] - previous;
		previous = pose.position[0];
		CHECK(step >= 0 && step <= 600);
		legacy_s32 behind = static_cast<legacy_s32>(now) * 20 - pose.position[0];
		CHECK(behind > 1000 && behind < 8000);
		legacy_s32 angle = (1000 + pose.position[0] / 100) % 1024;
		legacy_s32 difference = (pose.rotation[0] - angle + 1024 + 512) % 1024 - 512;
		CHECK(difference >= -2 && difference <= 2);
	}
	CHECK(motion.progress() > 170U);

	/* A car that stops sending continues a little and waits. */
	motion.sample(start + 60000U, &pose);
	CHECK(pose.position[0] <= 199000 + 5000);

	/* A car that returns to the track does not travel there. */
	motion.reset(20);
	motion.add(pose_at(0), start);
	NET_STUNTS_POSE moved = pose_at(1);
	moved.life = 1;
	moved.position[0] = 900000;
	motion.add(moved, start + 50U);
	for (legacy_u32 now = 0; now < 500U; now += 10U) {
		motion.sample(start + now, &pose);
		CHECK(pose.position[0] == 0 || pose.position[0] == 900000);
	}
}

/* A whole race between two players who lack each other's files. */
void test_race()
{
	std::string error;
	NetRoomTimes times;
	times.voted = 50;
	times.draw = 50;
	times.results = 300;
	NetSession host("test-net-host");
	NetSession client("test-net-client");
	const NetBytes track_bytes = contents(NET_CLASSIC_TRACK_SIZE, enet_time_get());
	/* Bigger than everything ENet keeps on its way at once. */
	const NetBytes car_bytes = contents(700001, enet_time_get() + 1U);
	NetFileKey track;
	NetFileKey car_file;
	CHECK(host.store().add("Only Host.trk", "x", track_bytes, &track));
	CHECK(client.store().add("carzzzz.res", "x", car_bytes, &car_file));
	host.set_tracks(std::vector<NetFileKey>(1, track));
	host.set_race_settings(3, 20);
	host.set_times(times);
	NetCarChoice car;
	car.id = "COUN";
	host.choose_car(car, std::vector<NetFileKey>());
	car.id = "ZZZZ";
	client.choose_car(car, std::vector<NetFileKey>(1, car_file));
	CHECK(host.open(options_for(NET_MODE_HOST, "Host"), &error));
	CHECK(client.open(options_for(NET_MODE_CLIENT, "Client"), &error));
	Sessions both = {&host, &client};
	/* Each game says that its car is on the grid when the track is open. */
	auto on_grid = [&]() {
		host.wait_on_grid();
		client.wait_on_grid();
		return client.view().phase == NET_PHASE_RACING;
	};
	CHECK(run_until(both, [&]() { return client.view().phase == NET_PHASE_VOTING; }));
	host.vote(0);
	client.vote(NET_VOTE_RANDOM);
	CHECK(run_until(both, on_grid, 20000U));
	legacy_u16 id = client.race().id;
	CHECK(client.race().track == track && client.race().rules == 3 &&
		  client.race().frame_rate == 20);
	CHECK(client.store().find(track) && *client.store().find(track) == track_bytes);
	CHECK(host.store().find(car_file) && *host.store().find(car_file) == car_bytes);
	CHECK(host.racing(id) && client.racing(id) && !client.racing(id + 1U));
	legacy_s32 host_clock = 0;
	legacy_s32 client_clock = 0;
	CHECK(host.race_clock(&host_clock) && client.race_clock(&client_clock));
	CHECK(host_clock < 0 && host_clock > -5000 && abs(host_clock - client_clock) < 100);

	/* Each one sees the other, and somebody who arrives now sees both. */
	NetSession late("test-net-late");
	CHECK(late.open(options_for(NET_MODE_CLIENT, "Late"), &error));
	Sessions three = {&host, &client, &late};
	NET_STUNTS_POSE seen[4];
	legacy_u32 tick = 0;
	CHECK(run_until(
		three,
		[&]() {
			++tick;
			host.send_pose(0, pose_at(tick));
			client.send_pose(1, pose_at(tick + 1000U));
			/* Nobody else moves this car. */
			legacy_u32 now = enet_time_get();
			return late.showing(id) && host.pose(1, now, &seen[0]) &&
				   client.pose(0, now, &seen[1]) && late.pose(0, now, &seen[2]) &&
				   late.pose(1, now, &seen[3]);
		},
		20000U));
	CHECK(seen[0].position[0] >= 1000000 && seen[1].position[0] < 1000000 &&
		  seen[2].position[0] < 1000000 && seen[3].position[0] >= 1000000);
	CHECK(!late.racing(id) && late.store().find(track) && late.store().find(car_file));
	CHECK(late.ranking().size() == 2 && late.ranking()[0].slot == 1);

	/* Closing the race keeps the player in the room, able to come back. */
	host.leave_race();
	CHECK(!host.showing(id) && !host.racing(id) && host.can_watch());
	host.watch_race();
	CHECK(host.showing(id) && !host.racing(id));
	CHECK(run_until(three, [&]() { return late.view().player(0)->outcome == NET_OUTCOME_OUT; }));
	late.close();
	client.finish_race(1, true, 1234);
	CHECK(client.showing(id) && !client.racing(id));
	CHECK(run_until(both, [&]() { return client.view().phase == NET_PHASE_RESULTS; }));
	CHECK(net_ranking(client.view())[0].name == "Client" &&
		  net_ranking(client.view())[0].time == 1234 && client.view().player(1)->points == 10);
	CHECK(run_until(both, [&]() {
		return client.view().phase == NET_PHASE_VOTING && client.players().size() == 2U &&
			   client.view().player(1)->vote == NET_VOTE_NONE;
	}));

	/* The second race needs no transfer, and losing a player ends it. */
	host.vote(0);
	client.vote(0);
	CHECK(run_until(both, on_grid));
	CHECK(client.race().id == id + 1U);
	host.close();
	CHECK(run_until(both, [&]() { return !client.racing(client.race().id); }));
}

/* A bare ENet connection that sends whatever a test asks. */
void test_strangers(const NetBytes &bytes, bool expects_refusal)
{
	std::string error;
	NetSession host(DOWNLOADS);
	CHECK(host.open(options_for(NET_MODE_HOST, "Host"), &error));
	ENetHost *stranger = enet_host_create(NULL, 1, NET_CHANNEL_COUNT, 0, 0);
	ENetAddress address;
	enet_address_set_host(&address, "127.0.0.1");
	address.port = TEST_PORT;
	enet_host_connect(stranger, &address, NET_CHANNEL_COUNT, 0);
	bool refused = false;
	bool dropped = false;
	run_until(Sessions(1, &host), [&]() {
		ENetEvent event;
		while (enet_host_service(stranger, &event, 0) > 0) {
			if (event.type == ENET_EVENT_TYPE_CONNECT) {
				enet_peer_send(
					event.peer, NET_CHANNEL_LOBBY,
					enet_packet_create(&bytes[0], bytes.size(), ENET_PACKET_FLAG_RELIABLE));
			} else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
				NetMessage reply;
				refused =
					net_message_decode(event.packet->data, event.packet->dataLength, &reply) &&
					reply.type == NET_MESSAGE_REFUSED && reply.refusal == NET_REFUSAL_VERSION;
				enet_packet_destroy(event.packet);
			} else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
				dropped = true;
			}
		}
		return dropped;
	});
	CHECK(dropped && refused == expects_refusal && host.players().size() == 1);
	enet_host_destroy(stranger);
}

} // namespace

int main()
{
	test_options();
	test_protocol();
	if (enet_initialize() != 0) {
		printf("Cannot start ENet\n");
		return 1;
	}
	test_files();
	test_room_rules();
	test_motion();
	test_bots();
	test_modes();
	test_choices();
	test_gaps();
	test_names();
	test_room();
	test_race();
	test_host_side();
	test_rooms();
	test_recordings();
	const legacy_u8 garbage[] = {0xFF, 0, 1, 2};
	test_strangers(NetBytes(garbage, garbage + sizeof(garbage)), false);
	NetMessage future;
	future.type = NET_MESSAGE_HELLO;
	future.version = NET_PROTOCOL_VERSION + 1U;
	future.text = "Future";
	test_strangers(net_message_encode(future), true);
	enet_deinitialize();
	printf(net_test_failures == 0 ? "All online tests passed\n" : "Online tests failed\n");
	return net_test_failures == 0 ? 0 : 1;
}
