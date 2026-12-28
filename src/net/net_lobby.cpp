#include "net_lobby.h"
#include "NetStunts.h"
#include "net_client.h"
#include "net_room.h"
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include "imgui.h"
#include "net_settings.h"
#include <stdio.h>

namespace
{

/* Sizes are for this window height and grow with the window. */
const legacy_f32 DESIGN_HEIGHT = 600.0F;
const legacy_f32 FONT_SIZE = 16.0F;
const legacy_f32 TITLE_SIZE = 28.0F;
const legacy_f32 MARGIN = 20.0F;
const legacy_f32 VOTE_HEIGHT = 48.0F;
const legacy_f32 BUTTON_HEIGHT = 36.0F;
const legacy_f32 PLAYERS_WIDTH = 0.62F;
const legacy_f32 MENU_WIDTH = 460.0F;
const legacy_f32 FIELD_WIDTH = 0.55F;
const legacy_f32 COLUMN_NAME = 2.8F;
const legacy_f32 COLUMN_CAR = 3.6F;
const legacy_f32 COLUMN_STATE = 2.8F;
const legacy_f32 COLUMN_POINTS = 1.0F;
/* The light of the draw stops on the winner this long before loading. */
const Uint64 ROULETTE_MS = 4000U;
const Uint64 ROULETTE_FASTEST_MS = 80U;
const legacy_u32 SECONDS_PER_MINUTE = 60U;
const legacy_u32 HUNDREDTHS = 100U;

const ImVec4 BACKGROUND(0.05F, 0.07F, 0.12F, 1.0F);
const ImVec4 PANEL(0.09F, 0.12F, 0.20F, 1.0F);
const ImVec4 BUTTON(0.15F, 0.23F, 0.42F, 1.0F);
const ImVec4 BUTTON_HOVERED(0.22F, 0.34F, 0.60F, 1.0F);
const ImVec4 CHOSEN(0.72F, 0.42F, 0.05F, 1.0F);
const ImVec4 HIGHLIGHT(1.0F, 0.80F, 0.25F, 1.0F);
const ImVec4 DIM(0.60F, 0.65F, 0.75F, 1.0F);
const ImVec4 PROBLEM(1.0F, 0.45F, 0.40F, 1.0F);

SDL_Renderer *renderer;
SDL_Window *window;
Uint64 draw_started;
legacy_u16 draw_race;
NetSettings settings;
/* Why the last attempt to open a room failed. */
std::string problem;

std::string number(legacy_u32 value)
{
	legacy_char text[16];
	snprintf(text, sizeof(text), "%" LEGACY_PRIu32, value);
	return text;
}

std::string countdown(legacy_u32 seconds)
{
	if (seconds < SECONDS_PER_MINUTE) {
		return number(seconds);
	}
	legacy_char text[16];
	snprintf(text, sizeof(text), "%" LEGACY_PRIu32 ":%02" LEGACY_PRIu32,
			 seconds / SECONDS_PER_MINUTE, seconds % SECONDS_PER_MINUTE);
	return text;
}

std::string race_time(legacy_u32 frames, legacy_u8 frame_rate)
{
	if (frame_rate == 0) {
		return "-";
	}
	legacy_u32 seconds = frames / frame_rate;
	legacy_char text[32];
	snprintf(text, sizeof(text), "%" LEGACY_PRIu32 ":%02" LEGACY_PRIu32 ".%02" LEGACY_PRIu32,
			 seconds / SECONDS_PER_MINUTE, seconds % SECONDS_PER_MINUTE,
			 frames % frame_rate * HUNDREDTHS / frame_rate);
	return text;
}

std::string car_name(const NetClient &client, const std::string &id)
{
	std::map<std::string, std::string>::const_iterator found = client.car_names.find(id);
	return found != client.car_names.end() ? found->second : id;
}

std::string player_name(const NetRoom &room, legacy_u8 slot)
{
	const NetPlayer *player = room.player(slot);
	return player != NULL ? player->name : "Somebody";
}

std::string vote_text(const NetRoom &room, legacy_u8 vote)
{
	if (vote == NET_VOTE_RANDOM) {
		return "Random";
	}
	return vote < room.proposals.size() ? room.proposals[vote] : "";
}

std::string headline(const NetSession &session)
{
	const NetRoom &room = session.view();
	const NetPlayer *self = room.player(session.local_slot());
	if (self == NULL) {
		return session.status();
	}
	switch (room.phase) {
		case NET_PHASE_WAITING:
			return room.players.size() < NET_MIN_RACE_PLAYERS ? "Waiting for another player"
															  : "The host has no tracks to offer";
		case NET_PHASE_VOTING:
			return "Vote for the next track";
		case NET_PHASE_DRAW:
			return "Drawing the track";
		case NET_PHASE_LOADING:
			return "Next: " + room.proposals[room.winner];
		case NET_PHASE_RACING:
			return self->racing ? "Waiting for the others to finish"
								: "Race in progress. You enter the next one";
		default:
			return "Results of " +
				   (room.winner < room.proposals.size() ? room.proposals[room.winner] : "the race");
	}
}

std::string player_state(const NetRoom &room, const NetPlayer &player, legacy_u8 frame_rate)
{
	if (room.phase == NET_PHASE_VOTING) {
		return player.vote == NET_VOTE_NONE ? "Thinking..." : "Voted";
	}
	if (room.phase == NET_PHASE_WAITING) {
		return "";
	}
	if (!player.racing) {
		return "Next race";
	}
	switch (room.phase) {
		case NET_PHASE_DRAW:
			return vote_text(room, player.vote);
		case NET_PHASE_LOADING:
			return player.ready ? "Ready" : "Loading...";
		default:
			break;
	}
	switch (player.outcome) {
		case NET_OUTCOME_FINISHED:
			return race_time(player.time, frame_rate);
		case NET_OUTCOME_OUT:
			return "Out";
		default:
			return "Racing";
	}
}

/* The order of arrival while there is one, or else the order of the slots. */
std::vector<NetPlayer> listed_players(const NetRoom &room)
{
	if (room.phase != NET_PHASE_RACING && room.phase != NET_PHASE_RESULTS) {
		return room.players;
	}
	std::vector<NetPlayer> players = net_ranking(room);
	for (size_t index = 0; index < room.players.size(); ++index) {
		if (!room.players[index].racing) {
			players.push_back(room.players[index]);
		}
	}
	return players;
}

void draw_players(const NetClient &client)
{
	const NetSession &session = client.session;
	const NetRoom &room = session.view();
	if (!ImGui::BeginTable("players", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
		return;
	}
	ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthStretch, COLUMN_NAME);
	ImGui::TableSetupColumn("Car", ImGuiTableColumnFlags_WidthStretch, COLUMN_CAR);
	ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, COLUMN_STATE);
	ImGui::TableSetupColumn("Pts", ImGuiTableColumnFlags_WidthStretch, COLUMN_POINTS);
	ImGui::TableHeadersRow();
	std::vector<NetPlayer> players = listed_players(room);
	for (size_t index = 0; index < players.size(); ++index) {
		const NetPlayer &player = players[index];
		std::string car = car_name(client, player.car.id);
		std::string state = player_state(room, player, session.race().frame_rate);
		std::string points = number(player.points);
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		if (player.slot == session.local_slot()) {
			ImGui::TextColored(HIGHLIGHT, "%s", player.name.c_str());
		} else {
			ImGui::TextUnformatted(player.name.c_str());
		}
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(car.c_str());
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(state.c_str());
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(points.c_str());
	}
	ImGui::EndTable();
}

