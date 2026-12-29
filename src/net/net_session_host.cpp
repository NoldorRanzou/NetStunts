#include "net_session.h"
#include <sstream>

/* The side of a room that has it on its own computer. */

namespace
{

const enet_uint32 HELLO_TIMEOUT_MS = 5000U;
/* A slow moment is not a slow connection. */
const enet_uint32 SLOW_MS = 10000U;
const enet_uint32 PINGS_MS = 2000U;
/* For somebody whose name is taken. */
const legacy_char OTHER_NAME[] = "PLAYER";
const legacy_u32 FIRST_OTHER_NUMBER = 2U;
/* Lines that somebody can write in each period. */
const legacy_u32 CHAT_PERIOD_MS = 5000U;
const legacy_u32 CHAT_LINES = 4U;
const legacy_char REQUEST_MARK = '!';
const size_t ADDRESS_SIZE = 64U;

std::string address_text(const ENetPeer *peer)
{
	legacy_char text[ADDRESS_SIZE];
	return enet_address_get_host_ip(&peer->address, text, sizeof(text)) == 0 ? text : "?";
}

const legacy_char *refusal_reason(legacy_u8 reason)
{
	switch (reason) {
		case NET_REFUSAL_FULL:
			return "there is no free place";
		case NET_REFUSAL_BANNED:
			return "it is banned";
		case NET_REFUSAL_KICKED:
			return "it was kicked a moment ago";
		case NET_REFUSAL_PASSWORD:
			return "wrong password";
		default:
			return "it has a different version of the game";
	}
}

} // namespace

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

void NetSession::send_to_other_players(const NetMessage &message, legacy_u8 slot)
{
	for (size_t index = 0; index < peers.size(); ++index) {
		if (peers[index].stage == PEER_PLAYING && peers[index].slot != slot) {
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
			set_up_peer(event.peer);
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
	PeerRecord &record = record_of(peer);
	record.address = address_text(peer);
	legacy_u8 refusal = host_door(record.address, hello);
	bool spectator = hello.slot == NET_NO_SLOT;
	legacy_u8 slot = NET_NO_SLOT;
	std::string name = free_name(hello.text);
	if (refusal == 0 && !spectator) {
		slot = rules->join(name);
		refusal = slot == NET_NO_SLOT ? static_cast<legacy_u8>(NET_REFUSAL_FULL) : 0U;
	}
	if (refusal != 0) {
		std::string who = hello.text.empty() ? "Somebody" : hello.text;
		write_log(who + " could not enter: " + refusal_reason(refusal) + ".");
		write_detail("The address was " + record.address + ".");
		refuse(peer, refusal);
		return;
	}
	if (spectator) {
		record.seat = free_seat();
		rules->set_spectators(static_cast<legacy_u8>(count_spectators() + 1U));
		write_log(name + " watches the room.");
	}
	record.stage = PEER_PLAYING;
	record.slot = slot;
	record.name = name;
	record.needs_race = true;
	std::string known = name == hello.text ? name : hello.text + ", now " + name + ",";
	write_detail(known + " connected from " + record.address + ".");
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
			rules->choose(record->slot, message.car, message.files, message.vote, message.mode_vote,
						  message.rematch);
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
				write_detail("Sending " + message.file.name + " to " + record->name + ".");
			}
			return true;
		case NET_MESSAGE_FILE_BLOCK:
			if (record->transfer.receive(message, &files)) {
				write_detail("Received " + message.file.name + " from " + record->name + ".");
			}
			return true;
		case NET_MESSAGE_POSE:
			/* Nobody moves the car of another player. */
			if (message.slot == record->slot && receive_pose(message)) {
				send_to_other_players(message, message.slot);
			}
			return message.slot == record->slot;
		case NET_MESSAGE_CHAT:
			host_chat(record, message.chat);
			return true;
		default:
			return false;
	}
}

void NetSession::host_update()
{
	NetRoom before = host_news;
	rules->update(enet_time_get(), &files);
	const NetRoom &room = rules->room();
	if (before.phase != room.phase) {
		if (room.phase == NET_PHASE_LOADING) {
			prepare_race(rules->race());
			events.begin(rules->race());
			for (size_t index = 0; index < peers.size(); ++index) {
				peers[index].needs_race = true;
			}
		} else if (room.phase == NET_PHASE_RACING) {
			follow_race_clock(room, 0);
		}
	}
	follow_choices(room);
	update_pings();
	log_changes(before, room);
	log_votes(before, room);
	host_watch_race();
	host_news = room;
	update_loading();
	if (rules->take_change()) {
		NetMessage message;
		message.type = NET_MESSAGE_ROOM;
		message.room = rules->room();
		send_to_players(message);
		record_room(message.room);
	}
	send_race_to_new_players();
	for (size_t index = 0; index < peers.size(); ++index) {
		if (peers[index].stage == PEER_PLAYING) {
			move_files(&host->peers[index], &peers[index].transfer);
		}
	}
}

