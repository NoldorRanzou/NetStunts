#include "net_table.h"
#include "net_lobby.h"
#include "net_player_text.h"
#include "net_room.h"
#include "net_screen.h"
#include <algorithm>
#include <stdio.h>

namespace
{

const legacy_f32 TABLE_WIDTH = 0.92F;
const legacy_f32 TABLE_TOP = 0.06F;
const legacy_f32 TABLE_OPACITY = 0.90F;
const legacy_f32 COLUMN_PLACE = 0.3F;
const legacy_f32 COLUMN_NAME = 2.0F;
const legacy_f32 COLUMN_CAR = 2.4F;
const legacy_f32 COLUMN_LAP = 0.7F;
const legacy_f32 COLUMN_TIME = 1.0F;
const legacy_f32 COLUMN_PING = 0.9F;
const legacy_f32 COLUMN_POINTS = 0.6F;
const legacy_int MAX_COLUMNS = 7;
const legacy_f32 GAP_MS = 1000.0F;
const legacy_u32 SECONDS_PER_MINUTE = 60U;
const legacy_f32 OPTION_WIDTH = 170.0F;

enum Choosing { CHOOSING_NOTHING, CHOOSING_KEY, CHOOSING_BUTTON };

/* The race already uses them to drive, or only for the room. */
const SDL_Keycode USED_KEYS[] = {SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT, SDLK_RETURN,
								 SDLK_SPACE, SDLK_A, SDLK_Z, SDLK_C, SDLK_D,
								 SDLK_G, SDLK_N, SDLK_R, SDLK_T, SDLK_V, SDLK_Y};
const SDL_GamepadButton USED_BUTTONS[] = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
										  SDL_GAMEPAD_BUTTON_START,
										  SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
										  SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER};

Choosing choosing;
bool refused;
bool is_open;
bool key_held;
bool button_held;
SDL_Keycode table_key;
SDL_GamepadButton table_button;

template <typename Value, size_t Count>
bool contains(const Value (&values)[Count], legacy_u32 value)
{
	for (size_t index = 0; index < Count; ++index) {
		if (static_cast<legacy_u32>(values[index]) == value) {
			return true;
		}
	}
	return false;
}

/* The names that a player reads on an Xbox controller. */
const legacy_char *button_name(const std::string &name)
{
	switch (SDL_GetGamepadButtonFromString(name.c_str())) {
		case SDL_GAMEPAD_BUTTON_WEST:
			return "X";
		case SDL_GAMEPAD_BUTTON_NORTH:
			return "Y";
		case SDL_GAMEPAD_BUTTON_BACK:
			return "View / Back";
		case SDL_GAMEPAD_BUTTON_LEFT_STICK:
			return "Left stick click";
		case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
			return "Right stick click";
		case SDL_GAMEPAD_BUTTON_DPAD_UP:
			return "D-pad up";
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
			return "D-pad down";
		case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
			return "D-pad left";
		case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
			return "D-pad right";
		default:
			return name.c_str();
	}
}

void draw_choice(const std::string &name, const legacy_char *id, const legacy_char *question,
				 Choosing choice)
{
	legacy_f32 scale = ImGui::GetStyle().FontScaleMain;
	std::string label = (choosing == choice ? std::string(question) : name) + id;
	ImGui::PushStyleColor(ImGuiCol_Button, choosing == choice ? SCREEN_CHOSEN : SCREEN_BUTTON);
	if (ImGui::Button(label.c_str(), ImVec2(OPTION_WIDTH * scale, 0.0F))) {
		choosing = choice;
		refused = false;
	}
	ImGui::PopStyleColor();
}

/* The best time, the time behind the leader, or what became of the car. */
std::string time_text(const NetSession &session, const std::vector<NetPlayer> &cars, size_t index)
{
	const NetPlayer &player = cars[index];
	bool timed = session.view().game.mode == NET_STUNTS_TIME_TRIAL;
	if (player.time != 0) {
		return net_time_text(player.time, session.race().frame_rate);
	}
	if (player.outcome != NET_OUTCOME_NONE) {
		return "Out";
	}
	if (timed) {
		return "No time";
	}
	if (index == 0) {
		return "Leader";
	}
	legacy_u32 gap;
	/* Whoever finished is not on the track to measure it. */
	size_t leader = 0;
	while (leader < index && cars[leader].time != 0) {
		++leader;
	}
	if (leader == index || !session.gaps().behind(cars[leader].slot, player.slot, session.clock(),
												 &gap)) {
		return "";
	}
	legacy_char text[16];
	snprintf(text, sizeof(text), "+%.1f", static_cast<legacy_f64>(gap) / GAP_MS);
	return text;
}

void draw_cell(const std::string &text)
{
	ImGui::TableNextColumn();
	ImGui::TextUnformatted(text.c_str());
}

