#ifndef STUNTS_NET_SESSION_H
#define STUNTS_NET_SESSION_H

#include "net_bans.h"
#include "net_events.h"
#include "net_gaps.h"
#include "net_motion.h"
#include "net_options.h"
#include "net_protocol.h"
#include "net_recording.h"
#include "net_replay.h"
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
	/* Showing a race that was kept in a file. There is no network. */
	NET_SESSION_REPLAYING,
};

/* Somebody in the room, for the commands of the host. */
struct NetPerson {
	/* From 1 to 8 for the players, by their slots, and then the spectators. */
	legacy_u32 number;
	std::string name;
	/* Empty for the host and for the bots. */
	std::string address;
	/* Milliseconds of a trip to that computer and back. */
	legacy_u32 ping;
	bool bot;
	bool spectator;
};

struct NetLogLine {
	std::string text;
	/* Only for the console of a dedicated server. */
	bool detail;

	NetLogLine(const std::string &line, bool is_detail) : text(line), detail(is_detail)
	{
	}
};

/* What somebody wrote to the room, starting with an exclamation mark. */
struct NetRequest {
	legacy_u32 number;
	std::string name;
	std::string text;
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
	void vote_mode(legacy_u8 mode);
	/* Ask for the same race again, or stop asking. */
	void ask_rematch(bool wanted);
	/* Write to everybody in the room. */
	void say(const std::string &text);
	/* True while the screen of this race must be open, to drive or to watch. */
	bool showing(legacy_u16 race_id) const;
	/* True while the local player drives in this race. */
	bool racing(legacy_u16 race_id) const;
	const NetGaps &gaps() const
	{
		return trips;
	}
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
	/* The lap that a car of the race is doing, from 1. */
	legacy_u8 lap(legacy_u8 slot) const
	{
		return slot < NET_MAX_PLAYERS && laps[slot] != 0 ? laps[slot] : 1U;
	}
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

	/* Keep the next races in files. */
	void set_recording(bool wanted)
	{
		keeps_races = wanted;
	}
	/* The time of the positions, in milliseconds. That of ENet, except in a
	 * recorded race, which can stop and go back. */
	legacy_u32 clock() const;
	/* Take the place of a room with a recorded race. */
	void open_replay(const NetRecording &recording);
	/* The tracks of this computer are there. The race does not show if one is
	 * missing. */
	void start_replay();
	/* Go forward or back that many milliseconds. */
	void seek_replay(legacy_s32 change);
	/* Positive for a faster one. */
	void change_replay_speed(legacy_s8 direction);
	/* Stop, or go on. */
	void pause_replay();
	/* Returns false if this is not a recorded race. */
	bool replay_state(NET_STUNTS_REPLAY *result) const;

	/* A short line for the window title. */
	std::string status() const;
	/* Events since the last call, one line each. */
	std::vector<NetLogLine> take_log();

	/* The rest is only for the host. The rules are NULL in a client. */
	NetRoomHost *host_rules()
	{
		return rules.get();
	}
	/* The room itself writes to everybody. */
	void announce(const std::string &text);
	/* Players and then spectators. */
	std::vector<NetPerson> people() const;
	/* Take somebody out of the room, who learns the reason. Returns false for the
	 * host, the bots and the numbers that nobody has. */
	bool expel(legacy_u32 number, legacy_u8 reason);
	NetBans &bans()
	{
		return banned;
	}
	void set_room_name(const std::string &name);
	/* An empty one lets everybody in. */
	void set_password(const std::string &password);
	bool has_password() const
	{
		return !settings.password.empty();
	}
	/* Zero for no limit. */
	void set_max_ping(legacy_u32 milliseconds)
	{
		max_ping = milliseconds;
	}
	void set_max_spectators(legacy_u8 count)
	{
		max_spectators = count;
	}
	/* The cars of the own room, from NET_STUNTS_MIN_PLAYERS to NET_MAX_PLAYERS. */
	void set_max_players(legacy_u8 count);
	legacy_u8 player_limit() const
	{
		return max_players;
	}
	legacy_u8 spectator_limit() const
	{
		return max_spectators;
	}
	/* What the players asked for with their messages. */
	std::vector<NetRequest> take_requests();
	const NetOptions &options() const
	{
		return settings;
	}
	/* The connection of the room, whose port the list of rooms has to know. */
	ENetHost *network()
	{
		return host;
	}

