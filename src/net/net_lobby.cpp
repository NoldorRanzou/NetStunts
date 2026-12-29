#include "net_lobby.h"
#include "NetStunts.h"
#include "net_client.h"
#include "net_room.h"
#include "net_screen.h"
#include <stdio.h>

namespace
{

const legacy_char GAME_POPUP[] = "Game";
const legacy_char PLAYER_POPUP[] = "Player";
const legacy_char CONTROLLER_HELP[] = "A: choose   Y: car   Start: ready";
const legacy_char HOST_HELP[] = "Choose a player to kick or ban, or a bot to change its level";
const legacy_f32 POPUP_WIDTH = 420.0F;
/* Height of each step of the podium, as a part of its panel. */
const legacy_f32 PODIUM_STEPS[NET_STUNTS_WINNERS] = {0.60F, 0.45F, 0.32F};
/* The winner goes in the middle. */
const size_t PODIUM_ORDER[NET_STUNTS_WINNERS] = {1U, 0U, 2U};

/* A controller goes from one panel to another as if they were only one. */
const ImGuiChildFlags PANEL_FLAGS =
	ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened;

/* Sizes are for the window height of the design. */
const legacy_f32 VOTE_HEIGHT = 48.0F;
/* The votes for the mode need a part of the same panel. */
const legacy_f32 SHORT_VOTE_HEIGHT = 25.0F;
const legacy_f32 MODE_HEIGHT = 25.0F;
const legacy_char *const SHORT_MODE_NAMES[NET_STUNTS_MODE_COUNT] = {"Classic", "Trial",
																	"Laps", "Cup"};
const legacy_f32 PLAYERS_WIDTH = 0.66F;
const legacy_f32 CHAT_LINES = 4.0F;
const legacy_f32 COLUMN_NAME = 1.9F;
const legacy_f32 COLUMN_CAR = 2.0F;
const legacy_f32 COLUMN_STATE = 1.5F;
const legacy_f32 COLUMN_PING = 1.15F;
const legacy_f32 COLUMN_POINTS = 0.7F;
const legacy_f32 POPUP_BUTTONS_WIDTH = 260.0F;
/* The light of the draw stops on the winner this long before loading. */
const Uint64 ROULETTE_MS = 4000U;
const Uint64 ROULETTE_FASTEST_MS = 80U;
const legacy_u32 SECONDS_PER_MINUTE = 60U;

Uint64 draw_started;
legacy_u16 draw_race;
/* What the player is writing, and the last message on the screen. */
std::string chat_text;
bool chat_focus;
legacy_u32 shown_message;

/* The place of the player whose options are open. */
legacy_u8 player_menu;

std::string countdown(legacy_u32 seconds)
{
	if (seconds < SECONDS_PER_MINUTE) {
		return screen_number(seconds);
	}
	legacy_char text[16];
	snprintf(text, sizeof(text), "%" LEGACY_PRIu32 ":%02" LEGACY_PRIu32,
			 seconds / SECONDS_PER_MINUTE, seconds % SECONDS_PER_MINUTE);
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

std::string game_text(const NetRoom &room)
{
	const NET_STUNTS_GAME &game = room.game;
	std::string text = NET_MODE_NAMES[game.mode];
	if (game.mode == NET_STUNTS_CUP && room.cup_race != 0) {
		text += ", race " + screen_number(room.cup_race) + " of " +
				screen_number(NET_STUNTS_CUP_RACES);
	}
	if (screen_has_laps(game.mode)) {
		text += ", " + screen_number(game.laps) + (game.laps == 1U ? " lap" : " laps");
	}
	if (game.mode == NET_STUNTS_TIME_TRIAL) {
		text += ", " + screen_number(game.minutes) + (game.minutes == 1U ? " minute" : " minutes");
	} else {
		text += game.collisions != 0 ? ", with collisions" : ", without collisions";
	}
	if (game.cars != NET_CARS_ANY) {
		text += std::string(". ") + net_cars_name(game.cars);
	}
	return text;
}

std::string headline(const NetSession &session)
{
	const NetRoom &room = session.view();
	const NetPlayer *self = room.player(session.local_slot());
	if (room.players.empty() && session.state() != NET_SESSION_HOSTING) {
		return session.status();
	}
	switch (room.phase) {
		case NET_PHASE_WAITING:
			return room.players.size() < NET_MIN_RACE_PLAYERS ? "Waiting for another player"
															  : "The host has no tracks to offer";
		case NET_PHASE_VOTING:
			if (room.rematch) {
				return "Rematch: " + room.proposals[room.winner];
			}
			return room.track_picked() ? "Next: " + room.proposals[room.winner]
									   : "Vote for the next track";
		case NET_PHASE_DRAW:
			return "Drawing the track";
		case NET_PHASE_LOADING:
		case NET_PHASE_GRID:
			return "Next: " + room.proposals[room.winner];
		case NET_PHASE_RACING:
			if (self == NULL) {
				return "Race in progress";
			}
			return self->racing ? "Waiting for the others to finish"
								: "Race in progress. You enter the next one";
		case NET_PHASE_PODIUM:
			return "The cup goes to " + net_points_ranking(room)[0].name;
		default:
			return "Results of " +
				   (room.winner < room.proposals.size() ? room.proposals[room.winner] : "the race");
	}
}

std::string player_state(const NetRoom &room, const NetPlayer &player, legacy_u8 frame_rate)
{
	if (room.phase == NET_PHASE_VOTING) {
		if (room.track_picked()) {
			return player.vote == NET_VOTE_NONE ? "Choosing car" : "Ready";
		}
		return player.vote == NET_VOTE_NONE ? "Thinking..." : "Voted";
	}
	if (room.phase == NET_PHASE_WAITING || room.phase == NET_PHASE_PODIUM) {
		return "";
	}
	if (!player.racing) {
		return "Next race";
	}
	switch (room.phase) {
		case NET_PHASE_DRAW:
			return room.winner_slot == NET_NO_SLOT ? "Ready" : vote_text(room, player.vote);
		case NET_PHASE_LOADING:
		case NET_PHASE_GRID:
			return player.ready ? "Ready" : "Loading...";
		default:
			break;
	}
	if (player.time != 0) {
		return net_time_text(player.time, frame_rate);
	}
	switch (player.outcome) {
		case NET_OUTCOME_OUT:
			return "Out";
		default:
			return "Racing";
	}
}

/* The order of arrival while there is one, or else the order of the slots. */
std::vector<NetPlayer> listed_players(const NetRoom &room)
{
	if (room.phase == NET_PHASE_PODIUM) {
		return net_points_ranking(room);
	}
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

std::string ping_text(const NetPlayer &player)
{
	if (player.bot) {
		return SCREEN_LEVELS[player.level];
	}
	return player.ping == 0 ? "Host" : screen_number(player.ping) + " ms";
}

/* A square with the paint of the car. */
void draw_paint(const NetClient &client, const NetCarChoice &car)
{
	std::map<std::string, std::vector<legacy_u32>>::const_iterator found =
		client.car_colors.find(car.id);
	legacy_f32 size = ImGui::GetTextLineHeight();
	ImVec2 corner = ImGui::GetCursorScreenPos();
	ImGui::Dummy(ImVec2(size, size));
	ImGui::SameLine(0.0F, size * 0.4F);
	if (found == client.car_colors.end() || found->second.empty()) {
		return;
	}
	/* The race also paints it with the first one if there are not so many. */
	size_t paint = car.material < found->second.size() ? car.material : 0;
	legacy_u32 color = found->second[paint];
	ImDrawList *list = ImGui::GetWindowDrawList();
	ImVec2 end(corner.x + size, corner.y + size);
	list->AddRectFilled(corner, end,
						IM_COL32(color >> LEGACY_WORD_BITS & LEGACY_U8_MAX,
								 color >> LEGACY_BYTE_BITS & LEGACY_U8_MAX, color & LEGACY_U8_MAX,
								 LEGACY_U8_MAX),
						size * 0.2F);
	list->AddRect(corner, end, ImGui::GetColorU32(SCREEN_DIM), size * 0.2F);
}

/* What the host can do with somebody else: a bot drives better or worse, and a
 * person can be taken out. */
void draw_player_menu(NetClient *client, legacy_f32 scale)
{
	if (!ImGui::BeginPopup(PLAYER_POPUP)) {
		return;
	}
	NetSession &session = client->session;
	const NetPlayer *player = session.view().player(player_menu);
	ImVec2 size(POPUP_BUTTONS_WIDTH * scale, 0.0F);
	if (player == NULL || session.host_rules() == NULL) {
		ImGui::CloseCurrentPopup();
	} else if (player->bot) {
		ImGui::TextUnformatted(player->name.c_str());
		for (legacy_u8 level = 0; level < NET_STUNTS_LEVEL_COUNT; ++level) {
			ImGui::PushStyleColor(ImGuiCol_Button,
								  level == player->level ? SCREEN_CHOSEN : SCREEN_BUTTON);
			bool pressed = ImGui::Button(SCREEN_LEVELS[level], size);
			ImGui::PopStyleColor();
			if (pressed) {
				session.host_rules()->set_bot_level(player_menu, level);
				ImGui::CloseCurrentPopup();
				break;
			}
		}
	} else {
		std::string number = screen_number(player_menu + 1U);
		ImGui::TextUnformatted(player->name.c_str());
		bool kick = ImGui::Button("Kick for 5 minutes", size);
		bool ban = ImGui::Button("Ban forever", size);
		if (kick || ban) {
			net_client_say((kick ? "/KICK " : "/BAN ") + number);
			ImGui::CloseCurrentPopup();
		}
	}
	ImGui::EndPopup();
}

void draw_players(NetClient *room_client, legacy_f32 scale)
{
	const NetClient &client = *room_client;
	const NetSession &session = client.session;
	const NetRoom &room = session.view();
	bool hosting = session.state() == NET_SESSION_HOSTING;
	bool open_menu = false;
	if (!ImGui::BeginTable("players", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
		return;
	}
	ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthStretch, COLUMN_NAME);
	ImGui::TableSetupColumn("Car", ImGuiTableColumnFlags_WidthStretch, COLUMN_CAR);
	ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, COLUMN_STATE);
	ImGui::TableSetupColumn("Ping", ImGuiTableColumnFlags_WidthStretch, COLUMN_PING);
	ImGui::TableSetupColumn("Pts", ImGuiTableColumnFlags_WidthStretch, COLUMN_POINTS);
	/* There is nothing to choose in it with a controller. */
	ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
	ImGui::TableHeadersRow();
	ImGui::PopItemFlag();
	std::vector<NetPlayer> players = listed_players(room);
	for (size_t index = 0; index < players.size(); ++index) {
		const NetPlayer &player = players[index];
		std::string car = car_name(client, player.car.id);
		std::string state = player_state(room, player, session.race().frame_rate);
		std::string points = screen_number(player.points);
		std::string ping = ping_text(player);
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		draw_paint(client, player.car);
		if (player.slot == session.local_slot()) {
			ImGui::TextColored(SCREEN_HIGHLIGHT, "%s", player.name.c_str());
		} else if (hosting) {
			std::string label = player.name + "###" + screen_number(player.slot);
			if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_SpanAllColumns)) {
				player_menu = player.slot;
				open_menu = true;
			}
		} else {
			ImGui::TextUnformatted(player.name.c_str());
		}
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(car.c_str());
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(state.c_str());
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(ping.c_str());
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(points.c_str());
	}
	ImGui::EndTable();
	if (hosting) {
		ImGui::PushTextWrapPos(0.0F);
		ImGui::TextColored(SCREEN_DIM, "%s", HOST_HELP);
		ImGui::PopTextWrapPos();
	}
	if (open_menu) {
		ImGui::OpenPopup(PLAYER_POPUP);
	}
	draw_player_menu(room_client, scale);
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

bool controller_shortcut(ImGuiKey button)
{
	return !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) && ImGui::IsKeyPressed(button, false);
}

