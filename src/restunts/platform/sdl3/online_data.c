#include "online.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

/* The game directory of a package, next to the program. */
#define ONLINE_DATA_NAME "stunts"
#define ONLINE_DATA_TEXT_SIZE 1024

enum ONLINE_DATA_BUTTON {
	ONLINE_DATA_CLOSE,
	ONLINE_DATA_OPEN,
};

legacy_int online_data_is_here(void)
{
	static const legacy_char *const names[] = {"MISC.PRE", "MISC.RES", "misc.pre", "misc.res"};
	for (size_t index = 0; index < SDL_arraysize(names); index++) {
		if (SDL_GetPathInfo(names[index], NULL)) {
			return 1;
		}
	}
	return 0;
}

const legacy_char *online_data_directory(void)
{
	static legacy_char *directory;
	const legacy_char *base = SDL_GetBasePath();
	if (directory == NULL && base != NULL &&
		SDL_asprintf(&directory, "%s" ONLINE_DATA_NAME, base) < 0) {
		directory = NULL;
	}
	return directory != NULL ? directory : ONLINE_DATA_NAME;
}

void online_data_explain(void)
{
	const legacy_char *directory = online_data_directory();
	legacy_char text[ONLINE_DATA_TEXT_SIZE];
	SDL_snprintf(text, sizeof(text),
				 "NetStunts needs the files of the original Stunts, version 1.1, which it does "
				 "not include.\n\nCopy all the files of your Stunts to this folder, and open "
				 "NetStunts again:\n\n%s",
				 directory);
	fprintf(stderr, "%s\n", text);
#ifndef RESTUNTS_SERVER
	const SDL_MessageBoxButtonData buttons[] = {
		{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, ONLINE_DATA_CLOSE, "Close"},
		{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, ONLINE_DATA_OPEN, "Open that folder"},
	};
	const SDL_MessageBoxData box = {
		SDL_MESSAGEBOX_INFORMATION, NULL, "NetStunts", text, SDL_arraysize(buttons), buttons, NULL};
	legacy_int button = ONLINE_DATA_CLOSE;
	legacy_char *url = NULL;
	if (SDL_ShowMessageBox(&box, &button) && button == ONLINE_DATA_OPEN &&
		SDL_CreateDirectory(directory) &&
		SDL_asprintf(&url, "file://%s%s", directory[0] == '/' ? "" : "/", directory) >= 0) {
		SDL_OpenURL(url);
		SDL_free(url);
	}
#endif
}
