#ifndef STUNTS_NET_RECORDING_H
#define STUNTS_NET_RECORDING_H

#include "net_protocol.h"
#include <stdio.h>
#include <string>
#include <utility>
#include <vector>

/* A race of a room in a file: the messages that somebody who only watches would
 * have received, and when. Each race has its own file in a directory next to the
 * game data. Only the version that recorded a race can show it. */

struct NetRecordingInfo {
	/* The name of the file, which starts with the date. */
	std::string file;
	legacy_u16 version;
	/* Milliseconds. */
	legacy_u32 length;
	std::string room;
	std::string track;
	legacy_u8 mode;
	legacy_u8 laps;
	std::vector<std::string> players;

	NetRecordingInfo() : version(NET_PROTOCOL_VERSION), length(0), mode(0), laps(0)
	{
	}
	bool playable() const
	{
		return version == NET_PROTOCOL_VERSION;
	}
};

/* What the race needs and may not be on this computer. */
typedef std::pair<NetFileKey, NetBytes> NetRecordedFile;

struct NetRecordedMessage {
	/* Milliseconds since the first one. */
	legacy_u32 time;
	NetBytes bytes;
};

struct NetRecording {
	NetRecordingInfo info;
	std::vector<NetRecordedFile> files;
	std::vector<NetRecordedMessage> messages;
};

class NetRecorder
{
	public:
	NetRecorder();
	~NetRecorder();

	bool is_open() const
	{
		return file != NULL;
	}
	/* Creates the file, whose name comes from the date and the track. A failure
	 * only means that this race is not kept. */
	bool open(const NetRecordingInfo &info, const std::vector<NetRecordedFile> &files);
	void add(legacy_u32 time, const NetMessage &message);
	/* A race of a few seconds is not worth a file, and goes away. */
	void close();

	private:
	FILE *file;
	std::string path;
	legacy_u32 last_time;

	NetRecorder(const NetRecorder &);
	NetRecorder &operator=(const NetRecorder &);
};

/* The newest one first. */
std::vector<NetRecordingInfo> net_recording_list();
/* Returns false if the file is damaged or of another version. The end of a file
 * can be missing, if the program did not close well. */
bool net_recording_load(const std::string &file, NetRecording *recording);
bool net_recording_remove(const std::string &file);

#endif