/* The option under the moving light: fast at first, slower at the end. */
legacy_u8 roulette_position(const NetRoom &room)
{
	if (draw_race != room.race_id) {
		draw_race = room.race_id;
		draw_started = SDL_GetTicks();
	}
	Uint64 left = SDL_GetTicks() - draw_started;
	left = left < ROULETTE_MS ? ROULETTE_MS - left : 0;
	/* Going backwards from the end makes every step land on the winner. */
	Uint64 steps = 0;
	for (Uint64 step = ROULETTE_MS / 8U; left > 0; ++steps) {
		left -= left < step ? left : step;
		step = step * 4U / 5U > ROULETTE_FASTEST_MS ? step * 4U / 5U : ROULETTE_FASTEST_MS;
	}
	size_t count = room.proposals.size();
	return static_cast<legacy_u8>((room.winner + count - steps % count) % count);
}

void draw_votes(NetSession *session, legacy_f32 scale)
{
	const NetRoom &room = session->view();
	const NetPlayer *self = room.player(session->local_slot());
	bool voting = room.phase == NET_PHASE_VOTING && self != NULL;
	bool drawing = room.phase == NET_PHASE_DRAW;
	legacy_u8 lit = NET_VOTE_NONE;
	if (voting) {
		lit = self->vote;
	} else if (drawing) {
		lit = roulette_position(room);
	} else {
		lit = room.winner;
	}
	size_t options = room.proposals.size() + (voting ? 1U : 0U);
	for (size_t index = 0; index < options; ++index) {
		legacy_u8 vote =
			index < room.proposals.size() ? static_cast<legacy_u8>(index) : NET_VOTE_RANDOM;
		std::string label =
			number(static_cast<legacy_u32>(index + 1U)) + "   " + vote_text(room, vote) + "##vote";
		ImGui::BeginDisabled(!voting && lit != vote);
		ImGui::PushStyleColor(ImGuiCol_Button, lit == vote ? CHOSEN : BUTTON);
		bool pressed = ImGui::Button(label.c_str(), ImVec2(-1.0F, VOTE_HEIGHT * scale));
		ImGui::PopStyleColor();
		ImGui::EndDisabled();
		ImGuiKey key = static_cast<ImGuiKey>(ImGuiKey_1 + static_cast<legacy_int>(index));
		if (voting && (pressed || ImGui::IsKeyPressed(key, false))) {
			session->vote(vote);
		}
	}
	if (drawing && room.winner == lit && SDL_GetTicks() - draw_started >= ROULETTE_MS) {
		std::string winner = "Drawn: the vote of " + player_name(room, room.winner_slot);
		ImGui::TextWrapped("%s", winner.c_str());
	}
}

