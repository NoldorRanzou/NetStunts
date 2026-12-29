#include "net_cars.h"

namespace
{

struct CarClass {
	const legacy_char *name;
	const legacy_char *word;
};
const CarClass CLASSES[NET_CARS_CLASS_COUNT] = {
	{"Race cars", "RACE"}, {"Sports cars", "SPORT"}, {"Rally and off-road", "RALLY"}};
enum CarClassIndex { CLASS_RACE = 0, CLASS_SPORT = 1, CLASS_RALLY = 2 };

/* The cars that every copy of Stunts has. */
struct CarModel {
	const legacy_char *id;
	const legacy_char *name;
	CarClassIndex type;
};
const CarModel MODELS[NET_CARS_MODEL_COUNT] = {
	{"ANSX", "All: Acura NSX", CLASS_SPORT},
	{"AUDI", "All: Audi Quattro", CLASS_RALLY},
	{"COUN", "All: Lamborghini Countach", CLASS_SPORT},
	{"FGTO", "All: Ferrari GTO", CLASS_SPORT},
	{"JAGU", "All: Jaguar XJR9", CLASS_RACE},
	{"LANC", "All: Lancia Delta", CLASS_RALLY},
	{"LM02", "All: Lamborghini LM-002", CLASS_RALLY},
	{"P962", "All: Porsche 962", CLASS_RACE},
	{"PC04", "All: Porsche Carrera 4", CLASS_SPORT},
	{"PMIN", "All: Porsche March Indy", CLASS_RACE},
	{"VETT", "All: Corvette ZR1", CLASS_SPORT},
};

const legacy_u8 FIRST_MODEL = 1U + NET_CARS_CLASS_COUNT;

} // namespace

const legacy_char *net_cars_name(legacy_u8 rule)
{
	if (rule == NET_CARS_ANY || rule >= NET_CARS_RULE_COUNT) {
		return "Any car";
	}
	return rule < FIRST_MODEL ? CLASSES[rule - 1U].name : MODELS[rule - FIRST_MODEL].name;
}

const legacy_char *net_cars_word(legacy_u8 rule)
{
	if (rule == NET_CARS_ANY || rule >= NET_CARS_RULE_COUNT) {
		return "ANY";
	}
	return rule < FIRST_MODEL ? CLASSES[rule - 1U].word : MODELS[rule - FIRST_MODEL].id;
}

bool net_cars_allow(legacy_u8 rule, const std::string &id)
{
	if (rule == NET_CARS_ANY || rule >= NET_CARS_RULE_COUNT) {
		return true;
	}
	if (rule >= FIRST_MODEL) {
		return id == MODELS[rule - FIRST_MODEL].id;
	}
	for (size_t index = 0; index < NET_CARS_MODEL_COUNT; ++index) {
		if (id == MODELS[index].id) {
			return MODELS[index].type == static_cast<CarClassIndex>(rule - 1U);
		}
	}
	return false;
}

std::string net_cars_instead(legacy_u8 rule, legacy_u8 number)
{
	legacy_u32 left = number;
	while (true) {
		for (size_t index = 0; index < NET_CARS_MODEL_COUNT; ++index) {
			if (net_cars_allow(rule, MODELS[index].id) && left-- == 0) {
				return MODELS[index].id;
			}
		}
	}
}
