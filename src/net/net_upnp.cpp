#include "net_upnp.h"
#include <stdio.h>
#include <string.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <sstream>
#include <thread>
#ifdef _WIN32
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace
{

const legacy_char SEARCH_ADDRESS[] = "239.255.255.250";
const legacy_u16 SEARCH_PORT = 1900U;
const legacy_char *const SEARCH_TARGETS[] = {
	"urn:schemas-upnp-org:device:InternetGatewayDevice:1",
	"urn:schemas-upnp-org:device:InternetGatewayDevice:2",
	"urn:schemas-upnp-org:service:WANIPConnection:1",
	"urn:schemas-upnp-org:service:WANPPPConnection:1",
};
const size_t SEARCH_TARGET_COUNT = sizeof(SEARCH_TARGETS) / sizeof(SEARCH_TARGETS[0]);
const legacy_char *const SERVICE_KINDS[] = {":WANIPConnection:", ":WANPPPConnection:"};
const size_t SERVICE_KIND_COUNT = sizeof(SERVICE_KINDS) / sizeof(SERVICE_KINDS[0]);
const legacy_u32 SEARCH_MS = 3000U;
/* After the first answer, others that come together with it. */
const legacy_u32 SEARCH_MORE_MS = 400U;
const legacy_u32 SEARCH_STEP_MS = 100U;
const legacy_u32 HTTP_MS = 4000U;
const size_t MAX_ANSWER_SIZE = 256U * 1024U;
const size_t BUFFER_SIZE = 4096U;
const size_t MAX_ROUTERS = 8U;
const size_t HOST_NAME_SIZE = 256U;
const size_t ADDRESS_TEXT_SIZE = 64U;
const legacy_u16 HTTP_PORT = 80U;
const legacy_u32 HTTP_OK = 200U;
const legacy_u32 HTTP_ERROR = 500U;
/* The router forgets the port alone if this program ends badly. */
const legacy_u32 LEASE_SECONDS = 3600U;
const legacy_u32 RENEW_SECONDS = 1500U;
const legacy_u32 CLOSE_WAIT_MS = 2000U;
/* Errors of the router. */
const legacy_char ERROR_CONFLICT[] = "718";
const legacy_char ERROR_ONLY_PERMANENT[] = "725";

ENetAddress search_place;
bool search_place_set;

std::string number_text(legacy_u32 value)
{
	std::ostringstream stream;
	stream << value;
	return stream.str();
}

std::string address_text(const ENetAddress &address)
{
	legacy_char text[ADDRESS_TEXT_SIZE];
	return enet_address_get_host_ip(&address, text, sizeof(text)) == 0 ? text : "";
}

std::string lowercase(const std::string &text)
{
	std::string result = text;
	for (size_t index = 0; index < result.size(); ++index) {
		if (result[index] >= 'A' && result[index] <= 'Z') {
			result[index] = static_cast<legacy_char>(result[index] - 'A' + 'a');
		}
	}
	return result;
}

/* Closes a socket on its own. */
class Socket
{
	public:
	explicit Socket(ENetSocketType type) : handle(enet_socket_create(type))
	{
	}
	~Socket()
	{
		if (handle != ENET_SOCKET_NULL) {
			enet_socket_destroy(handle);
		}
	}
	bool ok() const
	{
		return handle != ENET_SOCKET_NULL;
	}
	bool wait(legacy_u32 wanted, legacy_u32 milliseconds) const
	{
		enet_uint32 condition = wanted;
		return enet_socket_wait(handle, &condition, milliseconds) == 0 && (condition & wanted) != 0;
	}
	bool send(const std::string &text, const ENetAddress *address) const
	{
		size_t sent = 0;
		while (sent < text.size()) {
			ENetBuffer buffer;
			buffer.data = const_cast<legacy_char *>(text.data() + sent);
			buffer.dataLength = text.size() - sent;
			legacy_int count = enet_socket_send(handle, address, &buffer, 1);
			if (count < 0 || (count == 0 && !wait(ENET_SOCKET_WAIT_SEND, HTTP_MS))) {
				return false;
			}
			sent += static_cast<size_t>(count);
		}
		return true;
	}
	/* Returns zero at the end, and less if it failed. */
	legacy_int receive(legacy_char *bytes, size_t size, ENetAddress *address) const
	{
		ENetBuffer buffer;
		buffer.data = bytes;
		buffer.dataLength = size;
		return enet_socket_receive(handle, address, &buffer, 1);
	}
	ENetSocket handle;

	private:
	Socket(const Socket &);
	Socket &operator=(const Socket &);
};

/* All the addresses of this computer. A computer can have several networks, and
 * the router is only in one. */
std::vector<ENetAddress> own_addresses()
{
	std::vector<ENetAddress> result;
	ENetAddress any;
	any.host = ENET_HOST_ANY;
	any.port = 0;
	result.push_back(any);
	legacy_char name[HOST_NAME_SIZE];
	addrinfo hints;
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_DGRAM;
	addrinfo *found = NULL;
	if (gethostname(name, sizeof(name)) != 0 || getaddrinfo(name, NULL, &hints, &found) != 0) {
		return result;
	}
	for (addrinfo *entry = found; entry != NULL; entry = entry->ai_next) {
		sockaddr_in address;
		memcpy(&address, entry->ai_addr, sizeof(address));
		any.host = address.sin_addr.s_addr;
		result.push_back(any);
	}
	freeaddrinfo(found);
	return result;
}

void send_search(const Socket &socket, const ENetAddress &own)
{
	if (!socket.ok() || enet_socket_bind(socket.handle, &own) != 0) {
		return;
	}
	enet_socket_set_option(socket.handle, ENET_SOCKOPT_NONBLOCK, 1);
	in_addr interface_address;
	interface_address.s_addr = own.host;
	setsockopt(socket.handle, IPPROTO_IP, IP_MULTICAST_IF,
			   reinterpret_cast<const legacy_char *>(&interface_address),
			   sizeof(interface_address));
	ENetAddress place = search_place;
	if (!search_place_set) {
		enet_address_set_host_ip(&place, SEARCH_ADDRESS);
		place.port = SEARCH_PORT;
	}
	for (size_t index = 0; index < SEARCH_TARGET_COUNT; ++index) {
		socket.send("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\n"
					"MAN: \"ssdp:discover\"\r\nMX: 2\r\nST: " +
						std::string(SEARCH_TARGETS[index]) + "\r\n\r\n",
					&place);
	}
}

/* The value of a line of an answer, whose name is in lowercase. */
std::string read_header(const std::string &answer, const std::string &name)
{
	std::string lower = lowercase(answer);
	size_t start = lower.find("\n" + name + ":");
	if (start == std::string::npos) {
		return std::string();
	}
	start = answer.find_first_not_of(" \t", start + name.size() + 2U);
	size_t end = answer.find_first_of("\r\n", start);
	return start != std::string::npos && end != std::string::npos
			   ? answer.substr(start, end - start)
			   : std::string();
}

/* A router, and where its description is. */
struct Router {
	ENetAddress address;
	std::string path;
};

void add_answer(const std::string &answer, const ENetAddress &from, std::vector<Router> *routers)
{
	Router router;
	/* A router only speaks about itself. Another address could be a trap. */
	if (!net_upnp_read_url(read_header(answer, "location"), &router.address, &router.path) ||
		router.address.host != from.host || routers->size() >= MAX_ROUTERS) {
		return;
	}
	for (size_t index = 0; index < routers->size(); ++index) {
		const Router &other = (*routers)[index];
		if (other.address.host == router.address.host &&
			other.address.port == router.address.port && other.path == router.path) {
			return;
		}
	}
	routers->push_back(router);
}

std::vector<Router> find_routers()
{
	std::vector<Router> routers;
	std::vector<ENetAddress> addresses = own_addresses();
	std::vector<Socket *> sockets;
	for (size_t index = 0; index < addresses.size(); ++index) {
		sockets.push_back(new Socket(ENET_SOCKET_TYPE_DATAGRAM));
		send_search(*sockets.back(), addresses[index]);
	}
	std::vector<legacy_char> buffer(BUFFER_SIZE);
	legacy_u32 limit = SEARCH_MS;
	for (legacy_u32 waited = 0; waited < limit; waited += SEARCH_STEP_MS) {
		for (size_t index = 0; index < sockets.size(); ++index) {
			ENetAddress from;
			legacy_int count;
			while (sockets[index]->ok() &&
				   (count = sockets[index]->receive(&buffer[0], buffer.size(), &from)) > 0) {
				add_answer(std::string(&buffer[0], static_cast<size_t>(count)), from, &routers);
			}
		}
		if (!routers.empty() && limit == SEARCH_MS) {
			limit = waited + SEARCH_MORE_MS < limit ? waited + SEARCH_MORE_MS : limit;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(SEARCH_STEP_MS));
	}
	for (size_t index = 0; index < sockets.size(); ++index) {
		delete sockets[index];
	}
	return routers;
}

/* Some routers divide the answer in pieces, even if nobody asked for it. */
std::string join_chunks(const std::string &body)
{
	std::string result;
	size_t position = 0;
	for (;;) {
		size_t end = body.find("\r\n", position);
		size_t size = 0;
		if (end == std::string::npos ||
			!(std::istringstream(body.substr(position, end - position)) >> std::hex >> size) ||
			size == 0 || size > body.size()) {
			return result;
		}
		result += body.substr(end + 2U, size);
		position = end + 2U + size + 2U;
		if (position >= body.size()) {
			return result;
		}
	}
}

struct Answer {
	/* Zero if there was none. */
	legacy_u32 status;
	std::string body;
	/* This computer, as the router sees it. */
	ENetAddress own;

	Answer() : status(0)
	{
		own.host = ENET_HOST_ANY;
		own.port = 0;
	}
};

Answer ask(const ENetAddress &address, const std::string &request)
{
	Answer answer;
	Socket socket(ENET_SOCKET_TYPE_STREAM);
	if (!socket.ok() || enet_socket_set_option(socket.handle, ENET_SOCKOPT_NONBLOCK, 1) != 0 ||
		enet_socket_connect(socket.handle, &address) != 0 ||
		!socket.wait(ENET_SOCKET_WAIT_SEND, HTTP_MS) || !socket.send(request, NULL) ||
		enet_socket_get_address(socket.handle, &answer.own) != 0) {
		return answer;
	}
	std::string text;
	std::vector<legacy_char> buffer(BUFFER_SIZE);
	enet_uint32 started = enet_time_get();
	while (text.size() < MAX_ANSWER_SIZE && enet_time_get() - started < HTTP_MS &&
		   socket.wait(ENET_SOCKET_WAIT_RECEIVE, HTTP_MS)) {
		legacy_int count = socket.receive(&buffer[0], buffer.size(), NULL);
		if (count <= 0) {
			break;
		}
		text.append(&buffer[0], static_cast<size_t>(count));
		/* Some routers do not close the connection. */
		size_t head = text.find("\r\n\r\n");
		size_t length;
		if (head != std::string::npos &&
			std::istringstream(read_header(text.substr(0, head + 2U), "content-length")) >>
				length &&
			text.size() - head - 4U >= length) {
			break;
		}
	}
	size_t head = text.find("\r\n\r\n");
	size_t space = text.find(' ');
	if (head == std::string::npos || space > head) {
		return answer;
	}
	std::istringstream(text.substr(space)) >> answer.status;
	answer.body = text.substr(head + 4U);
	std::string encoding = read_header(text.substr(0, head + 2U), "transfer-encoding");
	if (lowercase(encoding) == "chunked") {
		answer.body = join_chunks(answer.body);
	}
	return answer;
}

std::string host_header(const ENetAddress &address)
{
	return "Host: " + address_text(address) + ":" + number_text(address.port) +
		   "\r\nConnection: close\r\n";
}

/* A router that can receive orders. */
struct Gateway {
	ENetAddress address;
	NetRouterService service;
	std::string own;
};

Answer order(const Gateway &gateway, const std::string &action, const std::string &arguments)
{
	std::string body =
		"<?xml version=\"1.0\"?>\r\n"
		"<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
		"s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" +
		action + " xmlns:u=\"" + gateway.service.type + "\">" + arguments + "</u:" + action +
		"></s:Body></s:Envelope>\r\n";
	return ask(gateway.address,
			   "POST " + gateway.service.path + " HTTP/1.0\r\n" + host_header(gateway.address) +
				   "Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" +
				   gateway.service.type + "#" + action + "\"\r\nContent-Length: " +
				   number_text(static_cast<legacy_u32>(body.size())) + "\r\n\r\n" + body);
}

std::string port_arguments(legacy_u16 port)
{
	return "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + number_text(port) +
		   "</NewExternalPort><NewProtocol>UDP</NewProtocol>";
}

/* Returns an empty text if the port is open, or the error. */
std::string add_port(const Gateway &gateway, legacy_u16 port, legacy_u32 lease)
{
	Answer answer = order(gateway, "AddPortMapping",
						  port_arguments(port) + "<NewInternalPort>" + number_text(port) +
							  "</NewInternalPort><NewInternalClient>" + gateway.own +
							  "</NewInternalClient><NewEnabled>1</NewEnabled>"
							  "<NewPortMappingDescription>NetStunts</NewPortMappingDescription>"
							  "<NewLeaseDuration>" +
							  number_text(lease) + "</NewLeaseDuration>");
	if (answer.status == HTTP_OK) {
		return std::string();
	}
	std::string code = net_upnp_read_element(answer.body, "errorCode");
	return answer.status == HTTP_ERROR && !code.empty() ? code : "?";
}

std::string open_port(const Gateway &gateway, legacy_u16 port)
{
	std::string error = add_port(gateway, port, LEASE_SECONDS);
	return error == ERROR_ONLY_PERMANENT ? add_port(gateway, port, 0) : error;
}

bool find_gateway(Gateway *gateway)
{
	std::vector<Router> routers = find_routers();
	for (size_t index = 0; index < routers.size(); ++index) {
		const Router &router = routers[index];
		Answer answer = ask(router.address, "GET " + router.path + " HTTP/1.0\r\n" +
												host_header(router.address) + "\r\n");
		if (answer.status == HTTP_OK &&
			net_upnp_read_description(answer.body, &gateway->service)) {
			gateway->address = router.address;
			gateway->own = address_text(answer.own);
			return true;
		}
	}
	return false;
}

} // namespace

