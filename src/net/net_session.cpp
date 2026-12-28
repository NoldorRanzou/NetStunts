#include "net_session.h"
#include <sstream>

namespace
{

/* Extra connections let the host answer "the room is full" instead of leaving
 * the ninth player without a reply. */
const size_t REFUSAL_PEERS = 4U;
const size_t HOST_PEERS = NET_MAX_PLAYERS - 1U + REFUSAL_PEERS;
const size_t CLIENT_PEERS = 1U;
const size_t MAX_PACKET_SIZE = 4096U;
const size_t MAX_WAITING_DATA = 65536U;
const enet_uint32 HELLO_TIMEOUT_MS = 5000U;
/* The game stops reading the network while it loads or while its window is
 * being dragged, so a short silence must not end the connection. */
const enet_uint32 SILENCE_MIN_MS = 15000U;
const enet_uint32 SILENCE_MAX_MS = 30000U;

std::string number_text(legacy_u32 value)
{
	std::ostringstream stream;
	stream << value;
	return stream.str();
}

} // namespace

NetSession::NetSession()
	: host(NULL), server(NULL), current_state(NET_SESSION_CLOSED), state_since(0),
	  own_slot(NET_HOST_SLOT)
{
	server_address.host = ENET_HOST_ANY;
	server_address.port = ENET_PORT_ANY;
}

NetSession::~NetSession()
{
	close();
}

bool NetSession::open(const NetOptions &options, std::string *error)
{
	close();
	settings = options;
	return settings.mode == NET_MODE_HOST ? open_host(error) : open_client(error);
}

bool NetSession::open_host(std::string *error)
{
	ENetAddress address;
	address.host = ENET_HOST_ANY;
	address.port = settings.port;
	host = enet_host_create(&address, HOST_PEERS, NET_CHANNEL_COUNT, 0, 0);
	if (host == NULL) {
		*error = "Cannot open port " + number_text(settings.port) +
				 ". Another program or another room may be using it.";
		return false;
	}
	host->maximumPacketSize = MAX_PACKET_SIZE;
	host->maximumWaitingData = MAX_WAITING_DATA;
	PeerRecord unused = {PEER_UNUSED, NET_HOST_SLOT, 0};
	peers.assign(host->peerCount, unused);
	own_slot = NET_HOST_SLOT;
	slots[own_slot] = settings.name;
	room_name = settings.room;
	set_state(NET_SESSION_HOSTING);
	log.push_back("Room \"" + room_name + "\" open on UDP port " + number_text(settings.port) +
				  ".");
	return true;
}

bool NetSession::open_client(std::string *error)
{
	if (enet_address_set_host(&server_address, settings.address.c_str()) != 0) {
		*error = "Cannot find the address " + settings.address + ".";
		return false;
	}
	server_address.port = settings.port;
	host = enet_host_create(NULL, CLIENT_PEERS, NET_CHANNEL_COUNT, 0, 0);
	if (host == NULL) {
		*error = "Cannot open a network connection.";
		return false;
	}
	host->maximumPacketSize = MAX_PACKET_SIZE;
	host->maximumWaitingData = MAX_WAITING_DATA;
	log.push_back("Connecting to " + settings.address + ":" + number_text(settings.port) + "...");
	begin_connection();
	return true;
}

void NetSession::close()
{
	if (host != NULL) {
		for (size_t index = 0; index < host->peerCount; ++index) {
			if (host->peers[index].state != ENET_PEER_STATE_DISCONNECTED) {
				enet_peer_disconnect_now(&host->peers[index], 0);
			}
		}
		enet_host_destroy(host);
	}
	host = NULL;
	server = NULL;
	peers.clear();
	clear_players();
	set_state(NET_SESSION_CLOSED);
}

void NetSession::update()
{
	if (host == NULL) {
		return;
	}
	ENetEvent event;
	while (enet_host_service(host, &event, 0) > 0) {
		if (current_state == NET_SESSION_HOSTING) {
			host_event(event);
		} else {
			client_event(event);
		}
		if (event.type == ENET_EVENT_TYPE_RECEIVE) {
			enet_packet_destroy(event.packet);
		}
	}
	enet_uint32 elapsed = enet_time_get() - state_since;
	switch (current_state) {
		case NET_SESSION_HOSTING:
			drop_silent_peers();
			break;
		case NET_SESSION_CONNECTING:
		case NET_SESSION_GREETING:
			if (elapsed >= NET_CONNECT_TIMEOUT_MS) {
				lose_connection("The room does not answer");
			}
			break;
		case NET_SESSION_WAITING_RETRY:
			if (elapsed >= NET_RETRY_DELAY_MS) {
				begin_connection();
			}
			break;
		default:
			break;
	}
	enet_host_flush(host);
}

