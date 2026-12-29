#ifndef STUNTS_NET_UPNP_H
#define STUNTS_NET_UPNP_H

#include "../restunts/c/legacy.h"
#include <enet/enet.h>
#include <stddef.h>
#include <string>
#include <vector>

/* Asks the router to let the players of the internet reach a room, with UPnP.
 * Many home routers allow it. Everything happens in another thread, because a
 * router can take seconds to answer. */
class NetPortOpener
{
	public:
	NetPortOpener();
	~NetPortOpener();

	/* Open this UDP port, and keep it open. */
	void open(legacy_u16 port);
	/* Close it again. Waits a moment for the router if it was open. */
	void close();
	bool is_open() const
	{
		return job != NULL;
	}
	/* What the host should know, or an empty text. */
	std::string take_news();

	private:
	struct Job;
	Job *job;

	NetPortOpener(const NetPortOpener &);
	NetPortOpener &operator=(const NetPortOpener &);
};

/* Where a router receives the orders. */
struct NetRouterService {
	/* The kind of service, which every order repeats. */
	std::string type;
	/* The path in the router. */
	std::string path;
};

/* Read an address such as http://192.168.0.1:5000/a.xml. */
bool net_upnp_read_url(const std::string &url, ENetAddress *address, std::string *path);
/* Find the service in the description of a router. */
bool net_upnp_read_description(const std::string &xml, NetRouterService *service);
/* The text of an element without others inside, or an empty text. */
std::string net_upnp_read_element(const std::string &xml, const std::string &name);
/* Whether an address of the internet belongs only to this connection. */
bool net_upnp_is_public(const std::string &address);
/* Only for tests: look for the router here, and not in the whole home network. */
void net_upnp_search_at(const ENetAddress &address);

#endif
