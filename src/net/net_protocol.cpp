#include "net_protocol.h"

namespace
{

const legacy_char TEXT_FIRST = ' ';
const legacy_char TEXT_LAST = '~';
const legacy_char TEXT_REPLACEMENT = '?';
const legacy_u8 UTF8_CONTINUATION_MASK = 0xC0U;
const legacy_u8 UTF8_CONTINUATION = 0x80U;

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

	void text(const std::string &value)
	{
		std::string clean = net_clean_text(value);
		u8(static_cast<legacy_u8>(clean.size()));
		bytes.insert(bytes.end(), clean.begin(), clean.end());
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

	std::string text()
	{
		size_t length = u8();
		if (!valid || length > NET_MAX_TEXT_LENGTH || size - offset < length) {
			valid = false;
			return std::string();
		}
		std::string value(data + offset, data + offset + length);
		offset += length;
		if (value.empty() || value != net_clean_text(value)) {
			valid = false;
		}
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
	const legacy_u8 *data;
	size_t size;
	size_t offset;
	bool valid;
};

void read_players(Reader *reader, NetMessage *message)
{
	legacy_u8 count = reader->u8();
	legacy_u32 used_slots = 0;
	bool includes_receiver = false;
	for (legacy_u8 index = 0; reader->ok() && index < count; ++index) {
		NetPlayer player;
		player.slot = reader->slot();
		player.name = reader->text();
		if (!reader->ok() || (used_slots & (1U << player.slot)) != 0) {
			message->players.clear();
			return;
		}
		used_slots |= 1U << player.slot;
		includes_receiver = includes_receiver || player.slot == message->slot;
		message->players.push_back(player);
	}
	if (!includes_receiver) {
		message->players.clear();
	}
}

} // namespace

NetBytes net_message_encode(const NetMessage &message)
{
	Writer writer;
	writer.u8(message.type);
	switch (message.type) {
		case NET_MESSAGE_HELLO:
			writer.number(NET_PROTOCOL_MAGIC, LEGACY_DWORD_BYTES);
			writer.number(message.version, LEGACY_WORD_BYTES);
			writer.text(message.text);
			break;
		case NET_MESSAGE_WELCOME:
			writer.u8(message.slot);
			writer.text(message.text);
			writer.u8(static_cast<legacy_u8>(message.players.size()));
			for (size_t index = 0; index < message.players.size(); ++index) {
				writer.u8(message.players[index].slot);
				writer.text(message.players[index].name);
			}
			break;
		case NET_MESSAGE_REFUSED:
			writer.u8(message.refusal);
			writer.number(message.version, LEGACY_WORD_BYTES);
			break;
		case NET_MESSAGE_PLAYER_JOINED:
			writer.u8(message.slot);
			writer.text(message.text);
			break;
		case NET_MESSAGE_PLAYER_LEFT:
			writer.u8(message.slot);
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
			if (reader.number(LEGACY_DWORD_BYTES) != NET_PROTOCOL_MAGIC) {
				return false;
			}
			message->version = static_cast<legacy_u16>(reader.number(LEGACY_WORD_BYTES));
			if (reader.ok() && message->version != NET_PROTOCOL_VERSION) {
				return true;
			}
			message->text = reader.text();
			break;
		case NET_MESSAGE_WELCOME:
			message->slot = reader.slot();
			message->text = reader.text();
			read_players(&reader, message);
			if (message->players.empty()) {
				return false;
			}
			break;
		case NET_MESSAGE_REFUSED:
			message->refusal = reader.u8();
			message->version = static_cast<legacy_u16>(reader.number(LEGACY_WORD_BYTES));
			break;
		case NET_MESSAGE_PLAYER_JOINED:
			message->slot = reader.slot();
			message->text = reader.text();
			break;
		case NET_MESSAGE_PLAYER_LEFT:
			message->slot = reader.slot();
			break;
		default:
			return false;
	}
	return reader.finished();
}

std::string net_clean_text(const std::string &text)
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
		if (clean.size() == NET_MAX_TEXT_LENGTH) {
			break;
		}
		clean += character;
	}
	while (!clean.empty() && clean[clean.size() - 1] == TEXT_FIRST) {
		clean.erase(clean.size() - 1);
	}
	return clean;
}
