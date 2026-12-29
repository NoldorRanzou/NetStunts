#include "net_rooms.h"
#include "net_options.h"
#include "net_protocol.h"
#include <atomic>
#include <random>
#include <thread>

namespace
{

const legacy_u32 ROOMS_MAGIC = 0x524E5453UL; /* "STNR" */
const legacy_u8 INFO_PLAYING = 1U;
const legacy_u8 INFO_PASSWORD = 2U;

enum SearchState { SEARCH_WORKING, SEARCH_FOUND, SEARCH_FAILED };

} // namespace

NetRoomsPacket::NetRoomsPacket(NetRoomsPacketType type)
	: position(0), packet_type(static_cast<legacy_u8>(type)), valid(true)
{
	put(ROOMS_MAGIC, LEGACY_DWORD_BYTES);
	put(packet_type, 1U);
}

NetRoomsPacket::NetRoomsPacket(const legacy_u8 *data, size_t size)
	: bytes(data, data + size), position(0), packet_type(0), valid(true)
{
	bool ours = get(LEGACY_DWORD_BYTES) == ROOMS_MAGIC;
	legacy_u8 type = static_cast<legacy_u8>(get(1U));
	packet_type = ours && valid ? type : 0U;
}

void NetRoomsPacket::put(legacy_u32 value, size_t width)
{
	for (size_t index = 0; index < width; ++index) {
		bytes.push_back(static_cast<legacy_u8>(value >> (index * LEGACY_BYTE_BITS)));
	}
}

void NetRoomsPacket::put_text(const std::string &text)
{
	std::string clean = net_clean_text(text);
	put(static_cast<legacy_u32>(clean.size()), 1U);
	bytes.insert(bytes.end(), clean.begin(), clean.end());
}

void NetRoomsPacket::put_info(const NetRoomInfo &info)
{
	put(info.version, LEGACY_WORD_BYTES);
	put(info.mode, 1U);
	put(info.source, 1U);
	put(info.players, 1U);
	put(info.bots, 1U);
	put(info.max_players, 1U);
	put(info.spectators, 1U);
	put((info.playing ? INFO_PLAYING : 0U) | (info.has_password ? INFO_PASSWORD : 0U), 1U);
	put_text(info.name);
	put_text(info.track);
}

void NetRoomsPacket::pad(size_t size)
{
	if (bytes.size() < size) {
		bytes.resize(size, 0);
	}
}

legacy_u32 NetRoomsPacket::get(size_t width)
{
	if (!valid || bytes.size() - position < width) {
		valid = false;
		return 0;
	}
	legacy_u32 value = 0;
	for (size_t index = 0; index < width; ++index) {
		value |= static_cast<legacy_u32>(bytes[position++]) << (index * LEGACY_BYTE_BITS);
	}
	return value;
}

std::string NetRoomsPacket::get_text()
{
	size_t length = get(1U);
	if (!valid || length > NET_MAX_TEXT_LENGTH || bytes.size() - position < length) {
		valid = false;
		return std::string();
	}
	std::string text(bytes.begin() + static_cast<std::vector<legacy_u8>::difference_type>(position),
					 bytes.begin() +
						 static_cast<std::vector<legacy_u8>::difference_type>(position + length));
	position += length;
	return net_clean_text(text);
}

NetRoomInfo NetRoomsPacket::get_info()
{
	NetRoomInfo info;
	info.version = static_cast<legacy_u16>(get(LEGACY_WORD_BYTES));
	info.mode = static_cast<legacy_u8>(get(1U));
	info.source = static_cast<legacy_u8>(get(1U));
	info.players = static_cast<legacy_u8>(get(1U));
	info.bots = static_cast<legacy_u8>(get(1U));
	info.max_players = static_cast<legacy_u8>(get(1U));
	info.spectators = static_cast<legacy_u8>(get(1U));
	legacy_u32 flags = get(1U);
	info.playing = (flags & INFO_PLAYING) != 0;
	info.has_password = (flags & INFO_PASSWORD) != 0;
	info.name = get_text();
	info.track = get_text();
	if (info.name.empty()) {
		valid = false;
	}
	return info;
}

void NetRoomsPacket::send(ENetSocket socket, const ENetAddress &address) const
{
	ENetBuffer buffer;
	buffer.data = const_cast<legacy_u8 *>(&bytes[0]);
	buffer.dataLength = bytes.size();
	enet_socket_send(socket, &address, &buffer, 1U);
}

/* The thread can outlive the resolver, so both share this. Whoever leaves last
 * deletes it. */
struct NetResolver::Search {
	std::string host;
	ENetAddress address;
	std::atomic<legacy_int> state;
	std::atomic<legacy_int> owners;

	static void leave(Search *search)
	{
		if (search->owners.fetch_sub(1) == 1) {
			delete search;
		}
	}
	static void run(Search *search)
	{
		bool found = enet_address_set_host(&search->address, search->host.c_str()) == 0;
		search->state = found ? SEARCH_FOUND : SEARCH_FAILED;
		leave(search);
	}
};

NetResolver::NetResolver() : search(NULL)
{
}

NetResolver::~NetResolver()
{
	forget();
}

void NetResolver::forget()
{
	if (search != NULL) {
		Search::leave(search);
		search = NULL;
	}
}

void NetResolver::start(const std::string &address)
{
	forget();
	NetOptions options;
	if (address.find(':') == std::string::npos) {
		options.address = address;
		options.port = NET_MASTER_PORT;
	} else if (!net_options_set_address(address, &options)) {
		options.address.clear();
	}
	search = new Search();
	search->host = options.address;
	search->address.port = options.port;
	search->state = options.address.empty() ? SEARCH_FAILED : SEARCH_WORKING;
	search->owners = 1;
	if (search->state == SEARCH_WORKING) {
		search->owners = 2;
		std::thread(Search::run, search).detach();
	}
}

bool NetResolver::ready(ENetAddress *address) const
{
	if (search == NULL || search->state != SEARCH_FOUND) {
		return false;
	}
	*address = search->address;
	return true;
}

bool NetResolver::failed() const
{
	return search != NULL && search->state == SEARCH_FAILED;
}

legacy_u32 net_random_number()
{
	return static_cast<legacy_u32>(std::random_device()());
}
