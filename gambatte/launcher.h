#ifndef XTREME_GAMBATTE_LAUNCHER_H
#define XTREME_GAMBATTE_LAUNCHER_H

#include <stdbool.h>
#include "xtreme-seeds.h"

#define XTREME_PATH XTREME_SEED_DIRECTORY
#define VANILLA_ROM XTREME_PATH "vanilla.gbc"
#define RANDOMIZER_ROM XTREME_PATH "randomizer.gbc"

typedef const char* (*LaunchGame)(const char* path, bool randomizer, bool automated);
void launcherRun(LaunchGame play, bool automatedGeneration);

#endif
