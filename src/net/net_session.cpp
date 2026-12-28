#include "net_session.h"
#include <algorithm>
#include <sstream>

namespace
{

/* Extra connections let the host answer "the room is full" instead of leaving
 * the ninth player without a reply. */
const size_t REFUSAL_PEERS = 4U;
const size_t HOST_PEERS = NET_MAX_PLAYERS - 1U + REFUSAL_PEERS;
const size_t CLIENT_PEERS = 1U;
const size_t MAX_PACKET_SIZE = 4096U;
const size_t MAX_WAITING_DATA = 262144U;
/* Blocks handed to ENet at a time, so other messages never wait long. */
const size_t FILE_BLOCKS_PER_UPDATE = 16U;
const enet_uint32 HELLO_TIMEOUT_MS = 5000U;
/* The game stops reading the network while it loads or while its window is
 * being dragged, so a short silence must not end the connection. */
const enet_uint32 SILENCE_MIN_MS = 15000U;
const enet_uint32 SILENCE_MAX_MS = 30000U;
const enet_uint32 MS_PER_SECOND = 1000U;

std::string number_text(legacy_u32 value)
{
	std::ostringstream stream;
	stream << value;
	return stream.str();
}

} // namespace

NetSession::NetSession(const std::string &download_directory)
	: host(NULL), server(NULL), current_state(NET_SESSION_CLOSED), state_since(0),
	  own_slot(NET_HOST_SLOT), received_at(0), files(download_directory), driving_rules(0),
	  frame_rate(0), own_vote(NET_VOTE_NONE), ready_race(0), finished_race(0)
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
	peers.assign(host->peerCount, PeerRecord());
	rules.reset(new NetRoomHost(std::random_device()(), times));
	rules->set_tracks(tracks);
	rules->set_race_settings(driving_rules, frame_rate);
	own_slot = rules->join(settings.name);
	rules->use_test_drivers(settings.test_drivers);
	send_choice();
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
	rules.reset();
	clear_room();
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
			host_update();
			break;
		case NET_SESSION_JOINED:
			update_loading();
			move_files(server, &server_transfer);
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

const NetRoom &NetSession::view() const
{
	return rules ? rules->room() : received_room;
}

legacy_u32 NetSession::seconds_left() const
{
	legacy_u32 left = view().seconds_left;
	if (!rules) {
		legacy_u32 passed = (enet_time_get() - received_at) / MS_PER_SECOND;
		left = left > passed ? left - passed : 0;
	}
	return left;
}

void NetSession::set_tracks(const std::vector<NetFileKey> &available)
{
	tracks = available;
	if (rules) {
		rules->set_tracks(tracks);
	}
}

void NetSession::set_race_settings(legacy_u16 race_rules, legacy_u8 race_frame_rate)
{
	driving_rules = race_rules;
	frame_rate = race_frame_rate;
	if (rules) {
		rules->set_race_settings(driving_rules, frame_rate);
	}
}

void NetSession::set_times(const NetRoomTimes &room_times)
{
	times = room_times;
}

void NetSession::choose_car(const NetCarChoice &car, const std::vector<NetFileKey> &car_files)
{
	own_car = car;
	own_files = car_files;
	send_choice();
}

void NetSession::vote(legacy_u8 choice)
{
	own_vote = choice;
	send_choice();
}

void NetSession::send_choice()
{
	if (own_car.id.empty()) {
		return;
	}
	if (rules) {
		rules->choose(own_slot, own_car, own_files, own_vote);
	} else if (current_state == NET_SESSION_JOINED) {
		NetMessage message;
		message.type = NET_MESSAGE_CHOICE;
		message.car = own_car;
		message.files = own_files;
		message.vote = own_vote;
		send(server, message);
	}
}

bool NetSession::racing(legacy_u16 race_id) const
{
	const NetRoom &room = view();
	const NetPlayer *player = room.player(own_slot);
	return player != NULL && player->racing && finished_race != race_id &&
		   room.phase == NET_PHASE_RACING && room.race_id == race_id && current_race.id == race_id;
}

void NetSession::finish_race(legacy_u16 race_id, bool finished, legacy_u32 time)
{
	if (!racing(race_id)) {
		return;
	}
	finished_race = race_id;
	NetMessage message;
	message.type = NET_MESSAGE_RESULT;
	message.race.id = race_id;
	message.outcome = finished ? NET_OUTCOME_FINISHED : NET_OUTCOME_OUT;
	message.time = time;
	if (rules) {
		rules->finish(own_slot, race_id, message.outcome, time);
	} else {
		send(server, message);
	}
}

bool NetSession::race_uses(const NetFileKey &key) const
{
	bool found = current_race.track == key;
	for (size_t index = 0; !found && index < current_race.cars.size(); ++index) {
		found = current_race.cars[index].file == key;
	}
	return found;
}

