#include "net_update.h"
#include "net_release.h"

const legacy_int NET_UPDATE_RESTART = 75;

#ifndef _WIN32

void net_update_start(bool)
{
}

void net_update_set_enabled(bool)
{
}

bool net_update_install()
{
	return false;
}

bool net_update_server(bool, legacy_u32)
{
	return false;
}

std::string net_update_text()
{
	return std::string();
}

std::string net_update_take_news()
{
	return std::string();
}

bool net_update_supervise(legacy_int *)
{
	return false;
}

#else

#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <stdio.h>
#include <atomic>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

/* Everything happens in a directory next to the program:
 *
 * package.zip  what is downloaded
 * new          its files
 * old          the files that were replaced. Windows lets a program that is
 *              running move, but not disappear: the next start deletes them.
 * installing   only exists while the files are being replaced. If it is there
 *              at the start, something interrupted that, and the old ones return.
 */
namespace
{

typedef std::wstring Path;

const Path WORK_DIRECTORY = L"netstunts-update";
const legacy_char GAME_PROGRAM[] = "NetStunts.exe";
const legacy_char SERVER_PROGRAM[] = "NetStunts-Server.exe";
const legacy_char PACKAGE_SUFFIX[] = "-win64";
const legacy_char PACKAGE_TYPE[] = ".zip";
const wchar_t WORKER_VARIABLE[] = L"NETSTUNTS_SERVER_WORKER";
const std::string REPOSITORY = NETSTUNTS_REPOSITORY;
#ifdef NETSTUNTS_UPDATE_TEST
/* Only for tests: a computer without encryption instead of GitHub. */
const std::string LATEST_URL = std::string(NETSTUNTS_UPDATE_TEST) + "/latest";
const std::string DOWNLOAD_URL = std::string(NETSTUNTS_UPDATE_TEST) + "/download/";
const bool ONLY_SECURE = false;
const legacy_u32 SERVER_INTERVAL_MS = 8000U;
const legacy_u32 SERVER_EMPTY_MS = 3000U;
#else
const std::string LATEST_URL = "https://api.github.com/repos/" + REPOSITORY + "/releases/latest";
const std::string DOWNLOAD_URL = "https://github.com/" + REPOSITORY + "/releases/download/";
const bool ONLY_SECURE = true;
const legacy_u32 SERVER_INTERVAL_MS = 6U * 60U * 60U * 1000U;
/* Somebody who lost the connection may be coming back. */
const legacy_u32 SERVER_EMPTY_MS = 30000U;
#endif
const legacy_int TIMEOUT_MS = 15000;
const DWORD EXTRACT_MS = 120000U;
const DWORD CLOSE_MS = 5000U;
const size_t MAX_ANSWER_SIZE = 1024U * 1024U;
const size_t BUFFER_SIZE = 64U * 1024U;
const size_t URL_PART_SIZE = 1024U;
const size_t DIGEST_BYTES = 32U;
const legacy_int CLEAN_ATTEMPTS = 20;
const DWORD CLEAN_WAIT_MS = 500U;
const legacy_u32 WHOLE = 100U;

enum State {
	STATE_NONE,
	STATE_WORKING,
	STATE_READY,
	/* There is one, but this program cannot install it. */
	STATE_NOTICE,
};

/* The thread can live until the very end of the program, so this is never
 * deleted. */
struct Updater {
	std::atomic<legacy_int> state;
	std::atomic<legacy_u32> percent;
	std::atomic<bool> cancelled;
	std::atomic<bool> running;
	bool enabled;
	bool worker;
	legacy_u32 asked_at;
	legacy_u32 busy_at;
	Path directory;
	Path work;
	HANDLE lock;
	std::mutex mutex;
	/* These two change under the mutex. */
	NetRelease release;
	std::deque<std::string> news;

