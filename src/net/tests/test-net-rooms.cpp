#include "../net_announcer.h"
#include "../net_browser.h"
#include "../net_master.h"
#include "../net_release.h"
#include "../net_upnp.h"
#include "net_test.h"
#include <thread>

/* The public list of rooms: master server, host and list, all in this computer. */

namespace
{

const legacy_u16 MASTER_PORT = 27456U;
const legacy_char MASTER_ADDRESS[] = "127.0.0.1:27456";

NetRoomInfo test_info()
{
	NetRoomInfo info;
	info.version = NET_PROTOCOL_VERSION;
	info.mode = NET_STUNTS_CUP;
	info.source = NET_SOURCE_DEDICATED;
	info.players = 3U;
	info.bots = 2U;
	info.max_players = NET_MAX_PLAYERS;
	info.spectators = 1U;
	info.playing = true;
	info.has_password = true;
	info.name = "Room one";
	info.track = "DEFAULT";
	return info;
}

void test_packets()
{
	/* Every shorter one is wrong, and reading it is safe. */
	const legacy_u8 letters[] = {'S', 'T', 'N', 'R', NET_ROOM_PONG, 1, 2, 3};
	for (size_t size = 0; size <= sizeof(letters); ++size) {
		NetRoomsPacket wrong(letters, size);
		wrong.get(LEGACY_DWORD_BYTES);
		wrong.get_info();
		CHECK(!wrong.ok());
	}
	const legacy_u8 other[] = {'S', 'T', 'N', 'L', NET_ROOM_PONG};
	CHECK(NetRoomsPacket(other, sizeof(other)).type() == 0);
}

void send_from(ENetSocket socket, const NetRoomsPacket &packet, NetMaster *master)
{
	ENetAddress address;
	enet_address_set_host(&address, "127.0.0.1");
	address.port = MASTER_PORT;
	packet.send(socket, address);
	master->update(STEP_WAIT_MS * 10U);
}

/* A room only enters the list after repeating what the master server sent. */
void test_token(NetMaster *master)
{
	ENetSocket socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
	NetRoomsPacket first(NET_MASTER_HEARTBEAT);
	first.put(0, LEGACY_DWORD_BYTES);
	first.put_info(test_info());
	send_from(socket, first, master);
	CHECK(master->room_count() == 0);
	legacy_u8 data[NET_ROOMS_PACKET_SIZE];
	ENetBuffer buffer;
	buffer.data = data;
	buffer.dataLength = sizeof(data);
	ENetAddress from;
	legacy_int size = enet_socket_receive(socket, &from, &buffer, 1U);
	CHECK(size > 0);
	NetRoomsPacket answer(data, static_cast<size_t>(size > 0 ? size : 0));
	legacy_u32 token = answer.get(LEGACY_DWORD_BYTES);
	CHECK(answer.type() == NET_MASTER_ACK && answer.get(1U) == 0 && token != 0);
	NetRoomsPacket second(NET_MASTER_HEARTBEAT);
	second.put(token, LEGACY_DWORD_BYTES);
	second.put_info(test_info());
	send_from(socket, second, master);
	CHECK(master->room_count() == 1U);
	/* A question without its padding has no answer. */
	enet_socket_receive(socket, &from, &buffer, 1U);
	NetRoomsPacket small(NET_MASTER_QUERY);
	small.put(1U, LEGACY_DWORD_BYTES);
	small.put(0, LEGACY_WORD_BYTES);
	send_from(socket, small, master);
	enet_socket_set_option(socket, ENET_SOCKOPT_NONBLOCK, 1);
	buffer.dataLength = sizeof(data);
	CHECK(enet_socket_receive(socket, &from, &buffer, 1U) == 0);
	NetRoomsPacket goodbye(NET_MASTER_GOODBYE);
	goodbye.put(token + 1U, LEGACY_DWORD_BYTES);
	send_from(socket, goodbye, master);
	CHECK(master->room_count() == 1U);
	NetRoomsPacket right(NET_MASTER_GOODBYE);
	right.put(token, LEGACY_DWORD_BYTES);
	send_from(socket, right, master);
	CHECK(master->room_count() == 0 && master->take_log().size() == 2U);
	enet_socket_destroy(socket);
}

void test_list(NetMaster *master)
{
	std::string error;
	NetSession host(DOWNLOADS);
	NetSession guest(DOWNLOADS);
	CHECK(host.open(options_for(NET_MODE_HOST, "Ana"), &error));
	NetAnnouncer announcer;
	announcer.open(host.network(), MASTER_ADDRESS);
	NetBrowser browser;
	browser.open(MASTER_ADDRESS);
	Sessions all;
	all.push_back(&host);
	all.push_back(&guest);
	std::string news;
	bool listed = true;
	NetRoomInfo info = test_info();
	struct Step {
		static void run(NetMaster *master, NetAnnouncer *announcer, NetBrowser *browser,
						const NetRoomInfo &info, bool listed)
		{
			master->update(0);
			announcer->update(info, listed, enet_time_get());
			browser->update(enet_time_get());
		}
	};
	CHECK(run_until(all, [&]() {
		Step::run(master, &announcer, &browser, info, listed);
		news += announcer.take_news();
		return master->room_count() == 1U;
	}));
	/* The list may have asked before the room was there. */
	browser.refresh();
	CHECK(run_until(all, [&]() {
		Step::run(master, &announcer, &browser, info, listed);
		news += announcer.take_news();
		return browser.rooms().size() == 1U && browser.rooms()[0].answered && !news.empty();
	}));
	CHECK(browser.status().empty());
	if (!browser.rooms().empty()) {
		const NetFoundRoom &room = browser.rooms()[0];
		CHECK(room.info.name == "Room one" && room.info.track == "DEFAULT" &&
			  room.info.mode == NET_STUNTS_CUP && room.info.players == 3U &&
			  room.info.bots == 2U && room.info.has_password && room.info.playing &&
			  room.info.version == NET_PROTOCOL_VERSION);
		/* The address of the list is good to enter. */
		NetOptions options = options_for(NET_MODE_CLIENT, "Beto");
		CHECK(net_options_set_address(net_address_text(room.address), &options));
		CHECK(options.address == "127.0.0.1" && options.port == TEST_PORT);
		CHECK(guest.open(options, &error));
		CHECK(run_until(all, [&]() { return guest.state() == NET_SESSION_JOINED; }));
	}
	listed = false;
	CHECK(run_until(all, [&]() {
		Step::run(master, &announcer, &browser, info, listed);
		return master->room_count() == 0;
	}));
	browser.refresh();
	CHECK(run_until(all, [&]() {
		Step::run(master, &announcer, &browser, info, listed);
		return browser.rooms().empty();
	}));
	announcer.close();
}

void test_release()
{
	CHECK(net_version_is_newer("1.0", "0.9") && net_version_is_newer("0.10", "0.9") &&
		  net_version_is_newer("1.0.1", "1.0") && !net_version_is_newer("1.0", "1.0.0") &&
		  !net_version_is_newer("0.5", "0.10"));
	const std::string digest(64U, 'a');
	const std::string json =
		"{\"name\": \"v0.6\", \"tag_name\":\"v0.6\", \"body\": \"\\\"tag_name\\\": 1\", \"assets\":"
		" [{\"name\":\"other.zip\",\"size\":3,\"digest\":\"sha256:0\"},"
		"{\"name\":\"Game-0.6-win64.zip\",\"size\":1234,\"digest\":\"sha256:" +
		digest + "\"}]}";
	NetRelease release;
	CHECK(net_release_read(json, "0.5", "Game-", "-win64.zip", &release));
	CHECK(release.version == "0.6" && release.tag == "v0.6" && release.size == 1234U &&
		  release.file == "Game-0.6-win64.zip" && release.sha256 == digest);
	CHECK(!net_release_read(json, "0.6", "Game-", "-win64.zip", &release));
	CHECK(!net_release_read(json, "0.5", "Server-", "-win64.zip", &release));
	for (size_t size = 0; size + 5U < json.size(); ++size) {
		CHECK(!net_release_read(json.substr(0, size), "0.5", "Game-", "-win64.zip", &release));
	}
}

/* A router that answers in this computer. */
class FakeRouter
{
	public:
	std::string last_order;
	std::string external;
	/* The error of the next order to open, or an empty text. */
	std::string error;
	legacy_u32 opened;
	legacy_u32 closed;