/* The thread and the room share this, and the last one to leave deletes it. */
struct NetPortOpener::Job {
	legacy_u16 port;
	std::mutex mutex;
	std::condition_variable changed;
	/* All these change under the mutex. */
	bool closing;
	bool mapped;
	bool finished;
	std::string news;
	legacy_int owners;

	void tell(const std::string &text)
	{
		std::lock_guard<std::mutex> guard(mutex);
		news = text;
	}
	void leave()
	{
		bool last;
		{
			std::lock_guard<std::mutex> guard(mutex);
			last = --owners == 0;
		}
		if (last) {
			delete this;
		}
	}
	/* Returns true if it is time to close. */
	bool rest(legacy_u32 seconds)
	{
		std::unique_lock<std::mutex> guard(mutex);
		return changed.wait_for(guard, std::chrono::seconds(seconds), [this]() { return closing; });
	}
	void explain(const Gateway &gateway, const std::string &error)
	{
		std::string name = "UDP port " + number_text(port);
		if (error == ERROR_CONFLICT) {
			tell("Another computer already uses " + name + " of the router. Choose another port.");
			return;
		}
		if (!error.empty()) {
			tell("The router did not want to open " + name +
				 ". To play over the internet, open it by hand.");
			return;
		}
		Answer answer = order(gateway, "GetExternalIPAddress", "");
		std::string address = net_upnp_read_element(answer.body, "NewExternalIPAddress");
		if (address.empty()) {
			tell("The router opened " + name + ".");
		} else if (net_upnp_is_public(address)) {
			tell("The router opened " + name + ". Others can enter with " + address + ":" +
				 number_text(port));
		} else {
			tell("The router opened " + name +
				 ", but it is behind another one, or the internet provider shares the address. "
				 "Players of other homes may not be able to enter.");
		}
	}
	void work()
	{
		Gateway gateway;
		if (!find_gateway(&gateway)) {
			tell("No router answered to open UDP port " + number_text(port) +
				 ". To play over the internet, open it by hand.");
			return;
		}
		if (rest(0)) {
			return;
		}
		std::string error = open_port(gateway, port);
		if (error.empty()) {
			std::lock_guard<std::mutex> guard(mutex);
			mapped = true;
		}
		explain(gateway, error);
		if (!error.empty()) {
			return;
		}
		while (!rest(RENEW_SECONDS)) {
			open_port(gateway, port);
		}
		order(gateway, "DeletePortMapping", port_arguments(port));
	}
	static void run(Job *job)
	{
		/* The room can close the network before this ends. */
		if (enet_initialize() == 0) {
			job->work();
			enet_deinitialize();
		}
		{
			std::lock_guard<std::mutex> guard(job->mutex);
			job->finished = true;
		}
		job->changed.notify_all();
		job->leave();
	}
};