	Updater()
		: state(STATE_NONE), percent(0), cancelled(false), running(false), enabled(false),
		  worker(false), asked_at(0), busy_at(0), lock(INVALID_HANDLE_VALUE)
	{
	}
};

Updater &updater()
{
	static Updater *instance = new Updater();
	return *instance;
}

void tell(const std::string &line)
{
	std::lock_guard<std::mutex> guard(updater().mutex);
	updater().news.push_back(line);
}

Path wide(const std::string &text)
{
	/* Only for names of this program and GitHub, which are plain. */
	return Path(text.begin(), text.end());
}

Path join(const Path &directory, const Path &name)
{
	return directory + L'\\' + name;
}

bool exists(const Path &path)
{
	return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool make_directory(const Path &path)
{
	return CreateDirectoryW(path.c_str(), NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}

std::vector<WIN32_FIND_DATAW> list_directory(const Path &path)
{
	std::vector<WIN32_FIND_DATAW> files;
	WIN32_FIND_DATAW found;
	HANDLE search = FindFirstFileW(join(path, L"*").c_str(), &found);
	if (search == INVALID_HANDLE_VALUE) {
		return files;
	}
	do {
		Path name = found.cFileName;
		if (name != L"." && name != L"..") {
			files.push_back(found);
		}
	} while (FindNextFileW(search, &found));
	FindClose(search);
	return files;
}

/* Links disappear, but not what they point to. */
bool delete_tree(const Path &path)
{
	bool done = true;
	std::vector<WIN32_FIND_DATAW> files = list_directory(path);
	for (size_t index = 0; index < files.size(); ++index) {
		Path file = join(path, files[index].cFileName);
		DWORD attributes = files[index].dwFileAttributes;
		if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
			done = DeleteFileW(file.c_str()) && done;
		} else if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
			done = RemoveDirectoryW(file.c_str()) && done;
		} else {
			done = delete_tree(file) && done;
		}
	}
	return RemoveDirectoryW(path.c_str()) && done;
}

/* Move all the files to another directory. Those that were there go to the
 * backup, or disappear if there is none. */
bool move_tree(const Path &from, const Path &to, const Path &backup)
{
	if (!make_directory(to) || (!backup.empty() && !make_directory(backup))) {
		return false;
	}
	std::vector<WIN32_FIND_DATAW> files = list_directory(from);
	for (size_t index = 0; index < files.size(); ++index) {
		Path name = files[index].cFileName;
		Path source = join(from, name);
		Path target = join(to, name);
		Path saved = backup.empty() ? backup : join(backup, name);
		if ((files[index].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
			if (!move_tree(source, target, saved)) {
				return false;
			}
			continue;
		}
		if (!saved.empty() && exists(target) &&
			!MoveFileExW(target.c_str(), saved.c_str(), MOVEFILE_REPLACE_EXISTING)) {
			return false;
		}
		if (!MoveFileExW(source.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) {
			return false;
		}
	}
	return true;
}

bool find_directories()
{
	Updater &self = updater();
	wchar_t program[MAX_PATH];
	DWORD length = GetModuleFileNameW(NULL, program, MAX_PATH);
	Path path(program, length);
	size_t end = path.find_last_of(L'\\');
	if (length == 0 || length >= MAX_PATH || end == Path::npos) {
		return false;
	}
	self.directory = path.substr(0, end);
	self.work = join(self.directory, WORK_DIRECTORY);
	return true;
}

/* A directory where the program is compiled must not change by itself. */
bool is_build_directory()
{
	return exists(join(updater().directory, L"CMakeCache.txt"));
}

/* Two programs of the same directory must not change it at the same time. */
bool take_lock()
{
	Updater &self = updater();
	Path path = join(self.directory, WORK_DIRECTORY + L".lock");
	self.lock = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
							FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, NULL);
	return self.lock != INVALID_HANDLE_VALUE;
}

void release_lock()
{
	Updater &self = updater();
	if (self.lock != INVALID_HANDLE_VALUE) {
		CloseHandle(self.lock);
		self.lock = INVALID_HANDLE_VALUE;
	}
}

/* Receives the pieces of a download. Returns false to stop it. */
class Receiver
{
	public:
	virtual ~Receiver()
	{
	}
	virtual bool take(const legacy_u8 *bytes, size_t count) = 0;
};

class TextReceiver : public Receiver
{
	public:
	std::string text;

	bool take(const legacy_u8 *bytes, size_t count)
	{
		text.append(bytes, bytes + count);
		return text.size() <= MAX_ANSWER_SIZE;
	}
};

/* Writes the package, and calculates its SHA-256. */
class PackageReceiver : public Receiver
{
	public:
	PackageReceiver(const Path &path, legacy_u32 expected_size)
		: file(_wfopen(path.c_str(), L"wb")), algorithm(NULL), hash(NULL), received(0),
		  expected(expected_size)
	{
		if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0) {
			BCryptCreateHash(algorithm, &hash, NULL, 0, NULL, 0, 0);
		}
	}
	~PackageReceiver()
	{
		if (hash != NULL) {
			BCryptDestroyHash(hash);
		}
		if (algorithm != NULL) {
			BCryptCloseAlgorithmProvider(algorithm, 0);
		}
		if (file != NULL) {
			fclose(file);
		}
	}
	bool take(const legacy_u8 *bytes, size_t count)
	{
		received += static_cast<legacy_u32>(count);
		if (file == NULL || hash == NULL || received > expected) {
			return false;
		}
		updater().percent = static_cast<legacy_u32>(static_cast<legacy_f32>(received) /
													static_cast<legacy_f32>(expected) *
													static_cast<legacy_f32>(WHOLE));
		return fwrite(bytes, 1U, count, file) == count &&
			   BCryptHashData(hash, const_cast<legacy_u8 *>(bytes), static_cast<ULONG>(count),
							  0) >= 0;
	}
	bool finish(const std::string &sha256)
	{
		if (file == NULL || hash == NULL || received != expected) {
			return false;
		}
		legacy_u8 digest[DIGEST_BYTES];
		bool done = BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0;
		done = fclose(file) == 0 && done;
		file = NULL;
		static const legacy_char digits[] = "0123456789abcdef";
		std::string text;
		for (size_t index = 0; index < sizeof(digest); ++index) {
			text += digits[digest[index] >> 4U];
			text += digits[digest[index] & 15U];
		}
		return done && text == sha256;
	}

	private:
	FILE *file;
	BCRYPT_ALG_HANDLE algorithm;
	BCRYPT_HASH_HANDLE hash;
	legacy_u32 received;
	legacy_u32 expected;

	PackageReceiver(const PackageReceiver &);
	PackageReceiver &operator=(const PackageReceiver &);
};

/* Closes a handle of WinHTTP on its own. */
class Internet
{
	public:
	explicit Internet(HINTERNET opened) : handle(opened)
	{
	}
	~Internet()
	{
		if (handle != NULL) {
			WinHttpCloseHandle(handle);
		}
	}
	operator HINTERNET() const
	{
		return handle;
	}

