#include "launcher.h"
#include "touch-menu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct LaunchView view = { .settings = { .options = 7, .gear = RANDOMIZER_GEAR_NORMAL } };
static struct XtremeRandomizer defaults;
static bool palettesLoaded;
static char status[96], generatedPath[SEED_PATH_SIZE];
static struct XtremeSeeds seeds;
static Thread worker;
static uint64_t entropy, started;
static bool generated;
static char generationError[96];

static bool hit(touchPosition p, unsigned x, unsigned y, unsigned w, unsigned h) {
    return p.px >= x && p.px < x + w && p.py >= y && p.py < y + h;
}

static bool loadPalettes(void) {
    if (palettesLoaded) return true;
    if (!xtremeReadPalettes(VANILLA_ROM, &defaults)) {
        snprintf(status, sizeof(status), "Falta vanilla.gbc en la SD");
        return false;
    }
    memcpy(view.settings.colors, defaults.colors, sizeof(defaults.colors));
    return palettesLoaded = true;
}

static void generate(void* unused) {
    (void) unused;
    uint8_t* bytes = xtremeReadRandomizerRom(VANILLA_ROM);
    if (!bytes) {
        snprintf(generationError, sizeof(generationError), "Se requiere la ROM limpia de 1 MiB");
        return;
    }
    struct XtremeGeneratedRom result = {0};
    generated = xtremeGenerateRandomizer(bytes, &view.settings, entropy, &result,
        generationError, sizeof(generationError));
    if (generated) {
        char path[96];
        generated = xtremeWriteRandomizer(&result, entropy, path, sizeof(path));
        if (generated) {
            const char* name = strrchr(path, '/') + 1;
            snprintf(generatedPath, sizeof(generatedPath), "%s%s", XTREME_PATH, name);
            FILE* last = fopen(XTREME_PATH "randomizer-last.txt", "w");
            if (last) {
                fputs(name, last);
                fclose(last);
            }
        } else {
            snprintf(generationError, sizeof(generationError), "No se pudo guardar la ROM");
        }
    }
    free(result.seed);
    free(result.data);
    free(bytes);
}

static bool startGeneration(void) {
    if (!loadPalettes()) return false;
    generated = false;
    generationError[0] = 0;
    entropy = svcGetSystemTick() ^ osGetTime();
    started = osGetTime();
    view.animation = 0;
    view.page = LAUNCH_LOADING;
    return true;
}

static bool updateGeneration(bool loadingDrawn) {
    if (!loadingDrawn) return false;
    if (!worker) {
        s32 priority = 0x30;
        svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
        if (priority < 0x3F) ++priority;
        worker = threadCreate(generate, NULL, 0x40000, priority, 0, false);
        if (!worker) {
            snprintf(status, sizeof(status), "No se pudo iniciar el generador");
            view.page = LAUNCH_OPTIONS;
            return true;
        }
    }
    if (osGetTime() - started < 650 || threadJoin(worker, 0) != 0) return false;
    threadFree(worker);
    worker = NULL;
    const char* message = generated ? "ROM generada. Toca Jugar." : generationError;
    snprintf(status, sizeof(status), "%.36s", message[0] ? message : "No se pudo generar");
    view.page = LAUNCH_OPTIONS;
    return true;
}

static void playFromMenu(LaunchGame play, const char* path, bool randomizer, bool automated) {
    touchMenuLeaveLauncher();
    const char* error = play(path, randomizer, automated);
    snprintf(status, sizeof(status), "%s", error ? error : "");
    touchMenuBegin(false);
}

static bool paletteInput(u32 pressed, u32 held, touchPosition touch) {
    if (pressed & KEY_B || ((pressed & KEY_TOUCH) && hit(touch, 14, 204, 102, 28))) {
        view.page = LAUNCH_OPTIONS;
        return true;
    }
    if (pressed & KEY_LEFT || ((pressed & KEY_TOUCH) && hit(touch, 17, 26, 34, 24))) {
        view.palette = (view.palette + RANDOMIZER_PALETTES - 1) % RANDOMIZER_PALETTES;
        return true;
    }
    if (pressed & KEY_RIGHT || ((pressed & KEY_TOUCH) && hit(touch, 268, 26, 34, 24))) {
        view.palette = (view.palette + 1) % RANDOMIZER_PALETTES;
        return true;
    }
    if ((pressed & KEY_TOUCH) && hit(touch, 162, 204, 144, 28)) {
        memcpy(view.settings.colors[view.palette], defaults.colors[view.palette], sizeof(defaults.colors[0]));
        return true;
    }
    for (unsigned i = 0; i < RANDOMIZER_COLORS; ++i) {
        if ((pressed & KEY_TOUCH) && hit(touch, 54 + 54 * i, 60, 28, 25)) {
            view.color = i;
            return true;
        }
    }
    for (unsigned i = 0; i < 3; ++i) {
        if ((held & KEY_TOUCH) && hit(touch, 93, 98 + 27 * i, 192, 20)) {
            uint16_t* color = &view.settings.colors[view.palette][view.color];
            const uint16_t changed = (*color & ~(31u << (5 * i))) | (((touch.px - 93) / 6) << (5 * i));
            if (changed == *color) return false;
            *color = changed;
            return true;
        }
    }
    return false;
}

