#include "net_recording.h"
#include <algorithm>
#include <dirent.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

namespace
{

const legacy_char DIRECTORY[] = "races";
const legacy_char EXTENSION[] = ".nsr";
const legacy_char MARK[] = "NSRACE";
const size_t MARK_LENGTH = sizeof(MARK) - 1U;
/* After the mark and the version. */
const long LENGTH_OFFSET = 8L;
const legacy_u32 MIN_LENGTH_MS = 5000U;
const size_t MAX_RECORDED_FILES = 1U + NET_MAX_PLAYERS * NET_MAX_CAR_FILES;
const size_t MAX_RECORDED_MESSAGE = 4096U;
const size_t DATE_SIZE = 32U;

void make_directory(const legacy_char *path)
{
#ifdef _WIN32
	_mkdir(path);
#else
	mkdir(path, 0755);
#endif
}

std::string path_of(const std::string &file)
{
	return std::string(DIRECTORY) + "/" + file;
}

void write_number(FILE *file, legacy_u32 value, size_t size)
{
	for (size_t index = 0; index < size; ++index) {
		fputc(static_cast<legacy_u8>(value >> index * LEGACY_BYTE_BITS), file);
	}
}

void write_text(FILE *file, const std::string &text)
{
	std::string part = text.substr(0, LEGACY_U8_MAX);
	write_number(file, static_cast<legacy_u32>(part.size()), sizeof(legacy_u8));
	fwrite(part.data(), 1U, part.size(), file);
}

bool read_number(FILE *file, legacy_u32 *value, size_t size)
{
	legacy_u8 bytes[sizeof(legacy_u32)];
	*value = 0;
	if (fread(bytes, 1U, size, file) != size) {
		return false;
	}
	for (size_t index = 0; index < size; ++index) {
		*value |= static_cast<legacy_u32>(bytes[index]) << index * LEGACY_BYTE_BITS;
	}
	return true;
}

bool read_bytes(FILE *file, NetBytes *bytes, size_t size)
{
	bytes->resize(size);
	return size == 0 || fread(&(*bytes)[0], 1U, size, file) == size;
}

/* Somebody else may have made the file, so no text is shown as it comes. */
bool read_text(FILE *file, std::string *text)
{
	legacy_u32 size;
	NetBytes bytes;
	if (!read_number(file, &size, sizeof(legacy_u8)) || !read_bytes(file, &bytes, size)) {
		return false;
	}
	*text = net_clean_text(std::string(bytes.begin(), bytes.end()), LEGACY_U8_MAX);
	return true;
}

bool read_info(FILE *file, NetRecordingInfo *info)
{
	legacy_char mark[MARK_LENGTH];
	legacy_u32 version;
	legacy_u32 mode;
	legacy_u32 laps;
	legacy_u32 count;
	if (fread(mark, 1U, MARK_LENGTH, file) != MARK_LENGTH ||
		memcmp(mark, MARK, MARK_LENGTH) != 0 ||
		!read_number(file, &version, sizeof(legacy_u16)) ||
		!read_number(file, &info->length, sizeof(legacy_u32)) || !read_text(file, &info->room) ||
		!read_text(file, &info->track) || !read_number(file, &mode, sizeof(legacy_u8)) ||
		!read_number(file, &laps, sizeof(legacy_u8)) ||
		!read_number(file, &count, sizeof(legacy_u8)) || count > NET_MAX_PLAYERS ||
		mode >= NET_STUNTS_MODE_COUNT) {
		return false;
	}
	info->version = static_cast<legacy_u16>(version);
	info->mode = static_cast<legacy_u8>(mode);
	info->laps = static_cast<legacy_u8>(laps);
	info->players.resize(count);
	for (size_t index = 0; index < count; ++index) {
		if (!read_text(file, &info->players[index])) {
			return false;
		}
	}
	return true;
}

bool read_files(FILE *file, std::vector<NetRecordedFile> *files)
{
	legacy_u32 count;
	if (!read_number(file, &count, sizeof(legacy_u8)) || count > MAX_RECORDED_FILES) {
		return false;
	}
	files->resize(count);
	for (size_t index = 0; index < count; ++index) {
		NetFileKey &key = (*files)[index].first;
		if (!read_text(file, &key.name) || !read_number(file, &key.size, sizeof(legacy_u32)) ||
			!read_number(file, &key.crc, sizeof(legacy_u32)) || key.size > NET_MAX_FILE_SIZE ||
			!read_bytes(file, &(*files)[index].second, key.size)) {
			return false;
		}
	}
	return true;
}

void read_messages(FILE *file, std::vector<NetRecordedMessage> *messages)
{
	NetRecordedMessage message;
	legacy_u32 size;
	legacy_u32 last_time = 0;
	while (read_number(file, &message.time, sizeof(legacy_u32)) &&
		   read_number(file, &size, sizeof(legacy_u16)) && size <= MAX_RECORDED_MESSAGE &&
		   message.time >= last_time && read_bytes(file, &message.bytes, size)) {
		last_time = message.time;
		messages->push_back(message);
	}
}

bool newest_first(const NetRecordingInfo &first, const NetRecordingInfo &second)
{
	return first.file > second.file;
}

bool has_extension(const std::string &name)
{
	const size_t length = sizeof(EXTENSION) - 1U;
	return name.size() > length && name.compare(name.size() - length, length, EXTENSION) == 0;
}

} // namespace

