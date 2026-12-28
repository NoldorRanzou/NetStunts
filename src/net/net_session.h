#ifndef STUNTS_NET_SESSION_H
#define STUNTS_NET_SESSION_H

#include "net_options.h"
#include "net_protocol.h"
#include <enet/enet.h>
#include <string>
#include <vector>

/* A client waits this long for an answer, and then before trying again. */
static const legacy_u32 NET_CONNECT_TIMEOUT_MS = 5000U;
static const legacy_u32 NET_RETRY_DELAY_MS = 3000U;

enum NetSessionState {
	NET_SESSION_CLOSED,
	NET_SESSION_HOSTING,
	NET_SESSION_CONNECTING,
	NET_SESSION_GREETING,
	NET_SESSION_JOINED,
	NET_SESSION_WAITING_RETRY,
	NET_SESSION_REFUSED,
};

/* One room, seen from the host or from a client. Everything runs on the thread
 * that calls update(), which never waits for the network. The caller keeps ENet
 * initialized while a session exists. */
class NetSession
{
	public:
	NetSession();
	~NetSession();

	bool open(const NetOptions &options, std::string *error);
	void update();
	void close();

	NetSessionState state() const
	{
		return current_state;
	}
	legacy_u8 local_slot() const
	{
		return own_slot;
	}
	const std::string &room() const
	{
		return room_name;
	}
	/* Players in slot order, including the local one. */
	std::vector<NetPlayer> players() const;
	/* A short line for the window title. */
	std::string status() const;
	/* Events since the last call, one line each. */
	std::vector<std::string> take_log();

	private:
	enum PeerStage {
		PEER_UNUSED,
		PEER_WAITING_HELLO,
		PEER_PLAYING,
		PEER_CLOSING,
	};
	struct PeerRecord {
		PeerStage stage;
		legacy_u8 slot;
		enet_uint32 connected_at;
	};

	ENetHost *host;
	ENetPeer *server;
	ENetAddress server_address;
	NetOptions settings;
	NetSessionState current_state;
	enet_uint32 state_since;
	legacy_u8 own_slot;
	std::string room_name;
	/* An empty name marks a free slot. */
	std::string slots[NET_MAX_PLAYERS];
	std::vector<PeerRecord> peers;
	std::vector<std::string> log;

	NetSession(const NetSession &);
	NetSession &operator=(const NetSession &);

	bool open_host(std::string *error);
	bool open_client(std::string *error);
	void set_state(NetSessionState state);
	void clear_players();
	void begin_connection();
	void lose_connection(const std::string &reason);
	PeerRecord &record_of(const ENetPeer *peer);
	void send(ENetPeer *peer, const NetMessage &message);
	void send_to_players(const NetMessage &message, const ENetPeer *except);
	void refuse(ENetPeer *peer, legacy_u8 reason);
	void drop_silent_peers();
	void host_event(const ENetEvent &event);
	void host_receive(ENetPeer *peer, const ENetPacket *packet);
	void host_peer_left(ENetPeer *peer);
	void client_event(const ENetEvent &event);
	void client_receive(const ENetPacket *packet);
};

#endif
