#ifndef STUNTS_NET_TEST_H
#define STUNTS_NET_TEST_H

#include "../net_options.h"
#include "../net_protocol.h"
#include "../net_room.h"
#include "../net_session.h"
#include <stdio.h>
#include <string>
#include <vector>

/* What the files of the online test share. */
static const legacy_u16 TEST_PORT = 27455U;
/* Received files go to the build directory, where the test runs. */
static const legacy_char DOWNLOADS[] = "test-net-files";
static const enet_uint32 STEP_LIMIT_MS = 4000U;
static const enet_uint32 STEP_WAIT_MS = 2U;
extern legacy_int net_test_failures;

#define CHECK(condition)                                                                           \
	do {                                                                                           \
		if (!(condition)) {                                                                        \
			printf("FAILED line %d: %s\n", __LINE__, #condition);                                  \
			++net_test_failures;                                                                   \
		}                                                                                          \
	} while (0)

inline NetFileKey file_key(const std::string &name, legacy_u32 size)
{
	NetFileKey key;
	key.name = name;
	key.size = size;
	key.crc = size;
	return key;
}

typedef std::vector<NetSession *> Sessions;

template <typename Condition>
bool run_until(const Sessions &sessions, Condition condition, enet_uint32 limit = STEP_LIMIT_MS)
{
	enet_uint32 start = enet_time_get();
	while (enet_time_get() - start < limit) {
		for (size_t index = 0; index < sessions.size(); ++index) {
			sessions[index]->update();
		}
		if (condition()) {
			return true;
		}
		ENetSocketSet none;
		ENET_SOCKETSET_EMPTY(none);
#ifdef _WIN32
		Sleep(STEP_WAIT_MS);
#else
		enet_socketset_select(0, &none, NULL, STEP_WAIT_MS);
#endif
	}
	return false;
}

inline NetOptions options_for(NetMode mode, const std::string &name)
{
	NetOptions options;
	options.mode = mode;
	options.port = TEST_PORT;
	options.address = "127.0.0.1";
	options.name = name;
	options.room = "Prueba";
	return options;
}

/* test-net-host.cpp */
void test_host_side();
/* test-net-rooms.cpp */
void test_rooms();
/* test-net-recording.cpp */
void test_recordings();

#endif
