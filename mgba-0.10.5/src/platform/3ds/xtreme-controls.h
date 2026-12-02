#ifndef XTREME_CONTROLS_H
#define XTREME_CONTROLS_H

#include <stdint.h>

enum { XTREME_SHOT_COUNT = 0xD532, XTREME_SPECIAL_SHOT_COUNT = 0xD596 };

static inline unsigned xtremeNextWeapon(unsigned current, uint16_t unlocked, int direction) {
    if (current >= 9) return 0;
    const unsigned step = direction < 0 ? 8 : 1;
    unsigned id = current;
    for (unsigned i = 0; i < 8; ++i) {
        id = (id + step) % 9;
        if (unlocked & (1u << id)) return id;
    }
    return current;
}

#endif
