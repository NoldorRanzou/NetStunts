#include "net_screen.h"
#include "net_lobby.h"
#include "net_table.h"
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include <stdio.h>

const legacy_char *const SCREEN_LEVELS[NET_STUNTS_LEVEL_COUNT] = {"Easy", "Medium", "Hard"};

namespace
{

const legacy_char *const MODE_RULES[NET_STUNTS_MODE_COUNT] = {
	"One lap. The first three win, and a crash leaves you out.",
	"The best lap wins. After each crash you start again. The cars are ghosts.",
	"The first three to complete the laps win. After a crash you return to the track.",
	"Four races of laps. Each one gives points, and the most points win."};
/* In the order of host_picks. */
const legacy_char *const TRACK_CHOICES[] = {"The players vote", "The host chooses"};

/* Sizes are for this window height and grow with the window. */
const legacy_f32 DESIGN_HEIGHT = 600.0F;
const legacy_f32 FIELD_WIDTH = 0.55F;
const ImVec4 BACKGROUND(0.05F, 0.07F, 0.12F, 1.0F);
const ImVec4 PANEL(0.09F, 0.12F, 0.20F, 1.0F);
const ImVec4 BUTTON_HOVERED(0.22F, 0.34F, 0.60F, 1.0F);

const legacy_char KEYBOARD_POPUP[] = "Keyboard";
/* Everything that the texts of the room admit and somebody would write. */
const legacy_char *const KEYBOARD_ROWS[] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm.:_",
											"!?,'/@&()+"};
const legacy_f32 KEY_SIZE = 38.0F;
const legacy_f32 WIDE_KEY_SIZE = 90.0F;

SDL_Renderer *renderer;
SDL_Window *window;
bool controller_used;
bool capitals;
NetSettings settings;

void apply_style(legacy_f32 scale)
{
	/* Scaling an already scaled style would accumulate rounding. */
	ImGuiStyle &style = ImGui::GetStyle();
	style = ImGuiStyle();
	ImGui::StyleColorsDark(&style);
	style.FontSizeBase = SCREEN_FONT_SIZE;
	style.FontScaleMain = scale;
	style.FrameRounding = 6.0F;
	style.ChildRounding = 8.0F;
	style.WindowPadding = ImVec2(SCREEN_MARGIN, SCREEN_MARGIN);
	style.FramePadding = ImVec2(14.0F, 6.0F);
	style.CellPadding = ImVec2(8.0F, 4.0F);
	style.ItemSpacing = ImVec2(12.0F, 10.0F);
	style.Colors[ImGuiCol_WindowBg] = BACKGROUND;
	style.Colors[ImGuiCol_ChildBg] = PANEL;
	style.Colors[ImGuiCol_PopupBg] = BACKGROUND;
	style.Colors[ImGuiCol_Button] = SCREEN_BUTTON;
	style.Colors[ImGuiCol_ButtonHovered] = BUTTON_HOVERED;
	style.Colors[ImGuiCol_ButtonActive] = SCREEN_CHOSEN;
	style.ScaleAllSizes(scale);
}

/* Returns true if something changed. */
bool draw_number(const legacy_char *label, legacy_u8 *value, legacy_int least, legacy_u32 most)
{
	legacy_int shown = *value;
	bool changed = ImGui::SliderInt(label, &shown, least, static_cast<legacy_int>(most), "%d",
									ImGuiSliderFlags_AlwaysClamp);
	*value = static_cast<legacy_u8>(shown);
	return changed;
}

void toggle_capitals()
{
	capitals = !capitals;
}

/* Returns true when the text is ready. */
bool draw_keyboard(std::string *value, size_t limit, bool hidden)
{
	legacy_f32 scale = ImGui::GetStyle().FontScaleMain;
	ImVec2 key_size(KEY_SIZE * scale, KEY_SIZE * scale);
	ImVec2 wide_size(WIDE_KEY_SIZE * scale, KEY_SIZE * scale);
	std::string shown = hidden ? std::string(value->size(), '*') : *value;
	shown += '_';
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0F, 0.0F));
	ImGui::TextUnformatted(shown.c_str());
	for (size_t row = 0; row < sizeof(KEYBOARD_ROWS) / sizeof(KEYBOARD_ROWS[0]); ++row) {
		for (const legacy_char *key = KEYBOARD_ROWS[row]; *key != 0; ++key) {
			bool letter = *key >= 'a' && *key <= 'z';
			legacy_char symbol =
				capitals && letter ? static_cast<legacy_char>(*key - 'a' + 'A') : *key;
			/* The name stays, so the focus does too when the capitals change. */
			const legacy_char label[] = {symbol, '#', '#', '#', *key, 0};
			if (key != KEYBOARD_ROWS[row]) {
				ImGui::SameLine();
			}
			if (ImGui::Button(label, key_size) && value->size() < limit) {
				*value += symbol;
			}
		}
	}
	if (ImGui::Button("ABC", wide_size)) {
		toggle_capitals();
	}
	ImGui::SameLine();
	if (ImGui::Button("Space", wide_size) && value->size() < limit) {
		*value += ' ';
	}
	ImGui::SameLine();
	bool erase = ImGui::Button("Erase (X)", wide_size);
	if ((erase || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft)) && !value->empty()) {
		value->erase(value->size() - 1U);
	}
	ImGui::SameLine();
	bool done = ImGui::Button("Done", wide_size) ||
				ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false);
	ImGui::PopStyleVar();
	return done;
}

