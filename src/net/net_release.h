#ifndef STUNTS_NET_RELEASE_H
#define STUNTS_NET_RELEASE_H

#include "../restunts/c/legacy.h"
#include <string>

/* A file of the latest release, as GitHub describes it. */
struct NetRelease {
	std::string version;
	std::string tag;
	std::string file;
	legacy_u32 size;
	/* In hexadecimal. */
	std::string sha256;

	NetRelease() : size(0)
	{
	}
};

/* True if a version such as 1.2.1 goes after another one. */
bool net_version_is_newer(const std::string &version, const std::string &than);
/* Read the answer of GitHub about the latest release, whose tag is the letter v
 * and the version. Returns false if it is not newer than this program, or if it
 * does not have the file, whose name has the version between both parts. */
bool net_release_read(const std::string &json, const std::string &current,
					  const std::string &before, const std::string &after, NetRelease *release);

#endif