void draw_download(const NetSession &session)
{
	legacy_u32 received;
	legacy_u32 total;
	session.download_progress(&received, &total);
	if (session.view().phase == NET_PHASE_LOADING && received < total) {
		ImGui::TextUnformatted("Receiving files");
		ImGui::ProgressBar(static_cast<legacy_f32>(received) / static_cast<legacy_f32>(total));
	}
}

NET_LOBBY_ACTION draw_buttons(legacy_f32 scale)
{
	NET_LOBBY_ACTION action = NET_LOBBY_STAY;
	ImVec2 size(0.0F, BUTTON_HEIGHT * scale);
	ImGui::BeginDisabled(!net_stunts_can_choose_car());
	if (ImGui::Button("Change car (C)", size) || ImGui::IsKeyPressed(ImGuiKey_C, false)) {
		action = net_stunts_can_choose_car() ? NET_LOBBY_CHOOSE_CAR : NET_LOBBY_STAY;
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Leave the room", size)) {
		action = NET_LOBBY_LEAVE;
	}
	return action;
}

void apply_style(legacy_f32 scale)
{
	/* Scaling an already scaled style would accumulate rounding. */
	ImGuiStyle &style = ImGui::GetStyle();
	style = ImGuiStyle();
	ImGui::StyleColorsDark(&style);
	style.FontSizeBase = FONT_SIZE;
	style.FontScaleMain = scale;
	style.FrameRounding = 6.0F;
	style.ChildRounding = 8.0F;
	style.WindowPadding = ImVec2(MARGIN, MARGIN);
	style.FramePadding = ImVec2(14.0F, 6.0F);
	style.CellPadding = ImVec2(8.0F, 6.0F);
	style.ItemSpacing = ImVec2(12.0F, 10.0F);
	style.Colors[ImGuiCol_WindowBg] = BACKGROUND;
	style.Colors[ImGuiCol_ChildBg] = PANEL;
	style.Colors[ImGuiCol_Button] = BUTTON;
	style.Colors[ImGuiCol_ButtonHovered] = BUTTON_HOVERED;
	style.Colors[ImGuiCol_ButtonActive] = CHOSEN;
	style.ScaleAllSizes(scale);
}

