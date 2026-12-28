#include "net_transfer.h"
#include <algorithm>

namespace
{

const legacy_u32 MAX_ATTEMPTS = 3U;
const legacy_u32 MAX_TOTAL_REQUESTED = 128U * 1024U * 1024U;
const size_t MAX_OUTGOING = NET_MAX_CAR_FILES * NET_MAX_PLAYERS + 1U;

} // namespace

NetTransfer::NetTransfer() : total_requested(0)
{
}

void NetTransfer::request(const NetFileKey &key)
{
	for (size_t index = 0; index < incoming.size(); ++index) {
		if (incoming[index].key == key) {
			return;
		}
	}
	if (total_requested + key.size > MAX_TOTAL_REQUESTED) {
		return;
	}
	total_requested += key.size;
	Incoming file;
	file.key = key;
	file.attempts = 0;
	file.asked = false;
	incoming.push_back(file);
}

void NetTransfer::serve(const NetFileKey &key, const NetSharedBytes &bytes)
{
	if (!bytes || outgoing.size() >= MAX_OUTGOING) {
		return;
	}
	for (size_t index = 0; index < outgoing.size(); ++index) {
		if (outgoing[index].key == key) {
			return;
		}
	}
	Outgoing file = {key, bytes, 0};
	outgoing.push_back(file);
}

bool NetTransfer::receive(const NetMessage &message, NetFileStore *store)
{
	for (size_t index = 0; index < incoming.size(); ++index) {
		Incoming &file = incoming[index];
		if (!(file.key == message.file)) {
			continue;
		}
		if (!file.asked || message.offset != file.bytes.size() ||
			message.block.size() > file.key.size - file.bytes.size()) {
			return false;
		}
		file.bytes.insert(file.bytes.end(), message.block.begin(), message.block.end());
		if (file.bytes.size() < file.key.size) {
			return false;
		}
		bool saved = store->save(file.key, file.bytes);
		if (saved || file.attempts >= MAX_ATTEMPTS) {
			incoming.erase(incoming.begin() +
						   static_cast<std::vector<Incoming>::difference_type>(index));
		} else {
			file.bytes.clear();
			file.asked = false;
		}
		return saved;
	}
	return false;
}

std::vector<NetMessage> NetTransfer::take_requests()
{
	std::vector<NetMessage> messages;
	for (size_t index = 0; index < incoming.size(); ++index) {
		if (!incoming[index].asked) {
			incoming[index].asked = true;
			++incoming[index].attempts;
			NetMessage message;
			message.type = NET_MESSAGE_FILE_REQUEST;
			message.file = incoming[index].key;
			messages.push_back(message);
		}
	}
	return messages;
}

std::vector<NetMessage> NetTransfer::take_blocks(size_t limit)
{
	std::vector<NetMessage> messages;
	while (!outgoing.empty() && messages.size() < limit) {
		Outgoing &file = outgoing.front();
		size_t end = std::min(file.offset + NET_FILE_BLOCK_SIZE, file.bytes->size());
		NetMessage message;
		message.type = NET_MESSAGE_FILE_BLOCK;
		message.file = file.key;
		message.offset = file.offset;
		message.block.assign(file.bytes->begin() +
								 static_cast<NetBytes::difference_type>(file.offset),
							 file.bytes->begin() + static_cast<NetBytes::difference_type>(end));
		messages.push_back(message);
		file.offset = static_cast<legacy_u32>(end);
		if (end == file.bytes->size()) {
			outgoing.pop_front();
		}
	}
	return messages;
}

legacy_u32 NetTransfer::received(const NetFileKey &key) const
{
	for (size_t index = 0; index < incoming.size(); ++index) {
		if (incoming[index].key == key) {
			return static_cast<legacy_u32>(incoming[index].bytes.size());
		}
	}
	return 0;
}
