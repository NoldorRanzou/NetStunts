#include "net_files.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

namespace
{

const legacy_u32 CRC32_POLYNOMIAL = 0xEDB88320UL;
const legacy_u32 CRC32_INITIAL = 0xFFFFFFFFUL;
const size_t CAR_ID_LENGTH = 4U;
const size_t MAX_STEM_LENGTH = 24U;
const legacy_char FORBIDDEN_CHARACTERS[] = "\"*/:<>?\\|.";
const legacy_char *const SHARED_CARS[] = {"ANSX", "AUDI", "COUN", "FGTO", "JAGU", "LANC", "LM02",
										  "P962", "PC04", "PMIN", "VETT", "MCMU", "TERR"};
const legacy_char *const ORIGINAL_TRACKS[] = {"BERNIES.TRK", "CHERRY.TRK", "DEFAULT.TRK",
											  "HELEN.TRK",	 "JOES.TRK",   "SKIDS.TRK"};
/* Windows opens these names as devices, whatever their extension is. */
const legacy_char *const DEVICE_NAMES[] = {"CON", "PRN", "AUX", "NUL", "COM", "LPT"};
const size_t DEVICE_NAME_LENGTH = 3U;

struct CarFileFamily {
	const legacy_char *prefix;
	const legacy_char *extensions;
};
const CarFileFamily CAR_FILE_FAMILIES[] = {
	{"CAR", ".RES.PRE"},
	{"STDA", ".PVS.VSH.XVS.PES.ESH"},
	{"STDB", ".PVS.VSH.XVS.PES.ESH"},
	{"ST", ".P3S.3SH.H3D"},
	{"", ".ZIP"},
};

template <typename Type, size_t Count> size_t count_of(const Type (&)[Count])
{
	return Count;
}

void make_directory(const std::string &path)
{
#ifdef _WIN32
	_mkdir(path.c_str());
#else
	const mode_t directory_mode = 0755;
	mkdir(path.c_str(), directory_mode);
#endif
}

bool stem_valid(const std::string &stem)
{
	if (stem.empty() || stem.size() > MAX_STEM_LENGTH) {
		return false;
	}
	for (size_t index = 0; index < stem.size(); ++index) {
		legacy_char character = stem[index];
		if (character < ' ' || character > '~' || (character >= 'a' && character <= 'z') ||
			strchr(FORBIDDEN_CHARACTERS, character) != NULL) {
			return false;
		}
	}
	if (stem[0] == ' ' || stem[stem.size() - 1U] == ' ') {
		return false;
	}
	for (size_t index = 0; index < count_of(DEVICE_NAMES); ++index) {
		if (stem.compare(0, DEVICE_NAME_LENGTH, DEVICE_NAMES[index]) == 0 &&
			stem.size() <= DEVICE_NAME_LENGTH + 1U) {
			return false;
		}
	}
	return true;
}

/* Separate a valid name at its only dot. */
bool split(const NetFileKey &key, std::string *stem, std::string *extension)
{
	size_t dot = key.name.find('.');
	if (dot == std::string::npos || key.size == 0 || key.size > NET_MAX_FILE_SIZE) {
		return false;
	}
	*stem = key.name.substr(0, dot);
	*extension = key.name.substr(dot);
	return stem_valid(*stem);
}

} // namespace

bool NetFileKey::operator<(const NetFileKey &other) const
{
	if (crc != other.crc) {
		return crc < other.crc;
	}
	return size != other.size ? size < other.size : name < other.name;
}

legacy_u32 net_crc32(const legacy_u8 *data, size_t size)
{
	legacy_u32 crc = CRC32_INITIAL;
	for (size_t index = 0; index < size; ++index) {
		crc ^= data[index];
		for (legacy_u32 bit = 0; bit < LEGACY_BYTE_BITS; ++bit) {
			crc = (crc >> 1U) ^ ((crc & 1U) != 0 ? CRC32_POLYNOMIAL : 0U);
		}
	}
	return ~crc;
}

bool net_file_is_track(const NetFileKey &key)
{
	std::string stem;
	std::string extension;
	/* The game reads classic tracks into a buffer of exactly this size. */
	return split(key, &stem, &extension) &&
		   (extension == ".CSTRK" || (extension == ".TRK" && key.size == NET_CLASSIC_TRACK_SIZE));
}