NET_LOBBY_ACTION draw_room(NetClient *client, legacy_f32 scale)
{
	NetSession &session = client->session;
	ImGui::PushFont(NULL, TITLE_SIZE);
	ImGui::TextUnformatted(session.room().empty() ? "Stunts Online" : session.room().c_str());
	std::string text = headline(session);
	legacy_u32 seconds = session.seconds_left();
	if (seconds != 0) {
		text += "  -  " + countdown(seconds);
	}
	ImGui::TextColored(HIGHLIGHT, "%s", text.c_str());
	ImGui::PopFont();

	/* Leave room below for the messages and the buttons. */
	legacy_f32 bottom =
		ImGui::GetTextLineHeightWithSpacing() * static_cast<legacy_f32>(NET_VISIBLE_MESSAGES) +
		(BUTTON_HEIGHT + MARGIN) * scale;
	ImVec2 space = ImGui::GetContentRegionAvail();
	ImGui::BeginChild("players", ImVec2(space.x * PLAYERS_WIDTH, -bottom),
					  ImGuiChildFlags_AlwaysUseWindowPadding);
	draw_players(*client);
	ImGui::EndChild();
	ImGui::SameLine();
	ImGui::BeginChild("tracks", ImVec2(0.0F, -bottom), ImGuiChildFlags_AlwaysUseWindowPadding);
	draw_votes(&session, scale);
	draw_download(session);
	ImGui::EndChild();
	NET_LOBBY_ACTION action = draw_buttons(scale);
	for (size_t index = 0; index < client->messages.size(); ++index) {
		ImGui::TextColored(DIM, "%s", client->messages[index].c_str());
	}
	return action;
}

/* A line with a name and a text to edit. */
void draw_field(const legacy_char *label, std::string *value, size_t limit)
{
	legacy_char text[NET_SETTINGS_TEXT_SIZE];
	snprintf(text, sizeof(text), "%s", value->c_str());
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label);
	legacy_f32 width = ImGui::GetContentRegionAvail().x * FIELD_WIDTH;
	ImGui::SameLine(ImGui::GetWindowWidth() - width - ImGui::GetStyle().WindowPadding.x);
	ImGui::SetNextItemWidth(width);
	ImGui::PushID(label);
	if (ImGui::InputText("", text, limit + 1U)) {
		*value = text;
	}
	ImGui::PopID();
}

/* Only one of the two forms is on the screen, so Enter can confirm it. */
bool confirmed(const legacy_char *label, legacy_f32 scale)
{
	return ImGui::Button(label, ImVec2(-1.0F, BUTTON_HEIGHT * scale));
}

bool open_room(NetMode mode)
{
	NetOptions options;
	options.mode = mode;
	options.name = settings.name;
	options.room = settings.room;
	options.test_drivers = settings.test_drivers;
	net_options_complete(&options);
	settings.name = options.name;
	settings.room = options.room;
	if (mode == NET_MODE_HOST && !net_options_set_port(settings.port, &options)) {
		problem = "The port must be a number from 1 to 65535.";
		return false;
	}
	if (mode == NET_MODE_CLIENT && !net_options_set_address(settings.address, &options)) {
		problem = "Write an address and a port, for example 192.168.1.10:27001";
		return false;
	}
	net_settings_save(settings);
	return net_client_open(options, &problem);
}

NET_LOBBY_ACTION draw_menu(legacy_f32 scale)
{
	NET_LOBBY_ACTION action = NET_LOBBY_STAY;
	ImVec2 space = ImGui::GetContentRegionAvail();
	ImGui::SetCursorPosX((space.x - MENU_WIDTH * scale) / 2.0F + MARGIN * scale);
	ImGui::BeginChild("menu", ImVec2(MENU_WIDTH * scale, 0.0F),
					  ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeY |
						  ImGuiChildFlags_NavFlattened);
	ImGui::PushFont(NULL, TITLE_SIZE);
	ImGui::TextColored(HIGHLIGHT, "Stunts Online");
	ImGui::PopFont();
	draw_field("Your name", &settings.name, NET_MAX_TEXT_LENGTH);

	ImGui::SeparatorText("Create a room");
	draw_field("Name of the room", &settings.room, NET_MAX_TEXT_LENGTH);
	draw_field("UDP port", &settings.port, NET_SETTINGS_PORT_LENGTH);
	ImGui::Checkbox("Fill the free places with parked test cars", &settings.test_drivers);
	if (confirmed("Create the room", scale) && open_room(NET_MODE_HOST)) {
		action = NET_LOBBY_ENTER;
	}

	ImGui::SeparatorText("Join a room");
	draw_field("Address and port", &settings.address, NET_SETTINGS_ADDRESS_LENGTH);
	if (confirmed("Join", scale) && open_room(NET_MODE_CLIENT)) {
		action = NET_LOBBY_ENTER;
	}
	ImGui::PushTextWrapPos(0.0F);
	ImGui::TextColored(PROBLEM, "%s", problem.c_str());
	ImGui::PopTextWrapPos();
	/* Escape in a text field only leaves the field. */
	bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::GetIO().WantTextInput;
	if (confirmed("Back to the main menu", scale) || escape) {
		action = NET_LOBBY_LEAVE;
	}
	ImGui::EndChild();
	if (action != NET_LOBBY_STAY) {
		net_settings_save(settings);
		problem.clear();
	}
	return action;
}

