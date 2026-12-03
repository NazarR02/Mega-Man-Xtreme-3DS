#include "xtreme-seeds.h"

#include <dirent.h>
#include <errno.h>
#include <inttypes.h>
#include <mgba-util/crc32.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define LAST_PLAYED "randomizer-last-played.txt"

static bool generatedName(const char* file) {
	return strlen(file) == 24 && !strncmp(file, "mxt-", 4) &&
		strspn(file + 4, "0123456789abcdef") == 16 && !strcmp(file + 20, ".gbc");
}

static bool seedName(const char* file) {
	return generatedName(file) || !strcmp(file, "randomizer.gbc");
}

static bool joinPath(char path[SEED_PATH_SIZE], const char* directory, const char* file) {
	const int length = snprintf(path, SEED_PATH_SIZE, "%s%s", directory, file);
	return length > 0 && length < SEED_PATH_SIZE;
}

static void readTitle(struct XtremeSeed* seed, const char* directory) {
	if (!generatedName(seed->file)) {
		strcpy(seed->title, "ROM importada");
		return;
	}
	strcpy(seed->title, "Semilla");
	char name[sizeof(seed->file)], path[SEED_PATH_SIZE], line[64];
	strcpy(name, seed->file);
	memcpy(name + 20, ".txt", 5);
	if (!joinPath(path, directory, name)) return;
	FILE* file = fopen(path, "rb");
	if (!file) return;
	const bool read = fgets(line, sizeof(line), file) != NULL;
	fclose(file);
	if (!read || strncmp(line, "MXT2-", 5)) return;
	char* end = strstr(line + 5, "-7B22");
	if (!end) return;
	const size_t length = end - (line + 5);
	if (!length || length >= sizeof(seed->title)) return;
	line[5 + length] = 0;
	if (strspn(line + 5, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789- ") != length) return;
	memcpy(seed->title, line + 5, length + 1);
}

static int compareSeeds(const void* left, const void* right) {
	const struct XtremeSeed* a = left;
	const struct XtremeSeed* b = right;
	if (a->modified != b->modified) return a->modified > b->modified ? -1 : 1;
	return strcmp(b->file, a->file);
}

static void readLastPlayed(struct XtremeSeeds* list) {
	char path[SEED_PATH_SIZE], file[sizeof(list->lastPlayed) + 1];
	if (!joinPath(path, list->directory, LAST_PLAYED)) return;
	FILE* marker = fopen(path, "rb");
	if (!marker) return;
	const bool read = fgets(file, sizeof(file), marker) != NULL;
	fclose(marker);
	if (!read || !seedName(file)) return;
	for (size_t i = 0; i < list->count; ++i) {
		if (strcmp(file, list->entries[i].file)) continue;
		strcpy(list->lastPlayed, file);
		list->selected = i;
		break;
	}
}

bool xtremeSeedsOpen(struct XtremeSeeds* list, const char* directory) {
	xtremeSeedsClose(list);
	list->directory = directory;
	DIR* dir = opendir(directory);
	if (!dir) {
		if (errno == ENOENT) return true;
		list->status = "No se pudo leer la SD.";
		return false;
	}
	size_t capacity = 0;
	bool ok = true;
	for (;;) {
		errno = 0;
		const struct dirent* item = readdir(dir);
		if (!item) {
			ok = errno == 0;
			break;
		}
		if (!seedName(item->d_name)) continue;
		char path[SEED_PATH_SIZE];
		struct stat info;
		if (!joinPath(path, directory, item->d_name) || stat(path, &info) || !S_ISREG(info.st_mode)) continue;
		if (list->count == capacity) {
			if (capacity > SIZE_MAX / sizeof(*list->entries) / 2) { ok = false; break; }
			capacity = capacity ? capacity * 2 : 16;
			struct XtremeSeed* entries = realloc(list->entries, capacity * sizeof(*entries));
			if (!entries) { ok = false; break; }
			list->entries = entries;
		}
		struct XtremeSeed* seed = &list->entries[list->count++];
		strcpy(seed->file, item->d_name);
		seed->modified = info.st_mtime;
		readTitle(seed, directory);
	}
	closedir(dir);
	if (list->count > 1) qsort(list->entries, list->count, sizeof(*list->entries), compareSeeds);
	readLastPlayed(list);
	if (!ok) list->status = "No se pudo cargar toda la lista.";
	return ok;
}

void xtremeSeedsClose(struct XtremeSeeds* list) {
	free(list->entries);
	memset(list, 0, sizeof(*list));
}

bool xtremeSeedPath(const struct XtremeSeeds* list, char path[SEED_PATH_SIZE]) {
	return list->selected < list->count && joinPath(path, list->directory, list->entries[list->selected].file);
}

bool xtremeSeedMarkPlayed(const char* directory, const char* path) {
	const char* file = strrchr(path, '/');
	file = file ? file + 1 : path;
	char marker[SEED_PATH_SIZE];
	if (!seedName(file) || !joinPath(marker, directory, LAST_PLAYED)) return false;
	FILE* output = fopen(marker, "wb");
	if (!output) return false;
	const bool written = fputs(file, output) >= 0;
	return fclose(output) == 0 && written;
}

static bool readRomCrc(const char* path, uint32_t* crc) {
	FILE* file = fopen(path, "rb");
	if (!file) return false;
	uint8_t buffer[4096];
	size_t length;
	*crc = 0;
	while ((length = fread(buffer, 1, sizeof(buffer), file))) *crc = crc32(*crc, buffer, length);
	const bool ok = !ferror(file);
	return fclose(file) == 0 && ok;
}

static bool sameRom(const char* path, const char* other) {
	FILE* a = fopen(path, "rb");
	FILE* b = fopen(other, "rb");
	bool same = a && b;
	while (same) {
		uint8_t left[4096], right[4096];
		const size_t n = fread(left, 1, sizeof(left), a);
		const size_t m = fread(right, 1, sizeof(right), b);
		same = n == m && !ferror(a) && !ferror(b) && !memcmp(left, right, n);
		if (n < sizeof(left)) break;
	}
	if (a) fclose(a);
	if (b) fclose(b);
	return same;
}

static bool sharesCheckpoints(const struct XtremeSeeds* list, const char* rom) {
	char other[SEED_PATH_SIZE];
	if (joinPath(other, list->directory, "vanilla.gbc") && sameRom(rom, other)) return true;
	for (size_t i = 0; i < list->count; ++i) {
		if (i == list->selected || !joinPath(other, list->directory, list->entries[i].file)) continue;
		if (sameRom(rom, other)) return true;
	}
	return false;
}

static bool removeFile(const char* path) {
	struct stat info;
	if (stat(path, &info)) return errno == ENOENT;
	return S_ISREG(info.st_mode) && (!remove(path) || errno == ENOENT);
}

bool xtremeSeedDelete(struct XtremeSeeds* list) {
	char path[SEED_PATH_SIZE];
	if (!list->confirmDelete || !xtremeSeedPath(list, path)) return false;
	list->confirmDelete = false;
	list->status = NULL;
	const char* file = list->entries[list->selected].file;
	uint32_t crc;
	if (!readRomCrc(path, &crc)) {
		list->status = "No se pudo leer la ROM.";
		return false;
	}
	char checkpoint[SEED_PATH_SIZE], sidecar[SEED_PATH_SIZE];
	const int length = snprintf(checkpoint, sizeof(checkpoint), "%scheckpoints-%08" PRIX32 ".bin", list->directory, crc);
	if (length <= 0 || length >= SEED_PATH_SIZE) return false;
	strcpy(sidecar, path);
	char* suffix = sidecar + strlen(sidecar) - 4;
	strcpy(suffix, ".sav");
	if (!removeFile(sidecar)) {
		list->status = "No se pudo borrar la partida.";
		return false;
	}
	if (!sharesCheckpoints(list, path)) {
		bool removed = removeFile(checkpoint);
		for (unsigned slot = 1; slot <= 3; ++slot) {
			const int n = snprintf(checkpoint, sizeof(checkpoint),
				"%scheckpoints-%08" PRIX32 "-slot%u.bin", list->directory, crc, slot);
			if (n <= 0 || (size_t) n + sizeof(".items") > sizeof(checkpoint)) {
				removed = false;
				continue;
			}
			if (!removeFile(checkpoint)) removed = false;
			strcat(checkpoint, ".items");
			if (!removeFile(checkpoint)) removed = false;
		}
		if (!removed) {
			list->status = "No se pudieron borrar los checkpoints.";
			return false;
		}
	}
	strcpy(suffix, ".txt");
	if (generatedName(file) && !removeFile(sidecar)) {
		list->status = "No se pudo borrar el codigo de semilla.";
		return false;
	}
	if (!removeFile(path)) {
		list->status = "No se pudo borrar la ROM.";
		return false;
	}
	if (!strcmp(list->lastPlayed, file)) {
		list->lastPlayed[0] = 0;
		if (joinPath(path, list->directory, LAST_PLAYED)) remove(path);
	}
	--list->count;
	memmove(list->entries + list->selected, list->entries + list->selected + 1,
		(list->count - list->selected) * sizeof(*list->entries));
	if (list->selected >= list->count && list->selected) --list->selected;
	return true;
}

#ifdef __3DS__
#include <3ds.h>

static bool tap(unsigned pressed, unsigned x, unsigned y, unsigned left, unsigned top, unsigned width, unsigned height) {
	return (pressed & KEY_TOUCH) && x >= left && x < left + width && y >= top && y < top + height;
}

enum XtremeSeedAction xtremeSeedsInput(struct XtremeSeeds* list, unsigned pressed, unsigned x, unsigned y) {
	const bool back = (pressed & KEY_B) || tap(pressed, x, y, 14, 203, 92, 30);
	const bool accept = (pressed & KEY_A) || tap(pressed, x, y, 214, 203, 92, 30);
	if (list->confirmDelete) {
		if (back) list->confirmDelete = false;
		else if (accept) xtremeSeedDelete(list);
		else return SEED_NONE;
		return SEED_REDRAW;
	}
	if (back) return SEED_BACK;
	if (!list->count) return SEED_NONE;
	if (accept) return SEED_PLAY;
	if ((pressed & KEY_X) || tap(pressed, x, y, 114, 203, 92, 30)) {
		list->confirmDelete = true;
		return SEED_REDRAW;
	}
	size_t selected = list->selected;
	const size_t first = selected / SEED_ROWS * SEED_ROWS;
	if ((pressed & (KEY_L | KEY_LEFT)) || tap(pressed, x, y, 14, 169, 75, 24)) {
		if (first) selected = first - SEED_ROWS;
	} else if ((pressed & (KEY_R | KEY_RIGHT)) || tap(pressed, x, y, 231, 169, 75, 24)) {
		if (first + SEED_ROWS < list->count) selected = first + SEED_ROWS;
	} else if (pressed & KEY_UP) {
		if (selected) --selected;
	} else if (pressed & KEY_DOWN) {
		if (selected + 1 < list->count) ++selected;
	} else if (tap(pressed, x, y, 14, SEED_ROW_TOP, 292, SEED_ROWS * SEED_ROW_STEP)) {
		const size_t row = first + (y - SEED_ROW_TOP) / SEED_ROW_STEP;
		if (row < list->count) selected = row;
	}
	if (selected == list->selected) return SEED_NONE;
	list->selected = selected;
	list->status = NULL;
	return SEED_REDRAW;
}
#endif
