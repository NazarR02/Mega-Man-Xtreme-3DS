#ifndef XTREME_STAGE_LOG_H
#define XTREME_STAGE_LOG_H

#include <stdbool.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { XTREME_STAGE_LOG_COUNT = 8, XTREME_NO_STAGE_LOG = 8, XTREME_STAGE_MENU_OTHER = 9 };

static const char* const xtremeStageNames[] = { "Chill Penguin", "Spark Mandrill", "Armored Armadillo",
    "Storm Eagle", "Morph Moth", "Wheel Gator", "Magna Centipede", "Flame Stag" };
static const char* const xtremeWeaponNames[] = { "Shotgun Ice", "Electric Spark", "Rolling Shield",
    "Storm Tornado", "Silk Shot", "Spin Wheel", "Magnet Mine", "Speed Burner" };

struct XtremeStageLog {
    uint8_t obtained[XTREME_STAGE_LOG_COUNT], saved[XTREME_STAGE_LOG_COUNT];
    char path[100];
};

struct XtremeLogRow {
    const char* location;
    char reward[80];
};

static inline unsigned xtremeSelectedStage(const uint8_t* ram, unsigned sp, unsigned column,
                                           unsigned row) {
    if (!ram || ram[0xFA1] != 0x0A || ram[0xF29] ||
        sp < 0xD680 || sp >= 0xD6FF) return XTREME_NO_STAGE_LOG;
    static const uint8_t normal[] = { 0, 1, 3, 7 };
    static const uint8_t hard[] = { 5, 6, 2, 4 };
    static const uint8_t xtreme[] = { 0, 5, 1, 6, 3, 2, 7, 4 };
    // The VBlank routine can switch banks. Identify its inner and outer returns
    // on the live stack instead of consulting the currently mapped ROM bank.
    for (unsigned a = sp - 0xC000 + 2; a + 1 < 0x16FF; a += 2) {
        const unsigned ret = ram[a] | (ram[a + 1] << 8);
        if (ret != 0x73EF && ret != 0x769C && ret != 0x7954) continue;
        const unsigned inner = ram[a - 2] | (ram[a - 1] << 8);
        if (inner < 0x0A9C || inner > 0x0AAE || (inner - 0x0A9C) % 3) continue;
        if (ret == 0x73EF && row < 4) return normal[row];
        if (ret == 0x769C && row < 4) return hard[row];
        if (ret == 0x7954 && row < 4 && column < 2) return xtreme[row * 2 + column];
        return XTREME_STAGE_MENU_OTHER;
    }
    return XTREME_NO_STAGE_LOG;
}

static inline void xtremeLogFlush(struct XtremeStageLog* log) {
    if (!log->path[0] || !memcmp(log->saved, log->obtained, sizeof(log->saved))) return;
    // Each appended byte packs a stage and up to four collected-check flags.
    FILE* file = fopen(log->path, "ab");
    if (!file) return;
    bool ok = true;
    for (unsigned stage = 0; stage < XTREME_STAGE_LOG_COUNT; ++stage) {
        const uint8_t pending = log->obtained[stage] & ~log->saved[stage];
        if (pending && fputc((pending << 3) | stage, file) == EOF) ok = false;
    }
    if (!fclose(file) && ok) memcpy(log->saved, log->obtained, sizeof(log->saved));
}

static inline void xtremeLogSlot(struct XtremeStageLog* log, const char* checkpoint, bool transfer) {
    xtremeLogFlush(log);
    uint8_t transient[XTREME_STAGE_LOG_COUNT];
    memcpy(transient, log->obtained, sizeof(transient));
    memset(log, 0, sizeof(*log));
    if (!checkpoint[0]) return;
    snprintf(log->path, sizeof(log->path), "%s.items", checkpoint);
    FILE* file = transfer ? NULL : fopen(log->path, "rb");
    if (file) {
        int record;
        while ((record = fgetc(file)) != EOF) log->obtained[record & 7] |= (record >> 3) & 15;
        fclose(file);
    }
    memcpy(log->saved, log->obtained, sizeof(log->saved));
    if (transfer) {
        for (unsigned i = 0; i < XTREME_STAGE_LOG_COUNT; ++i) log->obtained[i] |= transient[i];
        xtremeLogFlush(log);
    }
}

static inline const char* xtremeRewardName(unsigned type, unsigned value, char name[24]) {
    static const char* const armor[] = { "Helmet", "Buster Upgrade", "Body Armor", "Boots" };
    unsigned bit = 0;
    while (bit < 8 && value != (1u << bit)) ++bit;
    switch (type) {
    case 1: return "Heart Tank";
    case 2: return "Sub-Tank";
    case 3: return bit < 4 ? armor[bit] : "?";
    case 4: if (bit < 4) { snprintf(name, 24, "Zero Skill %u", bit + 1); return name; } break;
    case 5: if (bit < 8) { snprintf(name, 24, "Boss Key %u", bit + 1); return name; } break;
    case 6: return value < 8 ? xtremeWeaponNames[value] : "?";
    case 7: if (bit < 2) { snprintf(name, 24, "Sigma Key %u", bit + 1); return name; } break;
    case 8: return "Shotokan";
    }
    return "?";
}

static inline unsigned xtremeLogRows(struct XtremeLogRow rows[4], unsigned stage, const uint8_t* ram,
                                    const uint8_t* rom, size_t size, unsigned obtained) {
    static const char* const labels[] = { "Heart Tank", "Sub-Tank", "Capsule", "Boss" };
    static const uint8_t subMask[] = { 0, 0x20, 0x40, 0x10, 0, 0, 0x80, 0 };
    if (stage >= XTREME_STAGE_LOG_COUNT || !ram) return 0;
    // These two pickup flags identify the physical check even in seeded ROMs.
    if (ram[0x139B] & (1u << stage)) obtained |= 1;
    if (ram[0x1383] & subMask[stage]) obtained |= 2;
    enum { BANK = 0x3F * 0x4000 - 0x4000, PTR = BANK + 0x7C4F, START = BANK + 0x7C5F, END = BANK + 0x7D20 };
    if (!rom || size < END) return 0;
    const uint8_t* ptr = rom + PTR + 2 * stage;
    unsigned offset = BANK + (ptr[0] | (ptr[1] << 8));
    if (offset < START || offset >= END) return 0;
    const unsigned count = rom[offset++];
    if (count < 1 || count > 4) return 0;
    unsigned seen = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (offset + 2 > END) return 0;
        const unsigned object = rom[offset++], rewards = rom[offset++];
        if (object < 0x1A || object > 0x1E || object == 0x1D ||
            rewards < 1 || rewards > 3 || offset + rewards * 2 > END) return 0;
        const unsigned check = object == 0x1E ? 3 : object - 0x1A;
        if (seen & (1u << check)) return 0;
        seen |= 1u << check;
        rows[i].location = labels[check];
        strcpy(rows[i].reward, "?");
        if (obtained & (1u << check)) {
            rows[i].reward[0] = 0;
            for (unsigned r = 0; r < rewards; ++r) {
                char name[24];
                const size_t used = strlen(rows[i].reward);
                const char* reward = xtremeRewardName(rom[offset + 2*r], rom[offset + 2*r + 1], name);
                snprintf(rows[i].reward + used, sizeof(rows[i].reward) - used, "%s%s", r ? " / " : "", reward);
            }
        }
        offset += rewards * 2;
    }
    return count;
}

#endif