/* The host chose the track, and the players only say that they are ready. */
void draw_ready(NetSession *session, legacy_f32 scale)
{
	const NetRoom &room = session->view();
	const NetPlayer *self = room.player(session->local_slot());
	ImGui::TextColored(SCREEN_DIM, "Next track");
	ImGui::PushFont(NULL, SCREEN_TITLE_SIZE);
	ImGui::TextWrapped("%s", room.proposals[room.winner].c_str());
	ImGui::PopFont();
	if (self == NULL) {
		return;
	}
	bool ready = self->vote != NET_VOTE_NONE;
	ImGui::PushStyleColor(ImGuiCol_Button, ready ? SCREEN_CHOSEN : SCREEN_BUTTON);
	bool pressed = ImGui::Button(ready ? "Ready!###ready" : "Ready (R)###ready",
								 ImVec2(-1.0F, VOTE_HEIGHT * scale));
	ImGui::PopStyleColor();
	if (pressed || screen_shortcut(ImGuiKey_R) || controller_shortcut(ImGuiKey_GamepadStart)) {
		session->vote(0);
	}
}

/* All the tracks of the host, to choose the next one. */
void draw_track_list(NetSession *session)
{
	NetRoomHost *rules = session->host_rules();
	const NetRoom &room = session->view();
	if (rules == NULL || room.game.host_picks == 0) {
		return;
	}
	std::string next = room.track_picked() ? room.proposals[room.winner] : std::string();
	std::string chosen;
	ImGui::SeparatorText("Choose the next track");
	ImGui::BeginChild("track list", ImVec2(0.0F, 0.0F), ImGuiChildFlags_NavFlattened);
	const std::vector<NetFileKey> &tracks = rules->track_list();
	for (size_t index = 0; index < tracks.size(); ++index) {
		std::string title = net_track_title(tracks[index]);
		ImGui::PushID(static_cast<legacy_int>(index));
		if (ImGui::Selectable(title.c_str(), title == next)) {
			chosen = tracks[index].name;
		}
		ImGui::PopID();
	}
	ImGui::EndChild();
	if (!chosen.empty()) {
		rules->pick_track(chosen);
	}
}