NetPortOpener::NetPortOpener() : job(NULL)
{
}

NetPortOpener::~NetPortOpener()
{
	close();
}

void NetPortOpener::open(legacy_u16 port)
{
	close();
	job = new Job();
	job->port = port;
	job->closing = false;
	job->mapped = false;
	job->finished = false;
	job->owners = 2;
	std::thread(Job::run, job).detach();
}

void NetPortOpener::close()
{
	if (job == NULL) {
		return;
	}
	{
		std::unique_lock<std::mutex> guard(job->mutex);
		job->closing = true;
		job->changed.notify_all();
		if (job->mapped) {
			job->changed.wait_for(guard, std::chrono::milliseconds(CLOSE_WAIT_MS),
								  [this]() { return job->finished; });
		}
	}
	job->leave();
	job = NULL;
}

std::string NetPortOpener::take_news()
{
	std::string result;
	if (job != NULL) {
		std::lock_guard<std::mutex> guard(job->mutex);
		result.swap(job->news);
	}
	return result;
}

bool net_upnp_read_url(const std::string &url, ENetAddress *address, std::string *path)
{
	static const std::string scheme = "http://";
	if (lowercase(url.substr(0, scheme.size())) != scheme ||
		url.find_first_of(" \t\r\n") != std::string::npos) {
		return false;
	}
	size_t slash = url.find('/', scheme.size());
	std::string host = url.substr(scheme.size(),
								  slash != std::string::npos ? slash - scheme.size() : slash);
	*path = slash != std::string::npos ? url.substr(slash) : "/";
	legacy_u32 port = HTTP_PORT;
	size_t colon = host.find(':');
	if (colon != std::string::npos) {
		if (!(std::istringstream(host.substr(colon + 1U)) >> port) || port == 0 ||
			port > LEGACY_U16_MAX) {
			return false;
		}
		host.resize(colon);
	}
	address->port = static_cast<enet_uint16>(port);
	return enet_address_set_host_ip(address, host.c_str()) == 0;
}

