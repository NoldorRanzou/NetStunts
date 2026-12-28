#ifndef STUNTS_NET_FILES_H
#define STUNTS_NET_FILES_H

#include "../restunts/c/legacy.h"
#include <stddef.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

typedef std::vector<legacy_u8> NetBytes;
typedef std::shared_ptr<const NetBytes> NetSharedBytes;

static const legacy_u32 NET_MAX_FILE_SIZE = 4U * 1024U * 1024U;
static const legacy_u32 NET_CLASSIC_TRACK_SIZE = 1802U;

/* Two files are the same only if all three values match. */
struct NetFileKey {
	std::string name;
	legacy_u32 size;
	legacy_u32 crc;

	NetFileKey() : size(0), crc(0)
	{
	}
	bool operator==(const NetFileKey &other) const
	{
		return size == other.size && crc == other.crc && name == other.name;
	}
	bool operator<(const NetFileKey &other) const;
};

legacy_u32 net_crc32(const legacy_u8 *data, size_t size);
/* Only tracks and added cars may travel: never programs, paths or the cars that
 * every copy of the game already has. */
bool net_file_is_track(const NetFileKey &key);
bool net_file_is_car(const NetFileKey &key);
/* Original tracks take part in the races, but are never sent. */
bool net_file_is_original_track(const NetFileKey &key);
/* The four letters of the car that a car file belongs to. */
std::string net_file_car_id(const NetFileKey &key);
bool net_car_id_valid(const std::string &id);

/* Files of this player plus the ones received from rooms. Received files stay
 * in their own directory, separated by contents, so they never replace a file
 * of the player and never have to be received twice. */
class NetFileStore
{
	public:
	/* Set where received files are kept, relative to the game data. */
	explicit NetFileStore(const std::string &cache_directory);

	/* Offer a file that is already on this computer. Its name is made
	 * uppercase. Returns false if it is not a file that may travel. */
	bool add(const std::string &name, const std::string &path, const NetBytes &bytes,
			 NetFileKey *key);
	/* Keep a received file, if its contents match the key. */
	bool save(const NetFileKey &key, const NetBytes &bytes);
	/* The contents, or nothing if the file is not here. */
	NetSharedBytes find(const NetFileKey &key);
	/* Where the game can open the file, or an empty text. */
	std::string path(const NetFileKey &key);

	private:
	struct Entry {
		std::string path;
		/* Nothing for a file that was looked for and is not in the directory. */
		NetSharedBytes bytes;
	};
	std::string directory;
	std::map<NetFileKey, Entry> files;

	std::string cache_directory(const NetFileKey &key) const;
};

#endif
