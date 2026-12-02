#ifndef XTREME_GAMBATTE_TOUCH_MENU_H
#define XTREME_GAMBATTE_TOUCH_MENU_H

#include <3ds.h>
#include "checkpoints.h"
#include "inventory.h"
#include "xtreme-randomizer.h"
#include "xtreme-seeds.h"

enum LaunchPage { LAUNCH_HOME, LAUNCH_OPTIONS, LAUNCH_PALETTES, LAUNCH_GEAR, LAUNCH_LOADING, LAUNCH_SEEDS };
struct LaunchView {
    enum LaunchPage page;
    struct XtremeRandomizer settings;
    unsigned palette, color, animation;
    const char* status;
    const struct XtremeSeeds* seeds;
};

bool touchMenuInit(void);
void touchMenuBegin(bool randomizer);
void touchMenuEnd(void);
void touchMenuFree(void);
bool touchMenuInput(touchPosition position, const struct InventoryGame* game, struct Checkpoints* history);
void touchMenuCycleWeapon(const struct InventoryGame* game, int direction);
void touchMenuDraw(const struct InventoryGame* game, const struct Checkpoints* history, bool paused);
bool touchMenuLaunch(const struct LaunchView* view);
void touchMenuLeaveLauncher(void);

#endif
