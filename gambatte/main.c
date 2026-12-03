#include <3ds.h>
#include "touch-menu.h"
#include "launcher.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mgba-util/crc32.h>
#include "xtreme-refill-patch.h"
#include "libretro.h"

#define APP_PATH XTREME_PATH
extern unsigned xtreme_gambatte_selector(unsigned* cursor);
extern void xtreme_gambatte_pickups(uint8_t* events);
#define PCM_SAMPLES 512
#define PCM_BUFFERS 4
#define HISTOGRAM_SIZE 101

enum { GB_WIDTH = 160, GB_HEIGHT = 144, TOP_WIDTH = 400, TOP_HEIGHT = 240,
       GAME_WIDTH = TOP_HEIGHT * GB_WIDTH / GB_HEIGHT, GAME_LEFT = (TOP_WIDTH - GAME_WIDTH) / 2 };

static const uint16_t* video;
static uint16_t image[GB_WIDTH * GB_HEIGHT];
static uint16_t keys;
static bool newImage, audioEnabled;
static unsigned replacedImages;
static unsigned clearTopFrames;
static bool touchReady;
static struct {
    uint8_t left, right, weight;
} scaleColumns[GAME_WIDTH];
static ndspWaveBuf waves[PCM_BUFFERS];
static int16_t* pcm;
static unsigned pcmSlot, pcmOffset, droppedBlocks;

u32 __ctru_heap_size = 0x02400000;
u32 __ctru_linear_heap_size = 0x01400000;

static bool environment(unsigned command, void* data) {
    switch (command) {
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        *(bool*) data = true;
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *(bool*) data = false;
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return *(enum retro_pixel_format*) data == RETRO_PIXEL_FORMAT_RGB565;
    default:
        return false;
    }
}

static void videoFrame(const void* data, unsigned w, unsigned h, size_t pitch) {
    const size_t rowBytes = GB_WIDTH * sizeof(*image);
    if (!data || w != GB_WIDTH || h != GB_HEIGHT || pitch < rowBytes) return;
    for (unsigned y = 0; y < GB_HEIGHT; ++y) memcpy(&image[y * GB_WIDTH], (const uint8_t*) data + y * pitch, rowBytes);
    video = image;
    if (newImage) ++replacedImages;
    newImage = true;
}

static void initVideoScale(void) {
    for (unsigned x = 0; x < GAME_WIDTH; ++x) {
        // Sample the same virtual 2x image that mGBA's Linear (2x) mode uses.
        const unsigned position = (2 * x + 1) * GB_WIDTH * 2 - GAME_WIDTH;
        const unsigned texel = position / (2 * GAME_WIDTH);
        scaleColumns[x].left = texel / 2;
        scaleColumns[x].right = (texel + 1) / 2;
        scaleColumns[x].weight = (position % (2 * GAME_WIDTH) * 32 + GAME_WIDTH) / (2 * GAME_WIDTH);
    }
}

static inline uint16_t mix565(unsigned a, unsigned b, unsigned weight) {
    // B, R and G occupy separate lanes with room for a 5-bit weight.
    a = (a & 0xF81F) | ((a & 0x07E0) << 16);
    b = (b & 0xF81F) | ((b & 0x07E0) << 16);
    const unsigned mixed = (a * (32 - weight) + b * weight + 0x02008010) >> 5;
    return (mixed & 0xF81F) | ((mixed >> 16) & 0x07E0);
}

static void drawGameImage(uint16_t* fb, const uint16_t* pixels) {
    for (unsigned x = 0; x < GAME_WIDTH; ++x) {
        const unsigned left = scaleColumns[x].left;
        const unsigned right = scaleColumns[x].right;
        const unsigned weight = scaleColumns[x].weight;
        uint16_t* column = fb + (GAME_LEFT + x) * TOP_HEIGHT;
        const uint16_t* source = pixels + left;
        const bool blend = left != right;
        for (int y = TOP_HEIGHT - 1; y >= 4; y -= 5, source += 3 * GB_WIDTH) {
            const unsigned a = blend ? mix565(source[0], source[1], weight) : source[0];
            const unsigned b = blend ? mix565(source[GB_WIDTH], source[GB_WIDTH + 1], weight) : source[GB_WIDTH];
            const unsigned c = blend ? mix565(source[2 * GB_WIDTH], source[2 * GB_WIDTH + 1], weight) : source[2 * GB_WIDTH];
            // At 144 -> 240, three source rows produce five LCD rows.
            column[y] = a;
            column[y - 1] = mix565(a, b, 10);
            column[y - 2] = b;
            column[y - 3] = mix565(b, c, 22);
            column[y - 4] = c;
        }
    }
}