std::vector<NetFileKey> NetSession::missing_files() const
{
	std::vector<NetFileKey> missing;
	if (!files.find(current_race.track)) {
		missing.push_back(current_race.track);
	}
	for (size_t index = 0; index < current_race.cars.size(); ++index) {
		if (!files.find(current_race.cars[index].file)) {
			missing.push_back(current_race.cars[index].file);
		}
	}
	return missing;
}

void NetSession::download_progress(legacy_u32 *received, legacy_u32 *total) const
{
	*total = current_race.track.size;
	for (size_t index = 0; index < current_race.cars.size(); ++index) {
		*total += current_race.cars[index].file.size;
	}
	*received = *total;
	std::vector<NetFileKey> missing = missing_files();
	for (size_t index = 0; index < missing.size(); ++index) {
		*received -= missing[index].size - server_transfer.received(missing[index]);
	}
}

/* Say once that everything for this race is here. */
void NetSession::update_loading()
{
	const NetRoom &room = view();
	const NetPlayer *player = room.player(own_slot);
	if (room.phase != NET_PHASE_LOADING || player == NULL || !player->racing ||
		current_race.id != room.race_id || ready_race == room.race_id || !missing_files().empty()) {
		return;
	}
	ready_race = room.race_id;
	if (rules) {
		rules->ready(own_slot, ready_race);
	} else {
		NetMessage message;
		message.type = NET_MESSAGE_READY;
		message.race.id = ready_race;
		send(server, message);
	}
}

void NetSession::move_files(ENetPeer *peer, NetTransfer *transfer)
{
	std::vector<NetMessage> messages = transfer->take_requests();
	for (size_t index = 0; index < messages.size(); ++index) {
		send(peer, messages[index]);
	}
	/* Wait until the last blocks left, or they would pile up in memory. */
	if (enet_list_empty(&peer->outgoingCommands) &&
		enet_list_empty(&peer->outgoingSendReliableCommands)) {
		messages = transfer->take_blocks(FILE_BLOCKS_PER_UPDATE);
		for (size_t index = 0; index < messages.size(); ++index) {
			send(peer, messages[index]);
		}
	}
}

