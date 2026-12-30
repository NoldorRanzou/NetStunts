#include "net_browser.h"
#include "net_client.h"
#include "net_lobby.h"
#include "net_screen.h"
#include "net_table.h"
#include "net_update.h"

namespace
{

const legacy_char LOCAL_ROOM[] = "Race against bots";
const legacy_f32 MENU_WIDTH = 700.0F;
const legacy_f32 LIST_HEIGHT = 250.0F;
const legacy_f32 COLUMN_ROOM = 3.4F;
const legacy_f32 COLUMN_GAME = 3.0F;
const legacy_f32 COLUMN_PLAYERS = 1.6F;
const legacy_f32 COLUMN_PING = 1.0F;

const legacy_char CONTROLLER_HELP[] = "A: choose   B: back   LB and RB: change the tab";

const legacy_f32 COLUMN_DATE = 1.7F;
const legacy_f32 COLUMN_TRACK = 1.3F;
const legacy_f32 COLUMN_MODE = 1.2F;
const legacy_f32 COLUMN_LENGTH = 0.7F;
const size_t DATE_LENGTH = 16U;
const legacy_u32 MS_PER_SECOND = 1000U;
const legacy_u32 SECONDS_PER_MINUTE = 60U;
const legacy_u32 TWO_DIGITS = 10U;
const legacy_char CREDIT[] = "NetStunts by Noldor Ranzou, based on Chocolate Stunts";
const legacy_char NO_RACES[] =
	"Your races in the rooms will appear here. Each one is a file in the folder races.";
const legacy_char RACE_KEYS[] =
	"Space: pause. Up and Down: 10 seconds. Home: beginning. F and S: faster and slower. "
	"Left and Right: another car.";

NetBrowser browser;
/* The button that closes a list or the keyboard does not leave the screen too. */
bool popup_open;
/* The room of the list that the player chose. */
const legacy_f32 CLOSE_SPACING = 5.0F;
const legacy_f32 CLOSE_PADDING = 3.0F;

ENetAddress selected;
/* Never saved: other people can read the file. */
std::string password;
bool spectate;
/* The races kept in files. The program reads them each time that the list opens. */
std::vector<NetRecordingInfo> recordings;
bool recordings_read;
std::string chosen_recording;
/* The button to delete was pressed once. */
bool removing;
/* Why the last attempt to open a room failed. */
std::string problem;

/* Returns true if the room is open. */
bool open_room(NetOptions options)
{
	NetSettings &settings = screen_settings();
	options.name = settings.name;
	options.password = password;
	net_options_complete(&options);
	settings.name = options.name;
	net_settings_save(settings);
	NET_STUNTS_GAME game = settings.game;
	if (options.local) {
		game.bots = game.bots != 0 ? game.bots : NET_STUNTS_MAX_BOTS;
	}
	return net_client_open(options, game, &problem);
}

bool create_room(bool local)
{
	NetSettings &settings = screen_settings();
	NetOptions options;
	options.mode = NET_MODE_HOST;
	options.local = local;
	if (local) {
		options.room = LOCAL_ROOM;
		return open_room(options);
	}
	if (!net_options_set_port(settings.port, &options)) {
		problem = "The port must be a number from 1 to 65535.";
		return false;
	}
	options.room = settings.room;
	net_options_complete(&options);
	settings.room = options.room;
	return open_room(options);
}

bool join_room(const std::string &address)
{
	NetOptions options;
	options.mode = NET_MODE_CLIENT;
	options.spectate = spectate;
	if (!net_options_set_address(address, &options)) {
		problem = "Write an address and a port, for example 192.168.1.10:27001";
		return false;
	}
	return open_room(options);
}

void draw_password(const legacy_char *label)
{
	screen_draw_field(label, &password, NET_MAX_TEXT_LENGTH, ImGuiInputTextFlags_Password);
}

std::string players_text(const NetRoomInfo &info)
{
	std::string text = screen_number(info.players) + "/" + screen_number(info.max_players);
	if (info.bots != 0) {
		text += " +" + screen_number(info.bots) + (info.bots == 1U ? " bot" : " bots");
	}
	return text;
}

/* Returns true if the player wants to enter that room now. */
bool draw_found_room(const NetFoundRoom &room)
{
	const NetRoomInfo &info = room.info;
	bool chosen = room.address.host == selected.host && room.address.port == selected.port;
	std::string name = info.name + (info.has_password ? " (password)" : "");
	std::string game = info.mode < NET_STUNTS_MODE_COUNT ? NET_MODE_NAMES[info.mode] : "?";
	if (!info.track.empty()) {
		game += ", " + info.track;
	}
	std::string players = players_text(info);
	std::string ping = room.answered ? screen_number(room.ping) : "-";
	if (info.version != NET_PROTOCOL_VERSION) {
		game = "Another version of the game";
	}
	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	bool pressed = ImGui::Selectable(
		name.c_str(), chosen,
		ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick);
	if (pressed) {
		selected = room.address;
	}
	bool enter = pressed && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
	ImGui::TableNextColumn();
	ImGui::TextUnformatted(game.c_str());
	ImGui::TableNextColumn();
	ImGui::TextUnformatted(players.c_str());
	ImGui::TableNextColumn();
	ImGui::TextUnformatted(ping.c_str());
	return enter;
}

bool draw_rooms(legacy_f32 scale)
{
	bool enter = false;
	bool has_password = false;
	bool found = false;
	const std::vector<NetFoundRoom> &rooms = browser.rooms();
	ImGui::BeginChild("list", ImVec2(0.0F, LIST_HEIGHT * scale), ImGuiChildFlags_NavFlattened);
	if (ImGui::BeginTable("rooms", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
		ImGui::TableSetupColumn("Room", ImGuiTableColumnFlags_WidthStretch, COLUMN_ROOM);
		ImGui::TableSetupColumn("Game", ImGuiTableColumnFlags_WidthStretch, COLUMN_GAME);
		ImGui::TableSetupColumn("Players", ImGuiTableColumnFlags_WidthStretch, COLUMN_PLAYERS);
		ImGui::TableSetupColumn("Ping", ImGuiTableColumnFlags_WidthStretch, COLUMN_PING);
		ImGui::TableHeadersRow();
		for (size_t index = 0; index < rooms.size(); ++index) {
			ImGui::PushID(static_cast<legacy_int>(index));
			enter = draw_found_room(rooms[index]) || enter;
			ImGui::PopID();
			if (rooms[index].address.host == selected.host &&
				rooms[index].address.port == selected.port) {
				found = true;
				has_password = rooms[index].info.has_password;
			}
		}
		ImGui::EndTable();
	}
	ImGui::EndChild();
	std::string status = browser.status();
	if (!status.empty()) {
		ImGui::TextColored(SCREEN_DIM, "%s", status.c_str());
	}
	if (has_password) {
		draw_password("Password of that room");
	}
	ImGui::Checkbox("Only watch", &spectate);
	ImGui::SameLine();
	if (ImGui::Button("Refresh")) {
		browser.refresh();
	}
	ImGui::BeginDisabled(!found);
	enter = screen_draw_button("Join that room", scale) || enter;
	ImGui::EndDisabled();
	return enter && found && join_room(net_address_text(selected));
}

bool draw_create(legacy_f32 scale)
{
	NetSettings &settings = screen_settings();
	/* The longest screen: its lines go closer together to fit in the window. */
	ImGui::PushStyleVarY(ImGuiStyleVar_ItemSpacing, CLOSE_SPACING * scale);
	ImGui::PushStyleVarY(ImGuiStyleVar_FramePadding, CLOSE_PADDING * scale);
	screen_draw_field("Name of the room", &settings.room, NET_MAX_TEXT_LENGTH);
	draw_password("Password (optional)");
	screen_draw_field("UDP port", &settings.port, NET_SETTINGS_PORT_LENGTH);
	screen_draw_game(&settings.game, &settings.max_players);
	ImGui::Checkbox("Show it in the public list of rooms", &settings.listed);
	ImGui::PopStyleVar(2);
	ImVec2 size((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.0F,
				SCREEN_BUTTON_HEIGHT * scale);
	bool create = ImGui::Button("Create the room", size);
	ImGui::SameLine();
	bool alone = ImGui::Button("Play alone against bots", size);
	return (create && create_room(false)) || (alone && create_room(true));
}

bool draw_join(legacy_f32 scale)
{
	NetSettings &settings = screen_settings();
	screen_draw_field("Address and port", &settings.address, NET_SETTINGS_ADDRESS_LENGTH);
	draw_password("Password, if it has one");
	ImGui::Checkbox("Only watch", &spectate);
	return screen_draw_button("Join", scale) && join_room(settings.address);
}

std::string length_text(legacy_u32 milliseconds)
{
	legacy_u32 seconds = milliseconds / MS_PER_SECOND;
	legacy_u32 rest = seconds % SECONDS_PER_MINUTE;
	return screen_number(seconds / SECONDS_PER_MINUTE) + (rest < TWO_DIGITS ? ":0" : ":") +
		   screen_number(rest);
}

std::string names_text(const std::vector<std::string> &names)
{
	std::string text;
	for (size_t index = 0; index < names.size(); ++index) {
		text += (index != 0 ? ", " : "") + names[index];
	}
	return text;
}

/* Returns true if the player wants to see that race now. */
bool draw_recording(const NetRecordingInfo &info)
{
	/* The file starts with its date and hour. */
	std::string date = info.file.substr(0, DATE_LENGTH);
	size_t hour = date.rfind('-');
	if (hour != std::string::npos) {
		date[hour] = ':';
	}
	std::string mode = info.playable() ? NET_MODE_NAMES[info.mode] : "Another version of the game";
	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	bool pressed = ImGui::Selectable(
		date.c_str(), info.file == chosen_recording,
		ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick);
	if (pressed) {
		chosen_recording = info.file;
		removing = false;
	}
	bool watch = pressed && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("%s: %s", info.room.c_str(), names_text(info.players).c_str());
	}
	ImGui::TableNextColumn();
	ImGui::TextUnformatted(info.track.substr(0, info.track.rfind('.')).c_str());
	ImGui::TableNextColumn();
	ImGui::TextUnformatted(mode.c_str());
	ImGui::TableNextColumn();
	ImGui::TextUnformatted(info.length != 0 ? length_text(info.length).c_str() : "?");
	return watch;
}

bool draw_recordings(legacy_f32 scale)
{
	bool watch = false;
	const NetRecordingInfo *chosen = NULL;
	if (ImGui::IsWindowAppearing() || !recordings_read) {
		recordings = net_recording_list();
		recordings_read = true;
		removing = false;
		bool there = false;
		for (size_t index = 0; index < recordings.size(); ++index) {
			there = there || recordings[index].file == chosen_recording;
		}
		if (!there) {
			chosen_recording = recordings.empty() ? "" : recordings[0].file;
		}
	}
	ImGui::BeginChild("races", ImVec2(0.0F, LIST_HEIGHT * scale), ImGuiChildFlags_NavFlattened);
	if (ImGui::BeginTable("races", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
		ImGui::TableSetupColumn("Date", ImGuiTableColumnFlags_WidthStretch, COLUMN_DATE);
		ImGui::TableSetupColumn("Track", ImGuiTableColumnFlags_WidthStretch, COLUMN_TRACK);
		ImGui::TableSetupColumn("Mode", ImGuiTableColumnFlags_WidthStretch, COLUMN_MODE);
		ImGui::TableSetupColumn("Length", ImGuiTableColumnFlags_WidthStretch, COLUMN_LENGTH);
		ImGui::TableHeadersRow();
		for (size_t index = 0; index < recordings.size(); ++index) {
			ImGui::PushID(static_cast<legacy_int>(index));
			watch = draw_recording(recordings[index]) || watch;
			ImGui::PopID();
			if (recordings[index].file == chosen_recording) {
				chosen = &recordings[index];
			}
		}
		ImGui::EndTable();
	}
	ImGui::EndChild();
	ImGui::PushTextWrapPos(0.0F);
	ImGui::TextColored(SCREEN_DIM, "%s", recordings.empty() ? NO_RACES : RACE_KEYS);
	ImGui::PopTextWrapPos();
	ImGui::BeginDisabled(chosen == NULL);
	if (ImGui::Button(removing ? "Delete it? Press again" : "Delete") && chosen != NULL) {
		if (removing) {
			net_recording_remove(chosen->file);
			recordings_read = false;
		}
		removing = !removing;
	}
	ImGui::EndDisabled();
	ImGui::BeginDisabled(chosen == NULL || !chosen->playable());
	watch = screen_draw_button("Watch that race", scale) || watch;
	ImGui::EndDisabled();
	if (!watch || chosen == NULL || !chosen->playable()) {
		return false;
	}
	recordings_read = false;
	return net_client_replay(chosen_recording, &problem);
}

bool draw_options(legacy_f32)
{
	ImGui::Checkbox("Show the names of the others in the race (key N)", &screen_settings().names);
	ImGui::Checkbox("Show the map in the race (key G)", &screen_settings().map);
	table_draw_options();
	ImGui::Checkbox("Keep my races, to watch them again", &screen_settings().record);
	ImGui::Checkbox("Open the port of my rooms in the router (UPnP)",
					&screen_settings().open_port);
#ifdef _WIN32
	/* Only the version for Windows can install them. */
	bool *updates = &screen_settings().updates;
	if (ImGui::Checkbox("Install new versions automatically", updates)) {
		net_update_set_enabled(*updates);
	}
#endif
	return false;
}

struct MenuTab {
	const legacy_char *name;
	/* Returns true if the player entered a room. */
	bool (*draw)(legacy_f32 scale);
};
const MenuTab TABS[] = {{"Rooms", draw_rooms},
						{"Create a room", draw_create},
						{"Join by address", draw_join},
						{"Races", draw_recordings},
						{"Options", draw_options}};
const size_t TAB_COUNT = sizeof(TABS) / sizeof(TABS[0]);
size_t open_tab;
bool reopening;

/* The shoulders of a controller change the tab. Returns the one to open, or the
 * count of tabs if the player did not press them. */
size_t tab_of_shoulders()
{
	if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) {
		return TAB_COUNT;
	}
	if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)) {
		return (open_tab + 1U) % TAB_COUNT;
	}
	if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false)) {
		return (open_tab + TAB_COUNT - 1U) % TAB_COUNT;
	}
	return TAB_COUNT;
}

