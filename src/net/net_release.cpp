#include "net_release.h"
#include <sstream>

namespace
{

const size_t MAX_VERSION_LENGTH = 20U;
const legacy_u32 MAX_PACKAGE_SIZE = 300UL * 1024UL * 1024UL;
const legacy_char DIGEST_PREFIX[] = "sha256:";
const size_t DIGEST_LENGTH = 64U;

/* The position of the value of a key, or npos. Quotes inside the texts are
 * escaped, so they cannot look like a key. */
size_t find_value(const std::string &json, const std::string &key, size_t from)
{
	std::string quoted = '"' + key + '"';
	for (size_t found = json.find(quoted, from); found != std::string::npos;
		 found = json.find(quoted, found)) {
		found += quoted.size();
		size_t after = json.find_first_not_of(" \r\n\t", found);
		if (after != std::string::npos && json[after] == ':') {
			return json.find_first_not_of(" \r\n\t", after + 1U);
		}
	}
	return std::string::npos;
}

std::string read_text(const std::string &json, size_t position)
{
	if (position == std::string::npos || json[position] != '"') {
		return std::string();
	}
	size_t end = json.find('"', position + 1U);
	return end != std::string::npos ? json.substr(position + 1U, end - position - 1U)
									: std::string();
}

} // namespace

bool net_version_is_newer(const std::string &version, const std::string &than)
{
	std::istringstream left(version);
	std::istringstream right(than);
	while (left || right) {
		legacy_u32 left_number = 0;
		legacy_u32 right_number = 0;
		legacy_char point;
		/* A missing number is a zero: 1.2 is the same as 1.2.0. */
		left >> left_number;
		right >> right_number;
		if (left_number != right_number) {
			return left_number > right_number;
		}
		left >> point;
		right >> point;
	}
	return false;
}

bool net_release_read(const std::string &json, const std::string &current,
					  const std::string &before, const std::string &after, NetRelease *release)
{
	NetRelease result;
	result.tag = read_text(json, find_value(json, "tag_name", 0));
	result.version = result.tag.substr(!result.tag.empty() && result.tag[0] == 'v' ? 1U : 0U);
	if (result.version.empty() || result.version.size() > MAX_VERSION_LENGTH ||
		result.version.find_first_not_of("0123456789.") != std::string::npos ||
		!net_version_is_newer(result.version, current)) {
		return false;
	}
	result.file = before + result.version + after;
	size_t asset = find_value(json, "assets", 0);
	while (asset != std::string::npos) {
		asset = find_value(json, "name", asset);
		if (read_text(json, asset) == result.file) {
			break;
		}
	}
	size_t size = asset != std::string::npos ? find_value(json, "size", asset) : asset;
	if (size == std::string::npos) {
		return false;
	}
	std::string digest = read_text(json, find_value(json, "digest", asset));
	std::istringstream(json.substr(size, MAX_VERSION_LENGTH)) >> result.size;
	if (result.size == 0 || result.size > MAX_PACKAGE_SIZE ||
		digest.compare(0, sizeof(DIGEST_PREFIX) - 1U, DIGEST_PREFIX) != 0) {
		return false;
	}
	result.sha256 = digest.substr(sizeof(DIGEST_PREFIX) - 1U);
	if (result.sha256.size() != DIGEST_LENGTH ||
		result.sha256.find_first_not_of("0123456789abcdef") != std::string::npos) {
		return false;
	}
	*release = result;
	return true;
}
