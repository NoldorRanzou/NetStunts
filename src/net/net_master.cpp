#include "net_master.h"
#include "net_browser.h"
#include "net_protocol.h"
#include <sstream>

namespace
{

const size_t MAX_ROOMS = 512U;
const size_t MAX_ROOMS_PER_ADDRESS = 16U;
/* The longest room of a list: address, port, numbers and two texts. */
const size_t ROOM_SIZE = 6U + 9U + 2U * (1U + NET_MAX_TEXT_LENGTH);
const size_t PACKETS_PER_UPDATE = 256U;
const legacy_int RECEIVE_BUFFER = 256 * 1024;
const size_t ADDRESS_BYTES = 4U;

legacy_u32 rotate(legacy_u32 value, legacy_u32 bits)
{
	return value << bits | value >> (LEGACY_DWORD_BYTES * LEGACY_BYTE_BITS - bits);
}

} // namespace

NetMaster::NetMaster() : socket(ENET_SOCKET_NULL)
{
	secret[0] = net_random_number();
	secret[1] = net_random_number();
}

NetMaster::~NetMaster()
{
	if (socket != ENET_SOCKET_NULL) {
		enet_socket_destroy(socket);
	}
}

bool NetMaster::open(legacy_u16 port)
{
	ENetAddress address;
	address.host = ENET_HOST_ANY;
	address.port = port;
	socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
	if (socket == ENET_SOCKET_NULL || enet_socket_bind(socket, &address) != 0) {
		return false;
	}
	enet_socket_set_option(socket, ENET_SOCKOPT_NONBLOCK, 1);
	enet_socket_set_option(socket, ENET_SOCKOPT_RCVBUF, RECEIVE_BUFFER);
	return true;
}

/* HalfSipHash-2-4 of the address. Only this server can calculate it, so it does
 * not have to remember the tokens that it gave. */
legacy_u32 NetMaster::token_of(const ENetAddress &address) const
{
	legacy_u32 v0 = secret[0];
	legacy_u32 v1 = secret[1];
	legacy_u32 v2 = secret[0] ^ 0x6C796765U;
	legacy_u32 v3 = secret[1] ^ 0x74656462U;
	/* The last word also has the length of what is hashed. */
	const legacy_u32 words[] = {address.host, 6U << 24U | address.port};
	const size_t word_count = sizeof(words) / sizeof(words[0]);
	const legacy_u32 rounds = 2U;
	const legacy_u32 final_rounds = 4U;
	for (size_t word = 0; word <= word_count; ++word) {
		bool last = word == word_count;
		v3 ^= last ? 0U : words[word];
		v2 ^= last ? 0xFFU : 0U;
		for (legacy_u32 round = 0; round < (last ? final_rounds : rounds); ++round) {
			v0 += v1;
			v1 = rotate(v1, 5U) ^ v0;
			v0 = rotate(v0, 16U);
			v2 += v3;
			v3 = rotate(v3, 8U) ^ v2;
			v0 += v3;
			v3 = rotate(v3, 7U) ^ v0;
			v2 += v1;
			v1 = rotate(v1, 13U) ^ v2;
			v2 = rotate(v2, 16U);
		}
		v0 ^= last ? 0U : words[word];
	}
	/* Zero is for those who do not have one yet. */
	legacy_u32 token = v1 ^ v3;
	return token != 0 ? token : 1U;
}

size_t NetMaster::find(const ENetAddress &address) const
{
	size_t index = 0;
	while (index < rooms.size() && (rooms[index].address.host != address.host ||
									rooms[index].address.port != address.port)) {
		++index;
	}
	return index;
}

void NetMaster::write(const legacy_char *what, const Room &room)
{
	std::ostringstream line;
	line << what << ' ' << net_address_text(room.address) << " \"" << room.info.name << "\" ("
		 << rooms.size() << " rooms)";
	log.push_back(line.str());
}

void NetMaster::remove(size_t index, const legacy_char *what)
{
	Room room = rooms[index];
	rooms.erase(rooms.begin() + static_cast<std::vector<Room>::difference_type>(index));
	write(what, room);
}

