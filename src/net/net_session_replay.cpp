#include "net_session.h"
#include <algorithm>

/* Keeping the races of a room in files, and showing them again. */

namespace
{

/* Far from zero, because some moments of the race are before its start. */
const legacy_u32 REPLAY_ORIGIN_MS = 1000000U;
/* The race, and the room where all wait for the start. */
const size_t REPLAY_FIRST_MESSAGES = 2U;
/* A pause of the program is not a part of the race. */
const legacy_u32 REPLAY_MAX_STEP_MS = 250U;
/* Going forward stops here, to see how it ends. */
const legacy_u32 REPLAY_END_MS = 3000U;
const legacy_u32 REPLAY_SPEEDS[] = {25U, 50U, 100U, 200U, 400U, 800U};
const size_t REPLAY_SPEED_COUNT = sizeof(REPLAY_SPEEDS) / sizeof(REPLAY_SPEEDS[0]);
const size_t REPLAY_USUAL_SPEED = 2U;
const legacy_u32 PERCENT = 100U;

} // namespace

legacy_u32 NetSession::clock() const
{
	return replay ? REPLAY_ORIGIN_MS + replay_time : enet_time_get();
}

/* Everything that the race needs, except the tracks of the original game. */
std::vector<NetRecordedFile> NetSession::race_files()
{
	std::vector<NetFileKey> keys;
	if (!net_file_is_original_track(current_race.track)) {
		keys.push_back(current_race.track);
	}
	for (size_t index = 0; index < current_race.cars.size(); ++index) {
		keys.push_back(current_race.cars[index].file);
	}
	std::vector<NetRecordedFile> result;
	for (size_t index = 0; index < keys.size(); ++index) {
		NetSharedBytes bytes = files.find(keys[index]);
		if (bytes) {
			result.push_back(NetRecordedFile(keys[index], *bytes));
		}
	}
	return result;
}

void NetSession::begin_recording(const NetRoom &room)
{
	NetRecordingInfo info;
	info.room = room_name;
	info.track = current_race.track.name;
	info.mode = current_race.game.mode;
	info.laps = current_race.game.laps;
	for (size_t index = 0; index < room.players.size(); ++index) {
		if (room.players[index].racing) {
			info.players.push_back(room.players[index].name);
		}
	}
	if (!recorder.open(info, race_files())) {
		return;
	}
	recording_since = clock();
	NetMessage load;
	load.type = NET_MESSAGE_LOAD;
	load.race = current_race;
	recorder.add(0, load);
	NetMessage grid;
	grid.type = NET_MESSAGE_ROOM;
	grid.room = room;
	grid.room.phase = NET_PHASE_GRID;
	recorder.add(0, grid);
}

/* The room changed. The file goes from the start of a race to its end. */
void NetSession::record_room(const NetRoom &room)
{
	bool racing_now = room.phase == NET_PHASE_RACING && room.race_id == current_race.id;
	if (!recorder.is_open()) {
		if (!keeps_races || settings.dedicated || replay || !racing_now ||
			!missing_files().empty()) {
			return;
		}
		begin_recording(room);
	}
	NetMessage message;
	message.type = NET_MESSAGE_ROOM;
	message.room = room;
	message.room.race_clock = static_cast<legacy_s32>(clock() - race_start);
	record(message);
	if (!racing_now) {
		recorder.close();
	}
}

void NetSession::record(const NetMessage &message)
{
	if (recorder.is_open()) {
		recorder.add(clock() - recording_since, message);
	}
}

void NetSession::open_replay(const NetRecording &recording)
{
	close();
	settings = NetOptions();
	settings.spectate = true;
	replay.reset(new NetRecording(recording));
	replay_next = 0;
	replay_time = 0;
	replay_speed = REPLAY_USUAL_SPEED;
	replay_paused = false;
	own_slot = NET_NO_SLOT;
	room_name = recording.info.room;
	set_state(NET_SESSION_REPLAYING);
}