void NetSession::log_changes(const NetRoom &before, const NetRoom &after)
{
	for (legacy_u8 slot = 0; slot < NET_MAX_PLAYERS; ++slot) {
		const NetPlayer *old_player = before.player(slot);
		const NetPlayer *new_player = after.player(slot);
		bool same =
			old_player != NULL && new_player != NULL && old_player->name == new_player->name;
		if (old_player != NULL && !same) {
			log.push_back(old_player->name + " left the room.");
		}
		if (new_player != NULL && !same) {
			log.push_back(new_player->name + " entered the room.");
		}
	}
	if (before.phase == after.phase) {
		return;
	}
	if (after.phase == NET_PHASE_DRAW) {
		log.push_back("Next track: " + after.proposals[after.winner] + ".");
	} else if (after.phase == NET_PHASE_RACING) {
		log.push_back("The race starts.");
	}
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
			return "Connected to \"" + room_name + "\" as " + settings.name + " - " + count;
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

void NetSession::clear_room()
{
	received_room = NetRoom();
	current_race = NetRace();
	server_transfer = NetTransfer();
	ready_race = 0;
	finished_race = 0;
	own_vote = NET_VOTE_NONE;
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

void NetSession::send_to_players(const NetMessage &message)
{
	for (size_t index = 0; index < peers.size(); ++index) {
		if (peers[index].stage == PEER_PLAYING) {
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
			record = PeerRecord();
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
	NetMessage message;
	bool valid = net_message_decode(packet->data, packet->dataLength, &message);
	if (valid && record.stage == PEER_WAITING_HELLO && message.type == NET_MESSAGE_HELLO) {
		host_greet(peer, message);
		return;
	}
	if (!valid || record.stage != PEER_PLAYING || !host_player_message(&record, message)) {
		/* This is not our game. */
		host_peer_left(peer);
		record.stage = PEER_CLOSING;
		enet_peer_disconnect(peer, 0);
	}
}

void NetSession::host_greet(ENetPeer *peer, const NetMessage &hello)
{
	if (hello.version != NET_PROTOCOL_VERSION) {
		log.push_back("A player with a different version of the game could not enter.");
		refuse(peer, NET_REFUSAL_VERSION);
		return;
	}
	legacy_u8 slot = rules->join(hello.text);
	if (slot == NET_NO_SLOT) {
		log.push_back(hello.text + " could not enter: the room is full.");
		refuse(peer, NET_REFUSAL_FULL);
		return;
	}
	PeerRecord &record = record_of(peer);
	record.stage = PEER_PLAYING;
	record.slot = slot;
	log.push_back(hello.text + " entered the room.");
	NetMessage welcome;
	welcome.type = NET_MESSAGE_WELCOME;
	welcome.slot = slot;
	welcome.text = room_name;
	send(peer, welcome);
	/* The room follows with the next update, for everybody. */
}

bool NetSession::host_player_message(PeerRecord *record, const NetMessage &message)
{
	switch (message.type) {
		case NET_MESSAGE_CHOICE:
			for (size_t index = 0; index < message.files.size(); ++index) {
				if (!files.find(message.files[index])) {
					record->transfer.request(message.files[index]);
				}
			}
			rules->choose(record->slot, message.car, message.files, message.vote);
			return true;
		case NET_MESSAGE_READY:
			rules->ready(record->slot, message.race.id);
			return true;
		case NET_MESSAGE_RESULT:
			rules->finish(record->slot, message.race.id, message.outcome, message.time);
			return true;
		case NET_MESSAGE_FILE_REQUEST:
			if (race_uses(message.file) && !net_file_is_original_track(message.file)) {
				record->transfer.serve(message.file, files.find(message.file));
			}
			return true;
		case NET_MESSAGE_FILE_BLOCK:
			record->transfer.receive(message, &files);
			return true;
		default:
			return false;
	}
}

void NetSession::host_update()
{
	NetRoom before = rules->room();
	rules->update(enet_time_get(), &files);
	const NetRoom &room = rules->room();
	if (before.phase != room.phase) {
		if (room.phase == NET_PHASE_VOTING) {
			own_vote = NET_VOTE_NONE;
		} else if (room.phase == NET_PHASE_LOADING) {
			current_race = rules->race();
			NetMessage load;
			load.type = NET_MESSAGE_LOAD;
			load.race = current_race;
			send_to_players(load);
		}
		log_changes(before, room);
	}
	update_loading();
	if (rules->take_change()) {
		NetMessage message;
		message.type = NET_MESSAGE_ROOM;
		message.room = rules->room();
		send_to_players(message);
	}
	for (size_t index = 0; index < peers.size(); ++index) {
		if (peers[index].stage == PEER_PLAYING) {
			move_files(&host->peers[index], &peers[index].transfer);
		}
	}
}

void NetSession::host_peer_left(ENetPeer *peer)
{
	PeerRecord &record = record_of(peer);
	if (record.stage != PEER_PLAYING) {
		return;
	}
	record.stage = PEER_CLOSING;
	log.push_back(rules->room().player(record.slot)->name + " left the room.");
	rules->leave(record.slot);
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
	clear_room();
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
		return;
	}
	if (valid && current_state == NET_SESSION_GREETING && message.type == NET_MESSAGE_REFUSED) {
		set_state(NET_SESSION_REFUSED);
		log.push_back(message.refusal == NET_REFUSAL_FULL
						  ? "The room is full."
						  : "The room uses a different version of the game.");
		return;
	}
	if (!valid || !client_room_message(message)) {
		lose_connection("The room sent an answer that this game does not understand");
	}
}

bool NetSession::client_room_message(const NetMessage &message)
{
	/* The first room after the welcome completes the entrance. */
	bool entering = current_state == NET_SESSION_GREETING && !room_name.empty() &&
					message.type == NET_MESSAGE_ROOM;
	if (current_state != NET_SESSION_JOINED && !entering) {
		return false;
	}
	switch (message.type) {
		case NET_MESSAGE_ROOM: {
			const NetRoom &room = message.room;
			if (room.player(own_slot) == NULL ||
				(room.phase == NET_PHASE_DRAW && room.winner == NET_VOTE_NONE)) {
				return false;
			}
			if (room.phase == NET_PHASE_VOTING && received_room.phase != NET_PHASE_VOTING) {
				own_vote = NET_VOTE_NONE;
			}
			if (entering) {
				set_state(NET_SESSION_JOINED);
				log.push_back("Entered the room \"" + room_name + "\".");
			} else {
				log_changes(received_room, room);
			}
			received_room = room;
			received_at = enet_time_get();
			if (entering) {
				send_choice();
			}
			return true;
		}
		case NET_MESSAGE_LOAD: {
			current_race = message.race;
			std::vector<NetFileKey> missing = missing_files();
			for (size_t index = 0; index < missing.size(); ++index) {
				if (net_file_is_original_track(missing[index])) {
					log.push_back(missing[index].name +
								  " comes with Stunts, but yours is missing or different.");
				} else {
					log.push_back("Receiving " + missing[index].name + "...");
					server_transfer.request(missing[index]);
				}
			}
			return true;
		}
		case NET_MESSAGE_FILE_REQUEST:
			if (std::find(own_files.begin(), own_files.end(), message.file) != own_files.end()) {
				server_transfer.serve(message.file, files.find(message.file));
			}
			return true;
		case NET_MESSAGE_FILE_BLOCK:
			if (server_transfer.receive(message, &files)) {
				log.push_back("Received " + message.file.name + ".");
			}
			return true;
		default:
			return false;
	}
}