bool NetMaster::add(const ENetAddress &from, const NetRoomInfo &info)
{
	size_t index = find(from);
	if (index == rooms.size()) {
		size_t neighbors = 0;
		for (size_t other = 0; other < rooms.size(); ++other) {
			neighbors += rooms[other].address.host == from.host ? 1U : 0U;
		}
		if (rooms.size() == MAX_ROOMS || neighbors >= MAX_ROOMS_PER_ADDRESS) {
			return false;
		}
		Room room;
		room.address = from;
		room.info = info;
		rooms.push_back(room);
		write("Opened", rooms.back());
	}
	rooms[index].info = info;
	rooms[index].heard_at = enet_time_get();
	return true;
}

void NetMaster::send_list(const ENetAddress &to, legacy_u32 nonce, size_t first)
{
	first = first < rooms.size() ? first : rooms.size();
	size_t count = 0;
	NetRoomsPacket body(NET_SERVER_LIST);
	size_t header = body.size() + LEGACY_DWORD_BYTES + 2U * LEGACY_WORD_BYTES + 1U;
	while (first + count < rooms.size() &&
		   header + (count + 1U) * ROOM_SIZE <= NET_ROOMS_PACKET_SIZE) {
		++count;
	}
	body.put(nonce, LEGACY_DWORD_BYTES);
	body.put(static_cast<legacy_u32>(rooms.size()), LEGACY_WORD_BYTES);
	body.put(static_cast<legacy_u32>(first), LEGACY_WORD_BYTES);
	body.put(static_cast<legacy_u32>(count), 1U);
	for (size_t index = first; index < first + count; ++index) {
		const legacy_u8 *bytes = reinterpret_cast<const legacy_u8 *>(&rooms[index].address.host);
		for (size_t byte = 0; byte < ADDRESS_BYTES; ++byte) {
			body.put(bytes[byte], 1U);
		}
		body.put(rooms[index].address.port, LEGACY_WORD_BYTES);
		body.put_info(rooms[index].info);
	}
	body.send(socket, to);
}

void NetMaster::receive(const ENetAddress &from, NetRoomsPacket *packet)
{
	if (packet->type() == NET_MASTER_HEARTBEAT) {
		legacy_u32 token = packet->get(LEGACY_DWORD_BYTES);
		NetRoomInfo info = packet->get_info();
		if (!packet->ok()) {
			return;
		}
		legacy_u32 right_token = token_of(from);
		bool listed = token == right_token && add(from, info);
		NetRoomsPacket answer(NET_MASTER_ACK);
		answer.put(right_token, LEGACY_DWORD_BYTES);
		answer.put(listed ? 1U : 0U, 1U);
		answer.send(socket, from);
	} else if (packet->type() == NET_MASTER_GOODBYE) {
		legacy_u32 token = packet->get(LEGACY_DWORD_BYTES);
		size_t index = find(from);
		if (packet->ok() && token == token_of(from) && index < rooms.size()) {
			remove(index, "Closed");
		}
	} else if (packet->type() == NET_MASTER_QUERY && packet->size() == NET_ROOMS_PACKET_SIZE) {
		legacy_u32 nonce = packet->get(LEGACY_DWORD_BYTES);
		send_list(from, nonce, packet->get(LEGACY_WORD_BYTES));
	}
}

void NetMaster::update(legacy_u32 wait_ms)
{
	enet_uint32 condition = ENET_SOCKET_WAIT_RECEIVE;
	if (enet_socket_wait(socket, &condition, wait_ms) == 0 &&
		(condition & ENET_SOCKET_WAIT_RECEIVE) != 0) {
		for (size_t count = 0; count < PACKETS_PER_UPDATE; ++count) {
			legacy_u8 data[NET_ROOMS_PACKET_SIZE];
			ENetAddress from;
			ENetBuffer buffer;
			buffer.data = data;
			buffer.dataLength = sizeof(data);
			legacy_int size = enet_socket_receive(socket, &from, &buffer, 1U);
			if (size == 0) {
				break;
			}
			if (size > 0) {
				NetRoomsPacket packet(data, static_cast<size_t>(size));
				receive(from, &packet);
			}
		}
	}
	for (size_t index = rooms.size(); index-- > 0;) {
		if (enet_time_get() - rooms[index].heard_at > NET_ROOM_TIMEOUT_MS) {
			remove(index, "Lost");
		}
	}
}

std::vector<std::string> NetMaster::take_log()
{
	std::vector<std::string> result;
	result.swap(log);
	return result;
}
