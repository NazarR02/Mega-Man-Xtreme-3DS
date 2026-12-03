#ifndef XTREME_REFILL_PATCH_H
#define XTREME_REFILL_PATCH_H

#include <stddef.h>
#include <stdint.h>

#define XTREME_REFILL_PATCH_NAME "Recarga-al-morir.bps"

enum XtremeRefillResult {
	XTREME_REFILL_SKIPPED,
	XTREME_REFILL_APPLIED,
	XTREME_REFILL_INVALID
};

enum XtremeRefillResult xtremeApplyRefillPatch(const char* path, uint8_t* rom, size_t size,
	uint32_t* patchedCrc);

#endif