/* The name of each rule of the cars, for a list. */
const legacy_char *cars_name(void *, legacy_int rule)
{
	return net_cars_name(static_cast<legacy_u8>(rule));
}

/* Returns true if something changed. */
bool draw_switch(const legacy_char *label, legacy_u8 *value)
{
	bool on = *value != 0;
	bool changed = ImGui::Checkbox(label, &on);
	*value = on ? 1U : 0U;
	return changed;
}

/* How many bots, and how well they drive. */
bool draw_bots(NET_STUNTS_GAME *game)
{
	legacy_f32 width = ImGui::GetContentRegionAvail().x * FIELD_WIDTH;
	legacy_f32 gap = ImGui::GetStyle().ItemSpacing.x;
	ImGui::PushItemWidth((width - gap) / 2.0F);
	bool changed = draw_number("##bots", &game->bots, 0, NET_STUNTS_MAX_BOTS);
	ImGui::SameLine();
	legacy_int level = game->bot_level;
	if (ImGui::Combo("Bots", &level, SCREEN_LEVELS, NET_STUNTS_LEVEL_COUNT)) {
		game->bot_level = static_cast<legacy_u8>(level);
		changed = true;
	}
	ImGui::PopItemWidth();
	return changed;
}

} // namespace

NetSettings &screen_settings()
{
	return settings;
}

std::string screen_number(legacy_u32 value)
{
	legacy_char text[16];
	snprintf(text, sizeof(text), "%" LEGACY_PRIu32, value);
	return text;
}

bool screen_has_laps(legacy_u8 mode)
{
	return mode == NET_STUNTS_LAPS || mode == NET_STUNTS_CUP;
}

bool screen_shortcut(ImGuiKey key)
{
	return !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(key, false);
}

bool screen_draw_game(NET_STUNTS_GAME *game, legacy_u8 *max_players)
{
	bool changed = false;
	ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * FIELD_WIDTH);
	legacy_int mode = game->mode;
	if (ImGui::Combo("Game mode", &mode, NET_MODE_NAMES, NET_STUNTS_MODE_COUNT)) {
		game->mode = static_cast<legacy_u8>(mode);
		changed = true;
	}
	if (screen_has_laps(game->mode)) {
		changed = draw_number("Laps", &game->laps, 1, NET_STUNTS_MAX_LAPS) || changed;
	}
	if (game->mode == NET_STUNTS_TIME_TRIAL) {
		changed = draw_number("Minutes", &game->minutes, 1, NET_STUNTS_MAX_MINUTES) || changed;
	} else {
		changed = draw_switch("The cars push each other", &game->collisions) || changed;
	}
	legacy_int picks = game->host_picks;
	if (ImGui::Combo("Tracks", &picks, TRACK_CHOICES,
					 static_cast<legacy_int>(sizeof(TRACK_CHOICES) / sizeof(TRACK_CHOICES[0])))) {
		game->host_picks = static_cast<legacy_u8>(picks);
		changed = true;
	}
	legacy_int cars = game->cars;
	if (ImGui::Combo("Cars", &cars, cars_name, NULL, NET_CARS_RULE_COUNT)) {
		game->cars = static_cast<legacy_u8>(cars);
		changed = true;
	}
	if (max_players != NULL) {
		changed = draw_number("Maximum players", max_players, NET_STUNTS_MIN_PLAYERS,
							  NET_MAX_PLAYERS) ||
				  changed;
	}
	ImGui::PopItemWidth();
	changed = draw_bots(game) || changed;
	changed = draw_switch("The players vote for the game mode", &game->mode_vote) || changed;
	ImGui::PushTextWrapPos(0.0F);
	ImGui::TextColored(SCREEN_DIM, "%s", MODE_RULES[game->mode]);
	ImGui::PopTextWrapPos();
	return changed;
}

void screen_draw_field(const legacy_char *label, std::string *value, size_t limit,
					   ImGuiInputTextFlags flags)
{
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label);
	legacy_f32 width = ImGui::GetContentRegionAvail().x * FIELD_WIDTH;
	ImGui::SameLine(ImGui::GetWindowWidth() - width - ImGui::GetStyle().WindowPadding.x);
	ImGui::SetNextItemWidth(width);
	screen_draw_text(label, "", value, limit, flags);
}