	private:
	HINTERNET handle;

	Internet(const Internet &);
	Internet &operator=(const Internet &);
};

/* Windows checks the certificate, and never goes from a secure address to one
 * that is not. */
bool download(const std::string &url, Receiver *receiver)
{
	wchar_t host[URL_PART_SIZE];
	wchar_t path[URL_PART_SIZE];
	URL_COMPONENTS parts;
	ZeroMemory(&parts, sizeof(parts));
	parts.dwStructSize = sizeof(parts);
	parts.lpszHostName = host;
	parts.dwHostNameLength = URL_PART_SIZE;
	parts.lpszUrlPath = path;
	parts.dwUrlPathLength = URL_PART_SIZE;
	if (!WinHttpCrackUrl(wide(url).c_str(), 0, 0, &parts)) {
		return false;
	}
	bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
	if (ONLY_SECURE && !secure) {
		return false;
	}
	Internet session(WinHttpOpen(L"NetStunts/" NETSTUNTS_WIDE_VERSION,
								 WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0));
	if (session == NULL ||
		!WinHttpSetTimeouts(session, TIMEOUT_MS, TIMEOUT_MS, TIMEOUT_MS, TIMEOUT_MS)) {
		return false;
	}
	Internet connection(WinHttpConnect(session, host, parts.nPort, 0));
	if (connection == NULL) {
		return false;
	}
	Internet request(WinHttpOpenRequest(connection, L"GET", path, NULL, WINHTTP_NO_REFERER,
										WINHTTP_DEFAULT_ACCEPT_TYPES,
										secure ? WINHTTP_FLAG_SECURE : 0));
	DWORD status = 0;
	DWORD status_size = sizeof(status);
	if (request == NULL ||
		!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, NULL, 0, 0, 0) ||
		!WinHttpReceiveResponse(request, NULL) ||
		!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
							 WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
							 WINHTTP_NO_HEADER_INDEX) ||
		status != HTTP_STATUS_OK) {
		return false;
	}
	std::vector<legacy_u8> buffer(BUFFER_SIZE);
	for (;;) {
		DWORD count = 0;
		if (updater().cancelled ||
			!WinHttpReadData(request, &buffer[0], static_cast<DWORD>(buffer.size()), &count)) {
			return false;
		}
		if (count == 0) {
			return true;
		}
		if (!receiver->take(&buffer[0], count)) {
			return false;
		}
	}
}

