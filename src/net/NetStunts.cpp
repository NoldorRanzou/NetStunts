#include "NetStunts.h"
#include "net_options.h"
#include "net_session.h"
#include <stdio.h>

namespace
{

const legacy_char TITLE_PREFIX[] = "Stunts Online - ";

NetSession *session;
std::string window_title;

void print_log()
{
	std::vector<std::string> lines = session->take_log();
	for (size_t index = 0; index < lines.size(); ++index) {
		printf("[net] %s\n", lines[index].c_str());
	}
	if (!lines.empty()) {
		fflush(stdout);
	}
}

legacy_int fail(const std::string &error)
{
	fprintf(stderr, "%s\n", error.c_str());
	return 0;
}

} // namespace

legacy_int net_stunts_start(legacy_int *argc, legacy_char **argv)
{
	NetOptions options;
	std::string error;
	if (!net_options_parse(argc, argv, &options, &error)) {
		return fail(error);
	}
	if (options.mode == NET_MODE_OFFLINE) {
		return 1;
	}
	if (enet_initialize() != 0) {
		return fail("Cannot start the network.");
	}
	session = new NetSession();
	bool opened = session->open(options, &error);
	if (!opened) {
		net_stunts_stop();
		return fail(error);
	}
	print_log();
	return 1;
}

void net_stunts_update(void)
{
	if (session != NULL) {
		session->update();
		print_log();
	}
}

const legacy_char *net_stunts_changed_title(void)
{
	if (session == NULL) {
		return NULL;
	}
	std::string title = TITLE_PREFIX + session->status();
	if (title == window_title) {
		return NULL;
	}
	window_title.swap(title);
	return window_title.c_str();
}

void net_stunts_stop(void)
{
	if (session != NULL) {
		delete session;
		session = NULL;
		enet_deinitialize();
	}
}