/* Returns true if the player entered a room. */
bool draw_tabs(legacy_f32 scale)
{
	bool entered = false;
	if (!ImGui::BeginTabBar("tabs")) {
		return entered;
	}
	/* After a race, the menu opens in the same tab. */
	size_t wanted = reopening ? open_tab : tab_of_shoulders();
	reopening = false;
	for (size_t index = 0; index < TAB_COUNT; ++index) {
		ImGuiTabItemFlags flags = index == wanted ? ImGuiTabItemFlags_SetSelected : 0;
		if (ImGui::BeginTabItem(TABS[index].name, NULL, flags)) {
			open_tab = index;
			entered = TABS[index].draw(scale);
			ImGui::EndTabItem();
		}
	}
	ImGui::EndTabBar();
	return entered;
}

NET_LOBBY_ACTION draw_menu(legacy_f32 scale)
{
	NET_LOBBY_ACTION action = NET_LOBBY_STAY;
	ImVec2 space = ImGui::GetContentRegionAvail();
	ImGui::SetCursorPosX((space.x - MENU_WIDTH * scale) / 2.0F + SCREEN_MARGIN * scale);
	ImGui::BeginChild("menu", ImVec2(MENU_WIDTH * scale, 0.0F),
					  ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeY |
						  ImGuiChildFlags_NavFlattened);
	screen_draw_field("Your name", &screen_settings().name, NET_MAX_TEXT_LENGTH);
	if (draw_tabs(scale)) {
		action = NET_LOBBY_ENTER;
	}
	if (!problem.empty()) {
		ImGui::PushTextWrapPos(0.0F);
		ImGui::TextColored(SCREEN_PROBLEM, "%s", problem.c_str());
		ImGui::PopTextWrapPos();
	}
	/* Escape in a text field only leaves the field. */
	bool back = screen_shortcut(ImGuiKey_Escape) ||
				(!popup_open && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false));
	if (screen_draw_button("Back to the main menu", scale) || back) {
		action = NET_LOBBY_LEAVE;
	}
	std::string update = net_update_text();
	if (!update.empty()) {
		ImGui::TextColored(SCREEN_HIGHLIGHT, "%s", update.c_str());
	}
	if (screen_uses_controller()) {
		ImGui::TextColored(SCREEN_DIM, "%s", CONTROLLER_HELP);
	}
	/* The longest tabs leave no place for it. */
	if (ImGui::GetCursorPosY() + ImGui::GetFrameHeight() < space.y) {
		ImGui::TextColored(SCREEN_DIM, "%s", CREDIT);
	}
	popup_open = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
	ImGui::EndChild();
	if (action != NET_LOBBY_STAY) {
		net_settings_save(screen_settings());
		problem.clear();
	}
	return action;
}

} // namespace

enum NET_LOBBY_ACTION net_lobby_menu_frame(void)
{
	if (!browser.is_open()) {
		browser.open(screen_settings().master);
	}
	browser.update(enet_time_get());
	NET_LOBBY_ACTION action = draw_menu(screen_begin());
	screen_end();
	return action;
}

legacy_u8 net_lobby_play_alone(void)
{
	return create_room(true);
}

void net_lobby_tell(const legacy_char *text)
{
	problem = text;
}

void menu_close()
{
	reopening = true;
	browser.close();
}
