#include "../net_options.h"
#include "../net_protocol.h"
#include "../net_room.h"
#include "../net_session.h"
#include <stdio.h>
#include <string.h>
#include <algorithm>

namespace
{

const legacy_u16 TEST_PORT = 27455U;
/* Received files go to the build directory, where the test runs. */
const legacy_char DOWNLOADS[] = "test-net-files";
const enet_uint32 STEP_LIMIT_MS = 4000U;
const enet_uint32 STEP_WAIT_MS = 2U;
legacy_int failures;

#define CHECK(condition)                                                                           \
	do {                                                                                           \
		if (!(condition)) {                                                                        \
			printf("FAILED line %d: %s\n", __LINE__, #condition);                                  \
			++failures;                                                                            \
		}                                                                                          \
	} while (0)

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
		{"-dedicated", "1"},
	};
	for (size_t index = 0; index < wrong.size(); ++index) {
		NetOptions options;
		error.clear();
		CHECK(!parse(wrong[index], &options, &error) && !error.empty());
	}
}

NetFileKey file_key(const std::string &name, legacy_u32 size)
{
	NetFileKey key;
	key.name = name;
	key.size = size;
	key.crc = size;
	return key;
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
	room.room.players.push_back(player);
	read = check_message(room);
	const NetPlayer *beto = read.room.player(3);
	CHECK(beto != NULL && beto->name == "Beto" && beto->car.id == "COUN" && beto->racing &&
		  !beto->ready && beto->time == 70000 && beto->points == 10 && beto->car.material == 2);
	CHECK(read.room.winner == 1 && read.room.seconds_left == 300 && read.room.race_id == 7 &&
		  read.room.proposals[1] == "TWO" && read.room.player(1) == NULL);
	room.room.players[0].slot = 3;
	bytes = net_message_encode(room);
	CHECK(!net_message_decode(&bytes[0], bytes.size(), &read));

	NetMessage load;
	load.type = NET_MESSAGE_LOAD;
	load.race.id = 9;
	load.race.rules = 5;
	load.race.frame_rate = 20;
	load.race.first_slot = 3;
	load.race.track = file_key("MY TRACK.CSTRK", 5000);
	load.race.cars.push_back(NetRaceCar());
	load.race.cars[0].file = file_key("CARZZZZ.RES", 10);
	load.race.cars[0].drivers = 0x81U;
	read = check_message(load);
	CHECK(read.race.cars.size() == 1U && read.race.cars[0].file == load.race.cars[0].file &&
		  read.race.cars[0].driven_by(0) && !read.race.cars[0].driven_by(1) &&
		  read.race.cars[0].driven_by(7));
	CHECK(read.race.track == load.race.track && read.race.id == 9 && read.race.rules == 5 &&
		  read.race.frame_rate == 20 && read.race.grid_place(3) == 0 &&
		  read.race.grid_place(2) == 7);
	load.race.track = file_key("CARZZZZ.RES", 10);
	bytes = net_message_encode(load);
	CHECK(!net_message_decode(&bytes[0], bytes.size(), &read));

	const legacy_u8 expected_hello[] = {1, 'S', 'T', 'N', 'L', 3, 0, 2, 'Y', 'o'};
	NetMessage hello;
	hello.type = NET_MESSAGE_HELLO;
	hello.text = "Yo";
	bytes = net_message_encode(hello);
	CHECK(bytes.size() == sizeof(expected_hello) &&
		  memcmp(&bytes[0], expected_hello, sizeof(expected_hello)) == 0);

	const legacy_u8 bad_slot[] = {NET_MESSAGE_WELCOME, NET_MAX_PLAYERS, 1, 'R'};
	CHECK(!net_message_decode(bad_slot, sizeof(bad_slot), &read));
	const legacy_u8 control_text[] = {NET_MESSAGE_WELCOME, 1, 1, '\n'};
	CHECK(!net_message_decode(control_text, sizeof(control_text), &read));
	CHECK(net_clean_text(std::string(100, 'x')).size() == NET_MAX_TEXT_LENGTH);
}

typedef std::vector<NetSession *> Sessions;

