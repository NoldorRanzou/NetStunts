#ifndef STUNTS_NET_SESSION_H
#define STUNTS_NET_SESSION_H

#include "net_motion.h"
#include "net_options.h"
#include "net_protocol.h"
#include "net_room.h"
#include "net_transfer.h"
#include <enet/enet.h>
#include <memory>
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
	explicit NetSession(const std::string &download_directory);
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
	/* The name of the room. */
	const std::string &room() const
	{
		return room_name;
	}
	/* The whole room, or an empty one while outside. */
	const NetRoom &view() const;
	/* Players in slot order, including the local one. */
	const std::vector<NetPlayer> &players() const
	{
		return view().players;
	}
	legacy_u32 seconds_left() const;

	/* Tracks that this player offers when hosting. */
	void set_tracks(const std::vector<NetFileKey> &tracks);
	void set_race_settings(legacy_u16 rules, legacy_u8 frame_rate);
	/* The game of the own room, now and in the next ones. */
	void set_game(const NET_STUNTS_GAME &chosen);
	void set_times(const NetRoomTimes &room_times);
	/* The files are those of an added car, already in the store. */
	void choose_car(const NetCarChoice &car, const std::vector<NetFileKey> &files);
	void vote(legacy_u8 choice);
	/* True while the screen of this race must be open, to drive or to watch. */
	bool showing(legacy_u16 race_id) const;
	/* True while the local player drives in this race. */
	bool racing(legacy_u16 race_id) const;
	/* The slot is the own one or, in the host, one of a bot. A time trial goes
	 * on after a finish, and all the other races end there for that car. */
	void finish_race(legacy_u8 slot, bool finished, legacy_u32 time);
	/* Close the screen of the race and, if there is one, stop driving. */
	void leave_race();
	/* True if the player closed that screen and can open it again. */
	bool can_watch() const;
	void watch_race();
	/* The computer of this player drives that car. */
	bool is_bot(legacy_u8 slot) const;
	/* The track is open and the car waits for the start. */
	void wait_on_grid();
	/* Milliseconds since the start, negative before it. Returns false while
	 * some players are still opening the track. */
	bool race_clock(legacy_s32 *clock) const;
	void send_pose(legacy_u8 slot, const NET_STUNTS_POSE &pose);
	/* Where a car was at a moment of the clock of ENet, which must be close to
	 * now. Returns false if that player is not in the race, and until the first
	 * position arrives. */
	bool pose(legacy_u8 slot, legacy_u32 now, NET_STUNTS_POSE *result) const;
	/* Everybody in the race, from first to last at this moment. */
	std::vector<NetPlayer> ranking() const;
	/* The race being prepared or driven. */
	const NetRace &race() const
	{
		return current_race;
	}
	/* Bytes of the race that are already here, and bytes in all. */
	void download_progress(legacy_u32 *received, legacy_u32 *total) const;
	NetFileStore &store()
	{
		return files;
	}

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
		/* Entered during a race, and still has to receive it. */
		bool needs_race;
		NetTransfer transfer;

		PeerRecord()
			: stage(PEER_UNUSED), slot(NET_HOST_SLOT), connected_at(0), needs_race(false)
		{
		}
	};

	ENetHost *host;
	ENetPeer *server;
	ENetAddress server_address;
	NetOptions settings;
	NetSessionState current_state;
	enet_uint32 state_since;
	legacy_u8 own_slot;
	std::string room_name;
	/* The host applies the rules; a client only repeats what it receives. */
	std::unique_ptr<NetRoomHost> rules;
	/* The room as it was the last time that the host looked for news. */
	NetRoom host_news;
	NetRoom received_room;
	enet_uint32 received_at;
	mutable NetFileStore files;
	std::vector<NetFileKey> tracks;
	legacy_u16 driving_rules;
	legacy_u8 frame_rate;
	NET_STUNTS_GAME game;
	NetCarChoice own_car;
	std::vector<NetFileKey> own_files;
	legacy_u8 own_vote;
	NetRace current_race;
	/* The last race that this player was ready for, the last one that ended for
	 * the own car, and the last one whose screen was closed. */
	legacy_u16 ready_race;
	legacy_u16 finished_race;
	legacy_u16 left_race;
	bool on_grid;
	/* When the race started or will start, on the clock of this computer. */
	enet_uint32 race_start;
	NetMotion motions[NET_MAX_PLAYERS];
	legacy_u32 own_progress;
	NetRoomTimes times;
	NetTransfer server_transfer;
	std::vector<PeerRecord> peers;
	std::vector<std::string> log;

	NetSession(const NetSession &);
	NetSession &operator=(const NetSession &);

	bool open_host(std::string *error);
	bool open_client(std::string *error);
	void set_state(NetSessionState state);
	void clear_room();
	void log_changes(const NetRoom &before, const NetRoom &after);
	void log_results(const NetRoom &before, const NetRoom &after);
	bool race_uses(const NetFileKey &key) const;
	std::vector<NetFileKey> missing_files() const;
	void prepare_race(const NetRace &race);
	void follow_race_clock(const NetRoom &room, enet_uint32 delay);
	void update_loading();
	void send_ready();
	void send_choice();
	void move_files(ENetPeer *peer, NetTransfer *transfer);
	void begin_connection();
	void lose_connection(const std::string &reason);
	PeerRecord &record_of(const ENetPeer *peer);
	void set_up_peer(ENetPeer *peer);
	void send(ENetPeer *peer, const NetMessage &message);
	void send_to_other_players(const NetMessage &message, legacy_u8 slot);
	bool receive_pose(const NetMessage &message);
	void send_to_players(const NetMessage &message);
	void send_race_to_new_players();
	void refuse(ENetPeer *peer, legacy_u8 reason);
	void drop_silent_peers();
	void host_event(const ENetEvent &event);
	void host_update();
	void host_receive(ENetPeer *peer, const ENetPacket *packet);
	void host_greet(ENetPeer *peer, const NetMessage &hello);
	bool host_player_message(PeerRecord *record, const NetMessage &message);
	void host_peer_left(ENetPeer *peer);
	void client_event(const ENetEvent &event);
	void client_receive(const ENetPacket *packet);
	bool client_room_message(const NetMessage &message);
};

#endif
