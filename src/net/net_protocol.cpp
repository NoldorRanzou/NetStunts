#include "net_protocol.h"
#include <stdio.h>

const legacy_char *const NET_MODE_NAMES[NET_STUNTS_MODE_COUNT] = {"Classic race", "Time trial",
																  "Laps", "Cup"};

namespace
{

const legacy_char TEXT_FIRST = ' ';
const legacy_char TEXT_LAST = '~';
const legacy_char TEXT_REPLACEMENT = '?';
const legacy_u8 UTF8_CONTINUATION_MASK = 0xC0U;
const legacy_u8 UTF8_CONTINUATION = 0x80U;
const size_t MAX_FILE_NAME_LENGTH = 32U;
const size_t TRANSMISSION_COUNT = 2U;
const legacy_u8 PLAYER_RACING = 1U;
const legacy_u8 PLAYER_READY = 2U;
const legacy_u8 PLAYER_BOT = 4U;
const legacy_u8 PLAYER_REMATCH = 8U;
const size_t TIME_TEXT_SIZE = 32U;
const legacy_u32 SECONDS_PER_MINUTE = 60U;
const legacy_u32 HUNDREDTHS = 100U;

class Writer
{
	public:
	NetBytes bytes;

	void u8(legacy_u8 value)
	{
		bytes.push_back(value);
	}

	void number(legacy_u32 value, legacy_u32 width)
	{
		for (legacy_u32 index = 0; index < width; ++index) {
			u8(static_cast<legacy_u8>(value >> (index * LEGACY_BYTE_BITS)));
		}
	}

	void text(const std::string &value, size_t limit = NET_MAX_TEXT_LENGTH)
	{
		std::string clean = net_clean_text(value, limit);
		u8(static_cast<legacy_u8>(clean.size()));
		bytes.insert(bytes.end(), clean.begin(), clean.end());
	}

	void u16(legacy_u16 value)
	{
		number(value, LEGACY_WORD_BYTES);
	}

	void u32(legacy_u32 value)
	{
		number(value, LEGACY_DWORD_BYTES);
	}

	void s16(legacy_s16 value)
	{
		u16(static_cast<legacy_u16>(value));
	}

	void s32(legacy_s32 value)
	{
		u32(static_cast<legacy_u32>(value));
	}

	void pose(const NET_STUNTS_POSE &value)
	{
		u32(value.tick);
		u8(value.life);
		for (size_t axis = 0; axis < NET_STUNTS_AXES; ++axis) {
			s32(value.position[axis]);
			s16(value.rotation[axis]);
		}
		s16(value.steering);
		for (size_t wheel = 0; wheel < NET_STUNTS_WHEELS; ++wheel) {
			s16(value.suspension[wheel]);
			u8(value.surfaces[wheel]);
		}
		u16(value.speed);
		s16(value.rpm);
		u8(value.braking);
		u8(value.crash);
		u8(value.sounds);
		u8(value.touched);
		u8(value.lap);
		u32(value.progress);
	}

	void game(const NET_STUNTS_GAME &value)
	{
		u8(value.mode);
		u8(value.collisions);
		u8(value.laps);
		u8(value.minutes);
		u8(value.bots);
		u8(value.host_picks);
		u8(value.bot_level);
		u8(value.cars);
		u8(value.mode_vote);
	}

	void car(const NetCarChoice &choice)
	{
		text(choice.id);
		u8(choice.material);
		u8(choice.transmission);
	}

	void file(const NetFileKey &key)
	{
		u8(static_cast<legacy_u8>(key.name.size()));
		bytes.insert(bytes.end(), key.name.begin(), key.name.end());
		u32(key.size);
		u32(key.crc);
	}

	void files(const std::vector<NetFileKey> &keys)
	{
		u8(static_cast<legacy_u8>(keys.size()));
		for (size_t index = 0; index < keys.size(); ++index) {
			file(keys[index]);
		}
	}
};

class Reader
{
	public:
	Reader(const legacy_u8 *source, size_t source_size)
		: data(source), size(source_size), offset(0), valid(true)
	{
	}