template <typename Condition>
bool run_until(const Sessions &sessions, Condition condition, enet_uint32 limit = STEP_LIMIT_MS)
{
	enet_uint32 start = enet_time_get();
	while (enet_time_get() - start < limit) {
		for (size_t index = 0; index < sessions.size(); ++index) {
			sessions[index]->update();
		}
		if (condition()) {
			return true;
		}
		ENetSocketSet none;
		ENET_SOCKETSET_EMPTY(none);
#ifdef _WIN32
		Sleep(STEP_WAIT_MS);
#else
		enet_socketset_select(0, &none, NULL, STEP_WAIT_MS);
#endif
	}
	return false;
}

NetOptions options_for(NetMode mode, const std::string &name)
{
	NetOptions options;
	options.mode = mode;
	options.port = TEST_PORT;
	options.address = "127.0.0.1";
	options.name = name;
	options.room = "Prueba";
	return options;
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

/* One real player can race alone against invented ones. */
void test_test_drivers()
{
	const std::vector<NetFileKey> no_files;
	NetRoomTimes times;
	NetFileStore store(DOWNLOADS);
	NetRoomHost room(1, times);
	room.set_tracks(tracks_named({"A", "B"}));
	room.use_test_drivers(true);
	NetCarChoice car;
	car.id = "VETT";
	legacy_u32 now = 1000;
	CHECK(room.join("Host") == 0);
	room.choose(0, car, no_files, NET_VOTE_NONE);
	room.update(now, &store);
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_VOTING && room.room().players.size() == NET_MAX_PLAYERS);
	CHECK(room.room().player(0)->vote == NET_VOTE_NONE && room.room().seconds_left == 30);

	/* A real player takes one of their places. */
	CHECK(room.join("Real") == 7 && room.room().players.size() == NET_MAX_PLAYERS);
	room.choose(7, car, no_files, NET_VOTE_RANDOM);
	room.choose(0, car, no_files, 0);
	room.update(now, &store);
	now += times.voted;
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_DRAW);
	now += times.draw;
	room.update(now, &store);
	legacy_u16 id = room.race().id;
	room.ready(0, id);
	room.ready(7, id);
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_RACING && room.room().player(6)->racing);
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_RACING);
	room.finish(0, id, NET_OUTCOME_FINISHED, 100);
	room.finish(7, id, NET_OUTCOME_OUT, 0);
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_RESULTS && room.room().player(0)->points == 10 &&
		  room.room().player(1)->points == 0);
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
	CHECK(run_until(both, [&]() { return client.view().phase == NET_PHASE_VOTING; }));
	host.vote(0);
	client.vote(NET_VOTE_RANDOM);
	CHECK(run_until(both, [&]() { return client.view().phase == NET_PHASE_RACING; }, 20000U));
	legacy_u16 id = client.race().id;
	CHECK(client.race().track == track && client.race().rules == 3 &&
		  client.race().frame_rate == 20);
	CHECK(client.store().find(track) && *client.store().find(track) == track_bytes);
	CHECK(host.store().find(car_file) && *host.store().find(car_file) == car_bytes);
	CHECK(host.racing(id) && client.racing(id) && !client.racing(id + 1U));
	host.finish_race(id, false, 0);
	client.finish_race(id, true, 1234);
	CHECK(!host.racing(id) && !client.racing(id));
	CHECK(run_until(both, [&]() { return client.view().phase == NET_PHASE_RESULTS; }));
	CHECK(net_ranking(client.view())[0].name == "Client" &&
		  net_ranking(client.view())[0].time == 1234 && client.view().player(1)->points == 10);
	CHECK(run_until(both, [&]() {
		return client.view().phase == NET_PHASE_VOTING &&
			   client.view().player(1)->vote == NET_VOTE_NONE;
	}));

	/* The second race needs no transfer, and losing a player ends it. */
	host.vote(0);
	client.vote(0);
	CHECK(run_until(both, [&]() { return client.view().phase == NET_PHASE_RACING; }));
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
	test_test_drivers();
	test_room();
	test_race();
	const legacy_u8 garbage[] = {0xFF, 0, 1, 2};
	test_strangers(NetBytes(garbage, garbage + sizeof(garbage)), false);
	NetMessage future;
	future.type = NET_MESSAGE_HELLO;
	future.version = NET_PROTOCOL_VERSION + 1U;
	future.text = "Future";
	test_strangers(net_message_encode(future), true);
	enet_deinitialize();
	printf(failures == 0 ? "All online tests passed\n" : "Online tests failed\n");
	return failures == 0 ? 0 : 1;
}
