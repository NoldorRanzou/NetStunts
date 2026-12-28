#ifndef RESTUNTS_MENU_ONLINE_SIGN_H
#define RESTUNTS_MENU_ONLINE_SIGN_H

#include "../game_input.h"

/* The road sign of the online mode, which the original artwork does not have.
 * It stands over the sign of the options. */
extern const struct BUTTON_AREA menu_online_button;

/* Draw it on the selected sprite, over the background of the main menu. */
void menu_online_sign_draw(void);

#endif
