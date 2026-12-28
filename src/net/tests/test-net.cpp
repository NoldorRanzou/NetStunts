#include "../net_options.h"
#include "../net_protocol.h"
#include "../net_session.h"
#include <stdio.h>
#include <string.h>

namespace
{

const legacy_u16 TEST_PORT = 27455U;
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

void test_protocol()
{
	NetMessage welcome;
	welcome.type = NET_MESSAGE_WELCOME;
	welcome.slot = 3;
	welcome.text = "Room";
	NetPlayer first = {0, "Ana"};
	NetPlayer second = {3, "Beto"};
	welcome.players.push_back(first);
	welcome.players.push_back(second);
	NetBytes bytes = net_message_encode(welcome);
	NetMessage read;
	CHECK(net_message_decode(&bytes[0], bytes.size(), &read));
	CHECK(read.slot == 3 && read.text == "Room" && read.players.size() == 2 &&
		  read.players[1].name == "Beto");
	/* Every shortened copy and every trailing byte is an error. */
	for (size_t size = 0; size < bytes.size(); ++size) {
		CHECK(!net_message_decode(&bytes[0], size, &read));
	}
	bytes.push_back(0);
	CHECK(!net_message_decode(&bytes[0], bytes.size(), &read));

	const legacy_u8 expected_hello[] = {1, 'S', 'T', 'N', 'L', 1, 0, 2, 'Y', 'o'};
	NetMessage hello;
	hello.type = NET_MESSAGE_HELLO;
	hello.text = "Yo";
	bytes = net_message_encode(hello);
	CHECK(bytes.size() == sizeof(expected_hello) &&
		  memcmp(&bytes[0], expected_hello, sizeof(expected_hello)) == 0);

	const legacy_u8 bad_slot[] = {NET_MESSAGE_PLAYER_LEFT, NET_MAX_PLAYERS};
	CHECK(!net_message_decode(bad_slot, sizeof(bad_slot), &read));
	const legacy_u8 control_text[] = {NET_MESSAGE_PLAYER_JOINED, 1, 1, '\n'};
	CHECK(!net_message_decode(control_text, sizeof(control_text), &read));
	const legacy_u8 repeated_slot[] = {NET_MESSAGE_WELCOME, 0, 1, 'R', 2, 0, 1, 'A', 0, 1, 'B'};
	CHECK(!net_message_decode(repeated_slot, sizeof(repeated_slot), &read));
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
	NetSession host;
	CHECK(host.open(options_for(NET_MODE_HOST, "Host"), &error));
	NetSession second_host;
	CHECK(!second_host.open(options_for(NET_MODE_HOST, "Other"), &error) && !error.empty());

	NetSession clients[NET_MAX_PLAYERS];
	Sessions all(1, &host);
	for (legacy_u8 index = 0; index + 1 < NET_MAX_PLAYERS; ++index) {
		NetSession &client = clients[index];
		all.push_back(&client);
		CHECK(client.open(options_for(NET_MODE_CLIENT, std::string("C") + char('1' + index)),
						  &error));
		CHECK(run_until(all, [&]() { return client.state() == NET_SESSION_JOINED; }));
		CHECK(client.local_slot() == index + 1 && client.room() == "Prueba");
	}
	/* The first client must have heard about everyone who came later. */
	CHECK(run_until(all, [&]() { return clients[0].players().size() == NET_MAX_PLAYERS; }));
	CHECK(host.players().size() == NET_MAX_PLAYERS && host.players()[7].name == "C7");
	CHECK(clients[0].players()[7].name == "C7" && clients[6].players()[0].name == "Host");

	/* The ninth player gets a clear answer and does not insist. */
	NetSession &ninth = clients[NET_MAX_PLAYERS - 1];
	all.push_back(&ninth);
	CHECK(ninth.open(options_for(NET_MODE_CLIENT, "C8"), &error));
	CHECK(run_until(all, [&]() { return ninth.state() == NET_SESSION_REFUSED; }));
	CHECK(host.players().size() == NET_MAX_PLAYERS);

	/* A place that someone leaves is announced and can be used again. */
	clients[2].close();
	CHECK(run_until(
		all, [&]() { return host.players().size() == 7 && clients[0].players().size() == 7; }));
	ninth.close();
	CHECK(ninth.open(options_for(NET_MODE_CLIENT, "C8"), &error));
	CHECK(run_until(all, [&]() { return ninth.state() == NET_SESSION_JOINED; }));
	CHECK(ninth.local_slot() == 3);

	/* When the host leaves, clients wait; when it returns, they come back alone. */
	host.close();
	CHECK(run_until(all, [&]() { return clients[0].state() == NET_SESSION_WAITING_RETRY; }));
	CHECK(clients[0].players().empty());
	CHECK(host.open(options_for(NET_MODE_HOST, "Host"), &error));
	CHECK(run_until(all, [&]() { return host.players().size() == NET_MAX_PLAYERS; }, 12000U));
}

/* A bare ENet connection that sends whatever a test asks. */
void test_strangers(const NetBytes &bytes, bool expects_refusal)
{
	std::string error;
	NetSession host;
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
	test_room();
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