/* Windows 10 and 11 have a program that opens these files. */
bool extract()
{
	wchar_t system[MAX_PATH];
	UINT length = GetSystemDirectoryW(system, MAX_PATH);
	if (length == 0 || length >= MAX_PATH) {
		return false;
	}
	Path program = join(system, L"tar.exe");
	wchar_t command[] = L"tar.exe -xf package.zip -C new";
	STARTUPINFOW startup;
	ZeroMemory(&startup, sizeof(startup));
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process;
	if (!CreateProcessW(program.c_str(), command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL,
						updater().work.c_str(), &startup, &process)) {
		return false;
	}
	DWORD code = 1U;
	if (WaitForSingleObject(process.hProcess, EXTRACT_MS) != WAIT_OBJECT_0) {
		TerminateProcess(process.hProcess, code);
	} else if (!GetExitCodeProcess(process.hProcess, &code)) {
		code = 1U;
	}
	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	return code == 0;
}

/* Delete what the last update left. That program may still be closing. */
bool clean()
{
	const Path &work = updater().work;
	Path marker = join(work, L"installing");
	Path old = join(work, L"old");
	if (exists(marker)) {
		if (exists(old) && !move_tree(old, updater().directory, Path())) {
			return false;
		}
		DeleteFileW(marker.c_str());
	}
	for (legacy_int attempt = 0; attempt < CLEAN_ATTEMPTS && !updater().cancelled; ++attempt) {
		if (!exists(work) || delete_tree(work)) {
			return true;
		}
		Sleep(CLEAN_WAIT_MS);
	}
	return false;
}

/* A directory without the game has only a server, whose package is smaller. */
bool only_server()
{
	return !exists(join(updater().directory, wide(GAME_PROGRAM)));
}

std::string package_prefix()
{
	return only_server() ? "NetStunts-Server-" : "NetStunts-";
}

/* The package has one directory with everything. */
Path new_directory(const NetRelease &release)
{
	Path name = wide(package_prefix() + release.version + PACKAGE_SUFFIX);
	return join(join(updater().work, L"new"), name);
}

bool prepare(const NetRelease &release)
{
	const Path &work = updater().work;
	Path package = join(work, L"package.zip");
	if (!make_directory(work) || !make_directory(join(work, L"new"))) {
		return false;
	}
	PackageReceiver receiver(package, release.size);
	if (!download(DOWNLOAD_URL + release.tag + "/" + release.file, &receiver) ||
		!receiver.finish(release.sha256) || !extract()) {
		return false;
	}
	Path program = wide(only_server() ? SERVER_PROGRAM : GAME_PROGRAM);
	return exists(join(new_directory(release), program));
}