static bool present(void) {
    if (!newImage || !video) return false;
    uint16_t* fb = (uint16_t*) gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    const size_t bytes = TOP_WIDTH * TOP_HEIGHT * sizeof(*fb);
    if (clearTopFrames) {
        memset(fb, 0, bytes);
        --clearTopFrames;
    }
    drawGameImage(fb, video);
    GSPGPU_FlushDataCache(fb, bytes);
    gfxScreenSwapBuffers(GFX_TOP, false);
    newImage = false;
    return true;
}

static uint64_t waitUntil(uint64_t deadline) {
    uint64_t now = svcGetSystemTick();
    while (now < deadline) {
        const uint64_t delay = deadline - now;
        svcSleepThread((delay * 1000000000ULL + SYSCLOCK_ARM11 - 1) / SYSCLOCK_ARM11);
        now = svcGetSystemTick();
    }
    return now;
}

static void startAudio(double rate) {
    if (!audioEnabled) return;
    ndspChnWaveBufClear(0);
    ndspChnReset(0);
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
    ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
    ndspChnSetRate(0, rate);
    memset(waves, 0, sizeof(waves));
    for (unsigned i = 0; i < PCM_BUFFERS; ++i) {
        waves[i].data_pcm16 = pcm + i * PCM_SAMPLES * 2;
        waves[i].nsamples = PCM_SAMPLES;
    }
    pcmSlot = pcmOffset = droppedBlocks = 0;
}

static size_t audioBatch(const int16_t* samples, size_t count) {
    if (!audioEnabled) return count;
    size_t offset = 0;
    while (offset < count) {
        ndspWaveBuf* wave = &waves[pcmSlot];
        if (wave->status == NDSP_WBUF_QUEUED || wave->status == NDSP_WBUF_PLAYING) {
            ++droppedBlocks;
            break;
        }
        size_t copy = PCM_SAMPLES - pcmOffset;
        if (copy > count - offset) copy = count - offset;
        memcpy(wave->data_pcm16 + pcmOffset * 2, samples + offset * 2, copy * 2 * sizeof(*samples));
        offset += copy;
        pcmOffset += copy;
        if (pcmOffset == PCM_SAMPLES) {
            DSP_FlushDataCache(wave->data_pcm16, PCM_SAMPLES * 2 * sizeof(*samples));
            ndspChnWaveBufAdd(0, wave);
            pcmSlot = (pcmSlot + 1) % PCM_BUFFERS;
            pcmOffset = 0;
        }
    }
    return count;
}

static void audioSample(int16_t left, int16_t right) {
    const int16_t stereo[] = { left, right };
    audioBatch(stereo, 1);
}

static void pollInput(void) {}
static int16_t inputState(unsigned port, unsigned device, unsigned index, unsigned button) {
    if (port || device != RETRO_DEVICE_JOYPAD || index || button >= 16) return 0;
    return (keys >> button) & 1;
}

static uint16_t mapKeys(uint32_t held) {
    static const uint32_t physical[] = { KEY_B, KEY_Y, KEY_SELECT, KEY_START, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_A };
    uint16_t result = 0;
    for (unsigned i = 0; i < sizeof(physical) / sizeof(*physical); ++i) {
        if (held & physical[i]) result |= 1u << i;
    }
    return result;
}

static uint16_t replayKeys(unsigned frame) {
    if (frame < 420) return frame >= 120 && frame % 30 == 0 ? KEY_START : 0;
    uint32_t held = frame % 360 < 300 ? KEY_RIGHT : KEY_LEFT;
    if (frame % 97 < 9) held |= KEY_A;
    if (frame % 17 == 0) held |= KEY_B;
    if (frame < 660 && frame % 29 == 0) held |= KEY_START;
    return mapKeys(held);
}