	FakeRouter() : external("203.0.113.9"), opened(0), closed(0)
	{
		ENetAddress address;
		enet_address_set_host_ip(&address, "127.0.0.1");
		address.port = ROUTER_PORT;
		search = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
		server = enet_socket_create(ENET_SOCKET_TYPE_STREAM);
		enet_socket_set_option(search, ENET_SOCKOPT_NONBLOCK, 1);
		enet_socket_set_option(server, ENET_SOCKOPT_NONBLOCK, 1);
		CHECK(enet_socket_bind(search, &address) == 0 && enet_socket_bind(server, &address) == 0 &&
			  enet_socket_listen(server, -1) == 0);
		net_upnp_search_at(address);
	}
	~FakeRouter()
	{
		enet_socket_destroy(search);
		enet_socket_destroy(server);
	}
	void update()
	{
		legacy_char bytes[4096];
		ENetBuffer buffer;
		buffer.data = bytes;
		buffer.dataLength = sizeof(bytes);
		ENetAddress from;
		if (enet_socket_receive(search, &from, &buffer, 1) > 0) {
			/* The first one is a trap: it sends to another computer. */
			say(search, "HTTP/1.1 200 OK\r\nLOCATION: http://10.1.2.3:1/x\r\n\r\n", &from);
			say(search, "HTTP/1.1 200 OK\r\nLocation: http://127.0.0.1:27193/a.xml\r\n\r\n", &from);
		}
		ENetSocket client = enet_socket_accept(server, NULL);
		if (client == ENET_SOCKET_NULL) {
			return;
		}
		enet_uint32 condition = ENET_SOCKET_WAIT_RECEIVE;
		enet_socket_wait(client, &condition, 1000U);
		legacy_int count = enet_socket_receive(client, NULL, &buffer, 1);
		say(client, answer(std::string(bytes, count > 0 ? static_cast<size_t>(count) : 0U)), NULL);
		enet_socket_shutdown(client, ENET_SOCKET_SHUTDOWN_WRITE);
		enet_socket_destroy(client);
	}

