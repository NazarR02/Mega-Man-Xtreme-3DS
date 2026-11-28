#ifndef XTREME_RANDOMIZER_H
#define XTREME_RANDOMIZER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { RANDOMIZER_PALETTES = 9, RANDOMIZER_COLORS = 4 };
enum { RANDOMIZER_GEAR_NONE, RANDOMIZER_GEAR_NORMAL, RANDOMIZER_GEAR_GENEROUS,
	RANDOMIZER_GEAR_CUSTOM, RANDOMIZER_GEAR_COUNT };
struct XtremeRandomizer {
	unsigned options;
	unsigned gear;
	uint16_t customGear;
	uint16_t colors[RANDOMIZER_PALETTES][RANDOMIZER_COLORS];
};
struct XtremeGeneratedRom {
	uint8_t* data;
	char* seed;
};

bool xtremeReadPalettes(const char* rom, struct XtremeRandomizer* settings);
uint8_t* xtremeReadRandomizerRom(const char* path);
bool xtremeGenerateRandomizer(uint8_t* rom, const struct XtremeRandomizer* settings,
	uint64_t entropy, struct XtremeGeneratedRom* generated, char* error, size_t errorSize);
bool xtremeWriteRandomizer(const struct XtremeGeneratedRom* generated, uint64_t entropy,
	char* path, size_t pathSize);

#endif
