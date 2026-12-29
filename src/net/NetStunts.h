#ifndef STUNTS_NET_STUNTS_H
#define STUNTS_NET_STUNTS_H

#include "../restunts/c/legacy.h"
#include "net_game.h"
#include "net_pose.h"
#include "net_replay.h"

/* The only door between the C game and the C++ online module. Call all of it
 * from the main thread. */

#ifdef __cplusplus
extern "C" {
#endif

#define NET_STUNTS_NAME_SIZE 40U
#define NET_STUNTS_PATH_SIZE 260U
#define NET_STUNTS_CAR_ID_SIZE 5U
#define NET_STUNTS_PLAYER_NAME_SIZE 25U
/* A spectator sees all the cars. */
#define NET_STUNTS_MAX_RIVALS 8U
#define NET_STUNTS_MAX_CARS 8U
#define NET_STUNTS_NOTICE_SIZE 120U
/* A line of the chat, with its end mark. */
#define NET_STUNTS_CHAT_SIZE 81U

/* What the game needs to start a race of the room. */
struct NET_STUNTS_RACE {
	legacy_u16 id;
	legacy_u16 rules;
	legacy_u8 frame_rate;
	legacy_u8 material;
	legacy_u8 transmission;
	/* Place at the start, from 0 to 7. */
	legacy_u8 grid_place;
	/* Nonzero for a player who only watches this race. */
	legacy_u8 watching;
	struct NET_STUNTS_GAME game;
	legacy_char car_id[NET_STUNTS_CAR_ID_SIZE];
	/* File name with extension, and where to open it. */
	legacy_char track_name[NET_STUNTS_NAME_SIZE];
	legacy_char track_path[NET_STUNTS_PATH_SIZE];
};

/* Another player of the race being driven. */
struct NET_STUNTS_RIVAL {
	/* Place in the room, and place at the start, from 0 to 7. */
	legacy_u8 slot;
	legacy_u8 grid_place;
	legacy_u8 material;
	legacy_u8 transmission;
	/* Nonzero if this computer drives it. */
	legacy_u8 bot;
	/* How well it drives: a value of NET_STUNTS_LEVEL. */
	legacy_u8 level;
	legacy_char car_id[NET_STUNTS_CAR_ID_SIZE];
	legacy_char name[NET_STUNTS_PLAYER_NAME_SIZE];
};

/* The situation of one car of the race. */
struct NET_STUNTS_STANDING {
	legacy_u8 slot;
	/* Nonzero while it goes on driving. */
	legacy_u8 driving;
	/* Nonzero for the player of this computer. */
	legacy_u8 own;
	/* Finish time in simulation frames, the best one in a time trial, or zero. */
	legacy_u32 time;
	legacy_char name[NET_STUNTS_PLAYER_NAME_SIZE];
};

/* What a player can hide of the screen of the race. */
struct NET_STUNTS_VIEW {
	legacy_u8 names;
	legacy_u8 map;
};

/* What the host of a dedicated server asked for in its console. */
enum NET_STUNTS_REQUEST_TYPE {
	NET_STUNTS_REQUEST_SHOW,
	NET_STUNTS_REQUEST_HIDE,
	NET_STUNTS_REQUEST_SOUND_ON,
	NET_STUNTS_REQUEST_SOUND_OFF,
	NET_STUNTS_REQUEST_CAMERA_AUTO,
	NET_STUNTS_REQUEST_CAMERA_PLAYER,
	NET_STUNTS_REQUEST_QUIT,
};
struct NET_STUNTS_REQUEST {
	enum NET_STUNTS_REQUEST_TYPE type;
	/* The player that the camera must follow. */
	legacy_u8 slot;
};

/* Call it before net_stunts_start in the program that is only a server, which
 * opens a room even without options. */
void net_stunts_set_server_program(void);
/* Take the online options out of the arguments and open or join a room if they
 * ask for it. Returns zero after printing the reason when that is impossible. */
legacy_int net_stunts_start(legacy_int *argc, legacy_char **argv);
/* Exchange pending messages without waiting. Safe to call at any moment. */
void net_stunts_update(void);
/* The window title for the current situation, or NULL if it has not changed
 * since the last call or the game is offline. */
const legacy_char *net_stunts_changed_title(void);
/* Say goodbye and close. Does nothing if the game is offline. */
void net_stunts_stop(void);
legacy_int net_stunts_online(void);
/* The program that is only a server calls this before anything else. If it
 * returns nonzero, the program must end with that result: another process, which
 * the updates can replace, already had the room. */
legacy_int net_stunts_supervise(legacy_int *result);
/* Look for a new version, if the player wants them. */
void net_stunts_start_updates(void);
/* Call it in the menus, outside the rooms. Nonzero if the new version is open
 * and this program must end. */
legacy_int net_stunts_install_update(void);
/* The same for a dedicated server, which ends with this result. */
legacy_int net_stunts_update_server(legacy_int *result);
/* The options of the player, which stay for the next time. */
void net_stunts_get_view(struct NET_STUNTS_VIEW *view);
void net_stunts_set_view(const struct NET_STUNTS_VIEW *view);
/* Nonzero if nobody plays on this computer: it only has the room. */
legacy_int net_stunts_dedicated(void);
/* Nonzero if this program must open a window, or play sounds. */
legacy_int net_stunts_wants_video(void);
legacy_int net_stunts_wants_audio(void);
/* Take the next request of the console. Returns zero if there is none. */
legacy_int net_stunts_next_request(struct NET_STUNTS_REQUEST *request);
/* Write to the room. */
void net_stunts_say(const legacy_char *text);
/* A line for the console of a dedicated server. */
void net_stunts_report(const legacy_char *text);

/* Offer a track of this computer. The room proposes the host's tracks. */
void net_stunts_add_track(const legacy_char *name, const legacy_char *path, const legacy_u8 *bytes,
						  legacy_u32 size);
/* All the tracks are there. A dedicated server now reads its options, and a
 * recorded race can start. */
void net_stunts_tracks_ready(void);
/* The full name of a car, for the list of players. */
void net_stunts_add_car_name(const legacy_char *id, const legacy_char *name);
/* The color of its next paint, for the same list. */
void net_stunts_add_car_color(const legacy_char *id, legacy_u8 red, legacy_u8 green,
							  legacy_u8 blue);
/* The rules that the races of this player's room will use. */
void net_stunts_set_race_settings(legacy_u16 rules, legacy_u8 frame_rate);
/* Add the files of a car that does not come with the game, then choose it. */
void net_stunts_add_car_file(const legacy_char *name, const legacy_char *path,
							 const legacy_u8 *bytes, legacy_u32 size);
void net_stunts_choose_car(const legacy_char *id, legacy_u8 material, legacy_u8 transmission);
/* True while the car of this player can still be changed. */
legacy_int net_stunts_can_choose_car(void);

/* True while the screen of the race must be open, to drive or to watch. */
legacy_int net_stunts_showing_race(void);
/* True if this player must be driving now. */
legacy_int net_stunts_racing(void);
/* The track is open and this player waits for the start. */
void net_stunts_wait_on_grid(void);
/* Fill in the milliseconds since the start, negative before it. Returns zero
 * while some players are still opening the track. */
legacy_int net_stunts_race_clock(legacy_s32 *clock);
/* Milliseconds left of the race. */
legacy_u32 net_stunts_race_time_left(void);
/* Tell the others where a car of this computer is: the own one or a bot. */
void net_stunts_send_pose(legacy_u8 slot, const struct NET_STUNTS_POSE *pose);
legacy_u8 net_stunts_own_slot(void);
/* The clock of the positions, in milliseconds. */
legacy_u32 net_stunts_clock(void);
/* Where the car of another player was at that moment, which must be close to
 * now. Returns zero if it is not in the race or has not moved yet. */
legacy_int net_stunts_rival_pose(legacy_u8 slot, legacy_u32 clock, struct NET_STUNTS_POSE *pose);
/* Fill in all the cars of the race from first to last, and return how many. */
legacy_u32 net_stunts_get_standings(struct NET_STUNTS_STANDING standings[NET_STUNTS_MAX_CARS]);
/* How long ago the car of the first slot was where the second one is now, in
 * milliseconds. Returns zero if it has not been there. */
legacy_int net_stunts_gap(legacy_u8 ahead, legacy_u8 behind, legacy_u32 *gap);
/* Take the next thing that happened in the race. Returns zero if there is none. */
legacy_int net_stunts_next_notice(legacy_char notice[NET_STUNTS_NOTICE_SIZE]);
/* Fill in the race to drive. Returns zero if there is none. */
legacy_int net_stunts_get_race(struct NET_STUNTS_RACE *race);
/* Fill in the other players of the race, in slot order, and return how many. */
legacy_u32 net_stunts_get_rivals(struct NET_STUNTS_RIVAL rivals[NET_STUNTS_MAX_RIVALS]);
/* The files that the added car of a slot uses in this race, counted from zero.
 * Returns zero after the last one. Cars of the original game have none. */
legacy_int net_stunts_rival_file(legacy_u8 slot, legacy_u32 index,
								 legacy_char name[NET_STUNTS_NAME_SIZE],
								 legacy_char path[NET_STUNTS_PATH_SIZE]);
/* The own car or a bot ended its race. In a time trial, a car can finish many
 * times. The time counts simulation frames and includes penalties. */
void net_stunts_finish_race(legacy_u8 slot, legacy_int finished, legacy_u32 time);
/* The player closed the screen of the race. */
void net_stunts_leave_race(void);

/* Fill in how a recorded race goes. Returns zero if this is not one. */
legacy_int net_stunts_get_replay(struct NET_STUNTS_REPLAY *replay);
/* Move that many milliseconds, change to a faster or slower speed, and stop or
 * go on. */
void net_stunts_seek_replay(legacy_s32 change);
void net_stunts_change_replay_speed(legacy_s8 direction);
void net_stunts_pause_replay(void);

#ifdef __cplusplus
}
#endif

#endif
