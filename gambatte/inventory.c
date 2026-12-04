#include "inventory.h"
#include "xtreme-controls.h"
#include <string.h>

enum {
    TANKS = 0xD368, AMMO = 0xD36D, ARMOR = 0xD383, ZERO_ENERGY = 0xD37D,
    MAX_HP = 0xD384, WEAPON = 0xD395, ZERO = 0xD3A0, KEYS = 0xD3E2, SIGMA = 0xD3E3,
    HP = 0xD521, TANK_OWNED = 0x80, TANK_CAPACITY = 12,
    ZERO_ACTIVE = 0xD3A1, ZERO_FREE = 0xD3A8, CONTROL_MODE = 0xD3A9,
    STAGE_ID = 0xD35F, STAGE_EXIT = 0xD3AC,
    INTRO_STAGE = 9, STAGE_COUNT = 13
};

// Libretro exposes the physical WRAM banks consecutively. These game values
// use bank 1 at D000, independent of the currently selected CPU bank.
#define WRAM(address) ram[(address) - 0xC000]

static const uint8_t* romAt(const struct InventoryGame* game, unsigned bank, unsigned address, size_t length) {
    if (address < 0x4000 || address >= 0x8000 || length > 0x8000 - address) return NULL;
    const size_t offset = bank * 0x4000u + address - 0x4000u;
    if (!game->rom || offset > game->romSize || length > game->romSize - offset) return NULL;
    return game->rom + offset;
}

static unsigned readWord(const uint8_t* bytes) {
    return bytes[0] | (bytes[1] << 8);
}

bool inventoryReadProjectile(const struct InventoryGame* game, unsigned weapon, struct ProjectileGraphics* graphics) {
    if (weapon >= 9) return false;
    const uint8_t* selector = romAt(game, 0x18, 0x4AAC + weapon, 1);
    const uint8_t* entry = selector ? romAt(game, 0x17, 0x4400 + *selector, 4) : NULL;
    if (!entry) return false;
    const unsigned bank = entry[0], address = readWord(entry + 2);
    const uint8_t* code = romAt(game, bank, address, 3);
    if (!code || code[0] != 0x21 || readWord(code + 1) != 0x8BC0) return false;

    // The nine ROM callbacks emit literal tile bytes and end at the OBJ palette loader.
    // Read their byte patterns without executing the original LCD wait instructions.
    uint8_t a = 0, c = 0, d = 0, e = 0;
    unsigned hl = 0x8BC0, pc = address + 3;
    size_t written = 0;
    while (pc - address < 1536) {
        const uint8_t* op = romAt(game, bank, pc, 1);
        if (!op) return false;
        const unsigned length = *op == 0x21 || *op == 0xC3 ? 3 :
            (*op == 0x0E || *op == 0x16 || *op == 0x1E || *op == 0x3E) ? 2 : 1;
        if (!romAt(game, bank, pc, length)) return false;
        pc += length;
        switch (*op) {
        case 0x0E: c = op[1]; break;
        case 0x16: d = op[1]; break;
        case 0x1E: e = op[1]; break;
        case 0x21: hl = readWord(op + 1); break;
        case 0x22:
            if (hl != 0x8BC0 + written || written == sizeof(graphics->tiles)) return false;
            graphics->tiles[written++] = a;
            ++hl;
            break;
        case 0x3C: ++a; break;
        case 0x3D: --a; break;
        case 0x3E: a = op[1]; break;
        case 0x79: a = c; break;
        case 0x7A: a = d; break;
        case 0x7B: a = e; break;
        case 0xAF: a = 0; break;
        case 0xDF: break;
        case 0xC3: {
            if (!written || (written & 15) || readWord(op + 1) != 0x2888) return false;
            const uint8_t* palette = romAt(game, bank, hl, sizeof(graphics->palette));
            if (!palette) return false;
            memcpy(graphics->palette, palette, sizeof(graphics->palette));
            graphics->size = written;
            return true;
        }
        default: return false;
        }
    }
    return false;
}

bool inventoryPlayable(const uint8_t* ram, size_t size) {
    // The stage screen also runs during its opening sequence, before X's update starts.
    return ram && size >= 0x2000 && WRAM(0xCFA1) == 0x0A && WRAM(0xD501) == 2 && (WRAM(HP) & 0x7F) &&
        !WRAM(0xD32D) && WRAM(0xD5BC) != 0x8C && !WRAM(STAGE_EXIT);
}

bool inventorySimpleControls(const uint8_t* ram, size_t size) {
    return ram && size >= 0x2000 && WRAM(CONTROL_MODE) != 0;
}

void inventoryToggleControls(const struct InventoryGame* game) {
    uint8_t* ram = game->ram;
    if (ram && game->ramSize >= 0x2000) WRAM(CONTROL_MODE) = !WRAM(CONTROL_MODE);
}

struct Inventory inventoryRead(const uint8_t* ram, size_t size) {
    struct Inventory view = {0};
    if (!ram || size < 0x2000) return view;
    view.playable = inventoryPlayable(ram, size);
    view.simple = inventorySimpleControls(ram, size);
    view.weapon = WRAM(WEAPON);
    view.weapons = 1;
    view.armor = WRAM(ARMOR);
    view.shotokan = (WRAM(0xD3C7) & 1) != 0;
    view.zero = WRAM(ZERO) & 0x0F;
    view.zeroEnergy = WRAM(ZERO_ENERGY);
    view.keys = WRAM(KEYS);
    view.sigma = WRAM(SIGMA) & 3;
    for (unsigned i = 0; i < 4; ++i) view.tanks[i] = WRAM(TANKS + i);
    for (unsigned i = 1; i < 9; ++i) {
        const unsigned ammo = AMMO + 2 * (i - 1);
        view.ammo[i] = WRAM(ammo) & 0x7F;
        if (WRAM(ammo + 1) & 0x40) view.weapons |= 1u << i;
    }
    return view;
}

