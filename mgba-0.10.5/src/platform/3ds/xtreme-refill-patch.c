#include "xtreme-refill-patch.h"

#include <mgba-util/crc32.h>

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

enum { ROM_SIZE = 0x100000, MAX_PATCH_SIZE = 1024, FOOTER_SIZE = 12 };

static uint32_t readLe32(const uint8_t* bytes) {
	return (uint32_t) bytes[0] | (uint32_t) bytes[1] << 8 |
		(uint32_t) bytes[2] << 16 | (uint32_t) bytes[3] << 24;
}

static bool readNumber(const uint8_t** cursor, const uint8_t* end, uint32_t* number) {
	uint64_t value = 0;
	for (unsigned shift = 0; shift <= 28 && *cursor < end; shift += 7) {
		const uint8_t byte = *(*cursor)++;
		value += (uint64_t) (byte & 0x7F) << shift;
		if (byte & 0x80) {
			if (value > UINT32_MAX) return false;
			*number = value;
			return true;
		}
		value += UINT64_C(1) << (shift + 7);
	}
	return false;
}

// The refill patch keeps the ROM size and uses only SourceRead and TargetRead.
// First calculate the target CRC without writing. Then copy the literal runs
// into the loaded buffer, without allocating a second ROM on Old 2DS.
static bool applyRuns(const uint8_t* cursor, const uint8_t* end, uint8_t* rom, size_t size,
	uint32_t targetCrc, bool write) {
	size_t offset = 0;
	uint32_t crc = 0;
	while (cursor < end) {
		uint32_t command;
		if (!readNumber(&cursor, end, &command)) return false;
		const size_t length = (command >> 2) + 1;
		const unsigned action = command & 3;
		if (length > size - offset || action > 1) return false;
		const uint8_t* data = rom + offset;
		if (action == 1) {
			if (length > (size_t) (end - cursor)) return false;
			data = cursor;
			cursor += length;
			if (write) memcpy(rom + offset, data, length);
		}
		if (!write) crc = crc32(crc, data, length);
		offset += length;
	}
	return offset == size && (write || crc == targetCrc);
}

enum XtremeRefillResult xtremeApplyRefillPatch(const char* path, uint8_t* rom, size_t size,
	uint32_t* patchedCrc) {
	FILE* file = fopen(path, "rb");
	if (!file) return errno == ENOENT ? XTREME_REFILL_SKIPPED : XTREME_REFILL_INVALID;
	uint8_t patch[MAX_PATCH_SIZE];
	const size_t length = fread(patch, 1, sizeof(patch), file);
	const bool readOk = feof(file) && !ferror(file);
	fclose(file);
	if (!readOk || !rom || size != ROM_SIZE || length < 4 + 3 + FOOTER_SIZE ||
		memcmp(patch, "BPS1", 4) || doCrc32(patch, length - 4) != readLe32(patch + length - 4)) {
		return XTREME_REFILL_INVALID;
	}
	const uint8_t* footer = patch + length - FOOTER_SIZE;
	const uint32_t sourceCrc = readLe32(footer);
	const uint32_t targetCrc = readLe32(footer + 4);
	const uint8_t* cursor = patch + 4;
	uint32_t sourceSize, targetSize, metadataSize;
	if (sourceCrc != UINT32_C(0x3A4D94D5) ||
		!readNumber(&cursor, footer, &sourceSize) || sourceSize != size ||
		!readNumber(&cursor, footer, &targetSize) || targetSize != size ||
		!readNumber(&cursor, footer, &metadataSize) || metadataSize > (size_t) (footer - cursor)) {
		return XTREME_REFILL_INVALID;
	}
	cursor += metadataSize;
	const uint32_t crc = doCrc32(rom, size);
	if (crc == targetCrc) return XTREME_REFILL_SKIPPED;
	if (crc != sourceCrc || !applyRuns(cursor, footer, rom, size, targetCrc, false)) {
		return XTREME_REFILL_INVALID;
	}
	applyRuns(cursor, footer, rom, size, targetCrc, true);
	if (patchedCrc) *patchedCrc = targetCrc;
	return XTREME_REFILL_APPLIED;
}
