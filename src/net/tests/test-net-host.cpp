#include "../net_commands.h"
#include "../net_events.h"
#include "../net_votes.h"
#include "net_test.h"
#include <memory>

/* Everything that the host of a room can do: tracks, chat, kicks, bans, votes
 * and dedicated servers. */

namespace
{

const legacy_char BANS_FILE[] = "bans.txt";
const legacy_char CONFIG_FILE[] = "test-net-server.cfg";

std::vector<NetFileKey> three_tracks()
{
	std::vector<NetFileKey> tracks;
	const legacy_char *const names[] = {"ONE.TRK", "TWO WAYS.TRK", "SIX.TRK"};
	for (size_t index = 0; index < sizeof(names) / sizeof(names[0]); ++index) {
		tracks.push_back(file_key(names[index], NET_CLASSIC_TRACK_SIZE));
	}
	return tracks;
}

std::string all_lines(NetSession *session)
{
	std::vector<NetLogLine> lines = session->take_log();
	std::string text;
	for (size_t index = 0; index < lines.size(); ++index) {
		text += lines[index].text + "\n";
	}
	return text;
}

std::string joined(const std::vector<std::string> &lines)
{
	std::string text;
	for (size_t index = 0; index < lines.size(); ++index) {
		text += lines[index] + "\n";
	}
	return text;
}

bool has(const std::string &text, const std::string &part)
{
	return text.find(part) != std::string::npos;
}

/* The host chooses the tracks, one after another unless it says which one. */
void test_picked_tracks()
{
	const std::vector<NetFileKey> no_files;
	NetRoomTimes times;
	NetFileStore store(DOWNLOADS);
	NetRoomHost room(1, times);
	NetCarChoice car;
	car.id = "COUN";
	NET_STUNTS_GAME game = NET_STUNTS_GAME();
	game.laps = 1;
	game.minutes = 1;
	room.set_tracks(three_tracks());
	room.set_game(game);
	legacy_u32 now = 1000;
	CHECK(room.join("A") == 0 && room.join("B") == 1);
	room.choose(0, car, no_files, NET_VOTE_NONE);
	room.choose(1, car, no_files, NET_VOTE_NONE);
	room.update(now, &store);
	CHECK(!room.room().track_picked() && room.room().proposals.size() == 3);
	room.choose(0, car, no_files, 2);

	/* Another choice starts the phase again, without the votes. */
	game.host_picks = 1;
	room.set_game(game);
	CHECK(room.room().track_picked() && room.room().proposals.size() == 1 &&
		  room.room().proposals[0] == "ONE" && room.room().player(0)->vote == NET_VOTE_NONE);
	CHECK(room.pick_track("nothing").empty() && room.pick_track("two ways") == "TWO WAYS");
	CHECK(room.room().proposals[0] == "TWO WAYS");
	room.choose(0, car, no_files, 0);
	room.choose(1, car, no_files, 0);
	room.update(now, &store);
	now += times.voted;
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_DRAW && room.room().winner_slot == NET_NO_SLOT);
	now += times.picked;
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_LOADING && room.race().track.name == "TWO WAYS.TRK");
	for (legacy_u32 phase = 0; phase < 2U; ++phase) {
		room.ready(0, room.race().id);
		room.ready(1, room.race().id);
		room.update(now, &store);
	}
	CHECK(room.room().phase == NET_PHASE_RACING && room.end_race() && !room.end_race());
	CHECK(room.room().phase == NET_PHASE_RESULTS);
	room.hurry();
	now += 1U;
	room.update(now, &store);
	CHECK(room.room().track_picked() && room.room().proposals[0] == "SIX");
	CHECK(room.following_track() == "ONE.TRK");
}

/* The bots of a dedicated server do not race alone. */
void test_empty_server()
{
	const std::vector<NetFileKey> no_files;
	NetRoomTimes times;
	NetFileStore store(DOWNLOADS);
	NetRoomHost room(1, times);
	NetCarChoice car;
	car.id = "COUN";
	NET_STUNTS_GAME game = NET_STUNTS_GAME();
	game.bots = NET_STUNTS_MAX_BOTS;
	room.set_dedicated();
	room.set_tracks(three_tracks());
	room.set_game(game);
	legacy_u32 now = 1000;
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_WAITING && room.room().players.empty());
	CHECK(room.join("A") == 0);
	room.choose(0, car, no_files, NET_VOTE_NONE);
	room.update(now, &store);
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_VOTING && room.room().players.size() == 8);
	room.leave(0);
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_WAITING && room.room().players.empty());
}