	private:
	static const legacy_u16 ROUTER_PORT = 27193U;
	ENetSocket search;
	ENetSocket server;

	static void say(ENetSocket socket, const std::string &text, const ENetAddress *address)
	{
		ENetBuffer buffer;
		buffer.data = const_cast<legacy_char *>(text.data());
		buffer.dataLength = text.size();
		enet_socket_send(socket, address, &buffer, 1);
	}
	std::string answer(const std::string &request)
	{
		if (request.compare(0, 11U, "GET /a.xml ") == 0) {
			/* In two pieces. */
			return "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n9\r\n<service>\r\n"
				   "7a\r\n<serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>"
				   "<controlURL>/control</controlURL><x>12345</x></service>\r\n0\r\n\r\n";
		}
		if (request.compare(0, 14U, "POST /control ") != 0) {
			return "HTTP/1.1 404 No\r\n\r\n";
		}
		if (request.find("#GetExternalIPAddress\"") != std::string::npos) {
			return "HTTP/1.1 200 OK\r\n\r\n<NewExternalIPAddress>" + external +
				   "</NewExternalIPAddress>";
		}
		if (request.find("#DeletePortMapping\"") != std::string::npos) {
			++closed;
			return "HTTP/1.1 200 OK\r\n\r\n";
		}
		last_order = request;
		if (!error.empty()) {
			std::string code = error;
			error.clear();
			return "HTTP/1.1 500 Error\r\n\r\n<errorCode>" + code + "</errorCode>";
		}
		++opened;
		return "HTTP/1.1 200 OK\r\n\r\n";
	}
};

std::string open_with(FakeRouter *router, NetPortOpener *opener)
{
	opener->open(27001U);
	Sessions none;
	std::string news;
	CHECK(run_until(none, [&]() {
		router->update();
		news = opener->take_news();
		return !news.empty();
	}));
	return news;
}

void test_router()
{
	ENetAddress address;
	std::string path;
	CHECK(net_upnp_read_url("HTTP://192.168.0.1:5000/a/b", &address, &path) &&
		  address.port == 5000U && path == "/a/b");
	CHECK(net_upnp_read_url("http://192.168.0.1", &address, &path) && address.port == 80U &&
		  path == "/");
	CHECK(!net_upnp_read_url("https://192.168.0.1/", &address, &path) &&
		  !net_upnp_read_url("http://192.168.0.1:70000/", &address, &path) &&
		  !net_upnp_read_url("http://example/", &address, &path) &&
		  !net_upnp_read_url("", &address, &path));
	CHECK(net_upnp_is_public("203.0.113.9") && net_upnp_is_public("172.32.0.1") &&
		  !net_upnp_is_public("172.31.0.1") && !net_upnp_is_public("100.70.1.1") &&
		  !net_upnp_is_public("192.168.1.2") && !net_upnp_is_public("x"));
	NetRouterService service;
	CHECK(!net_upnp_read_description("<service><serviceType>:WANIPConnection:1", &service));

	FakeRouter router;
	NetPortOpener opener;
	std::string news = open_with(&router, &opener);
	CHECK(news.find("203.0.113.9:27001") != std::string::npos && router.opened == 1U);
	CHECK(router.last_order.find("<NewInternalClient>127.0.0.1<") != std::string::npos &&
		  router.last_order.find("<NewExternalPort>27001<") != std::string::npos);
	/* Closing waits for the router, which here needs its own turn. */
	std::thread closing([&]() { opener.close(); });
	Sessions none;
	CHECK(run_until(none, [&]() {
		router.update();
		return router.closed == 1U;
	}));
	closing.join();
	/* It only opens ports without an end. */
	router.error = "725";
	router.external = "100.64.0.9";
	news = open_with(&router, &opener);
	CHECK(router.opened == 2U && news.find("shares the address") != std::string::npos);
	CHECK(router.last_order.find("<NewLeaseDuration>0<") != std::string::npos);
	router.error = "718";
	news = open_with(&router, &opener);
	CHECK(news.find("Another computer") != std::string::npos);
}

} // namespace

void test_rooms()
{
	test_release();
	test_router();
	NetMaster master;
	CHECK(master.open(MASTER_PORT));
	test_packets();
	test_token(&master);
	test_list(&master);
}
