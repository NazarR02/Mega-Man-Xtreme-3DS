#ifndef XTREME_GAMBATTE_CHECKPOINTS_H
#define XTREME_GAMBATTE_CHECKPOINTS_H

#include "inventory.h"

enum { CHECKPOINT_STAGES = 13 };

struct Checkpoints {
    uint32_t visited[CHECKPOINT_STAGES], pending[CHECKPOINT_STAGES];
    char path[96];
    uint8_t livesBeforeJump;
    bool jumping;
};

struct CheckpointView {
    unsigned stage, count, current;
    uint32_t visited;
    bool canJump;
};

void checkpointsLoad(struct Checkpoints* history, const char* directory, uint32_t romCrc);
struct CheckpointView checkpointsView(const struct Checkpoints* history, const struct InventoryGame* game);
void checkpointsTrack(struct Checkpoints* history, const struct InventoryGame* game);
bool checkpointsSave(struct Checkpoints* history);
bool checkpointsJump(struct Checkpoints* history, const struct InventoryGame* game, unsigned checkpoint);

#endif