std::vector<NetPlayer> NetSession::players() const
{
	std::vector<NetPlayer> result;
	for (legacy_u8 slot = 0; slot < NET_MAX_PLAYERS; ++slot) {
		if (!slots[slot].empty()) {
			NetPlayer player;
			player.slot = slot;
			player.name = slots[slot];
			result.push_back(player);
		}
	}
	return result;
}

std::string NetSession::status() const
{
	std::string count = number_text(static_cast<legacy_u32>(players().size())) + "/" +
						number_text(NET_MAX_PLAYERS) + " players";
	switch (current_state) {
		case NET_SESSION_HOSTING:
			return "Hosting \"" + room_name + "\" on port " + number_text(settings.port) + " - " +
				   count;
		case NET_SESSION_JOINED:
			return "Connected to \"" + room_name + "\" as " + slots[own_slot] + " - " + count;
		case NET_SESSION_CONNECTING:
		case NET_SESSION_GREETING:
		case NET_SESSION_WAITING_RETRY:
			return "Connecting to " + settings.address + ":" + number_text(settings.port) + "...";
		case NET_SESSION_REFUSED:
			return "The room did not let you in";
		default:
			return "Offline";
	}
}

std::vector<std::string> NetSession::take_log()
{
	std::vector<std::string> result;
	result.swap(log);
	return result;
}

void NetSession::set_state(NetSessionState state)
{
	current_state = state;
	state_since = enet_time_get();
}

void NetSession::clear_players()
{
	for (legacy_u8 slot = 0; slot < NET_MAX_PLAYERS; ++slot) {
		slots[slot].clear();
	}
	own_slot = NET_HOST_SLOT;
	room_name.clear();
}

void NetSession::send(ENetPeer *peer, const NetMessage &message)
{
	NetBytes bytes = net_message_encode(message);
	ENetPacket *packet = enet_packet_create(&bytes[0], bytes.size(), ENET_PACKET_FLAG_RELIABLE);
	if (packet != NULL && enet_peer_send(peer, NET_CHANNEL_LOBBY, packet) != 0) {
		enet_packet_destroy(packet);
	}
}

/* Host side. */

NetSession::PeerRecord &NetSession::record_of(const ENetPeer *peer)
{
	return peers[static_cast<size_t>(peer - host->peers)];
}

void NetSession::send_to_players(const NetMessage &message, const ENetPeer *except)
{
	for (size_t index = 0; index < peers.size(); ++index) {
		if (peers[index].stage == PEER_PLAYING && &host->peers[index] != except) {
			send(&host->peers[index], message);
		}
	}
}

void NetSession::refuse(ENetPeer *peer, legacy_u8 reason)
{
	NetMessage message;
	message.type = NET_MESSAGE_REFUSED;
	message.refusal = reason;
	send(peer, message);
	record_of(peer).stage = PEER_CLOSING;
	enet_peer_disconnect_later(peer, 0);
}

void NetSession::drop_silent_peers()
{
	enet_uint32 now = enet_time_get();
	for (size_t index = 0; index < peers.size(); ++index) {
		if (peers[index].stage == PEER_WAITING_HELLO &&
			now - peers[index].connected_at >= HELLO_TIMEOUT_MS) {
			peers[index].stage = PEER_CLOSING;
			enet_peer_disconnect(&host->peers[index], 0);
		}
	}
}

void NetSession::host_event(const ENetEvent &event)
{
	switch (event.type) {
		case ENET_EVENT_TYPE_CONNECT: {
			PeerRecord &record = record_of(event.peer);
			record.stage = PEER_WAITING_HELLO;
			record.connected_at = enet_time_get();
			enet_peer_timeout(event.peer, 0, SILENCE_MIN_MS, SILENCE_MAX_MS);
			break;
		}
		case ENET_EVENT_TYPE_RECEIVE:
			host_receive(event.peer, event.packet);
			break;
		case ENET_EVENT_TYPE_DISCONNECT:
			host_peer_left(event.peer);
			record_of(event.peer).stage = PEER_UNUSED;
			break;
		default:
			break;
	}
}