std::string net_file_car_id(const NetFileKey &key)
{
	std::string stem;
	std::string extension;
	if (!split(key, &stem, &extension)) {
		return std::string();
	}
	for (size_t index = 0; index < count_of(CAR_FILE_FAMILIES); ++index) {
		const CarFileFamily &family = CAR_FILE_FAMILIES[index];
		size_t prefix = strlen(family.prefix);
		/* All extensions of the families are a dot and three letters. */
		if (stem.size() == prefix + CAR_ID_LENGTH && stem.compare(0, prefix, family.prefix) == 0 &&
			extension.size() == CAR_ID_LENGTH &&
			strstr(family.extensions, extension.c_str()) != NULL) {
			return stem.substr(prefix);
		}
	}
	return std::string();
}

bool net_file_is_car(const NetFileKey &key)
{
	std::string id = net_file_car_id(key);
	for (size_t index = 0; index < count_of(SHARED_CARS); ++index) {
		if (id == SHARED_CARS[index]) {
			return false;
		}
	}
	return !id.empty();
}

bool net_file_is_original_track(const NetFileKey &key)
{
	for (size_t index = 0; index < count_of(ORIGINAL_TRACKS); ++index) {
		if (key.name == ORIGINAL_TRACKS[index]) {
			return true;
		}
	}
	return false;
}

bool net_car_id_valid(const std::string &id)
{
	return id.size() == CAR_ID_LENGTH && stem_valid(id);
}

NetFileStore::NetFileStore(const std::string &cache_directory) : directory(cache_directory)
{
}

bool NetFileStore::add(const std::string &name, const std::string &path, const NetBytes &bytes,
					   NetFileKey *key)
{
	key->name = name;
	for (size_t index = 0; index < key->name.size(); ++index) {
		legacy_char &character = key->name[index];
		if (character >= 'a' && character <= 'z') {
			character = static_cast<legacy_char>(character - 'a' + 'A');
		}
	}
	if (bytes.empty() || bytes.size() > NET_MAX_FILE_SIZE) {
		return false;
	}
	key->size = static_cast<legacy_u32>(bytes.size());
	key->crc = net_crc32(&bytes[0], bytes.size());
	if (!net_file_is_track(*key) && !net_file_is_car(*key)) {
		return false;
	}
	Entry &entry = files[*key];
	entry.path = path;
	entry.bytes.reset(new NetBytes(bytes));
	return true;
}

std::string NetFileStore::cache_directory(const NetFileKey &key) const
{
	legacy_char contents[32];
	snprintf(contents, sizeof(contents), "/%08" LEGACY_PRIX32 "-%" LEGACY_PRIu32, key.crc,
			 key.size);
	return directory + contents;
}

NetSharedBytes NetFileStore::find(const NetFileKey &key)
{
	std::map<NetFileKey, Entry>::iterator known = files.find(key);
	if (known != files.end()) {
		return known->second.bytes;
	}
	if (!net_file_is_track(key) && !net_file_is_car(key)) {
		return NetSharedBytes();
	}
	Entry &entry = files[key];
	entry.path = cache_directory(key) + "/" + key.name;
	FILE *file = fopen(entry.path.c_str(), "rb");
	if (file == NULL) {
		return NetSharedBytes();
	}
	/* One extra byte reveals a file that grew. */
	std::shared_ptr<NetBytes> bytes(new NetBytes(key.size + 1U));
	size_t count = fread(&(*bytes)[0], 1U, bytes->size(), file);
	fclose(file);
	if (count == key.size && net_crc32(&(*bytes)[0], count) == key.crc) {
		bytes->resize(count);
		entry.bytes = bytes;
	}
	return entry.bytes;
}

std::string NetFileStore::path(const NetFileKey &key)
{
	return find(key) ? files[key].path : std::string();
}

bool NetFileStore::save(const NetFileKey &key, const NetBytes &bytes)
{
	if ((!net_file_is_track(key) && !net_file_is_car(key)) || bytes.size() != key.size ||
		net_crc32(&bytes[0], bytes.size()) != key.crc) {
		return false;
	}
	make_directory(directory);
	make_directory(cache_directory(key));
	Entry entry;
	entry.path = cache_directory(key) + "/" + key.name;
	FILE *file = fopen(entry.path.c_str(), "wb");
	if (file == NULL) {
		return false;
	}
	bool written = fwrite(&bytes[0], 1U, bytes.size(), file) == bytes.size();
	written = fclose(file) == 0 && written;
	if (written) {
		entry.bytes.reset(new NetBytes(bytes));
		files[key] = entry;
	}
	return written;
}