void draw_votes(NetSession *session, legacy_f32 scale)
{
	const NetRoom &room = session->view();
	if (room.track_picked()) {
		draw_ready(session, scale);
		return;
	}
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
	legacy_f32 height = room.mode_open() ? SHORT_VOTE_HEIGHT : VOTE_HEIGHT;
	for (size_t index = 0; index < options; ++index) {
		legacy_u8 vote =
			index < room.proposals.size() ? static_cast<legacy_u8>(index) : NET_VOTE_RANDOM;
		std::string label =
			screen_number(static_cast<legacy_u32>(index + 1U)) + "   " + vote_text(room, vote) +
			"##vote";
		ImGui::BeginDisabled(!voting && lit != vote);
		ImGui::PushStyleColor(ImGuiCol_Button, lit == vote ? SCREEN_CHOSEN : SCREEN_BUTTON);
		bool pressed = ImGui::Button(label.c_str(), ImVec2(-1.0F, height * scale));
		ImGui::PopStyleColor();
		ImGui::EndDisabled();
		ImGuiKey key = static_cast<ImGuiKey>(ImGuiKey_1 + static_cast<legacy_int>(index));
		if (voting && (pressed || screen_shortcut(key))) {
			session->vote(vote);
		}
	}
	if (drawing && room.winner == lit && room.winner_slot != NET_NO_SLOT &&
		 SDL_GetTicks() - draw_started >= ROULETTE_MS) {
		std::string winner = "Drawn: the vote of " + player_name(room, room.winner_slot);
		ImGui::TextWrapped("%s", winner.c_str());
	}
}

