#include "net_player_text.h"
#include "net_room.h"
#include "net_screen.h"

std::string car_name(const NetClient &client, const std::string &id)
{
	std::map<std::string, std::string>::const_iterator found = client.car_names.find(id);
	return found != client.car_names.end() ? found->second : id;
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

std::string ping_text(const NetPlayer &player)
{
	if (player.bot) {
		return SCREEN_LEVELS[player.level];
	}
	return player.ping == 0 ? "Host" : screen_number(player.ping) + " ms";
}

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