	private:
	enum PeerStage {
		PEER_UNUSED,
		PEER_WAITING_HELLO,
		PEER_PLAYING,
		PEER_CLOSING,
	};
	struct PeerRecord {
		PeerStage stage;
		/* None for a spectator, who has a seat and a name instead. */
		legacy_u8 slot;
		legacy_u8 seat;
		std::string name;
		std::string address;
		/* When it wrote its last lines, to stop those who write too much. */
		legacy_u32 written_at;
		legacy_u32 written;
		/* Since when its connection is slower than what the host allows. */
		enet_uint32 slow_since;
		bool slow;
		enet_uint32 connected_at;
		/* Entered during a race, and still has to receive it. */
		bool needs_race;
		NetTransfer transfer;

		PeerRecord()
			: stage(PEER_UNUSED), slot(NET_NO_SLOT), seat(0), written_at(0), written(0),
			  slow_since(0), slow(false), connected_at(0), needs_race(false)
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
	legacy_u8 own_mode_vote;
	bool own_rematch;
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
	NetGaps trips;
	NetRoomTimes times;
	NetTransfer server_transfer;
	std::vector<PeerRecord> peers;
	NetBans banned;
	NetRaceEvents events;
	legacy_u32 max_ping;
	legacy_u8 max_players;
	legacy_u8 max_spectators;
	enet_uint32 pings_at;
	std::vector<NetRequest> requests;
	std::vector<NetLogLine> log;
	/* As the last position of each car says, or zero. */
	legacy_u8 laps[NET_MAX_PLAYERS];
	bool keeps_races;
	NetRecorder recorder;
	legacy_u32 recording_since;
	std::unique_ptr<NetRecording> replay;
	/* The next message to show, and the present moment of the recorded race. */
	size_t replay_next;
	legacy_u32 replay_time;
	enet_uint32 replay_updated_at;
	size_t replay_speed;
	bool replay_paused;

	NetSession(const NetSession &);
	NetSession &operator=(const NetSession &);

	bool open_host(std::string *error);
	bool open_client(std::string *error);
	void set_state(NetSessionState state);
	void write_log(const std::string &line);
	void write_detail(const std::string &line);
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
	std::vector<NetRecordedFile> race_files();
	void begin_recording(const NetRoom &room);
	void record_room(const NetRoom &room);
	void record(const NetMessage &message);
	void show_message(const NetRecordedMessage &recorded);
	void show_until(legacy_u32 time);
	void update_replay();
	/* The host can start the votes again. */
	void follow_choices(const NetRoom &room);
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
	legacy_u8 host_door(const std::string &address, const NetMessage &hello) const;
	std::vector<std::string> spectator_names() const;
	legacy_u8 free_seat() const;
	void log_votes(const NetRoom &before, const NetRoom &after);
	static legacy_u32 number_of(const PeerRecord &record);
	void host_chat(PeerRecord *record, const std::string &text);
	void host_spread_chat(legacy_u32 number, legacy_u8 slot, const std::string &name,
						  const std::string &text);
	void host_watch_race();
	void drop_slow_peers();
	void update_pings();
	/* The name, or another one if somebody here already has it. */
	std::string free_name(const std::string &name) const;
	void host_peer_left(ENetPeer *peer);
	void client_event(const ENetEvent &event);
	void client_receive(const ENetPacket *packet);
	bool client_room_message(const NetMessage &message);
};

#endif