/* Each player can choose a mode, and sees how many want each one. */
void draw_mode_votes(NetSession *session, legacy_f32 scale)
{
	const NetRoom &room = session->view();
	const NetPlayer *self = room.player(session->local_slot());
	if (!room.mode_open()) {
		return;
	}
	ImGui::SeparatorText("Vote for the mode");
	legacy_f32 gap = ImGui::GetStyle().ItemSpacing.x;
	ImVec2 size((ImGui::GetContentRegionAvail().x - gap) / 2.0F, MODE_HEIGHT * scale);
	ImGui::BeginDisabled(self == NULL);
	for (legacy_u8 mode = 0; mode < NET_STUNTS_MODE_COUNT; ++mode) {
		legacy_u32 votes = 0;
		for (size_t index = 0; index < room.players.size(); ++index) {
			votes += room.players[index].mode_vote == mode ? 1U : 0U;
		}
		std::string label = SHORT_MODE_NAMES[mode];
		label += votes != 0 ? " +" + screen_number(votes) : "";
		label += "###mode" + screen_number(mode);
		bool chosen = self != NULL && self->mode_vote == mode;
		if (mode % 2U != 0) {
			ImGui::SameLine();
		}
		ImGui::PushStyleColor(ImGuiCol_Button, chosen ? SCREEN_CHOSEN : SCREEN_BUTTON);
		if (ImGui::Button(label.c_str(), size)) {
			session->vote_mode(mode);
		}
		ImGui::SetItemTooltip("%s", NET_MODE_NAMES[mode]);
		ImGui::PopStyleColor();
	}
	ImGui::EndDisabled();
}