/* The columns that this mode needs, in the same places for both lists. */
bool begin_list(const legacy_char *id, const NET_STUNTS_GAME &game, bool with_names)
{
	legacy_int columns = MAX_COLUMNS - (screen_has_laps(game.mode) ? 0 : 1) -
						 (game.mode == NET_STUNTS_CUP ? 0 : 1);
	if (!ImGui::BeginTable(id, columns, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
		return false;
	}
	const legacy_char *time = game.mode == NET_STUNTS_TIME_TRIAL ? "Best" : "Time";
	ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthStretch, COLUMN_PLACE);
	ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthStretch, COLUMN_NAME);
	ImGui::TableSetupColumn("Car", ImGuiTableColumnFlags_WidthStretch, COLUMN_CAR);
	if (screen_has_laps(game.mode)) {
		ImGui::TableSetupColumn("Lap", ImGuiTableColumnFlags_WidthStretch, COLUMN_LAP);
	}
	ImGui::TableSetupColumn(time, ImGuiTableColumnFlags_WidthStretch, COLUMN_TIME);
	ImGui::TableSetupColumn("Ping", ImGuiTableColumnFlags_WidthStretch, COLUMN_PING);
	if (game.mode == NET_STUNTS_CUP) {
		ImGui::TableSetupColumn("Cup", ImGuiTableColumnFlags_WidthStretch, COLUMN_POINTS);
	}
	if (with_names) {
		ImGui::TableHeadersRow();
	}
	return true;
}

void draw_player(const NetClient &client, const NetPlayer &player, const std::string &place,
				 const std::string &time)
{
	const NetSession &session = client.session;
	const NET_STUNTS_GAME &game = session.view().game;
	ImGui::TableNextRow();
	draw_cell(place);
	ImGui::TableNextColumn();
	draw_paint(client, player.car);
	if (player.slot == session.local_slot()) {
		ImGui::TextColored(SCREEN_HIGHLIGHT, "%s", player.name.c_str());
	} else {
		ImGui::TextUnformatted(player.name.c_str());
	}
	draw_cell(car_name(client, player.car.id));
	if (screen_has_laps(game.mode)) {
		legacy_u8 lap = player.outcome == NET_OUTCOME_FINISHED ? game.laps
															   : session.lap(player.slot);
		draw_cell(player.racing ? screen_number(lap) + "/" + screen_number(game.laps) : "");
	}
	draw_cell(time);
	draw_cell(ping_text(player));
	if (game.mode == NET_STUNTS_CUP) {
		draw_cell(screen_number(player.points));
	}
}

void draw_title(const NetSession &session)
{
	const NetRoom &room = session.view();
	ImGui::PushFont(NULL, SCREEN_TITLE_SIZE);
	ImGui::TextUnformatted(net_track_title(session.race().track).c_str());
	ImGui::PopFont();
	std::string text = game_text(room);
	if (room.phase == NET_PHASE_RACING && room.game.mode == NET_STUNTS_TIME_TRIAL) {
		legacy_u32 left = session.seconds_left();
		legacy_char clock[16];
		snprintf(clock, sizeof(clock), "%" LEGACY_PRIu32 ":%02" LEGACY_PRIu32,
				 left / SECONDS_PER_MINUTE, left % SECONDS_PER_MINUTE);
		text += std::string(". ") + clock + " left";
	}
	ImGui::TextColored(SCREEN_DIM, "%s", text.c_str());
}

/* Those who drive in the next race, and those who only watch. */
void draw_others(const NetClient &client)
{
	const NetRoom &room = client.session.view();
	bool waiting = false;
	for (size_t index = 0; index < room.players.size(); ++index) {
		waiting = waiting || !room.players[index].racing;
	}
	if (waiting) {
		ImGui::SeparatorText("They drive in the next race");
		if (begin_list("waiting", room.game, false)) {
			for (size_t index = 0; index < room.players.size(); ++index) {
				if (!room.players[index].racing) {
					draw_player(client, room.players[index], "", "");
				}
			}
			ImGui::EndTable();
		}
	}
	if (room.spectators.empty()) {
		return;
	}
	std::string names;
	for (size_t index = 0; index < room.spectators.size(); ++index) {
		names += (index != 0 ? ", " : "") + room.spectators[index];
	}
	ImGui::SeparatorText("Spectators");
	ImGui::PushTextWrapPos(0.0F);
	ImGui::TextUnformatted(names.c_str());
	ImGui::PopTextWrapPos();
}