static void* loadRom(const char* path, size_t* size) {
    FILE* file = fopen(path, "rb");
    if (!file) return NULL;
    void* data = NULL;
    if (!fseek(file, 0, SEEK_END)) {
        const long length = ftell(file);
        if (length > 0 && length <= 8 * 1024 * 1024 && !fseek(file, 0, SEEK_SET)) {
            data = malloc(length);
            if (data && fread(data, 1, length, file) == (size_t) length) *size = length;
            else { free(data); data = NULL; }
        }
    }
    fclose(file);
    return data;
}

static uint8_t* loadBattery(const char* romPath, char* savePath, size_t capacity, bool* incompatible) {
    const size_t length = strlen(romPath);
    if (length < 4 || length >= capacity) return NULL;
    memcpy(savePath, romPath, length - 4);
    memcpy(savePath + length - 4, ".sav", 5);
    uint8_t* sram = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    const size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    uint8_t* original = sram && size ? malloc(size) : NULL;
    if (!original) return NULL;
    FILE* file = fopen(savePath, "rb");
    if (file) {
        const bool valid = fread(original, 1, size, file) == size && fgetc(file) == EOF && !ferror(file);
        fclose(file);
        if (!valid) {
            *incompatible = true;
            free(original);
            return NULL;
        }
        memcpy(sram, original, size);
    }
    memcpy(original, sram, size);
    return original;
}

static bool writeBattery(const char* path, const uint8_t* original) {
    uint8_t* sram = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    const size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    if (!original || !sram || !size || !memcmp(original, sram, size)) return true;
    char temporary[104];
    const int count = snprintf(temporary, sizeof(temporary), "%s.part", path);
    if (count < 0 || (size_t) count >= sizeof(temporary)) return false;
    FILE* file = fopen(temporary, "wb");
    if (!file) return false;
    const bool written = fwrite(sram, 1, size, file) == size;
    return fclose(file) == 0 && written && rename(temporary, path) == 0;
}