bool screen_uses_controller()
{
	return controller_used;
}

bool screen_draw_text(const legacy_char *id, const legacy_char *hint, std::string *value,
					  size_t limit, ImGuiInputTextFlags flags)
{
	bool ready = false;
	bool hidden = (flags & ImGuiInputTextFlags_Password) != 0;
	ImGui::PushID(id);
	if (controller_used) {
		std::string shown = hidden ? std::string(value->size(), '*') : *value;
		shown = (shown.empty() ? hint : shown) + "###text";
		if (ImGui::Button(shown.c_str(), ImVec2(ImGui::CalcItemWidth(), 0.0F))) {
			ImGui::OpenPopup(KEYBOARD_POPUP);
		}
	} else {
		legacy_char text[NET_SETTINGS_TEXT_SIZE];
		snprintf(text, sizeof(text), "%s", value->c_str());
		bool changed = ImGui::InputTextWithHint("##text", hint, text, limit + 1U, flags);
		ready = changed && (flags & ImGuiInputTextFlags_EnterReturnsTrue) != 0;
		/* With that option, the text only changes after Enter. */
		if (changed || ImGui::IsItemActive() || ImGui::IsItemDeactivated()) {
			*value = text;
		}
	}
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always,
							ImVec2(0.5F, 0.5F));
	if (ImGui::BeginPopup(KEYBOARD_POPUP)) {
		ready = draw_keyboard(value, limit, hidden);
		if (ready) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	ImGui::PopID();
	return ready;
}

bool screen_draw_button(const legacy_char *label, legacy_f32 scale)
{
	return ImGui::Button(label, ImVec2(-1.0F, SCREEN_BUTTON_HEIGHT * scale));
}

legacy_f32 screen_new_frame()
{
	legacy_int width;
	legacy_int height;
	SDL_GetWindowSize(window, &width, &height);
	legacy_f32 scale = static_cast<legacy_f32>(height) / DESIGN_HEIGHT;
	apply_style(scale);
	ImGui_ImplSDLRenderer3_NewFrame();
	ImGui_ImplSDL3_NewFrame();
	ImGui::NewFrame();
	return scale;
}

legacy_f32 screen_begin()
{
	legacy_f32 scale = screen_new_frame();
	const ImGuiViewport *viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(viewport->Pos);
	ImGui::SetNextWindowSize(viewport->Size);
	ImGui::Begin("screen", NULL,
				 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
					 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
	return scale;
}

void screen_draw_over()
{
	ImGui::Render();
	const ImVec2 &pixels = ImGui::GetIO().DisplayFramebufferScale;
	SDL_SetRenderScale(renderer, pixels.x, pixels.y);
	ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
}

void screen_end()
{
	ImGui::End();
	SDL_RenderClear(renderer);
	screen_draw_over();
	SDL_RenderPresent(renderer);
}

void net_lobby_open(SDL_Window *game_window, SDL_Renderer *game_renderer)
{
	window = game_window;
	renderer = game_renderer;
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO &io = ImGui::GetIO();
	io.IniFilename = NULL;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
	/* The vector font stays sharp at every window size. */
	io.Fonts->AddFontDefaultVector();
	settings = net_settings_load();
	ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
	ImGui_ImplSDLRenderer3_Init(renderer);
}

legacy_u8 net_lobby_event(const SDL_Event *event)
{
	if (table_choose_event(event)) {
		return 1;
	}
	SDL_Event own_event = *event;
	if ((event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_KEY_UP) &&
		event->key.windowID == 0) {
		/* Keys sent to the window by other programs come without its number,
		 * and the game has only this one. */
		own_event.key.windowID = SDL_GetWindowID(window);
	}
	ImGui_ImplSDL3_ProcessEvent(&own_event);
	switch (event->type) {
		case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
			controller_used = true;
			return 1;
		case SDL_EVENT_KEY_DOWN:
			controller_used = false;
			/* Alt and Enter change to full screen, here as everywhere. */
			return (event->key.mod & SDL_KMOD_ALT) == 0;
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
			controller_used = false;
			return 1;
		case SDL_EVENT_MOUSE_MOTION:
		case SDL_EVENT_MOUSE_WHEEL:
		case SDL_EVENT_TEXT_INPUT:
			return 1;
		default:
			/* The game still has to know what was released or closed. */
			return 0;
	}
}

void net_lobby_close(void)
{
	menu_close();
	SDL_SetRenderScale(renderer, 1.0F, 1.0F);
	ImGui_ImplSDLRenderer3_Shutdown();
	ImGui_ImplSDL3_Shutdown();
	ImGui::DestroyContext();
	renderer = NULL;
	window = NULL;
}