/* The limit counts the bots, which still give their places. */
void test_max_players()
{
	const std::vector<NetFileKey> no_files;
	NetRoomTimes times;
	NetFileStore store(DOWNLOADS);
	NetRoomHost room(1, times);
	NetCarChoice car;
	car.id = "COUN";
	NET_STUNTS_GAME game = NET_STUNTS_GAME();
	game.bots = NET_STUNTS_MAX_BOTS;
	room.set_max_players(4U);
	room.set_tracks(three_tracks());
	room.set_game(game);
	legacy_u32 now = 1000;
	CHECK(room.join("Host") == 0);
	room.choose(0, car, no_files, NET_VOTE_NONE);
	room.update(now, &store);
	room.update(now, &store);
	CHECK(room.room().phase == NET_PHASE_VOTING && room.room().players.size() == 4U);
	for (legacy_u32 index = 0; index < 3U; ++index) {
		legacy_u8 slot = room.join("Guest");
		CHECK(slot != NET_NO_SLOT && !room.is_bot(slot) && room.room().players.size() == 4U);
	}
	CHECK(room.join("Late") == NET_NO_SLOT);
	/* With a lower limit nobody leaves, but the place of who leaves is lost. */
	room.set_max_players(3U);
	CHECK(room.room().players.size() == 4U);
	room.leave(0);
	CHECK(room.join("Late") == NET_NO_SLOT && room.room().players.size() == 3U);
	room.set_max_players(NET_MAX_PLAYERS);
	CHECK(room.join("Late") == 0);
}

void test_events()
{
	NetRace race;
	race.frame_rate = 20;
	race.game.mode = NET_STUNTS_LAPS;
	race.game.laps = 3;
	NetRoom room;
	NetPlayer player;
	player.name = "Ana";
	room.players.push_back(player);
	player.slot = 1;
	player.name = "Beto";
	player.progress = 5;
	room.players.push_back(player);
	NetRaceEvents events;
	events.begin(race);
	NET_STUNTS_POSE pose = NET_STUNTS_POSE();
	pose.tick = 1;
	pose.lap = 1;
	events.pose(room.players[0], room, pose, 0);
	CHECK(events.take().empty());
	pose.tick = 401;
	pose.lap = 2;
	pose.touched = 2;
	events.pose(room.players[0], room, pose, 100);
	std::string text = joined(events.take());
	CHECK(has(text, "Ana completed lap 1 of 3 in 0:20.05") && has(text, "Ana hit Beto."));
	pose.tick = 402;
	events.pose(room.players[0], room, pose, 200);
	CHECK(events.take().empty());
	pose.tick = 403;
	pose.touched = 0;
	pose.crash = 2;
	events.pose(room.players[0], room, pose, 300);
	pose.tick = 404;
	pose.crash = 0;
	pose.life = 1;
	events.pose(room.players[0], room, pose, 400);
	CHECK(joined(events.take()) == "Ana fell into the water.\nAna returned to the track.\n");
	std::vector<NetPlayer> ranking(room.players.rbegin(), room.players.rend());
	events.ranking(ranking, 1000);
	CHECK(events.take().empty());
	events.ranking(ranking, 3000);
	events.ranking(ranking, 9000);
	CHECK(joined(events.take()) == "Beto takes the lead.\n");
}

void test_bans()
{
	CHECK(net_address_valid("1.2.3.255") && !net_address_valid("1.2.3") &&
		  !net_address_valid("1.2.3.256") && !net_address_valid("1.2.3.4.") &&
		  !net_address_valid("a.b.c.d") && !net_address_valid(""));
	remove(BANS_FILE);
	NetBans first;
	first.load(BANS_FILE);
	CHECK(first.add("10.0.0.1", "Bad One") && !first.add("10.0.0.1", "Again") &&
		  first.add("10.0.0.2", "Other"));
	NetBans second;
	second.load(BANS_FILE);
	CHECK(second.list().size() == 2 && second.list()[0].name == "Bad One");
	CHECK(second.remove("2") == "10.0.0.2" && second.remove("2").empty());
	CHECK(second.contains("10.0.0.1") && !second.contains("10.0.0.2"));
	second.kick("10.0.0.3", 1000);
	CHECK(second.kicked("10.0.0.3", 1000 + NET_KICK_MS - 1U) &&
		  !second.kicked("10.0.0.3", 1000 + NET_KICK_MS));
	remove(BANS_FILE);
}