std::string net_upnp_read_element(const std::string &xml, const std::string &name)
{
	size_t start = xml.find("<" + name + ">");
	if (start == std::string::npos) {
		return std::string();
	}
	start += name.size() + 2U;
	size_t end = xml.find('<', start);
	if (end == std::string::npos) {
		return std::string();
	}
	std::string text = xml.substr(start, end - start);
	size_t first = text.find_first_not_of(" \t\r\n");
	size_t last = text.find_last_not_of(" \t\r\n");
	return first != std::string::npos ? text.substr(first, last - first + 1U) : std::string();
}

bool net_upnp_read_description(const std::string &xml, NetRouterService *service)
{
	static const std::string mark = "<service>";
	for (size_t kind = 0; kind < SERVICE_KIND_COUNT; ++kind) {
		for (size_t start = xml.find(mark); start != std::string::npos;
			 start = xml.find(mark, start + mark.size())) {
			std::string part = xml.substr(start, xml.find("</service>", start) - start);
			std::string type = net_upnp_read_element(part, "serviceType");
			std::string path = net_upnp_read_element(part, "controlURL");
			if (type.find(SERVICE_KINDS[kind]) == std::string::npos || path.empty() ||
				(type + path).find_first_of(" \t\r\n\"") != std::string::npos) {
				continue;
			}
			/* It can be a whole address, but the router is the one that answered. */
			ENetAddress ignored;
			std::string only_path;
			if (net_upnp_read_url(path, &ignored, &only_path)) {
				path = only_path;
			}
			service->type = type;
			service->path = path[0] == '/' ? path : "/" + path;
			return true;
		}
	}
	return false;
}

bool net_upnp_is_public(const std::string &address)
{
	struct Range {
		const legacy_char *first;
		legacy_u32 bits;
	};
	/* Homes, providers that share an address, and this computer. */
	static const Range ranges[] = {{"10.0.0.0", 8U},	 {"172.16.0.0", 12U}, {"192.168.0.0", 16U},
								   {"100.64.0.0", 10U}, {"169.254.0.0", 16U}, {"127.0.0.0", 8U},
								   {"0.0.0.0", 8U}};
	static const legacy_u32 address_bits = 32U;
	ENetAddress number;
	if (enet_address_set_host_ip(&number, address.c_str()) != 0) {
		return false;
	}
	for (size_t index = 0; index < sizeof(ranges) / sizeof(ranges[0]); ++index) {
		ENetAddress first;
		enet_address_set_host_ip(&first, ranges[index].first);
		legacy_u32 shift = address_bits - ranges[index].bits;
		if (ENET_NET_TO_HOST_32(number.host) >> shift == ENET_NET_TO_HOST_32(first.host) >> shift) {
			return false;
		}
	}
	return true;
}

void net_upnp_search_at(const ENetAddress &address)
{
	search_place = address;
	search_place_set = true;
}