/* Start a frame with one window that fills the screen. Returns the scale. */
legacy_f32 begin_screen()
{
	legacy_int width;
	legacy_int height;
	SDL_GetWindowSize(window, &width, &height);
	legacy_f32 scale = static_cast<legacy_f32>(height) / DESIGN_HEIGHT;
	apply_style(scale);
	ImGui_ImplSDLRenderer3_NewFrame();
	ImGui_ImplSDL3_NewFrame();
	ImGui::NewFrame();
	const ImGuiViewport *viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(viewport->Pos);
	ImGui::SetNextWindowSize(viewport->Size);
	ImGui::Begin("screen", NULL,
				 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
					 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
	return scale;
}

void end_screen()
{
	ImGui::End();
	ImGui::Render();
	const ImVec2 &pixels = ImGui::GetIO().DisplayFramebufferScale;
	SDL_SetRenderScale(renderer, pixels.x, pixels.y);
	SDL_RenderClear(renderer);
	ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
	SDL_RenderPresent(renderer);
}

} // namespace

void net_lobby_open(SDL_Window *game_window, SDL_Renderer *game_renderer)
{
	window = game_window;
	renderer = game_renderer;
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO &io = ImGui::GetIO();
	io.IniFilename = NULL;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	/* The vector font stays sharp at every window size. */
	io.Fonts->AddFontDefaultVector();
	settings = net_settings_load();
	ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
	ImGui_ImplSDLRenderer3_Init(renderer);
}

legacy_u8 net_lobby_event(const SDL_Event *event)
{
	SDL_Event own_event = *event;
	if ((event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_KEY_UP) &&
		event->key.windowID == 0) {
		/* Keys sent to the window by other programs come without its number,
		 * and the game has only this one. */
		own_event.key.windowID = SDL_GetWindowID(window);
	}
	ImGui_ImplSDL3_ProcessEvent(&own_event);
	switch (event->type) {
		case SDL_EVENT_KEY_DOWN:
			/* Alt and Enter change to full screen, here as everywhere. */
			return (event->key.mod & SDL_KMOD_ALT) == 0;
		case SDL_EVENT_MOUSE_MOTION:
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_WHEEL:
		case SDL_EVENT_TEXT_INPUT:
			return 1;
		default:
			/* The game still has to know what was released or closed. */
			return 0;
	}
}

enum NET_LOBBY_ACTION net_lobby_frame(void)
{
	NetClient *client = net_client();
	if (client == NULL) {
		return NET_LOBBY_LEAVE;
	}
	if (net_stunts_racing()) {
		return NET_LOBBY_RACE;
	}
	legacy_f32 scale = begin_screen();
	NET_LOBBY_ACTION action = draw_room(client, scale);
	end_screen();
	return action;
}

enum NET_LOBBY_ACTION net_lobby_menu_frame(void)
{
	NET_LOBBY_ACTION action = draw_menu(begin_screen());
	end_screen();
	return action;
}

void net_lobby_close(void)
{
	SDL_SetRenderScale(renderer, 1.0F, 1.0F);
	ImGui_ImplSDLRenderer3_Shutdown();
	ImGui_ImplSDL3_Shutdown();
	ImGui::DestroyContext();
	renderer = NULL;
	window = NULL;
}
