#ifndef STUNTS_NET_GAPS_H
#define STUNTS_NET_GAPS_H

#include "net_protocol.h"
#include <vector>

/* The time between two cars of a race: how long ago the one ahead was where the
 * other one is now. */
class NetGaps
{
	public:
	void reset();
	/* The progress of a car, as in its positions, and a clock in milliseconds. */
	void add(legacy_u8 slot, legacy_u32 progress, legacy_u32 now);
	/* Returns false if that car has not been there. */
	bool behind(legacy_u8 ahead, legacy_u8 slot, legacy_u32 now, legacy_u32 *gap) const;

	private:
	struct Passage {
		legacy_u32 progress;
		legacy_u32 time;
	};
	struct Trip {
		/* Both numbers always grow. */
		std::vector<Passage> passages;
		/* Since when the car is much further ahead than it could drive. */
		legacy_u32 jumped_at;
		bool jumped;

		Trip() : jumped_at(0), jumped(false)
		{
		}
	};
	Trip trips[NET_MAX_PLAYERS];
};

#endif