	legacy_u32 number(legacy_u32 width)
	{
		if (!valid || size - offset < width) {
			valid = false;
			return 0;
		}
		legacy_u32 value = 0;
		for (legacy_u32 index = 0; index < width; ++index) {
			value |= static_cast<legacy_u32>(data[offset++]) << (index * LEGACY_BYTE_BITS);
		}
		return value;
	}

	legacy_u8 u8()
	{
		return static_cast<legacy_u8>(number(1U));
	}

	legacy_u8 slot()
	{
		legacy_u8 value = u8();
		if (value >= NET_MAX_PLAYERS) {
			valid = false;
		}
		return value;
	}

	/* The same, for somebody who may not have one. */
	legacy_u8 optional_slot()
	{
		legacy_u8 value = u8();
		if (value >= NET_MAX_PLAYERS && value != NET_NO_SLOT) {
			valid = false;
		}
		return value;
	}

	legacy_u16 u16()
	{
		return static_cast<legacy_u16>(number(LEGACY_WORD_BYTES));
	}

	legacy_u32 u32()
	{
		return number(LEGACY_DWORD_BYTES);
	}

	legacy_s16 s16()
	{
		return static_cast<legacy_s16>(u16());
	}

	legacy_s32 s32()
	{
		return static_cast<legacy_s32>(u32());
	}

	NET_STUNTS_POSE pose()
	{
		NET_STUNTS_POSE value = NET_STUNTS_POSE();
		value.tick = u32();
		value.life = u8();
		for (size_t axis = 0; axis < NET_STUNTS_AXES; ++axis) {
			value.position[axis] = s32();
			value.rotation[axis] = s16();
		}
		value.steering = s16();
		for (size_t wheel = 0; wheel < NET_STUNTS_WHEELS; ++wheel) {
			value.suspension[wheel] = s16();
			value.surfaces[wheel] = u8();
		}
		value.speed = u16();
		value.rpm = s16();
		value.braking = u8();
		value.crash = u8();
		value.sounds = u8();
		value.touched = below(NET_MAX_PLAYERS + 1U);
		value.lap = u8();
		value.progress = u32();
		return value;
	}

	NET_STUNTS_GAME game()
	{
		NET_STUNTS_GAME value = NET_STUNTS_GAME();
		value.mode = below(NET_STUNTS_MODE_COUNT);
		value.collisions = u8();
		value.laps = below(NET_STUNTS_MAX_LAPS + 1U);
		value.minutes = below(NET_STUNTS_MAX_MINUTES + 1U);
		value.bots = below(NET_STUNTS_MAX_BOTS + 1U);
		value.host_picks = u8();
		value.bot_level = below(NET_STUNTS_LEVEL_COUNT);
		value.cars = below(NET_CARS_RULE_COUNT);
		value.mode_vote = u8();
		return value;
	}

	/* A number below a limit. */
	legacy_u8 below(size_t limit)
	{
		legacy_u8 value = u8();
		if (value >= limit) {
			valid = false;
		}
		return value;
	}

	std::string text(bool may_be_empty = false, size_t limit = NET_MAX_TEXT_LENGTH)
	{
		std::string value = characters(limit);
		if ((value.empty() && !may_be_empty) || value != net_clean_text(value, limit)) {
			valid = false;
		}
		return value;
	}

	NetCarChoice car(bool may_be_empty)
	{
		NetCarChoice choice;
		choice.id = text(may_be_empty);
		choice.material = u8();
		choice.transmission = below(TRANSMISSION_COUNT);
		if (!choice.id.empty() && !net_car_id_valid(choice.id)) {
			valid = false;
		}
		return choice;
	}

	legacy_u8 vote()
	{
		legacy_u8 value = u8();
		if (value > NET_VOTE_RANDOM && value != NET_VOTE_NONE) {
			valid = false;
		}
		return value;
	}

	legacy_u8 mode_vote()
	{
		legacy_u8 value = u8();
		if (value >= NET_STUNTS_MODE_COUNT && value != NET_VOTE_NONE) {
			valid = false;
		}
		return value;
	}

	NetFileKey file()
	{
		NetFileKey key;
		key.name = characters(MAX_FILE_NAME_LENGTH);
		key.size = u32();
		key.crc = u32();
		if (!net_file_is_track(key) && !net_file_is_car(key)) {
			valid = false;
		}
		return key;
	}