NetRecorder::NetRecorder() : file(NULL), last_time(0)
{
}

NetRecorder::~NetRecorder()
{
	close();
}

bool NetRecorder::open(const NetRecordingInfo &info, const std::vector<NetRecordedFile> &files)
{
	close();
	legacy_char date[DATE_SIZE];
	time_t now = time(NULL);
	strftime(date, sizeof(date), "%Y-%m-%d %H-%M-%S ", localtime(&now));
	make_directory(DIRECTORY);
	path = path_of(date + info.track.substr(0, info.track.rfind('.')) + EXTENSION);
	file = fopen(path.c_str(), "wb");
	if (file == NULL) {
		return false;
	}
	last_time = 0;
	fwrite(MARK, 1U, MARK_LENGTH, file);
	write_number(file, NET_PROTOCOL_VERSION, sizeof(legacy_u16));
	write_number(file, 0, sizeof(legacy_u32));
	write_text(file, info.room);
	write_text(file, info.track);
	write_number(file, info.mode, sizeof(legacy_u8));
	write_number(file, info.laps, sizeof(legacy_u8));
	write_number(file, static_cast<legacy_u32>(info.players.size()), sizeof(legacy_u8));
	for (size_t index = 0; index < info.players.size(); ++index) {
		write_text(file, info.players[index]);
	}
	write_number(file, static_cast<legacy_u32>(files.size()), sizeof(legacy_u8));
	for (size_t index = 0; index < files.size(); ++index) {
		write_text(file, files[index].first.name);
		write_number(file, files[index].first.size, sizeof(legacy_u32));
		write_number(file, files[index].first.crc, sizeof(legacy_u32));
		fwrite(files[index].second.data(), 1U, files[index].second.size(), file);
	}
	return true;
}

void NetRecorder::add(legacy_u32 time, const NetMessage &message)
{
	if (file == NULL) {
		return;
	}
	NetBytes bytes = net_message_encode(message);
	last_time = std::max(last_time, time);
	write_number(file, last_time, sizeof(legacy_u32));
	write_number(file, static_cast<legacy_u32>(bytes.size()), sizeof(legacy_u16));
	fwrite(bytes.data(), 1U, bytes.size(), file);
}

void NetRecorder::close()
{
	if (file == NULL) {
		return;
	}
	fseek(file, LENGTH_OFFSET, SEEK_SET);
	write_number(file, last_time, sizeof(legacy_u32));
	bool written = ferror(file) == 0;
	written = fclose(file) == 0 && written;
	file = NULL;
	if (!written || last_time < MIN_LENGTH_MS) {
		remove(path.c_str());
	}
}

std::vector<NetRecordingInfo> net_recording_list()
{
	std::vector<NetRecordingInfo> list;
	DIR *directory = opendir(DIRECTORY);
	if (directory == NULL) {
		return list;
	}
	while (const dirent *entry = readdir(directory)) {
		NetRecordingInfo info;
		info.file = entry->d_name;
		FILE *file = has_extension(info.file) ? fopen(path_of(info.file).c_str(), "rb") : NULL;
		if (file == NULL) {
			continue;
		}
		if (read_info(file, &info)) {
			list.push_back(info);
		}
		fclose(file);
	}
	closedir(directory);
	std::sort(list.begin(), list.end(), newest_first);
	return list;
}

bool net_recording_load(const std::string &name, NetRecording *recording)
{
	FILE *file = fopen(path_of(name).c_str(), "rb");
	if (file == NULL) {
		return false;
	}
	*recording = NetRecording();
	recording->info.file = name;
	bool complete = read_info(file, &recording->info) && recording->info.playable() &&
					read_files(file, &recording->files);
	if (complete) {
		read_messages(file, &recording->messages);
		if (!recording->messages.empty()) {
			recording->info.length = recording->messages.back().time;
		}
	}
	fclose(file);
	return complete && !recording->messages.empty();
}

bool net_recording_remove(const std::string &file)
{
	return remove(path_of(file).c_str()) == 0;
}
