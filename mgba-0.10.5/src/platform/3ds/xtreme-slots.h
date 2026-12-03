#ifndef XTREME_SLOTS_H
#define XTREME_SLOTS_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

enum { XTREME_SAVE_SLOTS = 3, XTREME_SLOT_SIZE = 0x40, XTREME_NO_SLOT = 3 };

struct XtremeSlots {
    uint8_t records[XTREME_SAVE_SLOTS][XTREME_SLOT_SIZE];
    unsigned active;
    uint8_t mode;
    bool ready;
};

struct XtremeSlotUpdate {
    unsigned erased;
    bool transfer;
};

static inline struct XtremeSlotUpdate xtremeSlotsUpdate(struct XtremeSlots* slots,
        const uint8_t* sram, size_t size, uint8_t mode, uint8_t cursor) {
    struct XtremeSlotUpdate result = { 0, false };
    const bool playing = mode == 0x0A;
    const bool validSram = sram && size >= 0x100 + sizeof(slots->records);
    if (!playing) slots->active = XTREME_NO_SLOT;
    if (validSram) {
        // Bank 32 saves three user records and mirrors each at +$100. Slot 3 is temporary.
        for (unsigned slot = 0; slot < XTREME_SAVE_SLOTS; ++slot) {
            const uint8_t* record = sram + slot * XTREME_SLOT_SIZE;
            if (memcmp(record, record + 0x100, XTREME_SLOT_SIZE)) continue;
            const bool valid = record[0x2E] == 0xFF;
            const bool changed = memcmp(record, slots->records[slot], XTREME_SLOT_SIZE) != 0;
            if (slots->ready && changed) {
                if (!playing || !valid) result.erased |= 1u << slot;
                else if (slot == cursor && slots->mode != 2 && slots->active != slot) {
                    result.erased |= 1u << slot;
                    result.transfer = true;
                    slots->active = slot;
                }
            }
            memcpy(slots->records[slot], record, XTREME_SLOT_SIZE);
            if (playing && slots->mode == 2 && slot == cursor && valid)
                slots->active = slot;
        }
        slots->ready = true;
    }
    slots->mode = mode;
    return result;
}

#endif
