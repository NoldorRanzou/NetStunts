#include "../net/net_console.h"
#include "../net/net_master.h"
#include "../net/net_options.h"
#include <stdio.h>
#include <string>

/* NetStunts-Master: the public list of rooms. See src/net/net_rooms.h. */

namespace
{

const legacy_char LOG_FILE[] = "master.log";
const legacy_u32 WAIT_MS = 1000U;

} // namespace

/* Match the argument and result types required by the C runtime. */
int main(int argc, char **argv)
{
	NetOptions options;
	options.port = NET_MASTER_PORT;
	bool has_port = argc == 3 && std::string(argv[1]) == "-port";
	if (argc != 1 && (!has_port || !net_options_set_port(argv[2], &options))) {
		fprintf(stderr, "Usage: NetStunts-Master [-port PORT], from 1 to 65535.\n");
		return 1;
	}
	if (enet_initialize() != 0) {
		fprintf(stderr, "Cannot start the network.\n");
		return 1;
	}
	NetMaster master;
	if (!master.open(options.port)) {
		fprintf(stderr, "Cannot open UDP port %u. Another program may be using it.\n",
				static_cast<legacy_uint>(options.port));
		return 1;
	}
	net_console_log_to(LOG_FILE);
	net_console_write("Master server of NetStunts on UDP port " + std::to_string(options.port) +
					  ". Press Ctrl+C to close it.");
	for (;;) {
		master.update(WAIT_MS);
		std::vector<std::string> lines = master.take_log();
		for (size_t index = 0; index < lines.size(); ++index) {
			net_console_write(lines[index]);
		}
	}
}
