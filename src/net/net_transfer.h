#ifndef STUNTS_NET_TRANSFER_H
#define STUNTS_NET_TRANSFER_H

#include "net_protocol.h"
#include <deque>
#include <vector>

/* Files going and coming between this computer and one other. The caller
 * carries the messages, so nothing here waits for the network. */
class NetTransfer
{
	public:
	NetTransfer();

	/* Ask for a file, unless it is already on its way. */
	void request(const NetFileKey &key);
	/* Send a file that the other side asked for. */
	void serve(const NetFileKey &key, const NetSharedBytes &bytes);
	/* Add a received block. True when it completes a good file in the store. */
	bool receive(const NetMessage &message, NetFileStore *store);
	/* Requests to send now. */
	std::vector<NetMessage> take_requests();
	/* The next blocks to send, up to a number of them. */
	std::vector<NetMessage> take_blocks(size_t limit);
	/* Bytes of this file that have arrived so far. */
	legacy_u32 received(const NetFileKey &key) const;

	private:
	struct Incoming {
		NetFileKey key;
		NetBytes bytes;
		legacy_u32 attempts;
		bool asked;
	};
	struct Outgoing {
		NetFileKey key;
		NetSharedBytes bytes;
		legacy_u32 offset;
	};
	std::vector<Incoming> incoming;
	std::deque<Outgoing> outgoing;
	/* Limits what one player can make this computer store. */
	legacy_u32 total_requested;
};

#endif
