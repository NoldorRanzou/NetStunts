#ifndef STUNTS_NET_CARS_H
#define STUNTS_NET_CARS_H

#include "../restunts/c/legacy.h"
#include <string>

/* The host can limit the cars of its room: any car, the cars of one class, or only
 * one car for everybody. Added cars belong to no class. */
static const legacy_u8 NET_CARS_ANY = 0U;
static const legacy_u8 NET_CARS_CLASS_COUNT = 3U;
static const legacy_u8 NET_CARS_MODEL_COUNT = 11U;
static const legacy_u8 NET_CARS_RULE_COUNT = 1U + NET_CARS_CLASS_COUNT + NET_CARS_MODEL_COUNT;

/* For the screens. */
const legacy_char *net_cars_name(legacy_u8 rule);
/* For the commands: ANY, the name of a class or the letters of a car. */
const legacy_char *net_cars_word(legacy_u8 rule);
bool net_cars_allow(legacy_u8 rule, const std::string &id);
/* What somebody with another car drives. The number spreads the cars of a class. */
std::string net_cars_instead(legacy_u8 rule, legacy_u8 number);

#endif
