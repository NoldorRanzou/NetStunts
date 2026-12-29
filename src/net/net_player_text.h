#ifndef STUNTS_NET_PLAYER_TEXT_H
#define STUNTS_NET_PLAYER_TEXT_H

#include "net_client.h"
#include <string>

/* What the screen of the room and the table of the race say in the same way. */

/* The full name of a car. */
std::string car_name(const NetClient &client, const std::string &id);
/* The mode and its rules. */
std::string game_text(const NetRoom &room);
/* The ping, or the level of a bot. */
std::string ping_text(const NetPlayer &player);
/* A square with the paint of the car. The next text goes at its right. */
void draw_paint(const NetClient &client, const NetCarChoice &car);

#endif