	NetFileKey car_file()
	{
		NetFileKey key = file();
		if (!net_file_is_car(key)) {
			valid = false;
		}
		return key;
	}

	std::vector<NetFileKey> car_files()
	{
		std::vector<NetFileKey> keys;
		size_t count = below(NET_MAX_CAR_FILES + 1U);
		for (size_t index = 0; valid && index < count; ++index) {
			keys.push_back(car_file());
		}
		return keys;
	}

	std::vector<NetRaceCar> race_cars()
	{
		std::vector<NetRaceCar> cars;
		size_t count = below(NET_MAX_CAR_FILES * NET_MAX_PLAYERS + 1U);
		for (size_t index = 0; valid && index < count; ++index) {
			NetRaceCar car;
			car.file = car_file();
			car.drivers = u8();
			cars.push_back(car);
		}
		return cars;
	}

	/* Everything up to the end of the message. */
	NetBytes rest(size_t limit)
	{
		if (!valid || size == offset || size - offset > limit) {
			valid = false;
			return NetBytes();
		}
		NetBytes value(data + offset, data + size);
		offset = size;
		return value;
	}

	bool ok() const
	{
		return valid;
	}

	bool finished() const
	{
		return valid && offset == size;
	}

	private:
	std::string characters(size_t limit)
	{
		size_t length = u8();
		if (!valid || length > limit || size - offset < length) {
			valid = false;
			return std::string();
		}
		std::string value(data + offset, data + offset + length);
		offset += length;
		return value;
	}

	const legacy_u8 *data;
	size_t size;
	size_t offset;
	bool valid;
};

void write_room(Writer *writer, const NetRoom &room)
{
	writer->u8(room.phase);
	writer->u16(room.seconds_left);
	writer->u16(room.race_id);
	writer->s32(room.race_clock);
	writer->game(room.game);
	writer->u8(room.cup_race);
	writer->u8(static_cast<legacy_u8>(room.proposals.size()));
	for (size_t index = 0; index < room.proposals.size(); ++index) {
		writer->text(room.proposals[index]);
	}
	writer->u8(room.winner);
	writer->u8(room.winner_slot);
	writer->u8(room.rematch);
	writer->u8(static_cast<legacy_u8>(room.spectators.size()));
	for (size_t index = 0; index < room.spectators.size(); ++index) {
		writer->text(room.spectators[index]);
	}
	writer->u8(static_cast<legacy_u8>(room.players.size()));
	for (size_t index = 0; index < room.players.size(); ++index) {
		const NetPlayer &player = room.players[index];
		writer->u8(player.slot);
		writer->text(player.name);
		writer->car(player.car);
		writer->u8(player.vote);
		writer->u8(static_cast<legacy_u8>((player.racing ? PLAYER_RACING : 0U) |
										  (player.ready ? PLAYER_READY : 0U) |
										  (player.bot ? PLAYER_BOT : 0U) |
										  (player.rematch ? PLAYER_REMATCH : 0U)));
		writer->u8(player.mode_vote);
		writer->u8(player.level);
		writer->u16(player.ping);
		writer->u8(player.outcome);
		writer->u32(player.time);
		writer->u16(player.points);
		writer->u32(player.progress);
	}
}

bool read_room(Reader *reader, NetRoom *room)
{
	room->phase = reader->below(NET_PHASE_COUNT);
	room->seconds_left = reader->u16();
	room->race_id = reader->u16();
	room->race_clock = reader->s32();
	room->game = reader->game();
	room->cup_race = reader->u8();
	size_t proposals = reader->below(NET_PROPOSAL_COUNT + 1U);
	for (size_t index = 0; reader->ok() && index < proposals; ++index) {
		room->proposals.push_back(reader->text());
	}
	room->winner = reader->u8();
	room->winner_slot = reader->optional_slot();
	room->rematch = reader->u8() != 0;
	size_t spectators = reader->below(NET_MAX_SPECTATORS + 1U);
	for (size_t index = 0; reader->ok() && index < spectators; ++index) {
		room->spectators.push_back(reader->text());
	}
	if (room->winner != NET_VOTE_NONE && room->winner >= room->proposals.size()) {
		return false;
	}
	legacy_u8 count = reader->u8();
	for (legacy_u8 index = 0; reader->ok() && index < count; ++index) {
		NetPlayer player;
		player.slot = reader->slot();
		player.name = reader->text();
		player.car = reader->car(true);
		player.vote = reader->vote();
		legacy_u8 flags = reader->u8();
		player.racing = (flags & PLAYER_RACING) != 0;
		player.ready = (flags & PLAYER_READY) != 0;
		player.bot = (flags & PLAYER_BOT) != 0;
		player.rematch = (flags & PLAYER_REMATCH) != 0;
		player.mode_vote = reader->mode_vote();
		player.level = reader->below(NET_STUNTS_LEVEL_COUNT);
		player.ping = reader->u16();
		player.outcome = reader->below(NET_OUTCOME_COUNT);
		player.time = reader->u32();
		player.points = reader->u16();
		player.progress = reader->u32();
		/* Slot order also rules out repeated slots. */
		if (!room->players.empty() && player.slot <= room->players.back().slot) {
			return false;
		}
		room->players.push_back(player);
	}
	return reader->ok();
}

} // namespace