static bool optionsInput(u32 pressed, touchPosition touch) {
    if (pressed & KEY_B || ((pressed & KEY_TOUCH) && hit(touch, 14, 204, 78, 28))) {
        view.page = LAUNCH_HOME;
        status[0] = 0;
        return true;
    }
    if (pressed & KEY_A || ((pressed & KEY_TOUCH) && hit(touch, 214, 170, 92, 23))) {
        xtremeSeedsOpen(&seeds, XTREME_PATH);
        view.page = LAUNCH_SEEDS;
        status[0] = 0;
        return true;
    }
    if (!(pressed & KEY_TOUCH)) return false;
    if (hit(touch, 14, 170, 92, 23)) {
        if (loadPalettes()) view.page = LAUNCH_PALETTES;
    } else if (hit(touch, 114, 170, 92, 23)) {
        startGeneration();
    } else if (hit(touch, 14, 144, 192, 23)) {
        view.settings.gear = (view.settings.gear + 1) % RANDOMIZER_GEAR_COUNT;
    } else if (hit(touch, 222, 144, 84, 23) && view.settings.gear == RANDOMIZER_GEAR_CUSTOM) {
        view.page = LAUNCH_GEAR;
    } else {
        for (unsigned i = 0; i < 7; ++i) {
            if (hit(touch, 14, 28 + 16 * i, 292, 15)) {
                view.settings.options ^= 1u << i;
                status[0] = 0;
                return true;
            }
        }
        return false;
    }
    return true;
}

void launcherRun(LaunchGame play, bool automatedGeneration) {
    view.status = status;
    view.seeds = &seeds;
    touchMenuBegin(false);
    bool dirty = true, loadingDrawn = false;
    if (automatedGeneration && !startGeneration()) automatedGeneration = false;
    while (aptMainLoop()) {
        hidScanInput();
        const u32 pressed = hidKeysDown(), held = hidKeysHeld();
        touchPosition touch = {0};
        if (held & KEY_TOUCH) hidTouchRead(&touch);
        if (view.page != LAUNCH_LOADING && (pressed & KEY_START)) break;
        switch (view.page) {
        case LAUNCH_HOME:
            if ((pressed & KEY_A) || ((pressed & KEY_TOUCH) && hit(touch, 32, 46, 256, 47))) {
                playFromMenu(play, VANILLA_ROM, false, false);
                dirty = true;
            } else if ((pressed & KEY_B) || ((pressed & KEY_TOUCH) && hit(touch, 32, 103, 256, 47))) {
                view.page = LAUNCH_OPTIONS;
                status[0] = 0;
                dirty = true;
            }
            break;
        case LAUNCH_OPTIONS:
            dirty |= optionsInput(pressed, touch);
            break;
        case LAUNCH_SEEDS: {
            const enum XtremeSeedAction action = xtremeSeedsInput(&seeds, pressed, touch.px, touch.py);
            if (action == SEED_BACK) view.page = LAUNCH_OPTIONS;
            if (action == SEED_PLAY) {
                char path[SEED_PATH_SIZE];
                if (xtremeSeedPath(&seeds, path)) {
                    playFromMenu(play, path, true, false);
                    xtremeSeedsOpen(&seeds, XTREME_PATH);
                    if (status[0]) seeds.status = status;
                }
            }
            dirty |= action != SEED_NONE;
            break;
        }
        case LAUNCH_PALETTES:
            dirty |= paletteInput(pressed, held, touch);
            break;
        case LAUNCH_GEAR:
            if ((pressed & KEY_B) || ((pressed & KEY_TOUCH) && hit(touch, 104, 204, 112, 28))) {
                view.page = LAUNCH_OPTIONS;
                dirty = true;
            } else if (pressed & KEY_TOUCH) {
                for (unsigned column = 0; column < 2; ++column) {
                    for (unsigned row = 0; row < 8; ++row) {
                        if (!hit(touch, 10 + 160 * column, 36 + 17 * row, 148, 16)) continue;
                        const unsigned item = column ? 4 + row : row < 4 ? row : 8 + row;
                        view.settings.customGear ^= 1u << item;
                        dirty = true;
                    }
                }
            }
            break;
        case LAUNCH_LOADING: {
            const unsigned step = (osGetTime() - started) / 160;
            if (step != view.animation) { view.animation = step; dirty = true; }
            if (updateGeneration(loadingDrawn)) {
                loadingDrawn = false;
                dirty = true;
                if (automatedGeneration) {
                    automatedGeneration = false;
                    if (generated) playFromMenu(play, generatedPath, true, true);
                }
            }
            break;
        }
        }
        if (dirty && touchMenuLaunch(&view)) {
            dirty = false;
            if (view.page == LAUNCH_LOADING) loadingDrawn = true;
        }
        gspWaitForVBlank();
    }
    if (worker) {
        threadJoin(worker, UINT64_MAX);
        threadFree(worker);
        worker = NULL;
    }
    touchMenuLeaveLauncher();
    touchMenuEnd();
    xtremeSeedsClose(&seeds);
}
