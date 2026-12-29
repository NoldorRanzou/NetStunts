#include "net_announcer.h"

namespace
{

const legacy_u32 RESOLVE_AGAIN_MS = 300000U;
const legacy_u32 SILENCE_MS = 30000U;
/* ENet does not tell its callback who owns the host. */
NetAnnouncer *current;

} // namespace

NetAnnouncer::NetAnnouncer()
	: host(NULL), known(false), announced(false), accepted(false), unanswered_told(false),
	  token(0), sent_at(0), silent_since(0), resolved_at(0)
{
}

NetAnnouncer::~NetAnnouncer()
{
	close();
}

void NetAnnouncer::open(ENetHost *room_host, const std::string &master_address)
{
	close();
	host = room_host;
	master_name = master_address;
	current = this;
	host->intercept = intercept;
	resolver.start(master_name);
	resolved_at = enet_time_get();
}

void NetAnnouncer::close()
{
	if (host == NULL) {
		return;
	}
	send_goodbye();
	host->intercept = NULL;
	host = NULL;
	current = NULL;
	known = false;
	token = 0;
}

void NetAnnouncer::send_goodbye()
{
	if (announced && token != 0) {
		NetRoomsPacket packet(NET_MASTER_GOODBYE);
		packet.put(token, LEGACY_DWORD_BYTES);
		packet.send(host->socket, master);
	}
	announced = false;
	accepted = false;
}

void NetAnnouncer::update(const NetRoomInfo &info, bool listed, legacy_u32 now)
{
	if (host == NULL) {
		return;
	}
	room = info;
	if (!listed) {
		send_goodbye();
		return;
	}
	if (resolver.ready(&master)) {
		known = true;
	}
	/* The number of a home server can change from one day to another. */
	bool silent = announced && now - silent_since >= SILENCE_MS;
	if ((resolver.failed() || silent) && now - resolved_at >= RESOLVE_AGAIN_MS) {
		resolver.start(master_name);
		resolved_at = now;
	}
	if ((resolver.failed() || silent) && !unanswered_told) {
		unanswered_told = true;
		news = "The public list of rooms does not answer. Others can enter with the address.";
	}
	if (!known || (announced && now - sent_at < NET_HEARTBEAT_MS)) {
		return;
	}
	if (!announced) {
		silent_since = now;
	}
	NetRoomsPacket packet(NET_MASTER_HEARTBEAT);
	packet.put(token, LEGACY_DWORD_BYTES);
	packet.put_info(room);
	packet.send(host->socket, master);
	announced = true;
	sent_at = now;
}

std::string NetAnnouncer::take_news()
{
	std::string result;
	result.swap(news);
	return result;
}

legacy_int NetAnnouncer::intercept(ENetHost *host, ENetEvent *)
{
	return current != NULL &&
		   current->receive(host->receivedAddress, host->receivedData, host->receivedDataLength);
}

/* Returns true if it was not a message of ENet. */
bool NetAnnouncer::receive(const ENetAddress &from, const legacy_u8 *data, size_t size)
{
	NetRoomsPacket packet(data, size);
	if (packet.type() == 0) {
		return false;
	}
	if (packet.type() == NET_ROOM_PING && packet.size() >= NET_ROOM_PING_SIZE) {
		legacy_u32 nonce = packet.get(LEGACY_DWORD_BYTES);
		if (!room.name.empty()) {
			NetRoomsPacket answer(NET_ROOM_PONG);
			answer.put(nonce, LEGACY_DWORD_BYTES);
			answer.put_info(room);
			answer.send(host->socket, from);
		}
	}
	bool from_master = known && from.host == master.host && from.port == master.port;
	if (packet.type() == NET_MASTER_ACK && from_master) {
		legacy_u32 new_token = packet.get(LEGACY_DWORD_BYTES);
		bool listed = packet.get(1U) != 0;
		if (!packet.ok()) {
			return true;
		}
		silent_since = enet_time_get();
		unanswered_told = false;
		if (new_token != token) {
			/* Repeat it at once. */
			token = new_token;
			sent_at -= NET_HEARTBEAT_MS;
		}
		if (listed && !accepted) {
			news = "The room is in the public list.";
		}
		accepted = listed;
	}
	return true;
}