const NetPlayer *NetRoom::player(legacy_u8 slot) const
{
	for (size_t index = 0; index < players.size(); ++index) {
		if (players[index].slot == slot) {
			return &players[index];
		}
	}
	return NULL;
}

NetPlayer *NetRoom::player(legacy_u8 slot)
{
	return const_cast<NetPlayer *>(static_cast<const NetRoom *>(this)->player(slot));
}

NetBytes net_message_encode(const NetMessage &message)
{
	Writer writer;
	writer.u8(message.type);
	switch (message.type) {
		case NET_MESSAGE_HELLO:
			writer.u32(NET_PROTOCOL_MAGIC);
			writer.u16(message.version);
			writer.text(message.text);
			writer.text(message.password);
			writer.u8(message.slot == NET_NO_SLOT);
			break;
		case NET_MESSAGE_WELCOME:
			writer.u8(message.slot);
			writer.text(message.text);
			break;
		case NET_MESSAGE_REFUSED:
			writer.u8(message.refusal);
			writer.u16(message.version);
			break;
		case NET_MESSAGE_ROOM:
			write_room(&writer, message.room);
			break;
		case NET_MESSAGE_CHOICE:
			writer.car(message.car);
			writer.u8(message.vote);
			writer.u8(message.mode_vote);
			writer.u8(message.rematch);
			writer.files(message.files);
			break;
		case NET_MESSAGE_LOAD:
			writer.u16(message.race.id);
			writer.u16(message.race.rules);
			writer.u8(message.race.frame_rate);
			writer.u8(message.race.first_slot);
			writer.game(message.race.game);
			writer.file(message.race.track);
			writer.u8(static_cast<legacy_u8>(message.race.cars.size()));
			for (size_t index = 0; index < message.race.cars.size(); ++index) {
				writer.file(message.race.cars[index].file);
				writer.u8(message.race.cars[index].drivers);
			}
			break;
		case NET_MESSAGE_READY:
			writer.u16(message.race.id);
			break;
		case NET_MESSAGE_RESULT:
			writer.u16(message.race.id);
			writer.u8(message.outcome);
			writer.u32(message.time);
			break;
		case NET_MESSAGE_FILE_REQUEST:
			writer.file(message.file);
			break;
		case NET_MESSAGE_FILE_BLOCK:
			writer.file(message.file);
			writer.u32(message.offset);
			writer.bytes.insert(writer.bytes.end(), message.block.begin(), message.block.end());
			break;
		case NET_MESSAGE_POSE:
			writer.u16(message.race.id);
			writer.u8(message.slot);
			writer.pose(message.pose);
			break;
		case NET_MESSAGE_CHAT:
			writer.u8(message.slot);
			writer.text(message.text);
			writer.text(message.chat, NET_MAX_CHAT_LENGTH);
			break;
	}
	return writer.bytes;
}