/* After a race: more than half of the people can repeat it. */
void draw_rematch(NetSession *session, legacy_f32 scale)
{
	const NetRoom &room = session->view();
	const NetPlayer *self = room.player(session->local_slot());
	if (!room.rematch_open() || self == NULL) {
		return;
	}
	legacy_u32 people = 0;
	legacy_u32 wanted = 0;
	for (size_t index = 0; index < room.players.size(); ++index) {
		people += room.players[index].bot ? 0U : 1U;
		wanted += room.players[index].rematch ? 1U : 0U;
	}
	std::string label = "Rematch (R)  " + screen_number(wanted) + "/" + screen_number(people) +
						"###rematch";
	ImGui::PushStyleColor(ImGuiCol_Button, self->rematch ? SCREEN_CHOSEN : SCREEN_BUTTON);
	bool pressed = ImGui::Button(label.c_str(), ImVec2(-1.0F, VOTE_HEIGHT * scale));
	ImGui::PopStyleColor();
	if (pressed || screen_shortcut(ImGuiKey_R) || controller_shortcut(ImGuiKey_GamepadStart)) {
		session->ask_rematch(!self->rematch);
	}
}

/* The three winners of a cup, on their steps. */
void draw_podium(const NetRoom &room)
{
	std::vector<NetPlayer> players = net_points_ranking(room);
	ImVec2 origin = ImGui::GetCursorScreenPos();
	ImVec2 space = ImGui::GetContentRegionAvail();
	ImDrawList *list = ImGui::GetWindowDrawList();
	legacy_f32 width = space.x / static_cast<legacy_f32>(NET_STUNTS_WINNERS);
	legacy_f32 line = ImGui::GetTextLineHeightWithSpacing();
	for (size_t column = 0; column < NET_STUNTS_WINNERS; ++column) {
		size_t place = PODIUM_ORDER[column];
		if (place >= players.size()) {
			continue;
		}
		legacy_f32 left = origin.x + width * static_cast<legacy_f32>(column);
		legacy_f32 top = origin.y + space.y * (1.0F - PODIUM_STEPS[place]);
		list->AddRectFilled(ImVec2(left + 2.0F, top),
							ImVec2(left + width - 2.0F, origin.y + space.y),
							ImGui::GetColorU32(place == 0 ? SCREEN_CHOSEN : SCREEN_BUTTON));
		std::string name = players[place].name;
		std::string points = screen_number(players[place].points) + " pts";
		std::string position = screen_number(static_cast<legacy_u32>(place + 1U));
		const std::string *const texts[] = {&name, &points, &position};
		const legacy_f32 heights[] = {top - line * 2.0F, top - line, top + line * 0.5F};
		for (size_t index = 0; index < sizeof(texts) / sizeof(texts[0]); ++index) {
			const legacy_char *text = texts[index]->c_str();
			legacy_f32 margin = (width - ImGui::CalcTextSize(text).x) / 2.0F;
			list->AddText(ImVec2(left + (margin > 0.0F ? margin : 0.0F), heights[index]),
						  ImGui::GetColorU32(ImGuiCol_Text), text);
		}
	}
}

