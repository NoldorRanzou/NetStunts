#include "net_browser.h"
#include <algorithm>
#include <sstream>

namespace
{

const legacy_u32 ANSWER_MS = 1500U;
const legacy_u32 MASTER_ATTEMPTS = 3U;
const legacy_u32 REFRESH_MS = 15000U;
const legacy_u32 PING_MS = 1000U;
const legacy_u32 PING_ATTEMPTS = 3U;
/* Each ping later in a list that is on the screen. */
const legacy_u32 PING_AGAIN_MS = 5000U;
const size_t MAX_ROOMS = 512U;
const size_t ADDRESS_BYTES = 4U;
const size_t PACKETS_PER_UPDATE = 64U;

bool same_address(const ENetAddress &left, const ENetAddress &right)
{
	return left.host == right.host && left.port == right.port;
}

bool goes_before(const NetFoundRoom &left, const NetFoundRoom &right)
{
	if (left.answered != right.answered) {
		return left.answered;
	}
	if (left.info.players != right.info.players) {
		return left.info.players > right.info.players;
	}
	/* The ping changes all the time, and the rooms would never stay still. */
	return left.info.name < right.info.name;
}

} // namespace

std::string net_address_text(const ENetAddress &address)
{
	/* ENet keeps the number as it travels, first byte first. */
	const legacy_u8 *bytes = reinterpret_cast<const legacy_u8 *>(&address.host);
	std::ostringstream text;
	for (size_t index = 0; index < ADDRESS_BYTES; ++index) {
		text << static_cast<legacy_u32>(bytes[index]) << (index + 1U < ADDRESS_BYTES ? "." : ":");
	}
	text << address.port;
	return text.str();
}

NetBrowser::NetBrowser()
	: socket(ENET_SOCKET_NULL), state(STATE_SEARCHING), nonce(0), asked_at(0), attempts(0)
{
}

NetBrowser::~NetBrowser()
{
	close();
}

void NetBrowser::open(const std::string &master_address)
{
	close();
	/* One for this object. Rooms count apart. */
	if (enet_initialize() != 0) {
		return;
	}
	socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
	if (socket == ENET_SOCKET_NULL) {
		enet_deinitialize();
		return;
	}
	enet_socket_set_option(socket, ENET_SOCKOPT_NONBLOCK, 1);
	master_name = master_address;
	refresh();
}

void NetBrowser::close()
{
	if (socket != ENET_SOCKET_NULL) {
		enet_socket_destroy(socket);
		socket = ENET_SOCKET_NULL;
		enet_deinitialize();
	}
	found.clear();
}

void NetBrowser::refresh()
{
	state = STATE_SEARCHING;
	attempts = 0;
	resolver.start(master_name);
}

void NetBrowser::ask_master(size_t first, legacy_u32 now)
{
	NetRoomsPacket packet(NET_MASTER_QUERY);
	packet.put(nonce, LEGACY_DWORD_BYTES);
	packet.put(static_cast<legacy_u32>(first), LEGACY_WORD_BYTES);
	packet.pad(NET_ROOMS_PACKET_SIZE);
	packet.send(socket, master);
	asked_at = now;
}

void NetBrowser::update(legacy_u32 now)
{
	if (socket == ENET_SOCKET_NULL) {
		return;
	}
	receive(now);
	bool waited = now - asked_at >= ANSWER_MS;
	if (state == STATE_SEARCHING && resolver.ready(&master)) {
		state = STATE_ASKING;
		waited = true;
	} else if (state == STATE_SEARCHING && resolver.failed()) {
		state = STATE_SILENT;
		asked_at = now;
	}
	if (state == STATE_ASKING && waited) {
		if (attempts == MASTER_ATTEMPTS) {
			state = STATE_SILENT;
			asked_at = now;
		} else {
			++attempts;
			nonce = net_random_number();
			ask_master(0, now);
		}
	} else if ((state == STATE_ANSWERED || state == STATE_SILENT) &&
			   now - asked_at >= REFRESH_MS) {
		refresh();
	}
	ask_rooms(now);
}