State look()
{
	Updater &self = updater();
	bool can_install = !is_build_directory() && take_lock();
	if (can_install && !clean()) {
		return STATE_NONE;
	}
	TextReceiver answer;
	NetRelease release;
	if (!download(LATEST_URL, &answer)) {
		tell("Could not look for new versions.");
		return STATE_NONE;
	}
	if (!net_release_read(answer.text, NETSTUNTS_VERSION, package_prefix(),
						  std::string(PACKAGE_SUFFIX) + PACKAGE_TYPE, &release)) {
		return STATE_NONE;
	}
	{
		std::lock_guard<std::mutex> guard(self.mutex);
		self.release = release;
	}
	tell("Version " + release.version + " is available.");
	if (!can_install) {
		return STATE_NOTICE;
	}
	if (prepare(release)) {
		return STATE_READY;
	}
	if (!self.cancelled) {
		tell("Could not download the new version.");
	}
	return STATE_NOTICE;
}

void run()
{
	State result = look();
	if (result != STATE_READY) {
		release_lock();
	}
	updater().state = updater().cancelled ? STATE_NONE : result;
	updater().running = false;
}

void begin()
{
	Updater &self = updater();
	self.asked_at = GetTickCount();
	if (REPOSITORY.empty() || self.running || self.state == STATE_READY ||
		!find_directories()) {
		return;
	}
	self.running = true;
	self.cancelled = false;
	self.percent = 0;
	self.state = STATE_WORKING;
	std::thread(run).detach();
}

bool replace_files()
{
	Updater &self = updater();
	Path marker = join(self.work, L"installing");
	Path old = join(self.work, L"old");
	HANDLE file = CreateFileW(marker.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
	if (file == INVALID_HANDLE_VALUE) {
		return false;
	}
	CloseHandle(file);
	bool done = move_tree(new_directory(self.release), self.directory, old);
	if (done || move_tree(old, self.directory, Path())) {
		DeleteFileW(marker.c_str());
	}
	return done;
}

/* The new program starts in the directory of the game data, where this one
 * already is, so it needs no arguments. */
bool open_new_version()
{
	Path program = join(updater().directory, wide(GAME_PROGRAM));
	std::vector<wchar_t> command(program.begin(), program.end());
	command.insert(command.begin(), L'"');
	command.push_back(L'"');
	command.push_back(0);
	STARTUPINFOW startup;
	ZeroMemory(&startup, sizeof(startup));
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process;
	if (!CreateProcessW(program.c_str(), &command[0], NULL, NULL, FALSE, 0, NULL, NULL, &startup,
						&process)) {
		return false;
	}
	AllowSetForegroundWindow(process.dwProcessId);
	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	return true;
}

HANDLE worker_process;

/* Closing the console tells both processes. The one with the room says goodbye
 * to the players, and this one waits. */
BOOL WINAPI on_console_event(DWORD event)
{
	if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT && worker_process != NULL) {
		WaitForSingleObject(worker_process, CLOSE_MS);
	}
	return TRUE;
}

/* If this process ends in any way, Windows also ends the other one. */
HANDLE create_job()
{
	HANDLE job = CreateJobObjectW(NULL, NULL);
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
	ZeroMemory(&limits, sizeof(limits));
	limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	if (job != NULL && !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits,
												sizeof(limits))) {
		CloseHandle(job);
		job = NULL;
	}
	return job;
}

/* Returns false if the other process could not start. */
bool run_worker(HANDLE job, DWORD *code)
{
	wchar_t program[MAX_PATH];
	DWORD length = GetModuleFileNameW(NULL, program, MAX_PATH);
	if (length == 0 || length >= MAX_PATH) {
		return false;
	}
	STARTUPINFOW startup;
	ZeroMemory(&startup, sizeof(startup));
	startup.cb = sizeof(startup);
	startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
	startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
	startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
	HANDLE handles[] = {startup.hStdInput, startup.hStdOutput, startup.hStdError};
	for (size_t index = 0; index < sizeof(handles) / sizeof(handles[0]); ++index) {
		if (handles[index] != NULL && handles[index] != INVALID_HANDLE_VALUE) {
			SetHandleInformation(handles[index], HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
			startup.dwFlags = STARTF_USESTDHANDLES;
		}
	}
	Path line = GetCommandLineW();
	std::vector<wchar_t> command(line.begin(), line.end());
	command.push_back(0);
	PROCESS_INFORMATION process;
	SetEnvironmentVariableW(WORKER_VARIABLE, L"1");
	bool started = CreateProcessW(program, &command[0], NULL, NULL, TRUE, CREATE_SUSPENDED, NULL,
								  NULL, &startup, &process) != 0;
	SetEnvironmentVariableW(WORKER_VARIABLE, NULL);
	if (!started) {
		return false;
	}
	AssignProcessToJobObject(job, process.hProcess);
	worker_process = process.hProcess;
	ResumeThread(process.hThread);
	CloseHandle(process.hThread);
	WaitForSingleObject(process.hProcess, INFINITE);
	if (!GetExitCodeProcess(process.hProcess, code)) {
		*code = 1U;
	}
	worker_process = NULL;
	CloseHandle(process.hProcess);
	return true;
}

} // namespace

