#ifndef XTREME_GAMBATTE_INVENTORY_H
#define XTREME_GAMBATTE_INVENTORY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct Inventory {
    uint8_t weapon, armor, zero, zeroEnergy, keys, sigma;
    uint8_t tanks[4], ammo[9];
    uint16_t weapons;
    bool playable, canEscape, simple, shotokan;
};
struct InventoryGame {
    uint8_t* ram;
    size_t ramSize;
    const uint8_t* rom;
    size_t romSize;
    bool randomizer;
};
struct ProjectileGraphics {
    uint8_t tiles[512];
    uint8_t palette[8];
    size_t size;
};

struct Inventory inventoryRead(const uint8_t* ram, size_t size);
bool inventoryPlayable(const uint8_t* ram, size_t size);
bool inventorySimpleControls(const uint8_t* ram, size_t size);
void inventoryToggleControls(const struct InventoryGame* game);
struct Inventory inventoryReadGame(const struct InventoryGame* game);
bool inventoryUseTank(uint8_t* ram, size_t size, unsigned slot);
bool inventoryEquip(const struct InventoryGame* game, unsigned weapon, uint8_t palette[8]);
bool inventoryReadProjectile(const struct InventoryGame* game, unsigned weapon, struct ProjectileGraphics* graphics);
bool inventoryUseZero(const struct InventoryGame* game, unsigned slot);
bool inventoryEscape(const struct InventoryGame* game);

#endif