/* The host can change the game of its room before each race. */
void draw_game_popup(NetSession *session, legacy_f32 scale)
{
	ImGui::SetNextWindowSize(ImVec2(POPUP_WIDTH * scale, 0.0F));
	if (!ImGui::BeginPopup(GAME_POPUP)) {
		return;
	}
	if (screen_draw_game(&screen_settings().game)) {
		session->set_game(screen_settings().game);
		net_settings_save(screen_settings());
	}
	if (ImGui::Button("Done", ImVec2(-1.0F, 0.0F))) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void draw_download(const NetSession &session)
{
	legacy_u32 received;
	legacy_u32 total;
	session.download_progress(&received, &total);
	if (received < total) {
		ImGui::TextUnformatted("Receiving files");
		ImGui::ProgressBar(static_cast<legacy_f32>(received) / static_cast<legacy_f32>(total));
	}
}

NET_LOBBY_ACTION draw_buttons(NetSession *session, legacy_f32 scale)
{
	NET_LOBBY_ACTION action = NET_LOBBY_STAY;
	ImVec2 size(0.0F, SCREEN_BUTTON_HEIGHT * scale);
	bool has_car = session->local_slot() != NET_NO_SLOT;
	ImGui::BeginDisabled(!has_car || !net_stunts_can_choose_car());
	if (ImGui::Button("Change car (C)", size) || screen_shortcut(ImGuiKey_C) ||
		controller_shortcut(ImGuiKey_GamepadFaceUp)) {
		action = has_car && net_stunts_can_choose_car() ? NET_LOBBY_CHOOSE_CAR : NET_LOBBY_STAY;
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	legacy_u8 phase = session->view().phase;
	if (session->state() == NET_SESSION_HOSTING) {
		ImGui::BeginDisabled(phase != NET_PHASE_WAITING && phase != NET_PHASE_VOTING);
		if (ImGui::Button("Game...", size)) {
			/* A command can have changed it. */
			screen_settings().game = session->view().game;
			ImGui::OpenPopup(GAME_POPUP);
		}
		ImGui::EndDisabled();
		draw_game_popup(session, scale);
		ImGui::SameLine();
	}
	if (session->can_watch()) {
		if (ImGui::Button("Watch the race (W)", size) || screen_shortcut(ImGuiKey_W)) {
			session->watch_race();
		}
		ImGui::SameLine();
	}
	const legacy_char *leave = session->options().dedicated ? "Close the server" : "Leave the room";
	if (ImGui::Button(leave, size)) {
		action = NET_LOBBY_LEAVE;
	}
	if (screen_uses_controller()) {
		ImGui::SameLine();
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(SCREEN_DIM, "%s", CONTROLLER_HELP);
	}
	return action;
}

/* What happened in the room and what the players write. */
void draw_chat(const NetClient &client, legacy_f32 height)
{
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(SCREEN_MARGIN / 2.0F, 4.0F));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 2.0F));
	ImGui::BeginChild("chat", ImVec2(0.0F, height), PANEL_FLAGS);
	ImGui::PushTextWrapPos(0.0F);
	for (size_t index = 0; index < client.messages.size(); ++index) {
		ImGui::TextUnformatted(client.messages[index].c_str());
	}
	ImGui::PopTextWrapPos();
	if (shown_message != client.message_count) {
		shown_message = client.message_count;
		ImGui::SetScrollHereY(1.0F);
	}
	ImGui::EndChild();
	ImGui::PopStyleVar(2);
	if (chat_focus) {
		ImGui::SetKeyboardFocusHere();
		chat_focus = false;
	}
	ImGui::SetNextItemWidth(-1.0F);
	const legacy_char *hint =
		screen_uses_controller() ? "Write to the room" : "Write to the room (Y)";
	if (screen_draw_text("say", hint, &chat_text, NET_MAX_CHAT_LENGTH,
						 ImGuiInputTextFlags_EnterReturnsTrue)) {
		net_client_say(chat_text);
		chat_text.clear();
		/* To write the next one. */
		chat_focus = !screen_uses_controller();
	}
}