void draw_table(const NetClient &client)
{
	const NetSession &session = client.session;
	const NetRoom &room = session.view();
	const ImVec2 &display = ImGui::GetIO().DisplaySize;
	/* The sides of a very wide window stay free. */
	legacy_f32 width = TABLE_WIDTH * std::min(display.x, display.y * 4.0F / 3.0F);
	ImGui::SetNextWindowPos(ImVec2(display.x / 2.0F, display.y * TABLE_TOP), ImGuiCond_Always,
							ImVec2(0.5F, 0.0F));
	ImGui::SetNextWindowSize(ImVec2(width, 0.0F));
	ImGui::SetNextWindowBgAlpha(TABLE_OPACITY);
	ImGui::Begin("table", NULL,
				 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
					 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
	draw_title(session);
	std::vector<NetPlayer> cars = session.ranking();
	if (begin_list("cars", room.game, true)) {
		for (size_t index = 0; index < cars.size(); ++index) {
			bool placed = room.game.mode != NET_STUNTS_TIME_TRIAL || cars[index].time != 0;
			draw_player(client, cars[index],
						placed ? screen_number(static_cast<legacy_u32>(index + 1U)) : "-",
						time_text(session, cars, index));
		}
		ImGui::EndTable();
	}
	draw_others(client);
	ImGui::End();
}

} // namespace

void table_draw_options()
{
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Table of the race, while you hold");
	ImGui::SameLine();
	draw_choice(screen_settings().table_key, "###table key", "Press a key", CHOOSING_KEY);
	ImGui::SameLine();
	draw_choice(button_name(screen_settings().table_button), "###table button", "Press a button",
				CHOOSING_BUTTON);
	if (refused) {
		ImGui::TextColored(SCREEN_PROBLEM, "The race already uses that one.");
	}
}

bool table_choose_event(const SDL_Event *event)
{
	if (choosing == CHOOSING_NOTHING) {
		return false;
	}
	if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
		(event->type == SDL_EVENT_KEY_DOWN && event->key.key == SDLK_ESCAPE)) {
		choosing = CHOOSING_NOTHING;
		return event->type == SDL_EVENT_KEY_DOWN;
	}
	if (event->type == SDL_EVENT_KEY_DOWN && choosing == CHOOSING_KEY) {
		if (event->key.repeat) {
			return true;
		}
		const legacy_char *name = SDL_GetKeyName(event->key.key);
		refused = name[0] == 0 || contains(USED_KEYS, event->key.key);
		if (!refused) {
			screen_settings().table_key = name;
		}
		choosing = CHOOSING_NOTHING;
		return true;
	}
	if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && choosing == CHOOSING_BUTTON) {
		SDL_GamepadButton button = static_cast<SDL_GamepadButton>(event->gbutton.button);
		const legacy_char *name = SDL_GetGamepadStringForButton(button);
		refused = name == NULL || contains(USED_BUTTONS, event->gbutton.button);
		if (!refused) {
			screen_settings().table_button = name;
		}
		choosing = CHOOSING_NOTHING;
		return true;
	}
	return false;
}

void net_table_open(SDL_Window *window, SDL_Renderer *renderer)
{
	if (window == NULL || renderer == NULL) {
		return;
	}
	net_lobby_open(window, renderer);
	/* The game decides whether there is a cursor. */
	ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
	table_key = SDL_GetKeyFromName(screen_settings().table_key.c_str());
	table_button = SDL_GetGamepadButtonFromString(screen_settings().table_button.c_str());
	key_held = false;
	button_held = false;
	is_open = true;
}

void net_table_close(void)
{
	if (is_open) {
		is_open = false;
		net_lobby_close();
	}
}

legacy_u8 net_table_event(const SDL_Event *event)
{
	if (!is_open) {
		return 0;
	}
	switch (event->type) {
		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP:
			if (event->key.key != table_key || table_key == SDLK_UNKNOWN ||
				(event->type == SDL_EVENT_KEY_DOWN && (event->key.mod & SDL_KMOD_ALT) != 0)) {
				return 0;
			}
			key_held = event->type == SDL_EVENT_KEY_DOWN;
			return 1;
		case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		case SDL_EVENT_GAMEPAD_BUTTON_UP:
			if (event->gbutton.button != static_cast<legacy_u32>(table_button)) {
				return 0;
			}
			button_held = event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
			return 1;
		case SDL_EVENT_WINDOW_FOCUS_LOST:
		case SDL_EVENT_GAMEPAD_REMOVED:
			/* Nobody will say that it was released. */
			key_held = false;
			button_held = false;
			return 0;
		default:
			return 0;
	}
}

void net_table_draw(SDL_Renderer *renderer)
{
	const NetClient *client = net_client();
	if (!is_open || client == NULL || (!key_held && !button_held)) {
		return;
	}
	legacy_int width;
	legacy_int height;
	SDL_RendererLogicalPresentation presentation;
	legacy_f32 scale_x;
	legacy_f32 scale_y;
	SDL_GetRenderLogicalPresentation(renderer, &width, &height, &presentation);
	SDL_GetRenderScale(renderer, &scale_x, &scale_y);
	SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
	screen_new_frame();
	draw_table(*client);
	screen_draw_over();
	SDL_SetRenderLogicalPresentation(renderer, width, height, presentation);
	SDL_SetRenderScale(renderer, scale_x, scale_y);
}
