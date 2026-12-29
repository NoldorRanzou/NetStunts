#include "../net_recording.h"
#include "net_test.h"

/* Races kept in files: writing one, reading it, and moving through it. */

namespace
{

const legacy_u16 RACE_ID = 7U;
const legacy_u32 POSE_STEP_MS = 100U;
const legacy_u32 RACE_MS = 30000U;
const legacy_s32 COUNTDOWN_MS = 1000;
const legacy_u8 CAR_SLOT = 2U;
/* The race moves the car this much each millisecond. */
const legacy_s32 CAR_SPEED = 10;

NetMessage room_message(legacy_u8 phase, legacy_s32 clock)
{
	NetMessage message;
	message.type = NET_MESSAGE_ROOM;
	message.room.phase = phase;
	message.room.race_id = RACE_ID;
	message.room.race_clock = clock;
	NetPlayer player;
	player.slot = CAR_SLOT;
	player.name = "Ana";
	player.racing = true;
	message.room.players.push_back(player);
	return message;
}

NetMessage pose_message(legacy_u32 time)
{
	NetMessage message;
	message.type = NET_MESSAGE_POSE;
	message.race.id = RACE_ID;
	message.slot = CAR_SLOT;
	message.pose = NET_STUNTS_POSE();
	message.pose.tick = time / POSE_STEP_MS;
	message.pose.position[0] = static_cast<legacy_s32>(time) * CAR_SPEED;
	return message;
}

/* Returns the name of the file, or nothing. */
std::string write_race(const NetFileKey &track, const NetBytes &bytes, legacy_u32 length)
{
	NetRecordingInfo info;
	info.room = "Room";
	info.track = "Test.trk";
	info.mode = NET_STUNTS_LAPS;
	info.laps = 3U;
	info.players.push_back("Ana");
	size_t before = net_recording_list().size();
	NetRecorder recorder;
	CHECK(recorder.open(info, std::vector<NetRecordedFile>(1, NetRecordedFile(track, bytes))));
	NetMessage load;
	load.type = NET_MESSAGE_LOAD;
	load.race.id = RACE_ID;
	load.race.track = track;
	recorder.add(0, load);
	recorder.add(0, room_message(NET_PHASE_GRID, 0));
	recorder.add(0, room_message(NET_PHASE_RACING, -COUNTDOWN_MS));
	for (legacy_u32 time = 0; time < length; time += POSE_STEP_MS) {
		recorder.add(time, pose_message(time));
	}
	recorder.add(length, room_message(NET_PHASE_RESULTS, 0));
	recorder.close();
	std::vector<NetRecordingInfo> list = net_recording_list();
	return list.size() > before ? list[0].file : "";
}

legacy_s32 car_place(const NetSession &session)
{
	NET_STUNTS_POSE pose;
	return session.pose(CAR_SLOT, session.clock(), &pose) ? pose.position[0] : -1;
}

void test_moving(const NetRecording &recording)
{
	NetSession session("test-net-replay");
	session.open_replay(recording);
	session.start_replay();
	CHECK(session.showing(RACE_ID) && !session.racing(RACE_ID));
	/* Nothing happens before the track is on the screen. */
	session.update();
	NET_STUNTS_REPLAY state;
	CHECK(session.replay_state(&state) && state.position == 0 && state.length == RACE_MS);
	session.wait_on_grid();
	session.seek_replay(10000);
	legacy_s32 clock = 0;
	CHECK(session.race_clock(&clock) && clock == 10000 - COUNTDOWN_MS);
	legacy_s32 later = car_place(session);
	CHECK(later > 9000 * CAR_SPEED && later <= 10000 * CAR_SPEED);
	session.seek_replay(-5000);
	CHECK(session.race_clock(&clock) && clock == 5000 - COUNTDOWN_MS);
	legacy_s32 earlier = car_place(session);
	CHECK(earlier > 4000 * CAR_SPEED && earlier <= 5000 * CAR_SPEED);
	session.seek_replay(-static_cast<legacy_s32>(LEGACY_S32_MAX));
	CHECK(session.replay_state(&state) && state.position == 0 && state.speed == 100U);
	session.change_replay_speed(1);
	CHECK(session.replay_state(&state) && state.speed == 200U);
	session.pause_replay();
	session.update();
	CHECK(session.replay_state(&state) && state.speed == 0 && state.position == 0);
	session.pause_replay();
	/* Going on from there reaches the end. */
	session.seek_replay(LEGACY_S32_MAX / 2);
	CHECK(session.replay_state(&state) && state.position < RACE_MS && state.position > 0);
	for (size_t step = 0; step < 10U; ++step) {
		session.change_replay_speed(1);
	}
	Sessions all(1, &session);
	CHECK(run_until(all, [&]() { return session.view().phase == NET_PHASE_RESULTS; }));
	session.close();
	CHECK(!session.replay_state(&state));
}

} // namespace

void test_recordings()
{
	NetFileStore store("test-net-replay-source");
	NetBytes bytes(NET_CLASSIC_TRACK_SIZE, static_cast<legacy_u8>(enet_time_get()));
	NetFileKey track;
	CHECK(store.add("Test.trk", "x", bytes, &track));
	/* A race of a moment is not kept. */
	CHECK(write_race(track, bytes, POSE_STEP_MS).empty());
	std::string file = write_race(track, bytes, RACE_MS);
	CHECK(!file.empty());
	NetRecording recording;
	CHECK(net_recording_load(file, &recording));
	CHECK(recording.info.length == RACE_MS && recording.info.players.size() == 1U &&
		  recording.info.mode == NET_STUNTS_LAPS && recording.info.laps == 3U &&
		  recording.info.playable() && recording.info.room == "Room");
	CHECK(recording.files.size() == 1U && recording.files[0].first == track &&
		  recording.files[0].second == bytes);
	test_moving(recording);
	/* A file that ends in the middle of a message still has the others. */
	FILE *cut = fopen("races/cut.nsr", "wb");
	FILE *whole = fopen(("races/" + file).c_str(), "rb");
	CHECK(cut != NULL && whole != NULL);
	if (cut != NULL && whole != NULL) {
		NetBytes part(6000U);
		size_t size = fread(&part[0], 1U, part.size(), whole);
		fwrite(&part[0], 1U, size, cut);
		fclose(cut);
		fclose(whole);
		NetRecording damaged;
		CHECK(net_recording_load("cut.nsr", &damaged));
		CHECK(damaged.messages.size() > 3U &&
			  damaged.messages.size() < recording.messages.size());
	}
	CHECK(net_recording_remove("cut.nsr") && net_recording_remove(file));
	CHECK(!net_recording_load(file, &recording));
}