void net_update_start(bool enabled)
{
	updater().enabled = enabled;
	if (enabled) {
		begin();
	}
}

void net_update_set_enabled(bool enabled)
{
	Updater &self = updater();
	if (self.enabled == enabled) {
		return;
	}
	self.enabled = enabled;
	if (enabled) {
		begin();
	} else {
		self.cancelled = true;
	}
}

bool net_update_install()
{
	Updater &self = updater();
	if (!self.enabled || self.running || self.state != STATE_READY) {
		return false;
	}
	bool done = replace_files();
	release_lock();
	self.state = done ? STATE_NONE : STATE_NOTICE;
	tell(done ? "Version " + self.release.version + " is installed."
			  : "Could not install the new version.");
	return done && (self.worker || open_new_version());
}

bool net_update_server(bool empty, legacy_u32 now)
{
	Updater &self = updater();
	if (!empty) {
		self.busy_at = now;
	}
	if (!self.enabled || self.running) {
		return false;
	}
	/* Without the other process, nobody would open the new version. */
	if (self.state == STATE_READY && self.worker) {
		return now - self.busy_at >= SERVER_EMPTY_MS && net_update_install();
	}
	if (GetTickCount() - self.asked_at >= SERVER_INTERVAL_MS) {
		begin();
	}
	return false;
}

std::string net_update_text()
{
	Updater &self = updater();
	std::lock_guard<std::mutex> guard(self.mutex);
	if (!self.enabled || self.release.version.empty()) {
		return std::string();
	}
	std::string name = "NetStunts " + self.release.version;
	switch (self.state) {
		case STATE_WORKING:
			return "Downloading " + name + ": " + std::to_string(self.percent) + "%";
		case STATE_READY:
			return "Installing " + name;
		case STATE_NOTICE:
			return name + " is available";
		default:
			return std::string();
	}
}

std::string net_update_take_news()
{
	Updater &self = updater();
	std::lock_guard<std::mutex> guard(self.mutex);
	if (self.news.empty()) {
		return std::string();
	}
	std::string line = self.news.front();
	self.news.pop_front();
	return line;
}

bool net_update_supervise(legacy_int *result)
{
	wchar_t value[2];
	if (GetEnvironmentVariableW(WORKER_VARIABLE, value, 2U) != 0) {
		SetEnvironmentVariableW(WORKER_VARIABLE, NULL);
		updater().worker = true;
		return false;
	}
	if (REPOSITORY.empty() || !find_directories() || is_build_directory()) {
		return false;
	}
	HANDLE job = create_job();
	if (job == NULL) {
		return false;
	}
	SetConsoleCtrlHandler(on_console_event, TRUE);
	DWORD code = static_cast<DWORD>(NET_UPDATE_RESTART);
	bool has_run = false;
	while (code == static_cast<DWORD>(NET_UPDATE_RESTART)) {
		if (!run_worker(job, &code)) {
			if (has_run) {
				code = 1U;
				break;
			}
			/* A server without updates is better than none. */
			SetConsoleCtrlHandler(on_console_event, FALSE);
			CloseHandle(job);
			return false;
		}
		has_run = true;
	}
	*result = static_cast<legacy_int>(code);
	return true;
}

#endif