bool net_message_decode(const legacy_u8 *data, size_t size, NetMessage *message)
{
	Reader reader(data, size);
	*message = NetMessage();
	message->type = reader.u8();
	switch (message->type) {
		case NET_MESSAGE_HELLO:
			if (reader.u32() != NET_PROTOCOL_MAGIC) {
				return false;
			}
			message->version = reader.u16();
			if (reader.ok() && message->version != NET_PROTOCOL_VERSION) {
				return true;
			}
			message->text = reader.text();
			message->password = reader.text(true);
			message->slot = reader.u8() != 0 ? NET_NO_SLOT : 0U;
			break;
		case NET_MESSAGE_WELCOME:
			message->slot = reader.optional_slot();
			message->text = reader.text();
			break;
		case NET_MESSAGE_REFUSED:
			message->refusal = reader.u8();
			message->version = reader.u16();
			break;
		case NET_MESSAGE_ROOM:
			if (!read_room(&reader, &message->room)) {
				return false;
			}
			break;
		case NET_MESSAGE_CHOICE:
			message->car = reader.car(false);
			message->vote = reader.vote();
			message->mode_vote = reader.mode_vote();
			message->rematch = reader.u8() != 0;
			message->files = reader.car_files();
			break;
		case NET_MESSAGE_LOAD:
			message->race.id = reader.u16();
			message->race.rules = reader.u16();
			message->race.frame_rate = reader.u8();
			message->race.first_slot = static_cast<legacy_u8>(reader.below(NET_MAX_PLAYERS));
			message->race.game = reader.game();
			message->race.track = reader.file();
			if (!net_file_is_track(message->race.track)) {
				return false;
			}
			message->race.cars = reader.race_cars();
			break;
		case NET_MESSAGE_READY:
			message->race.id = reader.u16();
			break;
		case NET_MESSAGE_RESULT:
			message->race.id = reader.u16();
			message->outcome = reader.below(NET_OUTCOME_COUNT);
			message->time = reader.u32();
			break;
		case NET_MESSAGE_FILE_REQUEST:
			message->file = reader.file();
			break;
		case NET_MESSAGE_FILE_BLOCK:
			message->file = reader.file();
			message->offset = reader.u32();
			message->block = reader.rest(NET_FILE_BLOCK_SIZE);
			break;
		case NET_MESSAGE_POSE:
			message->race.id = reader.u16();
			message->slot = reader.slot();
			message->pose = reader.pose();
			break;
		case NET_MESSAGE_CHAT:
			message->slot = reader.optional_slot();
			message->text = reader.text(true);
			message->chat = reader.text(false, NET_MAX_CHAT_LENGTH);
			break;
		default:
			return false;
	}
	return reader.finished();
}

std::string net_uppercase(const std::string &text)
{
	std::string result = text;
	for (size_t index = 0; index < result.size(); ++index) {
		if (result[index] >= 'a' && result[index] <= 'z') {
			result[index] = static_cast<legacy_char>(result[index] - 'a' + 'A');
		}
	}
	return result;
}

std::string net_time_text(legacy_u32 frames, legacy_u8 frame_rate)
{
	if (frame_rate == 0) {
		return "-";
	}
	legacy_u32 seconds = frames / frame_rate;
	legacy_char text[TIME_TEXT_SIZE];
	snprintf(text, sizeof(text), "%" LEGACY_PRIu32 ":%02" LEGACY_PRIu32 ".%02" LEGACY_PRIu32,
			 seconds / SECONDS_PER_MINUTE, seconds % SECONDS_PER_MINUTE,
			 frames % frame_rate * HUNDREDTHS / frame_rate);
	return text;
}

std::string net_clean_text(const std::string &text, size_t limit)
{
	std::string clean;
	for (size_t index = 0; index < text.size(); ++index) {
		legacy_char character = text[index];
		if ((static_cast<legacy_u8>(character) & UTF8_CONTINUATION_MASK) == UTF8_CONTINUATION) {
			/* The first byte of this letter already left one replacement. */
			continue;
		}
		if (character < TEXT_FIRST || character > TEXT_LAST) {
			character = TEXT_REPLACEMENT;
		}
		if (character == TEXT_FIRST && clean.empty()) {
			continue;
		}
		if (clean.size() == limit) {
			break;
		}
		clean += character;
	}
	while (!clean.empty() && clean[clean.size() - 1] == TEXT_FIRST) {
		clean.erase(clean.size() - 1);
	}
	return clean;
}
