#ifndef XTREME_SEEDS_H
#define XTREME_SEEDS_H

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#define XTREME_SEED_DIRECTORY "sdmc:/3ds/xtreme-emulator/"
enum { SEED_PATH_SIZE = 96, SEED_ROWS = 5, SEED_ROW_TOP = 30, SEED_ROW_STEP = 27 };

struct XtremeSeed {
	char file[25], title[32];
	time_t modified;
};

struct XtremeSeeds {
	const char* directory;
	struct XtremeSeed* entries;
	size_t count, selected;
	char lastPlayed[25];
	const char* status;
	bool confirmDelete;
};

bool xtremeSeedsOpen(struct XtremeSeeds* list, const char* directory);
void xtremeSeedsClose(struct XtremeSeeds* list);
bool xtremeSeedPath(const struct XtremeSeeds* list, char path[SEED_PATH_SIZE]);
bool xtremeSeedMarkPlayed(const char* directory, const char* path);
bool xtremeSeedDelete(struct XtremeSeeds* list);

enum XtremeSeedAction { SEED_NONE, SEED_REDRAW, SEED_BACK, SEED_PLAY };
#ifdef __3DS__
enum XtremeSeedAction xtremeSeedsInput(struct XtremeSeeds* list, unsigned pressed, unsigned x, unsigned y);
#endif

#endif
