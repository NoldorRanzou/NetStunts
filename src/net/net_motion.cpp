#include "net_motion.h"

#include <stddef.h>

namespace
{

const legacy_f64 MS_PER_SECOND = 1000.0;
const legacy_u8 DEFAULT_FRAME_RATE = 20U;
/* Enough for more than a second. */
const size_t KEPT_POSES = 32U;
/* Each arrival corrects the clock a little, so that one late packet is not
 * visible. A larger difference means that a computer stopped for a while. */
const legacy_f64 CLOCK_CORRECTION = 0.05;
const legacy_f64 CLOCK_JUMP_MS = 500.0;
/* The delay covers the distance between two steps and the usual variation. */
const legacy_f64 DELAY_TICKS = 1.25;
const legacy_f64 DELAY_JITTERS = 3.0;
const legacy_f64 MAX_DELAY_MS = 400.0;
/* A car whose positions stop arriving continues this long, and then waits. */
const legacy_f64 MAX_GUESS_MS = 250.0;
const legacy_s32 ANGLE_TURN = 1024;

legacy_s32 blend(legacy_s32 from, legacy_s32 to, legacy_f64 fraction)
{
	return from + static_cast<legacy_s32>((static_cast<legacy_f64>(to) - from) * fraction);
}

/* By the shortest way around. */
legacy_s16 blend_angle(legacy_s16 from, legacy_s16 to, legacy_f64 fraction)
{
	legacy_s32 difference = (to - from) & (ANGLE_TURN - 1);
	if (difference >= ANGLE_TURN / 2) {
		difference -= ANGLE_TURN;
	}
	return static_cast<legacy_s16>(blend(from, from + difference, fraction) & (ANGLE_TURN - 1));
}

void blend_poses(const NET_STUNTS_POSE &from, const NET_STUNTS_POSE &to, legacy_f64 fraction,
				 NET_STUNTS_POSE *result)
{
	for (size_t axis = 0; axis < NET_STUNTS_AXES; ++axis) {
		result->position[axis] = blend(from.position[axis], to.position[axis], fraction);
		result->rotation[axis] = blend_angle(from.rotation[axis], to.rotation[axis], fraction);
	}
	/* The wheels move within narrow limits, so nothing is guessed about them. */
	legacy_f64 inside = fraction < 1.0 ? fraction : 1.0;
	result->steering = static_cast<legacy_s16>(blend(from.steering, to.steering, inside));
	for (size_t wheel = 0; wheel < NET_STUNTS_WHEELS; ++wheel) {
		result->suspension[wheel] =
			static_cast<legacy_s16>(blend(from.suspension[wheel], to.suspension[wheel], inside));
	}
}

} // namespace

NetMotion::NetMotion() : tick_length(0.0), origin(0), arrival(0.0), jitter(0.0)
{
	reset(DEFAULT_FRAME_RATE);
}

void NetMotion::reset(legacy_u8 frame_rate)
{
	poses.clear();
	tick_length = MS_PER_SECOND / (frame_rate != 0 ? frame_rate : DEFAULT_FRAME_RATE);
	arrival = 0.0;
	jitter = 0.0;
}

void NetMotion::add(const NET_STUNTS_POSE &pose, legacy_u32 now)
{
	if (poses.empty()) {
		origin = now;
		arrival = -tick_length * pose.tick;
	}
	size_t position = poses.size();
	while (position > 0 && poses[position - 1U].tick > pose.tick) {
		--position;
	}
	if (position > 0 && poses[position - 1U].tick == pose.tick) {
		return;
	}
	typedef std::vector<NET_STUNTS_POSE>::difference_type Offset;
	poses.insert(poses.begin() + static_cast<Offset>(position), pose);
	if (poses.size() > KEPT_POSES) {
		poses.erase(poses.begin());
	}
	legacy_f64 difference =
		static_cast<legacy_f64>(now - origin) - tick_length * pose.tick - arrival;
	legacy_f64 distance = difference < 0.0 ? -difference : difference;
	if (distance > CLOCK_JUMP_MS) {
		arrival += difference;
		return;
	}
	arrival += difference * CLOCK_CORRECTION;
	jitter += (distance - jitter) * CLOCK_CORRECTION;
}

bool NetMotion::sample(legacy_u32 now, NET_STUNTS_POSE *pose) const
{
	if (poses.empty()) {
		return false;
	}
	legacy_f64 delay = DELAY_TICKS * tick_length + DELAY_JITTERS * jitter;
	delay = delay < MAX_DELAY_MS ? delay : MAX_DELAY_MS;
	legacy_f64 tick = (static_cast<legacy_f64>(now - origin) - arrival - delay) / tick_length;
	size_t next = 0;
	while (next < poses.size() && poses[next].tick <= tick) {
		++next;
	}
	if (next == 0) {
		*pose = poses[0];
		return true;
	}
	const NET_STUNTS_POSE &last = poses[next - 1U];
	*pose = last;
	size_t from = next - 1U;
	size_t to = next;
	if (next == poses.size()) {
		/* Nothing newer has arrived: continue the last movement. */
		if (next == 1U) {
			return true;
		}
		from = next - 2U;
		to = next - 1U;
		legacy_f64 limit = last.tick + MAX_GUESS_MS / tick_length;
		tick = tick < limit ? tick : limit;
	}
	if (poses[from].life == poses[to].life && poses[from].crash == poses[to].crash) {
		legacy_f64 span = poses[to].tick - poses[from].tick;
		blend_poses(poses[from], poses[to], (tick - poses[from].tick) / span, pose);
	}
	return true;
}

legacy_u32 NetMotion::progress() const
{
	return poses.empty() ? 0 : poses.back().progress;
}