NET_LOBBY_ACTION draw_room(NetClient *client, legacy_f32 scale)
{
	NetSession &session = client->session;
	ImGui::PushFont(NULL, SCREEN_TITLE_SIZE);
	ImGui::TextUnformatted(session.room().empty() ? "NetStunts" : session.room().c_str());
	std::string text = headline(session);
	legacy_u32 seconds = session.seconds_left();
	if (seconds != 0) {
		text += "  -  " + countdown(seconds);
	}
	ImGui::TextColored(SCREEN_HIGHLIGHT, "%s", text.c_str());
	ImGui::PopFont();
	if (!session.players().empty()) {
		ImGui::TextUnformatted(game_text(session.view()).c_str());
	}

	/* Leave space below for the messages, the line to write and the buttons. */
	legacy_f32 spacing = ImGui::GetStyle().ItemSpacing.y;
	legacy_f32 chat = ImGui::GetTextLineHeight() * CHAT_LINES + SCREEN_MARGIN * scale;
	legacy_f32 bottom = chat + ImGui::GetFrameHeight() + SCREEN_BUTTON_HEIGHT * scale +
						spacing * 3.0F;
	ImVec2 space = ImGui::GetContentRegionAvail();
	ImGui::BeginChild("players", ImVec2(space.x * PLAYERS_WIDTH, -bottom), PANEL_FLAGS);
	draw_players(client, scale);
	ImGui::EndChild();
	ImGui::SameLine();
	ImGui::BeginChild("tracks", ImVec2(0.0F, -bottom), PANEL_FLAGS);
	if (session.view().phase == NET_PHASE_PODIUM) {
		draw_rematch(&session, scale);
		draw_podium(session.view());
	} else {
		draw_votes(&session, scale);
		draw_rematch(&session, scale);
		draw_mode_votes(&session, scale);
		draw_download(session);
		draw_track_list(&session);
	}
	ImGui::EndChild();
	/* The letter that opens the line must not be the first one there. */
	chat_focus = chat_focus || (!ImGui::GetIO().WantTextInput && ImGui::IsKeyReleased(ImGuiKey_Y));
	draw_chat(*client, chat);
	return draw_buttons(&session, scale);
}

} // namespace

enum NET_LOBBY_ACTION net_lobby_frame(void)
{
	NetClient *client = net_client();
	if (client == NULL) {
		return NET_LOBBY_LEAVE;
	}
	if (net_stunts_showing_race()) {
		return NET_LOBBY_RACE;
	}
	legacy_f32 scale = screen_begin();
	NET_LOBBY_ACTION action = draw_room(client, scale);
	screen_end();
	return action;
}