static const char* run(const char* path, bool randomizer, bool automated) {
    size_t size = 0;
    void* data = loadRom(path, &size);
    if (!data) return randomizer ? "Falta una ROM del Randomizer" : "Falta vanilla.gbc en la SD";
    const bool xtreme = size >= 0x150 && !memcmp((const uint8_t*) data + 0x13F, "BM6E", 4);
    if (!xtreme) {
        free(data);
        return "ROM incompatible. Se requiere Mega Man Xtreme USA.";
    }
    const uint32_t checkpointCrc = automated ? 0 : doCrc32(data, size);
    if (!randomizer) {
        xtremeApplyRefillPatch(XTREME_PATH XTREME_REFILL_PATCH_NAME, data, size, NULL);
    }
    const struct retro_game_info game = { path, data, size, NULL };
    retro_init();
    if (!retro_load_game(&game)) {
        retro_deinit();
        free(data);
        return "Gambatte no pudo abrir la ROM";
    }
    const bool marked = !randomizer || automated || xtremeSeedMarkPlayed(XTREME_PATH, path);
    struct retro_system_av_info av;
    retro_get_system_av_info(&av);
    startAudio(av.timing.sample_rate);
    uint8_t* wram = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    const size_t wramSize = retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
    const struct InventoryGame inventory = { wram, wramSize, data, size, randomizer };
    struct Checkpoints history;
    checkpointsLoad(&history, automated ? NULL : APP_PATH, checkpointCrc);
    uint8_t pickupEvents[XTREME_STAGE_LOG_COUNT];
    xtreme_gambatte_pickups(pickupEvents);
    char savePath[96];
    bool incompatibleSave = false;
    uint8_t* originalSave = automated ? NULL : loadBattery(path, savePath, sizeof(savePath), &incompatibleSave);
    const uint8_t* sram = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    const size_t sramSize = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    uint64_t coreTicks = 0, frameTicks = 0;
    unsigned frame = 0, stageFrames = 0, over = 0, histogram[HISTOGRAM_SIZE] = {0};
    unsigned presented = 0, reanchors = 0;
    bool paused = false;
    const uint64_t framePeriod = (uint64_t) (SYSCLOCK_ARM11 / av.timing.fps + 0.5);
    uint64_t deadline = svcGetSystemTick();
    if (!touchReady) {
        consoleClear();
        printf("Gambatte / %s\nSELECT: pausa\nX: volver\n", randomizer ? "Randomizer" : "Vanilla");
    }
    video = NULL;
    newImage = false;
    clearTopFrames = 2;
    replacedImages = 0;
    if (touchReady) touchMenuBegin(randomizer);
    while (aptMainLoop() && (!automated || frame < 1200)) {
        hidScanInput();
        const uint32_t pressed = hidKeysDown();
        if (pressed & KEY_X) break;
        if (pressed & KEY_SELECT) {
            paused = !paused;
            const unsigned drops = droppedBlocks;
            startAudio(av.timing.sample_rate);
            droppedBlocks = drops;
            deadline = svcGetSystemTick();
        }
        if (touchReady && (pressed & KEY_TOUCH)) {
            touchPosition touch;
            hidTouchRead(&touch);
            if (touchMenuInput(touch, &inventory, &history) && paused) {
                paused = false;
                deadline = svcGetSystemTick();
            }
        }
        if (touchReady && automated) {
            if (frame == 600) touchMenuInput((touchPosition) { 78, 212 }, &inventory, &history);
            if (frame == 660 && randomizer) touchMenuInput((touchPosition) { 218, 212 }, &inventory, &history);
            if (frame == 720) touchMenuInput((touchPosition) { 28, 212 }, &inventory, &history);
            if (frame == 1100) touchMenuInput((touchPosition) { 270, 219 }, &inventory, &history);
            if (frame == 1170) touchMenuInput((touchPosition) { 28, 212 }, &inventory, &history);
        }
        if (paused) {
            if (touchReady) touchMenuDraw(&inventory, &history, true);
            present();
            gspWaitForVBlank();
            deadline = svcGetSystemTick();
            continue;
        }
        uint32_t held = hidKeysHeld() & ~KEY_SELECT;
        if (!automated && (held & (KEY_L | KEY_R)) && inventoryPlayable(inventory.ram, inventory.ramSize)) {
            if (inventorySimpleControls(inventory.ram, inventory.ramSize)) {
                held |= KEY_START;
            } else {
                const uint32_t shoulders = pressed & (KEY_L | KEY_R);
                if (shoulders == KEY_L || shoulders == KEY_R)
                    touchMenuCycleWeapon(&inventory, shoulders == KEY_L ? -1 : 1);
            }
        }
        keys = automated ? replayKeys(frame) : mapKeys(held);
        const uint64_t start = svcGetSystemTick();
        retro_run();
        const uint64_t coreTime = svcGetSystemTick() - start;
        deadline += framePeriod;
        uint64_t now = svcGetSystemTick();
        if (now > deadline + 2 * framePeriod) {
            // A long stall or applet should not trigger a burst of old frames.
            deadline = now;
            ++reanchors;
        }
        if (now < deadline + framePeriod) presented += present();
        checkpointsTrackSlot(&history, &inventory, sram, sramSize);
        checkpointsTrack(&history, &inventory);
        if (randomizer) {
            xtreme_gambatte_pickups(pickupEvents);
            for (unsigned i = 0; i < XTREME_STAGE_LOG_COUNT; ++i) history.stageLog.obtained[i] |= pickupEvents[i];
            xtremeLogFlush(&history.stageLog);
        }
        unsigned cursor = 0;
        const unsigned sp = xtreme_gambatte_selector(&cursor);
        history.selectedStage = sp && wramSize > 0x16FE
            ? xtremeSelectedStage(wram, sp, cursor >> 8, cursor & 255) : XTREME_NO_STAGE_LOG;
        if (touchReady) touchMenuDraw(&inventory, &history, false);
        const uint64_t elapsed = waitUntil(deadline) - start;
        if (wram && wramSize > 0xFA1 && wram[0xFA1] == 0x0A) {
            ++stageFrames;
            coreTicks += coreTime;
            frameTicks += elapsed;
            const unsigned bucket = coreTime / 268112;
            ++histogram[bucket < HISTOGRAM_SIZE ? bucket : HISTOGRAM_SIZE - 1];
            over += coreTime > framePeriod;
        }
        ++frame;
    }
    if (touchReady) touchMenuEnd();
    if (audioEnabled) ndspChnWaveBufClear(0);
    const bool checkpointsSaved = checkpointsSave(&history);
    xtremeLogFlush(&history.stageLog);
    const bool saved = writeBattery(savePath, originalSave);
    free(originalSave);
    retro_unload_game();
    retro_deinit();
    free(data);
    unsigned p95 = 0, count = histogram[0];
    while (p95 < HISTOGRAM_SIZE - 1 && (uint64_t) count * 100 < (uint64_t) stageFrames * 95) count += histogram[++p95];
    const char* output = randomizer ? APP_PATH "gambatte-tactil-randomizer.csv" : APP_PATH "gambatte-tactil-vanilla.csv";
    FILE* file = fopen(output, "w");
    if (file) {
        const double divisor = 268111.856 * (stageFrames ? stageFrames : 1);
        fprintf(file, "run_frames,stage_frames,core_mean_ms,frame_mean_ms,core_p95_ms_floor,core_late_frames,audio_enabled,audio_drops,sample_rate,touch_menu,presented_frames,replaced_frames,reanchors\n");
        fprintf(file, "%u,%u,%.3f,%.3f,%u,%u,%u,%u,%.2f,%u,%u,%u,%u\n", frame, stageFrames,
                coreTicks / divisor, frameTicks / divisor, p95, over, audioEnabled, droppedBlocks, av.timing.sample_rate,
                touchReady, presented, replacedImages, reanchors);
        fclose(file);
    }
    if (incompatibleSave) return "El archivo .sav es incompatible";
    if (!saved) return "No se pudo guardar la partida";
    if (!checkpointsSaved) return "No se guardaron los checkpoints";
    return marked ? NULL : "No se pudo guardar la ultima jugada";
}

