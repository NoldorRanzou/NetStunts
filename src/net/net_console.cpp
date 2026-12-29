#include "net_console.h"
#include "../restunts/c/legacy.h"
#include <stdio.h>
#include <time.h>
#include <deque>
#ifdef _WIN32
#include <process.h>
#include <windows.h>
#else
#include <poll.h>
#include <signal.h>
#include <unistd.h>
#endif

namespace
{

const legacy_s32 MAX_LOG_SIZE = 5 * 1024 * 1024;
const size_t LINE_SIZE = 512U;
const size_t TIME_SIZE = 32U;
FILE *log_file;

std::string time_text(const legacy_char *format)
{
	time_t now = time(NULL);
	legacy_char text[TIME_SIZE];
	const struct tm *local = localtime(&now);
	return local != NULL && strftime(text, sizeof(text), format, local) != 0 ? text : "";
}

#ifdef _WIN32
const DWORD CLOSE_MS = 4000U;
CRITICAL_SECTION lock;
std::deque<std::string> lines;

/* Closing the window is the same as the command to close. Windows ends the
 * program when this returns, or after a few seconds. */
BOOL WINAPI on_console_event(DWORD)
{
	EnterCriticalSection(&lock);
	lines.push_back("QUIT");
	LeaveCriticalSection(&lock);
	Sleep(CLOSE_MS);
	return TRUE;
}

/* A console of Windows can only be read by waiting for it. */
unsigned __stdcall read_lines(void *)
{
	legacy_char text[LINE_SIZE];
	while (fgets(text, sizeof(text), stdin) != NULL) {
		EnterCriticalSection(&lock);
		lines.push_back(text);
		LeaveCriticalSection(&lock);
	}
	return 0;
}
#else
std::string pending;
bool ended;
volatile sig_atomic_t asked_to_close;

/* Closing the terminal or stopping the service is the same as the command to
 * close. A second signal ends the program at once. */
void on_signal(legacy_int number)
{
	asked_to_close = 1;
	signal(number, SIG_DFL);
}
#endif

} // namespace

#ifdef _WIN32

void net_console_open()
{
	static bool open;
	if (open) {
		return;
	}
	open = true;
	InitializeCriticalSection(&lock);
	SetConsoleCtrlHandler(on_console_event, TRUE);
	uintptr_t thread = _beginthreadex(NULL, 0, read_lines, NULL, 0, NULL);
	if (thread != 0) {
		CloseHandle(reinterpret_cast<HANDLE>(thread));
	}
}

bool net_console_read(std::string *line)
{
	EnterCriticalSection(&lock);
	bool found = !lines.empty();
	if (found) {
		*line = lines.front();
		lines.pop_front();
	}
	LeaveCriticalSection(&lock);
	return found;
}

#else

void net_console_open()
{
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	signal(SIGHUP, on_signal);
}

bool net_console_read(std::string *line)
{
	if (asked_to_close != 0) {
		asked_to_close = 0;
		*line = "QUIT";
		return true;
	}
	struct pollfd input = {STDIN_FILENO, POLLIN, 0};
	while (!ended && poll(&input, 1, 0) > 0) {
		legacy_char text[LINE_SIZE];
		ssize_t count = read(STDIN_FILENO, text, sizeof(text));
		ended = count <= 0;
		if (count > 0) {
			pending.append(text, static_cast<size_t>(count));
		}
	}
	size_t end = pending.find('\n');
	if (end == std::string::npos) {
		return false;
	}
	*line = pending.substr(0, end);
	pending.erase(0, end + 1U);
	return true;
}

#endif

void net_console_write(const std::string &line)
{
	printf("%s  %s\n", time_text("%H:%M:%S").c_str(), line.c_str());
	fflush(stdout);
	if (log_file != NULL) {
		fprintf(log_file, "%s  %s\n", time_text("%Y-%m-%d %H:%M:%S").c_str(), line.c_str());
		fflush(log_file);
	}
}

void net_console_log_to(const std::string &path)
{
	if (log_file != NULL) {
		return;
	}
	log_file = fopen(path.c_str(), "a");
	if (log_file != NULL && fseek(log_file, 0, SEEK_END) == 0 && ftell(log_file) > MAX_LOG_SIZE) {
		std::string old = path + ".old";
		fclose(log_file);
		remove(old.c_str());
		rename(path.c_str(), old.c_str());
		log_file = fopen(path.c_str(), "a");
	}
}