/* A dedicated server with two players and somebody who only watches. */
void test_server()
{
	std::string error;
	remove(BANS_FILE);
	NetSession server(DOWNLOADS);
	NetCommands commands(&server);
	NetVotes votes(&server, &commands);
	server.set_tracks(three_tracks());
	NetOptions options = options_for(NET_MODE_HOST, "");
	options.dedicated = true;
	options.password = "secret";
	CHECK(server.open(options, &error) && server.local_slot() == NET_NO_SLOT);
	CHECK(server.players().empty());

	NetSession ana(DOWNLOADS);
	NetSession beto(DOWNLOADS);
	NetSession eye(DOWNLOADS);
	Sessions all = {&server, &ana, &beto, &eye};
	NetOptions guest = options_for(NET_MODE_CLIENT, "Ana");
	CHECK(ana.open(guest, &error));
	CHECK(run_until(all, [&]() { return ana.state() == NET_SESSION_REFUSED; }));
	CHECK(has(all_lines(&server), "Ana could not enter: wrong password."));
	guest.password = "secret";
	ana.close();
	CHECK(ana.open(guest, &error));
	guest.name = "Beto";
	CHECK(beto.open(guest, &error));
	guest.name = "Eye";
	guest.spectate = true;
	CHECK(eye.open(guest, &error));
	CHECK(run_until(all, [&]() {
		return ana.players().size() == 2 && eye.players().size() == 2 &&
			   ana.view().spectators == std::vector<std::string>(1, "Eye");
	}));
	CHECK(eye.local_slot() == NET_NO_SLOT && server.people().size() == 3 &&
		  server.people()[2].number == 9 && server.people()[2].spectator);

	/* Everybody reads what one of them writes, and nobody can write too much. */
	all_lines(&beto);
	all_lines(&eye);
	ana.say("Hello, everybody");
	std::string heard;
	CHECK(run_until(all, [&]() {
		heard += all_lines(&beto);
		return has(heard, "Ana: Hello, everybody\n");
	}));
	CHECK(has(all_lines(&server), "Ana: Hello, everybody"));
	for (legacy_u32 line = 0; line < 20U; ++line) {
		eye.say("noise");
	}
	eye.say(std::string(300, 'x'));
	CHECK(run_until(all, [&]() { return has(all_lines(&server), "writes too fast"); }));
	CHECK(eye.state() == NET_SESSION_JOINED);

	CHECK(has(joined(commands.run("mode cup")), "") && server.view().game.mode == NET_STUNTS_CUP);
	CHECK(has(joined(commands.run("players")), "1  Ana  127.0.0.1"));
	CHECK(commands.run("trackvote off").empty() && server.view().game.host_picks == 1);
	CHECK(commands.run("TRACK 3").empty() && server.view().proposals[0] == "SIX");
	CHECK(has(joined(commands.run("laps 10")), "from 1 to 9"));
	CHECK(has(joined(commands.run("dance")), "no command DANCE"));
	CHECK(has(joined(commands.run("help")), "BANLIST"));

	/* More than half of the players decide. */
	commands.votes_allowed = true;
	server.take_requests();
	ana.say("!mode laps");
	CHECK(run_until(all, [&]() {
		votes.update(enet_time_get());
		return has(all_lines(&beto), "Write !yes or !no");
	}));
	CHECK(server.view().game.mode == NET_STUNTS_CUP);
	beto.say("!yes");
	CHECK(run_until(all, [&]() {
		votes.update(enet_time_get());
		return ana.view().game.mode == NET_STUNTS_LAPS;
	}));

	/* A kick lasts a while, and a ban stays. */
	commands.run("KICK beto");
	CHECK(run_until(all, [&]() { return beto.state() == NET_SESSION_REFUSED; }));
	CHECK(run_until(all, [&]() { return ana.players().size() == 1; }));
	beto.close();
	CHECK(beto.open(options_for(NET_MODE_CLIENT, "Beto"), &error));
	CHECK(run_until(all, [&]() { return beto.state() == NET_SESSION_REFUSED; }));
	CHECK(has(joined(commands.run("BAN 127.0.0.1")), "can no longer enter"));
	CHECK(run_until(all, [&]() {
		return ana.state() == NET_SESSION_REFUSED && eye.state() == NET_SESSION_REFUSED;
	}));
	CHECK(server.people().empty() && has(joined(commands.run("BANLIST")), "127.0.0.1"));
	CHECK(has(joined(commands.run("UNBAN 1")), "can enter again"));
	ana.close();
	guest.spectate = false;
	guest.name = "Ana";
	CHECK(ana.open(guest, &error));
	CHECK(run_until(all, [&]() { return ana.state() == NET_SESSION_JOINED; }));
	remove(BANS_FILE);
}

void test_config()
{
	std::string error;
	NetSession server(DOWNLOADS);
	NetCommands commands(&server);
	NetOptions options = options_for(NET_MODE_HOST, "");
	options.dedicated = true;
	CHECK(server.open(options, &error));
	/* The file that it creates changes nothing. */
	remove(CONFIG_FILE);
	CHECK(commands.run_file(CONFIG_FILE).empty() && commands.run_file(CONFIG_FILE).empty());
	FILE *file = fopen(CONFIG_FILE, "w");
	fputs("# comment\r\nROOM My room\r\nLAPS 7\nCONFIG RELOAD\nMAXSPEC 2\n", file);
	fputs("MAXPLAYERS 3\nMAXPLAYERS 9\n", file);
	fclose(file);
	commands.run_file(CONFIG_FILE);
	CHECK(server.room() == "My room" && server.view().game.laps == 7 &&
		  server.spectator_limit() == 2 && server.player_limit() == 3);
	NET_STUNTS_REQUEST request;
	CHECK(!commands.take_request(&request));
	commands.run("quit");
	CHECK(commands.take_request(&request) && request.type == NET_STUNTS_REQUEST_QUIT);
	remove(CONFIG_FILE);
}

} // namespace

void test_host_side()
{
	test_picked_tracks();
	test_empty_server();
	test_max_players();
	test_events();
	test_bans();
	test_server();
	test_config();
}
