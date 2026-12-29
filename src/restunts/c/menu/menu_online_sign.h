#ifndef RESTUNTS_MENU_ONLINE_SIGN_H
#define RESTUNTS_MENU_ONLINE_SIGN_H

#include "../game_input.h"

/* The road sign of the online mode, which the original artwork does not have.
 * It stands over the sign of the options. */
extern const struct BUTTON_AREA menu_online_button;

/* Draw it on the selected sprite, over the background of the main menu. */
void menu_online_sign_draw(void);

enum MENU_OPPONENT_CHOICE { MENU_OPPONENT_BACK, MENU_OPPONENT_CLASSIC, MENU_OPPONENT_BOTS };

/* The sign of the opponents asks for the kind of race. */
enum MENU_OPPONENT_CHOICE menu_online_ask_opponent(void);

#endif
