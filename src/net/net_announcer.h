#ifndef STUNTS_NET_ANNOUNCER_H
#define STUNTS_NET_ANNOUNCER_H

#include "net_rooms.h"

/* Tells the master server about the room of this computer, and answers those
 * who ask for it. Only one at a time. */
class NetAnnouncer
{
	public:
	NetAnnouncer();
	~NetAnnouncer();

	/* Use the connection of the room, which must live longer than this. */
	void open(ENetHost *room_host, const std::string &master);
	/* Take the room out of the list. */
	void close();
	/* Call it often. Nothing is sent to the master server unless it is listed. */
	void update(const NetRoomInfo &info, bool listed, legacy_u32 now);
	/* What changed for the host, or an empty text. */
	std::string take_news();

	private:
	ENetHost *host;
	NetResolver resolver;
	ENetAddress master;
	std::string master_name;
	bool known;
	bool announced;
	bool accepted;
	bool unanswered_told;
	NetRoomInfo room;
	legacy_u32 token;
	legacy_u32 sent_at;
	legacy_u32 silent_since;
	legacy_u32 resolved_at;
	std::string news;

	static legacy_int ENET_CALLBACK intercept(ENetHost *host, ENetEvent *event);
	bool receive(const ENetAddress &from, const legacy_u8 *data, size_t size);
	void send_goodbye();
};

#endif