void NetSession::start_replay()
{
	for (size_t index = 0; index < replay->files.size(); ++index) {
		const NetRecordedFile &file = replay->files[index];
		if (!files.find(file.first)) {
			files.save(file.first, file.second);
		}
	}
	while (replay_next < REPLAY_FIRST_MESSAGES && replay_next < replay->messages.size()) {
		show_message(replay->messages[replay_next++]);
	}
	update_loading();
}

void NetSession::show_message(const NetRecordedMessage &recorded)
{
	NetMessage message;
	if (!net_message_decode(recorded.bytes.data(), recorded.bytes.size(), &message)) {
		return;
	}
	switch (message.type) {
		case NET_MESSAGE_LOAD:
			prepare_race(message.race);
			break;
		case NET_MESSAGE_ROOM:
			log_results(received_room, message.room);
			if (message.room.phase == NET_PHASE_RACING &&
				received_room.phase != NET_PHASE_RACING) {
				follow_race_clock(message.room, 0);
			}
			received_room = message.room;
			received_at = clock();
			break;
		case NET_MESSAGE_POSE:
			receive_pose(message);
			break;
		case NET_MESSAGE_CHAT:
			write_log(message.text.empty() ? message.chat : message.text + ": " + message.chat);
			break;
		default:
			break;
	}
}

void NetSession::show_until(legacy_u32 time)
{
	while (replay_next < replay->messages.size() &&
		   replay->messages[replay_next].time <= time) {
		replay_time = replay->messages[replay_next].time;
		show_message(replay->messages[replay_next++]);
	}
	replay_time = time;
}

void NetSession::update_replay()
{
	enet_uint32 now = enet_time_get();
	legacy_u32 elapsed = std::min<legacy_u32>(now - replay_updated_at, REPLAY_MAX_STEP_MS);
	replay_updated_at = now;
	/* The car of the first moment waits until the track is open. */
	if (!on_grid || replay_paused) {
		return;
	}
	show_until(replay_time + elapsed * REPLAY_SPEEDS[replay_speed] / PERCENT);
	if (replay_time > replay->info.length && received_room.phase == NET_PHASE_RACING) {
		/* The end of the file is missing. */
		received_room.phase = NET_PHASE_RESULTS;
	}
}

void NetSession::seek_replay(legacy_s32 change)
{
	if (!replay || !on_grid) {
		return;
	}
	legacy_s32 length = static_cast<legacy_s32>(replay->info.length);
	legacy_s32 last = std::max<legacy_s32>(length - static_cast<legacy_s32>(REPLAY_END_MS), 0);
	legacy_s32 now = static_cast<legacy_s32>(replay_time);
	if (change > 0 && now >= last) {
		return;
	}
	/* Do not add first: the change to go to the beginning can be any number. */
	legacy_s32 target = change < -now ? 0 : std::min(now + change, last);
	if (target < now) {
		/* The only way back is to show it again from the beginning. */
		prepare_race(current_race);
		on_grid = true;
		received_room.phase = NET_PHASE_GRID;
		replay_next = REPLAY_FIRST_MESSAGES;
	}
	show_until(static_cast<legacy_u32>(target));
	log.clear();
}

void NetSession::change_replay_speed(legacy_s8 direction)
{
	if (direction > 0 && replay_speed + 1U < REPLAY_SPEED_COUNT) {
		++replay_speed;
	} else if (direction < 0 && replay_speed > 0) {
		--replay_speed;
	}
}

void NetSession::pause_replay()
{
	replay_paused = !replay_paused;
}

bool NetSession::replay_state(NET_STUNTS_REPLAY *result) const
{
	if (!replay) {
		return false;
	}
	result->position = std::min(replay_time, replay->info.length);
	result->length = replay->info.length;
	result->speed = replay_paused ? 0 : static_cast<legacy_u16>(REPLAY_SPEEDS[replay_speed]);
	return true;
}
