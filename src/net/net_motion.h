#ifndef STUNTS_NET_MOTION_H
#define STUNTS_NET_MOTION_H

#include "net_pose.h"
#include <vector>

/* The movement of the car of another player. Positions arrive at irregular
 * moments, and some never arrive, so the car is shown a little in the past,
 * between two known positions. */
class NetMotion
{
	public:
	NetMotion();

	void reset(legacy_u8 frame_rate);
	/* The time is a clock of this computer, in milliseconds. */
	void add(const NET_STUNTS_POSE &pose, legacy_u32 now);
	/* Returns false until the first position arrives. */
	bool sample(legacy_u32 now, NET_STUNTS_POSE *pose) const;
	/* The newest progress, without the delay of what is shown. */
	legacy_u32 progress() const;

	private:
	/* In order of their steps. */
	std::vector<NET_STUNTS_POSE> poses;
	legacy_f64 tick_length;
	legacy_u32 origin;
	/* Usual time between a step of the other computer and its arrival here, on
	 * a clock that starts with the first position, and how much it varies. */
	legacy_f64 arrival;
	legacy_f64 jitter;
};

#endif