/* They receive the race in progress to watch it, after the room. */
void NetSession::send_race_to_new_players()
{
	legacy_u8 phase = rules->room().phase;
	bool in_race =
		phase == NET_PHASE_LOADING || phase == NET_PHASE_GRID || phase == NET_PHASE_RACING;
	for (size_t index = 0; index < peers.size(); ++index) {
		if (peers[index].stage == PEER_PLAYING && peers[index].needs_race) {
			peers[index].needs_race = false;
			if (in_race) {
				NetMessage load;
				load.type = NET_MESSAGE_LOAD;
				load.race = current_race;
				send(&host->peers[index], load);
			}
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
	if (record.slot == NET_NO_SLOT) {
		rules->set_spectators(count_spectators());
		write_log(record.name + " stopped watching.");
	} else {
		rules->leave(record.slot);
	}
}

/* Returns the reason to stay out, or zero. */
legacy_u8 NetSession::host_door(const std::string &address, const NetMessage &hello) const
{
	if (hello.version != NET_PROTOCOL_VERSION) {
		return NET_REFUSAL_VERSION;
	}
	if (banned.contains(address)) {
		return NET_REFUSAL_BANNED;
	}
	if (banned.kicked(address, enet_time_get())) {
		return NET_REFUSAL_KICKED;
	}
	if (has_password() && hello.password != settings.password) {
		return NET_REFUSAL_PASSWORD;
	}
	if (hello.slot == NET_NO_SLOT && count_spectators() >= max_spectators) {
		return NET_REFUSAL_FULL;
	}
	return 0;
}

legacy_u8 NetSession::count_spectators() const
{
	legacy_u8 count = 0;
	for (size_t index = 0; index < peers.size(); ++index) {
		if (peers[index].stage == PEER_PLAYING && peers[index].slot == NET_NO_SLOT) {
			++count;
		}
	}
	return count;
}

/* The first one that no other spectator has. */
legacy_u8 NetSession::free_seat() const
{
	legacy_u32 taken = 0;
	for (size_t index = 0; index < peers.size(); ++index) {
		if (peers[index].stage == PEER_PLAYING && peers[index].slot == NET_NO_SLOT) {
			taken |= 1U << peers[index].seat;
		}
	}
	legacy_u8 seat = 0;
	while ((taken >> seat & 1U) != 0) {
		++seat;
	}
	return seat;
}

legacy_u32 NetSession::number_of(const PeerRecord &record)
{
	return 1U + (record.slot != NET_NO_SLOT ? record.slot : NET_MAX_PLAYERS + record.seat);
}

void NetSession::host_chat(PeerRecord *record, const std::string &text)
{
	legacy_u32 now = enet_time_get();
	if (now - record->written_at >= CHAT_PERIOD_MS) {
		record->written_at = now;
		record->written = 0;
	}
	++record->written;
	if (record->written > CHAT_LINES) {
		if (record->written == CHAT_LINES + 1U) {
			write_detail(record->name + " writes too fast. Some lines are lost.");
		}
		return;
	}
	host_spread_chat(number_of(*record), record->slot, record->name, text);
}

void NetSession::host_spread_chat(legacy_u32 number, legacy_u8 slot, const std::string &name,
								  const std::string &text)
{
	NetMessage message;
	message.type = NET_MESSAGE_CHAT;
	message.slot = slot;
	message.text = name;
	message.chat = text;
	send_to_players(message);
	record(message);
	write_log(name + ": " + text);
	if (text[0] == REQUEST_MARK) {
		NetRequest request;
		request.number = number;
		request.name = name;
		request.text = text.substr(1U);
		requests.push_back(request);
	}
}

void NetSession::announce(const std::string &text)
{
	NetMessage message;
	message.type = NET_MESSAGE_CHAT;
	message.slot = NET_NO_SLOT;
	message.chat = net_clean_text(text, NET_MAX_CHAT_LENGTH);
	if (rules && !message.chat.empty()) {
		send_to_players(message);
		record(message);
		write_log(message.chat);
	}
}

std::vector<NetRequest> NetSession::take_requests()
{
	std::vector<NetRequest> result;
	result.swap(requests);
	return result;
}

std::vector<NetPerson> NetSession::people() const
{
	std::vector<NetPerson> result;
	for (size_t index = 0; index < players().size(); ++index) {
		const NetPlayer &player = players()[index];
		NetPerson person;
		person.number = player.slot + 1U;
		person.name = player.name;
		person.ping = 0;
		person.bot = player.bot;
		person.spectator = false;
		result.push_back(person);
	}
	for (size_t index = 0; index < peers.size(); ++index) {
		const PeerRecord &record = peers[index];
		if (record.stage != PEER_PLAYING) {
			continue;
		}
		if (record.slot == NET_NO_SLOT) {
			NetPerson person;
			person.number = number_of(record);
			person.name = record.name;
			person.bot = false;
			person.spectator = true;
			result.push_back(person);
		}
		for (size_t found = 0; found < result.size(); ++found) {
			if (result[found].number == number_of(record)) {
				result[found].address = record.address;
				result[found].ping = host->peers[index].roundTripTime;
			}
		}
	}
	return result;
}

bool NetSession::expel(legacy_u32 number, legacy_u8 reason)
{
	for (size_t index = 0; index < peers.size(); ++index) {
		if (peers[index].stage == PEER_PLAYING && number_of(peers[index]) == number) {
			host_peer_left(&host->peers[index]);
			refuse(&host->peers[index], reason);
			return true;
		}
	}
	return false;
}

void NetSession::set_room_name(const std::string &name)
{
	/* Those who are already inside keep the old one until they return. */
	settings.room = net_clean_text(name);
	net_options_complete(&settings);
	room_name = settings.room;
}

void NetSession::set_password(const std::string &password)
{
	settings.password = net_clean_text(password);
}

void NetSession::update_pings()
{
	enet_uint32 now = enet_time_get();
	/* A race does not show them, and has better things to send. */
	if (now - pings_at < PINGS_MS || rules->room().phase == NET_PHASE_RACING) {
		return;
	}
	pings_at = now;
	for (size_t index = 0; index < peers.size(); ++index) {
		if (peers[index].stage == PEER_PLAYING && peers[index].slot != NET_NO_SLOT) {
			rules->set_ping(peers[index].slot, host->peers[index].roundTripTime);
		}
	}
}

std::string NetSession::free_name(const std::string &name) const
{
	std::vector<NetPerson> here = people();
	std::string result = name;
	for (legacy_u32 number = FIRST_OTHER_NUMBER;; ++number) {
		size_t index = 0;
		while (index < here.size() && net_uppercase(here[index].name) != net_uppercase(result)) {
			++index;
		}
		if (index == here.size()) {
			return result;
		}
		std::ostringstream other;
		other << OTHER_NAME << number;
		result = other.str();
	}
}

void NetSession::drop_slow_peers()
{
	enet_uint32 now = enet_time_get();
	for (size_t index = 0; index < peers.size(); ++index) {
		PeerRecord &record = peers[index];
		bool slow = max_ping != 0 && record.stage == PEER_PLAYING &&
					host->peers[index].roundTripTime > max_ping;
		if (slow && !record.slow) {
			record.slow_since = now;
		}
		record.slow = slow;
		if (slow && now - record.slow_since >= SLOW_MS) {
			write_log(record.name + " has a connection that is too slow.");
			host_peer_left(&host->peers[index]);
			refuse(&host->peers[index], NET_REFUSAL_PING);
		}
	}
}

/* Votes are secret for the players until the draw. */
void NetSession::log_votes(const NetRoom &before, const NetRoom &after)
{
	if (after.phase != NET_PHASE_VOTING) {
		return;
	}
	if (before.phase != after.phase || before.proposals != after.proposals) {
		std::string line = after.track_picked() ? "The next track is " : "Vote between ";
		for (size_t index = 0; index < after.proposals.size(); ++index) {
			line += (index != 0 ? ", " : "") + after.proposals[index];
		}
		write_detail(line + ".");
	}
	for (size_t index = 0; index < after.players.size(); ++index) {
		const NetPlayer &player = after.players[index];
		const NetPlayer *old_player = before.player(player.slot);
		if (player.bot || player.vote == NET_VOTE_NONE ||
			(old_player != NULL && old_player->vote == player.vote)) {
			continue;
		}
		if (after.track_picked()) {
			write_detail(player.name + " is ready.");
		} else {
			write_detail(player.name + " votes for " +
						 (player.vote < after.proposals.size() ? after.proposals[player.vote]
															   : "a random track") +
						 ".");
		}
	}
}

void NetSession::host_watch_race()
{
	if (rules->room().phase == NET_PHASE_RACING) {
		events.ranking(ranking(), enet_time_get());
	}
	std::vector<std::string> lines = events.take();
	for (size_t index = 0; index < lines.size(); ++index) {
		write_detail(lines[index]);
	}
}