void NetSession::host_receive(ENetPeer *peer, const ENetPacket *packet)
{
	PeerRecord &record = record_of(peer);
	if (record.stage == PEER_CLOSING) {
		return;
	}
	NetMessage hello;
	if (record.stage != PEER_WAITING_HELLO ||
		!net_message_decode(packet->data, packet->dataLength, &hello) ||
		hello.type != NET_MESSAGE_HELLO) {
		/* Players have nothing else to say yet; this is not our game. */
		host_peer_left(peer);
		record.stage = PEER_CLOSING;
		enet_peer_disconnect(peer, 0);
		return;
	}
	if (hello.version != NET_PROTOCOL_VERSION) {
		log.push_back("A player with a different version of the game could not enter.");
		refuse(peer, NET_REFUSAL_VERSION);
		return;
	}
	legacy_u8 slot = 0;
	while (slot < NET_MAX_PLAYERS && !slots[slot].empty()) {
		++slot;
	}
	if (slot == NET_MAX_PLAYERS) {
		log.push_back(hello.text + " could not enter: the room is full.");
		refuse(peer, NET_REFUSAL_FULL);
		return;
	}
	slots[slot] = hello.text;
	record.stage = PEER_PLAYING;
	record.slot = slot;

	NetMessage welcome;
	welcome.type = NET_MESSAGE_WELCOME;
	welcome.slot = slot;
	welcome.text = room_name;
	welcome.players = players();
	send(peer, welcome);

	NetMessage joined;
	joined.type = NET_MESSAGE_PLAYER_JOINED;
	joined.slot = slot;
	joined.text = hello.text;
	send_to_players(joined, peer);
	log.push_back(hello.text + " entered the room.");
}

void NetSession::host_peer_left(ENetPeer *peer)
{
	PeerRecord &record = record_of(peer);
	if (record.stage != PEER_PLAYING) {
		return;
	}
	record.stage = PEER_CLOSING;
	log.push_back(slots[record.slot] + " left the room.");
	slots[record.slot].clear();
	NetMessage left;
	left.type = NET_MESSAGE_PLAYER_LEFT;
	left.slot = record.slot;
	send_to_players(left, peer);
}

/* Client side. */

void NetSession::begin_connection()
{
	server = enet_host_connect(host, &server_address, NET_CHANNEL_COUNT, 0);
	set_state(server != NULL ? NET_SESSION_CONNECTING : NET_SESSION_WAITING_RETRY);
}

void NetSession::lose_connection(const std::string &reason)
{
	if (server != NULL) {
		enet_peer_disconnect_now(server, 0);
		server = NULL;
	}
	clear_players();
	set_state(NET_SESSION_WAITING_RETRY);
	log.push_back(reason + ". Trying again...");
}

void NetSession::client_event(const ENetEvent &event)
{
	if (server == NULL || event.peer != server) {
		return;
	}
	switch (event.type) {
		case ENET_EVENT_TYPE_CONNECT: {
			enet_peer_timeout(server, 0, SILENCE_MIN_MS, SILENCE_MAX_MS);
			NetMessage hello;
			hello.type = NET_MESSAGE_HELLO;
			hello.text = settings.name;
			send(server, hello);
			set_state(NET_SESSION_GREETING);
			break;
		}
		case ENET_EVENT_TYPE_RECEIVE:
			client_receive(event.packet);
			break;
		case ENET_EVENT_TYPE_DISCONNECT:
			server = NULL;
			if (current_state != NET_SESSION_REFUSED) {
				lose_connection(current_state == NET_SESSION_CONNECTING
									? "The room does not answer"
									: "The connection with the room was lost");
			}
			break;
		default:
			break;
	}
}

void NetSession::client_receive(const ENetPacket *packet)
{
	NetMessage message;
	bool valid = net_message_decode(packet->data, packet->dataLength, &message);
	if (valid && current_state == NET_SESSION_GREETING && message.type == NET_MESSAGE_WELCOME) {
		own_slot = message.slot;
		room_name = message.text;
		for (size_t index = 0; index < message.players.size(); ++index) {
			slots[message.players[index].slot] = message.players[index].name;
		}
		set_state(NET_SESSION_JOINED);
		log.push_back("Entered the room \"" + room_name + "\" of " + slots[NET_HOST_SLOT] + ".");
		return;
	}
	if (valid && current_state == NET_SESSION_GREETING && message.type == NET_MESSAGE_REFUSED) {
		set_state(NET_SESSION_REFUSED);
		log.push_back(message.refusal == NET_REFUSAL_FULL
						  ? "The room is full."
						  : "The room uses a different version of the game.");
		return;
	}
	if (valid && current_state == NET_SESSION_JOINED && message.slot != own_slot) {
		if (message.type == NET_MESSAGE_PLAYER_JOINED) {
			slots[message.slot] = message.text;
			log.push_back(message.text + " entered the room.");
			return;
		}
		if (message.type == NET_MESSAGE_PLAYER_LEFT) {
			log.push_back(slots[message.slot] + " left the room.");
			slots[message.slot].clear();
			return;
		}
	}
	lose_connection("The room sent an answer that this game does not understand");
}