int main(void) {
    // Software RGB565 on the top LCD. Citro2D outputs RGB8 to the bottom LCD.
    gfxInit(GSP_RGB565_OES, GSP_BGR8_OES, false);
    gfxSetDoubleBuffering(GFX_TOP, true);
    initVideoScale();
    consoleInit(GFX_BOTTOM, NULL);
    touchReady = touchMenuInit();
    audioEnabled = R_SUCCEEDED(ndspInit());
    if (audioEnabled) {
        pcm = linearAlloc(PCM_BUFFERS * PCM_SAMPLES * 2 * sizeof(*pcm));
        if (!pcm) { ndspExit(); audioEnabled = false; }
    }
    retro_set_environment(environment);
    retro_set_video_refresh(videoFrame);
    retro_set_audio_sample(audioSample);
    retro_set_audio_sample_batch(audioBatch);
    retro_set_input_poll(pollInput);
    retro_set_input_state(inputState);
    bool automatedGeneration = false;
    FILE* replay = fopen(APP_PATH "gambatte-replay.txt", "r");
    if (replay) {
        const int mode = fgetc(replay);
        fclose(replay);
        if (mode == '0' || mode == '1') run(mode == '1' ? RANDOMIZER_ROM : VANILLA_ROM, mode == '1', true);
        automatedGeneration = mode == '2';
    }
    if (touchReady) launcherRun(run, automatedGeneration);
    else while (aptMainLoop()) {
        puts("\nA: Vanilla   B: Randomizer\nSTART: salir");
        do {
            gspWaitForVBlank();
            hidScanInput();
        } while (aptMainLoop() && !(hidKeysDown() & (KEY_START | KEY_A | KEY_B)));
        const uint32_t pressed = hidKeysDown();
        if (!aptMainLoop() || (pressed & KEY_START)) break;
        if (pressed & (KEY_A | KEY_B)) {
            const bool randomizer = pressed & KEY_B;
            const char* error = run(randomizer ? RANDOMIZER_ROM : VANILLA_ROM, randomizer, false);
            if (error) puts(error);
        }
    }
    if (audioEnabled) { ndspExit(); linearFree(pcm); }
    if (touchReady) touchMenuFree();
    gfxExit();
    return 0;
}
