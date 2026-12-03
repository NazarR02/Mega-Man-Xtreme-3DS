#include "checkpoints.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

// Number of spawn records for each stage in the game's bank 1F table.
static const uint8_t counts[CHECKPOINT_STAGES] = { 5, 5, 6, 5, 6, 6, 5, 5, 6, 5, 29, 29, 6 };
enum { STAGE_ID = 0x135F, EXTRA_LIVES = 0x1365, STAGE_CHECKPOINT = 0x1366,
       ZERO_ACTIVE = 0x13A1, STAGE_EXIT = 0x13AC, EXIT_DEATH = 2 };

void checkpointsLoad(struct Checkpoints* history, const char* directory, uint32_t romCrc) {
    memset(history, 0, sizeof(*history));
    history->directory = directory;
    history->romCrc = romCrc;
    history->slot = history->slots.active = XTREME_NO_SLOT;
    history->selectedStage = XTREME_NO_STAGE_LOG;
}

static bool slotPath(const struct Checkpoints* history, char* path, size_t size, unsigned slot) {
    if (!history->directory) return false;
    const int length = snprintf(path, size, "%scheckpoints-%08" PRIX32 "-slot%u.bin",
        history->directory, history->romCrc, slot + 1);
    return length > 0 && (size_t) length < size;
}

static void loadSlot(struct Checkpoints* history) {
    FILE* file = fopen(history->path, "rb");
    if (!file) return;
    // Share mGBA's format. Every byte indexes one spawn record across all stages.
    int record;
    while ((record = fgetc(file)) != EOF) {
        for (unsigned stage = 0; stage < CHECKPOINT_STAGES; ++stage) {
            if (record < counts[stage]) {
                history->visited[stage] |= UINT32_C(1) << record;
                break;
            }
            record -= counts[stage];
        }
    }
    fclose(file);
}

void checkpointsTrackSlot(struct Checkpoints* history, const struct InventoryGame* game,
                          const uint8_t* sram, size_t size) {
    if (!game->ram || game->ramSize <= 0xFA1) return;
    const uint8_t mode = game->ram[0xFA1];
    const struct XtremeSlotUpdate update = xtremeSlotsUpdate(&history->slots, sram, size,
        mode, game->ram[0xAE4]);
    for (unsigned slot = 0; slot < XTREME_SAVE_SLOTS; ++slot) {
        char path[sizeof(history->path) + sizeof(".items")];
        if ((update.erased & (1u << slot)) && slotPath(history, path, sizeof(path), slot)) {
            remove(path);
            strcat(path, ".items");
            remove(path);
        }
    }
    if (history->slot == history->slots.active) {
        if (mode != 0x0A) {
            memset(history->visited, 0, sizeof(history->visited));
            memset(history->stageLog.obtained, 0, sizeof(history->stageLog.obtained));
        }
        return;
    }
    checkpointsSave(history);
    uint32_t unsaved[CHECKPOINT_STAGES];
    memcpy(unsaved, history->visited, sizeof(unsaved));
    memset(history->visited, 0, sizeof(history->visited));
    memset(history->pending, 0, sizeof(history->pending));
    history->jumping = false;
    history->slot = history->slots.active;
    history->path[0] = '\0';
    if (history->slot < XTREME_SAVE_SLOTS &&
        !slotPath(history, history->path, sizeof(history->path), history->slot)) history->path[0] = '\0';
    if (game->randomizer) xtremeLogSlot(&history->stageLog, history->path, update.transfer);
    if (!history->path[0]) return;
    if (!update.transfer) loadSlot(history);
    if (update.transfer) {
        for (unsigned i = 0; i < CHECKPOINT_STAGES; ++i) {
            history->pending[i] = unsaved[i] & ~history->visited[i];
            history->visited[i] |= unsaved[i];
        }
        checkpointsSave(history);
    }
}

struct CheckpointView checkpointsView(const struct Checkpoints* history, const struct InventoryGame* game) {
    struct CheckpointView view = {0};
    uint8_t* ram = game->ram;
    if (!inventoryPlayable(ram, game->ramSize)) return view;
    const unsigned stage = ram[STAGE_ID], current = ram[STAGE_CHECKPOINT];
    if (stage >= CHECKPOINT_STAGES || current >= counts[stage]) return view;
    view.stage = stage;
    view.count = counts[stage];
    view.current = current;
    view.visited = history->visited[stage];
    view.canJump = !history->jumping && !ram[ZERO_ACTIVE] && ram[EXTRA_LIVES] <= 9;
    return view;
}

bool checkpointsSave(struct Checkpoints* history) {
    if (!history->path[0]) return true;
    uint8_t records[UINT8_MAX + 1];
    unsigned base = 0, size = 0;
    for (unsigned stage = 0; stage < CHECKPOINT_STAGES; ++stage) {
        const uint32_t mask = history->pending[stage];
        if (mask) {
            for (unsigned i = 0; i < counts[stage]; ++i)
                if (mask & (UINT32_C(1) << i)) records[size++] = base + i;
        }
        base += counts[stage];
    }
    if (!size) return true;
    FILE* file = fopen(history->path, "ab");
    if (!file) return false;
    const bool written = fwrite(records, 1, size, file) == size;
    if (fclose(file) || !written) return false;
    memset(history->pending, 0, sizeof(history->pending));
    return true;
}

void checkpointsTrack(struct Checkpoints* history, const struct InventoryGame* game) {
    uint8_t* ram = game->ram;
    if (history->jumping && inventoryPlayable(ram, game->ramSize)) {
        // Some stages reload without charging a life. Remove the unused compensation.
        if (ram[EXTRA_LIVES] == history->livesBeforeJump + 1) ram[EXTRA_LIVES] = history->livesBeforeJump;
        history->jumping = false;
    }
    const struct CheckpointView view = checkpointsView(history, game);
    if (!view.count) return;
    const uint32_t bit = UINT32_C(1) << view.current;
    if (view.visited & bit) return;
    history->visited[view.stage] |= bit;
    history->pending[view.stage] |= bit;
    checkpointsSave(history);
}

bool checkpointsJump(struct Checkpoints* history, const struct InventoryGame* game, unsigned checkpoint) {
    const struct CheckpointView view = checkpointsView(history, game);
    if (!view.canJump || checkpoint >= view.count || checkpoint == view.current ||
        !(view.visited & (UINT32_C(1) << checkpoint))) return false;
    uint8_t* ram = game->ram;
    history->livesBeforeJump = ram[EXTRA_LIVES];
    history->jumping = true;
    ram[STAGE_CHECKPOINT] = checkpoint;
    // The original death handler subtracts the extra life as it reloads the checkpoint.
    ++ram[EXTRA_LIVES];
    ram[STAGE_EXIT] = EXIT_DEATH;
    return true;
}