struct Inventory inventoryReadGame(const struct InventoryGame* game) {
    struct Inventory view = inventoryRead(game->ram, game->ramSize);
    const uint8_t* ram = game->ram;
    if (!view.playable || WRAM(ZERO_ACTIVE)) return view;
    const unsigned stage = WRAM(STAGE_ID);
    if (game->randomizer) {
        // The Randomizer patch at 18:484F skips the defeated-boss requirement.
        view.canEscape = stage < STAGE_COUNT && stage != INTRO_STAGE;
        return view;
    }
    if (stage >= 8) return view;
    const uint8_t* entry = romAt(game, 0x1E, 0x73A9 + 2 * stage, 2);
    if (entry) {
        const unsigned flag = readWord(entry);
        view.canEscape = flag >= 0xC000 && flag < 0xE000 && (WRAM(flag) & 0x40);
    }
    return view;
}

bool inventoryEquip(const struct InventoryGame* game, unsigned weapon, uint8_t palette[8]) {
    uint8_t* ram = game->ram;
    const struct Inventory view = inventoryRead(ram, game->ramSize);
    if (!view.playable || WRAM(ZERO_ACTIVE) || WRAM(XTREME_SHOT_COUNT) ||
        WRAM(XTREME_SPECIAL_SHOT_COUNT) || weapon >= 9 || weapon == view.weapon ||
        !(view.weapons & (1u << weapon))) return false;
    const uint8_t* settings = romAt(game, 0x18, 0x4A6D, 0x48);
    const uint8_t* entry = romAt(game, 0x15, 0x6DA4 + 2 * weapon, 2);
    const uint8_t* colors = entry ? romAt(game, 0x15, readWord(entry), 8) : NULL;
    if (!settings || !colors) return false;
    static const unsigned addresses[] = { 0xD531, 0xD580, 0xD5E0, 0xD5E1, 0xD5E2 };
    for (unsigned i = 0; i < 5; ++i) WRAM(addresses[i]) = settings[9 * i + weapon];
    WRAM(WEAPON) = weapon;
    memcpy(&WRAM(0xD38D), colors, 8);
    memcpy(palette, colors, 8);
    // The original stage loop uses this request to reload projectile tiles and palette.
    WRAM(0xD398) = settings[0x4AAC - 0x4A6D + weapon];
    if (WRAM(0xD3AA) & 1) memset(&WRAM(0xD570), 0, 5);
    return true;
}

bool inventoryUseZero(const struct InventoryGame* game, unsigned slot) {
    uint8_t* ram = game->ram;
    const struct Inventory view = inventoryRead(ram, game->ramSize);
    if (!view.playable || WRAM(ZERO_ACTIVE) || slot >= 4 || !(view.zero & (1u << slot))) return false;
    const uint8_t* cost = romAt(game, 0x1E, 0x6B7E + slot, 1);
    if (!cost) return false;
    if (!WRAM(ZERO_FREE)) {
        if (view.zeroEnergy < *cost) return false;
        WRAM(ZERO_ENERGY) = view.zeroEnergy - *cost;
    }
    static const uint8_t substate[] = { 0x6E, 0x72, 0x70, 0x74 };
    WRAM(0xD502) = substate[slot];
    WRAM(0xD503) = WRAM(0xD522) = WRAM(0xD523) = 0;
    WRAM(0xD530) = WRAM(0xD57D) = WRAM(0xD5A1) = WRAM(0xD5A3) = 1;
    WRAM(ZERO_ACTIVE) = 0xFF;
    return true;
}

bool inventoryEscape(const struct InventoryGame* game) {
    if (!inventoryReadGame(game).canEscape) return false;
    uint8_t* ram = game->ram;
    WRAM(STAGE_EXIT) = 3;
    return true;
}

bool inventoryUseTank(uint8_t* ram, size_t size, unsigned slot) {
    if (slot >= 4 || !inventoryRead(ram, size).playable) return false;
    const unsigned tank = WRAM(TANKS + slot);
    const unsigned charge = tank & 0x7F;
    const unsigned current = WRAM(HP);
    const unsigned hp = current & 0x7F;
    const unsigned max = WRAM(MAX_HP);
    if (!(tank & TANK_OWNED) || !charge || hp >= max) return false;
    const unsigned healed = charge == TANK_CAPACITY || hp + charge >= max ? max : hp + charge;
    WRAM(HP) = (current & 0x80) | healed;
    WRAM(TANKS + slot) = TANK_OWNED;
    WRAM(TANKS + 4) = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (WRAM(TANKS + i) != TANK_OWNED) continue;
        for (unsigned j = i + 1; j < 4; ++j) {
            if (WRAM(TANKS + j) <= TANK_OWNED) continue;
            WRAM(TANKS + i) = WRAM(TANKS + j);
            WRAM(TANKS + j) = TANK_OWNED;
            break;
        }
    }
    return true;
}