void NetBrowser::ask_rooms(legacy_u32 now)
{
	for (size_t index = 0; index < found.size(); ++index) {
		NetFoundRoom &room = found[index];
		legacy_u32 wait = room.answered || room.attempts >= PING_ATTEMPTS ? PING_AGAIN_MS : PING_MS;
		if (room.attempts != 0 && now - room.asked_at < wait) {
			continue;
		}
		++room.attempts;
		room.asked_at = now;
		room.nonce = net_random_number();
		NetRoomsPacket packet(NET_ROOM_PING);
		packet.put(room.nonce, LEGACY_DWORD_BYTES);
		packet.pad(NET_ROOM_PING_SIZE);
		packet.send(socket, room.address);
	}
}

void NetBrowser::receive(legacy_u32 now)
{
	legacy_u8 data[NET_ROOMS_PACKET_SIZE];
	for (size_t count = 0; count < PACKETS_PER_UPDATE; ++count) {
		ENetAddress from;
		ENetBuffer buffer;
		buffer.data = data;
		buffer.dataLength = sizeof(data);
		legacy_int size = enet_socket_receive(socket, &from, &buffer, 1U);
		if (size == 0) {
			return;
		}
		if (size < 0) {
			/* For example, a computer that says that nobody listens there. */
			continue;
		}
		NetRoomsPacket packet(data, static_cast<size_t>(size));
		if (packet.type() == NET_SERVER_LIST && same_address(from, master)) {
			read_list(&packet, now);
		} else if (packet.type() == NET_ROOM_PONG) {
			read_pong(&packet, from, now);
		}
	}
}

void NetBrowser::read_list(NetRoomsPacket *packet, legacy_u32 now)
{
	if (packet->get(LEGACY_DWORD_BYTES) != nonce || state != STATE_ASKING) {
		return;
	}
	size_t total = packet->get(LEGACY_WORD_BYTES);
	size_t first = packet->get(LEGACY_WORD_BYTES);
	size_t count = packet->get(1U);
	if (!packet->ok()) {
		return;
	}
	for (size_t index = 0; first == 0 && index < found.size(); ++index) {
		found[index].listed = false;
	}
	for (size_t index = 0; index < count; ++index) {
		NetFoundRoom room = NetFoundRoom();
		legacy_u8 *bytes = reinterpret_cast<legacy_u8 *>(&room.address.host);
		for (size_t byte = 0; byte < ADDRESS_BYTES; ++byte) {
			bytes[byte] = static_cast<legacy_u8>(packet->get(1U));
		}
		room.address.port = static_cast<legacy_u16>(packet->get(LEGACY_WORD_BYTES));
		room.info = packet->get_info();
		if (!packet->ok()) {
			return;
		}
		size_t position = 0;
		while (position < found.size() && !same_address(found[position].address, room.address)) {
			++position;
		}
		if (position == found.size() && position < MAX_ROOMS) {
			found.push_back(room);
		}
		if (position < found.size()) {
			found[position].info = room.info;
			found[position].listed = true;
		}
	}
	if (count != 0 && first + count < total) {
		attempts = 0;
		ask_master(first + count, now);
		return;
	}
	for (size_t index = found.size(); index-- > 0;) {
		if (!found[index].listed) {
			found.erase(found.begin() +
						static_cast<std::vector<NetFoundRoom>::difference_type>(index));
		}
	}
	state = STATE_ANSWERED;
	asked_at = now;
	sort();
}

void NetBrowser::read_pong(NetRoomsPacket *packet, const ENetAddress &from, legacy_u32 now)
{
	legacy_u32 number = packet->get(LEGACY_DWORD_BYTES);
	NetRoomInfo info = packet->get_info();
	for (size_t index = 0; packet->ok() && index < found.size(); ++index) {
		NetFoundRoom &room = found[index];
		if (same_address(room.address, from) && room.nonce == number) {
			room.answered = true;
			room.ping = now - room.asked_at;
			room.info = info;
			sort();
			return;
		}
	}
}

void NetBrowser::sort()
{
	std::stable_sort(found.begin(), found.end(), goes_before);
}

std::string NetBrowser::status() const
{
	switch (state) {
		case STATE_SILENT:
			return "The list of rooms does not answer. You can still join with an address.";
		case STATE_ANSWERED:
			return found.empty() ? "There are no rooms now. Create the first one!" : "";
		default:
			return found.empty() ? "Looking for rooms..." : "";
	}
}
