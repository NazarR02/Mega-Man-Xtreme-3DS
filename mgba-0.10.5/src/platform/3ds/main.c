/* Copyright (c) 2013-2015 Jeffrey Pfau
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include <mgba/core/blip_buf.h>
#include <mgba/core/core.h>
#ifdef M_CORE_GBA
#include <mgba/gba/interface.h>
#include <mgba/internal/gba/gba.h>
#include <mgba/internal/gba/input.h>
#endif
#ifdef M_CORE_GB
#include <mgba/internal/gb/gb.h>
#include <mgba/internal/sm83/sm83.h>
#endif
#include "feature/gui/gui-runner.h"
#include <mgba-util/gui.h>
#include <mgba-util/gui/file-select.h>
#include <mgba-util/gui/font.h>
#include <mgba-util/gui/menu.h>
#include <mgba-util/math.h>
#include <mgba-util/memory.h>
#include <mgba-util/vfs.h>

#include <mgba-util/platform/3ds/3ds-vfs.h>
#include <mgba-util/threading.h>
#include "ctr-gpu.h"
#include "xtreme-randomizer.h"
#include "xtreme-seeds.h"
#include "xtreme-selector-audio.h"
#include "xtreme_background.h"
#include "xtreme_launch_header.h"
#include "xtreme_launch_logo.h"
#include "xtreme_running_x.h"
#include "xtreme_weapons.h"
#include "xtreme_armor.h"
#include "xtreme_shotokan.h"
#include "xtreme_zero_icons.h"
#include "xtreme_config_normal.h"
#include "xtreme_config_simple.h"
#include "xtreme-controls.h"
#include "xtreme-palette-preview.h"
#include "xtreme-refill-patch.h"
#include "xtreme-slots.h"
#include "xtreme-stage-log.h"
#include "xtreme_bar.h"
#include "xtreme_keys_button.h"
#include "xtreme_checkpoints_button.h"
#include "xtreme_stage_log_button.h"
#include "xtreme_sigma_logo.h"
#include "xtreme_weapon_icons.h"
#include "xtreme_tanks.h"
#include "xtreme_helmet.h"
#include "xtreme_body.h"
#include "xtreme_arms.h"
#include "xtreme_boots.h"
#include <tex3ds.h>

#include <3ds.h>
#include <3ds/gpu/gx.h>

mLOG_DECLARE_CATEGORY(GUI_3DS);
mLOG_DEFINE_CATEGORY(GUI_3DS, "3DS", "gui.3ds");

static enum ScreenMode {
	SM_PA_BOTTOM,
	SM_AF_BOTTOM,
	SM_SF_BOTTOM,
	SM_PA_TOP,
	SM_AF_TOP,
	SM_SF_TOP,
	SM_MAX
} screenMode = SM_PA_TOP;

static enum FilterMode {
	FM_NEAREST,
	FM_LINEAR_1x,
	FM_LINEAR_2x,
	FM_MAX
} filterMode = FM_LINEAR_2x;

static enum DarkenMode {
	DM_NATIVE,
	DM_MULT,
	DM_MULT_SCALE,
	DM_MULT_SCALE_BIAS,
	DM_MAX
} darkenMode = DM_NATIVE;

#define _3DS_INPUT 0x3344534B

#define AUDIO_SAMPLES 384
#define DSP_BUFFERS 4

static struct m3DSRotationSource {
	struct mRotationSource d;
	accelVector accel;
	angularRate gyro;
} rotation;

static struct m3DSImageSource {
	struct mImageSource d;
	Handle handles[2];
	u32 bufferSize;
	u32 transferSize;
	void* buffer;
	unsigned cam;
} camera;

static enum {
	NO_SOUND,
	DSP_SUPPORTED
} hasSound;

// TODO: Move into context
static color_t* outputBuffer = NULL;
static color_t* screenshotBuffer = NULL;
static struct mAVStream stream;
static int16_t* audioLeft = 0;
static C3D_Tex outputTexture[2];
enum InventoryPage { PAGE_WEAPONS, PAGE_ARMOR, PAGE_CONFIG, PAGE_ZERO, PAGE_KEYS, PAGE_CHECKPOINTS };
extern uint8_t xtremeGbPickupEvents[8];
static struct XtremeStageLog stageLog;
static struct XtremeLogRow stageLogRows[4];
static unsigned selectedStage = XTREME_NO_STAGE_LOG, stageLogCount;
static bool stageLogOpen;
enum MenuTexture {
	MENU_BACKGROUND, MENU_LAUNCH_HEADER, MENU_LAUNCH_LOGO, MENU_RUNNING_X, MENU_WEAPONS, MENU_ARMOR, MENU_SHOTOKAN, MENU_NORMAL, MENU_SIMPLE,
	MENU_BAR, MENU_KEYS_BUTTON, MENU_CHECKPOINTS_BUTTON, MENU_STAGE_LOG_BUTTON, MENU_SIGMA_LOGO, MENU_ZERO_ICONS, MENU_WEAPON_ICONS, MENU_TANKS,
	MENU_HELMET, MENU_BODY, MENU_ARMS, MENU_BOOTS,
	MENU_TEXTURE_COUNT
};
static C3D_Tex inventoryTextures[MENU_TEXTURE_COUNT];
static Tex3DS_Texture inventoryRegions[MENU_TEXTURE_COUNT];
static enum InventoryPage inventoryPage;
// Number of spawn records indexed by D35F and D366 in bank 1F:7498.
static const uint8_t checkpointCounts[] = { 5, 5, 6, 5, 6, 6, 5, 5, 6, 5, 29, 29, 6 };
static uint32_t visitedCheckpoints[sizeof(checkpointCounts)];
static uint32_t savedCheckpoints[sizeof(checkpointCounts)];
static char checkpointPath[96];
static struct XtremeSlots checkpointSlots;
static unsigned checkpointSlot;
static uint32_t checkpointRomCrc;
static unsigned checkpointStage, checkpointCount, currentCheckpoint;
static struct {
	unsigned armor, weapon, zeroSkills, zeroEnergy, bossKeys, sigmaKeys;
	bool shotokan;
	unsigned tank[4], ammo[9];
	uint16_t bossKeyColors[8];
	bool unlocked[9], simple, inStage, canEscape;
} inventory;
static C3D_Tex inventoryDigits;
static bool inventoryDigitsReady;
static int activeOutputTexture = 0;
static ndspWaveBuf dspBuffer[DSP_BUFFERS];
static int bufferId = 0;
static Result audioInitResult;
static bool frameLimiter = true;
static u32 frameCounter;

static C3D_RenderTarget* topScreen[2];
static C3D_RenderTarget* bottomScreen[2];
static int doubleBuffer = 0;
static bool frameStarted = false;

static C3D_RenderTarget* upscaleBuffer;
static C3D_Tex upscaleBufferTex;
static bool interframeBlending = false;
static bool sgbCrop = false;

static bool core2;

static bool _initGpu(void) {
	if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
		return false;
	}

	if (gfxIsWide()) {
		topScreen[0] = C3D_RenderTargetCreate(240, 800, GPU_RB_RGB8, 0);
		topScreen[1] = C3D_RenderTargetCreate(240, 800, GPU_RB_RGB8, 0);
	} else {
		topScreen[0] = C3D_RenderTargetCreate(240, 400, GPU_RB_RGB8, 0);
		topScreen[1] = C3D_RenderTargetCreate(240, 400, GPU_RB_RGB8, 0);
	}
	bottomScreen[0] = C3D_RenderTargetCreate(240, 320, GPU_RB_RGB8, 0);
	bottomScreen[1] = C3D_RenderTargetCreate(240, 320, GPU_RB_RGB8, 0);
	if (!topScreen[0] || !topScreen[1] || !bottomScreen[0] || !bottomScreen[1]) {
		return false;
	}

	C3D_FrameBegin(0);
	C3D_FrameDrawOn(bottomScreen[0]);
	C3D_RenderTargetClear(bottomScreen[0], C3D_CLEAR_COLOR, 0, 0);
	C3D_FrameDrawOn(topScreen[0]);
	C3D_RenderTargetClear(topScreen[0], C3D_CLEAR_COLOR, 0, 0);
	C3D_RenderTargetSetOutput(topScreen[0], GFX_TOP, GFX_LEFT, GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8));
	C3D_RenderTargetSetOutput(bottomScreen[0], GFX_BOTTOM, GFX_LEFT, GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8));
	C3D_FrameEnd(0);

	if (!C3D_TexInitVRAM(&upscaleBufferTex, 512, 512, GPU_RGB8)) {
		return false;
	}
	upscaleBuffer = C3D_RenderTargetCreateFromTex(&upscaleBufferTex, GPU_TEXFACE_2D, 0, 0);
	if (!upscaleBuffer) {
		return false;
	}

	C3D_FrameBegin(0);
	C3D_FrameDrawOn(upscaleBuffer);
	C3D_RenderTargetClear(upscaleBuffer, C3D_CLEAR_COLOR, 0, 0);
	C3D_FrameEnd(0);

	return ctrInitGpu();
}

static void _resetAudioQueue(void) {
	if (hasSound != DSP_SUPPORTED) return;
	ndspChnWaveBufClear(0);
	memset(dspBuffer, 0, sizeof(dspBuffer));
	for (unsigned i = 0; i < DSP_BUFFERS; ++i) {
		dspBuffer[i].data_pcm16 = &audioLeft[AUDIO_SAMPLES * i * 2];
	}
	bufferId = 0;
}

static void _cleanup(void) {
	ctrDeinitGpu();

	if (outputBuffer) {
		linearFree(outputBuffer);
		outputBuffer = NULL;
	}
	if (screenshotBuffer) {
		linearFree(screenshotBuffer);
		screenshotBuffer = NULL;
	}

	C3D_RenderTargetDelete(topScreen[0]);
	C3D_RenderTargetDelete(topScreen[1]);
	C3D_RenderTargetDelete(bottomScreen[0]);
	C3D_RenderTargetDelete(bottomScreen[1]);
	C3D_RenderTargetDelete(upscaleBuffer);
	C3D_TexDelete(&upscaleBufferTex);
	C3D_TexDelete(&outputTexture[0]);
	C3D_TexDelete(&outputTexture[1]);
	for (unsigned i = 0; i < MENU_TEXTURE_COUNT; ++i) {
		if (inventoryRegions[i]) {
			Tex3DS_TextureFree(inventoryRegions[i]);
			C3D_TexDelete(&inventoryTextures[i]);
		}
	}
	if (inventoryDigits.data) C3D_TexDelete(&inventoryDigits);
	C3D_Fini();

	gfxExit();

	if (hasSound == DSP_SUPPORTED) {
		_resetAudioQueue();
		ndspExit();
		linearFree(audioLeft);
	}

	camExit();
	ptmuExit();
	mcuHwcExit();
}

static void _map3DSKey(struct mInputMap* map, int ctrKey, int key) {
	mInputBindKey(map, _3DS_INPUT, __builtin_ctz(ctrKey), key);
}

static void _postAudioBuffer(struct mAVStream* stream, blip_t* left, blip_t* right);

static void _drawStart(void) {
	if (frameStarted) {
		return;
	}
	frameStarted = true;

	int screen = screenMode >= SM_PA_TOP ? GSP_SCREEN_TOP : GSP_SCREEN_BOTTOM;
	if (frameLimiter) {
		u32 oldFrame = frameCounter;
		frameCounter = C3D_FrameCounter(screen);
		while (oldFrame == frameCounter) {
			gspWaitForAnyEvent();
			frameCounter = C3D_FrameCounter(screen);
		}
	} else {
		frameCounter = C3D_FrameCounter(screen);
	}
	C3D_FrameBegin(0);
	ctrStartFrame();

	C3D_FrameDrawOn(bottomScreen[doubleBuffer]);
	C3D_RenderTargetClear(bottomScreen[doubleBuffer], C3D_CLEAR_COLOR, 0, 0);
	C3D_FrameDrawOn(topScreen[doubleBuffer]);
	C3D_RenderTargetClear(topScreen[doubleBuffer], C3D_CLEAR_COLOR, 0, 0);
}

static void _drawEnd(void) {
	if (!frameStarted) {
		return;
	}
	ctrEndFrame();
	C3D_RenderTargetSetOutput(topScreen[doubleBuffer], GFX_TOP, GFX_LEFT, GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8));
	C3D_RenderTargetSetOutput(bottomScreen[doubleBuffer], GFX_BOTTOM, GFX_LEFT, GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8));
	C3D_FrameEnd(0);
	frameStarted = false;

	doubleBuffer ^= 1;
}

static int _batteryState(void) {
	u8 charge;
	u8 adapter;
	PTMU_GetBatteryChargeState(&adapter);

	int state = 0;
	if (R_SUCCEEDED(MCUHWC_GetBatteryLevel(&charge))) {
		charge |= BATTERY_PERCENTAGE_VALID;
	} else {
		PTMU_GetBatteryLevel(&charge);
		if (charge > 0) {
			--charge;
		}
	}
	if (adapter) {
		state |= BATTERY_CHARGING;
	}
	return state | charge;
}

static void _guiPrepare(void) {
	C3D_FrameDrawOn(bottomScreen[doubleBuffer]);
	ctrSetViewportSize(320, 240, true);
}

static void _guiFinish(void) {
	ctrFlushBatch();
}

static const char* const xtremePaths[] = {
	"/3ds/xtreme-emulator/vanilla.gbc",
	"/3ds/xtreme-emulator/randomizer.gbc",
};
static int xtremeMode = -1;
static const char* seedToMark;
static bool seedMarkFailed;
static char captureStatus[64];
static bool xtremePaused;
// Compare the game's rendered pixels before scaling or drawing the touch UI.
static void _captureGameFrame(struct mGUIRunner* runner) {
	unsigned width, height;
	runner->core->desiredVideoDimensions(runner->core, &width, &height);
	if (!width || width > 256 || !height || height > 224) {
		snprintf(captureStatus, sizeof(captureStatus), "Resolucion no disponible");
		return;
	}
	const char* outputPath = xtremeMode == 1
		? "sdmc:/3ds/xtreme-emulator/randomizer-frame.ppm"
		: "sdmc:/3ds/xtreme-emulator/vanilla-frame.ppm";
	const char* referencePath = xtremeMode == 1
		? "sdmc:/3ds/xtreme-emulator/randomizer-reference.ppm"
		: "sdmc:/3ds/xtreme-emulator/vanilla-reference.ppm";
	FILE* capture = fopen(outputPath, "wb");
	if (!capture) {
		snprintf(captureStatus, sizeof(captureStatus), "Error al abrir la captura");
		return;
	}
	FILE* reference = fopen(referencePath, "rb");
	char header[32];
	int headerSize = snprintf(header, sizeof(header), "P6\n%u %u\n255\n", width, height);
	bool written = fwrite(header, 1, headerSize, capture) == (size_t) headerSize;
	char referenceHeader[sizeof(header)];
	bool comparable = reference &&
		fread(referenceHeader, 1, headerSize, reference) == (size_t) headerSize &&
		!memcmp(referenceHeader, header, headerSize);
	unsigned different = 0;
	const color_t* captured = outputBuffer;
	for (unsigned y = 0; y < height; ++y) {
		uint8_t row[256 * 3];
		uint8_t expected[sizeof(row)];
		for (unsigned x = 0; x < width; ++x) {
			const unsigned color = captured[y * 256 + x];
			const unsigned red = (color >> 11) & 31;
			const unsigned green = (color >> 5) & 63;
			const unsigned blue = color & 31;
			row[3 * x] = (red << 3) | (red >> 2);
			row[3 * x + 1] = (green << 2) | (green >> 4);
			row[3 * x + 2] = (blue << 3) | (blue >> 2);
		}
		written = fwrite(row, 1, width * 3, capture) == width * 3 && written;
		if (comparable && fread(expected, 1, width * 3, reference) == width * 3) {
			for (unsigned x = 0; x < width; ++x)
				different += memcmp(&row[3 * x], &expected[3 * x], 3) != 0;
		} else {
			comparable = false;
		}
	}
	if (comparable && (fgetc(reference) != EOF || ferror(reference))) comparable = false;
	if (reference) fclose(reference);
	if (fclose(capture) || !written) {
		snprintf(captureStatus, sizeof(captureStatus), "Error al guardar la captura");
	} else if (comparable) {
		snprintf(captureStatus, sizeof(captureStatus), "%u / %u pixeles distintos",
			different, width * height);
	} else {
		snprintf(captureStatus, sizeof(captureStatus), "Captura guardada. Sin referencia valida");
	}
}

static void _drawMenuQuad(enum MenuTexture index, int sx, int sy, int sw, int sh,
		int x, int y, int width, int height, uint32_t color) {
	if (!inventoryRegions[index]) return;
	const Tex3DS_SubTexture* region = Tex3DS_GetSubTexture(inventoryRegions[index], 0);
	if (!region) return;
	C3D_Tex* texture = &inventoryTextures[index];
	ctrActivateTexture(texture);
	ctrAddRectEx(color, x, y + height, width, -height,
		region->left * texture->width + sx,
		region->bottom * texture->height + region->height - sy - sh,
		sw, sh, 0);
}

static void _drawMenuRegion(enum MenuTexture index, int sx, int sy,
		int width, int height, int x, int y) {
	_drawMenuQuad(index, sx, sy, width, height, x, y, width, height, 0xFFFFFFFF);
	ctrFlushBatch();
}

static void _menuRect(int x, int y, int width, int height, uint32_t color) {
	// White pixel from the weapons panel texture.
	_drawMenuQuad(MENU_WEAPONS, 183, 2, 1, 1, x, y, width, height, color);
}

static uint32_t _menuRgb555(uint16_t color) {
	unsigned r = color & 31;
	unsigned g = (color >> 5) & 31;
	unsigned b = (color >> 10) & 31;
	return 0xFF000000 | ((b << 3 | b >> 2) << 16) | ((g << 3 | g >> 2) << 8) | (r << 3 | r >> 2);
}

static const uint32_t inventoryYellow = 0xFF00DFFF;

static void _menuSelection(int x, int y, int width, int height, int thickness) {
	_menuRect(x, y, width, thickness, inventoryYellow);
	_menuRect(x, y + height - thickness, width, thickness, inventoryYellow);
	_menuRect(x, y + thickness, thickness, height - 2 * thickness, inventoryYellow);
	_menuRect(x + width - thickness, y + thickness, thickness, height - 2 * thickness, inventoryYellow);
	ctrFlushBatch();
}

static void _drawInventoryNumber(unsigned amount, int center, int y, int scale) {
	if (!inventoryDigitsReady) return;
	char number[4];
	const int count = snprintf(number, sizeof(number), "%u", amount);
	if (count < 1 || count >= (int) sizeof(number)) return;
	ctrActivateTexture(&inventoryDigits);
	const int size = 8 * scale;
	for (int i = 0; i < count; ++i) {
		const int x = center - size * count / 2 + size * i;
		ctrAddRectEx(0xFFFFFFFF, x, y + size, size, -size, 8 * (number[i] - '0'), 0, 8, 8, 0);
	}
	ctrFlushBatch();
}

static void _loadInventoryDigits(struct mCore* core) {
	if (!inventoryDigits.data && !C3D_TexInit(&inventoryDigits, 128, 8, GPU_RGBA8)) return;
	C3D_TexSetFilter(&inventoryDigits, GPU_NEAREST, GPU_NEAREST);
	uint32_t* pixels = inventoryDigits.data;
	// Citro3D textures interleave X and Y bits within each 8x8 block.
	static const unsigned interleaved[] = { 0, 1, 4, 5, 16, 17, 20, 21 };
	for (unsigned digit = 0; digit < 10; ++digit) {
		for (unsigned row = 0; row < 8; ++row) {
			const unsigned address = 0x6C1A + 16 * digit + 2 * row;
			const unsigned ink = core->rawRead8(core, address, 5);
			const unsigned shadow = core->rawRead8(core, address + 1, 5);
			for (unsigned col = 0; col < 8; ++col) {
				const unsigned bit = 0x80 >> col;
				const unsigned offset = 64 * digit + 2 * interleaved[row] + interleaved[col];
				pixels[offset] = ink & bit ? 0xFFFFFFFF : shadow & bit ? 0x4B7089FF : 0;
			}
		}
	}
	C3D_TexFlush(&inventoryDigits);
	inventoryDigitsReady = true;
}

static void _drawMenuTexture(enum MenuTexture index, int y) {
	if (!inventoryRegions[index]) return;
	const Tex3DS_SubTexture* region = Tex3DS_GetSubTexture(inventoryRegions[index], 0);
	if (region) _drawMenuRegion(index, 0, 0, region->width, region->height, 0, y);
}

enum { CONFIG_WIDTH = 261, CONFIG_HEIGHT = 196, CONFIG_LEFT = (320 - CONFIG_WIDTH) / 2 };
enum {
	WEAPON_X = 31, WEAPON_Y = 33, WEAPON_SHEET_Y = 13,
	WEAPON_COLUMN_STEP = 48, WEAPON_ROW_STEP = 45, INVENTORY_ICON_SIZE = 32
};

enum {
	TANK_BASE = 0xD368, WEAPON_AMMO = 0xD36D, ARMOR_FLAGS = 0xD383,
	MAX_HEALTH = 0xD384, EQUIPPED_WEAPON = 0xD395, ZERO_FLAGS = 0xD3A0,
	ZERO_ENERGY = 0xD37D, ZERO_ACTIVE = 0xD3A1, ZERO_FREE = 0xD3A8,
	CONTROL_MODE = 0xD3A9, BOSS_KEYS = 0xD3E2, SIGMA_KEYS = 0xD3E3,
	STAGE_ID = 0xD35F, EXTRA_LIVES = 0xD365, STAGE_CHECKPOINT = 0xD366,
	STAGE_EXIT = 0xD3AC, EXIT_DEATH = 2, INTRO_STAGE = 9, STAGE_COUNT = 13,
	PLAYER_HEALTH = 0xD521, TANK_OWNED = 0x80, TANK_CAPACITY = 12, ZERO_CAPACITY = 28
};

static unsigned _gameRead(struct mCore* core, unsigned address) {
	return core->rawRead8(core, address, 1);
}

static void _gameWrite(struct mCore* core, unsigned address, unsigned value) {
	core->rawWrite8(core, address, 1, value);
}

static void _readInventory(struct mCore* core) {
	inventory.inStage = _gameRead(core, 0xCFA1) == 0x0A && (_gameRead(core, PLAYER_HEALTH) & 0x7F) &&
		!_gameRead(core, 0xD32D) && _gameRead(core, 0xD5BC) != 0x8C;
	const unsigned stage = _gameRead(core, STAGE_ID);
	inventory.canEscape = false;
	if (inventory.inStage && !_gameRead(core, ZERO_ACTIVE)) {
		if (xtremeMode == 1) {
			// The Randomizer patch at 18:484F skips the defeated-boss requirement.
			inventory.canEscape = stage < STAGE_COUNT && stage != INTRO_STAGE &&
				_gameRead(core, 0xD501) == 2 && !_gameRead(core, STAGE_EXIT);
		} else if (stage < 8) {
			// 1E:7398 checks the defeated-boss flag for the eight selectable stages.
			inventory.canEscape = (_gameRead(core, core->rawRead16(core, 0x73A9 + 2 * stage, 0x1E)) & 0x40) != 0;
		}
	}
	if (!inventoryDigitsReady) _loadInventoryDigits(core);
	inventory.armor = _gameRead(core, ARMOR_FLAGS);
	inventory.shotokan = xtremeMode == 1 && (_gameRead(core, 0xD3C7) & 1);
	inventory.weapon = _gameRead(core, EQUIPPED_WEAPON);
	inventory.zeroSkills = _gameRead(core, ZERO_FLAGS) & 0x0F;
	inventory.zeroEnergy = _gameRead(core, ZERO_ENERGY);
	inventory.simple = _gameRead(core, CONTROL_MODE) != 0;
	inventory.bossKeys = _gameRead(core, BOSS_KEYS);
	inventory.sigmaKeys = _gameRead(core, SIGMA_KEYS);
	if (inventoryPage == PAGE_KEYS) {
		// The Randomizer mirrors each boss's edited palette into the original key menu.
		for (unsigned i = 0; i < 8; ++i)
			inventory.bossKeyColors[i] = core->rawRead16(core, 0x4802 + 8 * (i / 2) + 2 * (i % 2), 0x40);
	}
	inventory.unlocked[0] = true;
	for (unsigned i = 0; i < 4; ++i) inventory.tank[i] = _gameRead(core, TANK_BASE + i);
	for (unsigned i = 1; i < 9; ++i) {
		const unsigned ammo = WEAPON_AMMO + 2 * (i - 1);
		inventory.ammo[i] = _gameRead(core, ammo) & 0x7F;
		inventory.unlocked[i] = (_gameRead(core, ammo + 1) & 0x40) != 0;
	}
}

static void _applyPlayerWeaponPalette(struct mCore* core, unsigned id) {
	struct GB* gb = core->board;
	if (gb->model < GB_MODEL_CGB) return;
	struct GBVideo* video = &gb->video;
	// 15:6DBE loads X's own colors into WRAM and OBJ palette 0 after the pause menu.
	const unsigned playerPalette = core->rawRead16(core, 0x6DA4 + 2 * id, 0x15);
	for (unsigned i = 0; i < 4; ++i) {
		const unsigned playerColor = core->rawRead16(core, playerPalette + 2 * i, 0x15);
		_gameWrite(core, 0xD38D + 2 * i, playerColor & 0xFF);
		_gameWrite(core, 0xD38E + 2 * i, playerColor >> 8);
		video->palette[32 + i] = playerColor;
		video->renderer->writePalette(video->renderer, 32 + i, playerColor);
	}
	gb->memory.io[0x6B] = video->palette[32 + (video->ocpIndex >> 1)] >> (8 * (video->ocpIndex & 1));
}

static void _equipWeapon(struct mCore* core, unsigned id) {
	if (!inventory.inStage || !inventory.unlocked[id] || _gameRead(core, ZERO_ACTIVE)) return;
	if (id == inventory.weapon || _gameRead(core, XTREME_SHOT_COUNT) ||
		_gameRead(core, XTREME_SPECIAL_SHOT_COUNT)) return;
	// Pause menu equipment tables at 18:4A6D through 18:4A91.
	static const struct { unsigned address, table; } settings[] = {
		{ 0xD531, 0x4A6D }, { 0xD580, 0x4A76 }, { 0xD5E0, 0x4A7F },
		{ 0xD5E1, 0x4A88 }, { 0xD5E2, 0x4A91 }
	};
	for (unsigned i = 0; i < sizeof(settings) / sizeof(*settings); ++i) {
		_gameWrite(core, settings[i].address, core->rawRead8(core, settings[i].table + id, 0x18));
	}
	_gameWrite(core, EQUIPPED_WEAPON, id);
	_applyPlayerWeaponPalette(core, id);
	// 03F:5DD0 consumes this request before updating entities. The ROM then
	// loads the projectile tiles at 8BC0 and applies their OBJ palette.
	_gameWrite(core, 0xD398, core->rawRead8(core, 0x4AAC + id, 0x18));
	if (_gameRead(core, 0xD3AA) & 1) {
		for (unsigned i = 0; i < 5; ++i) _gameWrite(core, 0xD570 + i, 0);
	}
}

static void _useZeroSkill(struct mCore* core, unsigned slot) {
	if (!inventory.inStage || !(inventory.zeroSkills & (1u << slot)) || _gameRead(core, ZERO_ACTIVE)) return;
	const unsigned cost = core->rawRead8(core, 0x6B7E + slot, 0x1E);
	if (!_gameRead(core, ZERO_FREE)) {
		if (inventory.zeroEnergy < cost) return;
		_gameWrite(core, ZERO_ENERGY, inventory.zeroEnergy - cost);
	}
	// Bank 15's four handlers select these player substates, then 1E:6B57
	// sets the ability flags before returning to the normal player update.
	static const unsigned substate[] = { 0x6E, 0x72, 0x70, 0x74 };
	static const unsigned enabled[] = { 0xD530, 0xD57D, 0xD5A1, 0xD5A3 };
	_gameWrite(core, 0xD502, substate[slot]);
	_gameWrite(core, 0xD503, 0);
	for (unsigned i = 0; i < sizeof(enabled) / sizeof(*enabled); ++i) _gameWrite(core, enabled[i], 1);
	_gameWrite(core, 0xD522, 0);
	_gameWrite(core, 0xD523, 0);
	_gameWrite(core, ZERO_ACTIVE, 0xFF);
}

static void _checkpointPath(char* path, size_t size, uint32_t crc, unsigned slot) {
	snprintf(path, size, "sdmc:/3ds/xtreme-emulator/checkpoints-%08lX-slot%u.bin",
		(unsigned long) crc, slot + 1);
}

static void _loadCheckpoints(void) {
	FILE* file = fopen(checkpointPath, "rb");
	if (!file) return;

	// Each byte is a zero-based index across all stages' spawn records.
	int record;
	while ((record = fgetc(file)) != EOF) {
		for (unsigned stage = 0; stage < sizeof(checkpointCounts); ++stage) {
			if (record < checkpointCounts[stage]) {
				visitedCheckpoints[stage] |= UINT32_C(1) << record;
				break;
			}
			record -= checkpointCounts[stage];
		}
	}
	fclose(file);
	memcpy(savedCheckpoints, visitedCheckpoints, sizeof(savedCheckpoints));
}

static void _saveCheckpoints(void) {
	if (!checkpointPath[0] || !memcmp(savedCheckpoints, visitedCheckpoints, sizeof(savedCheckpoints))) return;

	FILE* file = fopen(checkpointPath, "ab");
	if (!file) return;

	bool ok = true;
	unsigned base = 0;
	for (unsigned stage = 0; ok && stage < sizeof(checkpointCounts); ++stage) {
		const uint32_t pending = visitedCheckpoints[stage] & ~savedCheckpoints[stage];
		for (unsigned checkpoint = 0; checkpoint < checkpointCounts[stage]; ++checkpoint) {
			if ((pending & (UINT32_C(1) << checkpoint)) && fputc(base + checkpoint, file) == EOF) {
				ok = false;
				break;
			}
		}
		base += checkpointCounts[stage];
	}
	if (fclose(file) == 0 && ok) memcpy(savedCheckpoints, visitedCheckpoints, sizeof(savedCheckpoints));
}

static void _trackCheckpoints(struct mCore* core) {
	const struct GB* gb = core->board;
	const struct XtremeSlotUpdate update = xtremeSlotsUpdate(&checkpointSlots, gb->memory.sram,
		gb->sramSize, _gameRead(core, 0xCFA1), _gameRead(core, 0xCAE4));
	for (unsigned slot = 0; slot < XTREME_SAVE_SLOTS; ++slot) {
		if (!(update.erased & (1u << slot))) continue;
		char path[sizeof(checkpointPath) + sizeof(".items")];
		_checkpointPath(path, sizeof(path), checkpointRomCrc, slot);
		remove(path);
		strcat(path, ".items");
		remove(path);
	}
	if (checkpointSlot != checkpointSlots.active) {
		_saveCheckpoints();
		uint32_t unsaved[sizeof(visitedCheckpoints) / sizeof(*visitedCheckpoints)];
		memcpy(unsaved, visitedCheckpoints, sizeof(unsaved));
		checkpointSlot = checkpointSlots.active;
		memset(visitedCheckpoints, 0, sizeof(visitedCheckpoints));
		memset(savedCheckpoints, 0, sizeof(savedCheckpoints));
		checkpointPath[0] = '\0';
		if (checkpointSlot < XTREME_SAVE_SLOTS) {
			_checkpointPath(checkpointPath, sizeof(checkpointPath), checkpointRomCrc, checkpointSlot);
			if (!update.transfer) _loadCheckpoints();
			if (update.transfer) {
				for (unsigned i = 0; i < sizeof(checkpointCounts); ++i) visitedCheckpoints[i] |= unsaved[i];
				_saveCheckpoints();
			}
		}
		if (xtremeMode == 1) xtremeLogSlot(&stageLog, checkpointPath, update.transfer);
	} else if (_gameRead(core, 0xCFA1) != 0x0A) {
		memset(visitedCheckpoints, 0, sizeof(visitedCheckpoints));
		memset(stageLog.obtained, 0, sizeof(stageLog.obtained));
	}
	checkpointStage = _gameRead(core, STAGE_ID);
	currentCheckpoint = _gameRead(core, STAGE_CHECKPOINT);
	checkpointCount = 0;
	if (!inventory.inStage || _gameRead(core, STAGE_EXIT) ||
		checkpointStage >= sizeof(checkpointCounts) ||
		currentCheckpoint >= checkpointCounts[checkpointStage]) return;

	checkpointCount = checkpointCounts[checkpointStage];
	const uint32_t bit = UINT32_C(1) << currentCheckpoint;
	if (!(visitedCheckpoints[checkpointStage] & bit)) {
		visitedCheckpoints[checkpointStage] |= bit;
		_saveCheckpoints();
	}
}

static void _visitCheckpoint(struct mCore* core, unsigned checkpoint) {
	if (checkpoint >= checkpointCount || checkpoint == currentCheckpoint ||
		!(visitedCheckpoints[checkpointStage] & (UINT32_C(1) << checkpoint)) ||
		_gameRead(core, ZERO_ACTIVE)) return;

	const unsigned lives = _gameRead(core, EXTRA_LIVES);
	if (lives > 9) return;

	// The game's death handler at 2F:56A4 subtracts one life before loading D366.
	_gameWrite(core, STAGE_CHECKPOINT, checkpoint);
	_gameWrite(core, EXTRA_LIVES, lives + 1);
	_gameWrite(core, STAGE_EXIT, EXIT_DEATH);
	checkpointCount = 0;
	xtremePaused = false;
}

static void _escapeStage(struct mCore* core) {
	// The stage loop handles exit reason 3 using the original transition.
	if (inventory.canEscape) _gameWrite(core, STAGE_EXIT, 3);
}

static void _useTank(struct mCore* core, unsigned slot) {
	const unsigned tank = inventory.tank[slot];
	const unsigned charge = tank & 0x7F;
	const unsigned current = _gameRead(core, PLAYER_HEALTH);
	const unsigned hp = current & 0x7F;
	const unsigned max = _gameRead(core, MAX_HEALTH);
	if (!inventory.inStage || !(tank & TANK_OWNED) || !charge || hp >= max) return;
	const unsigned healed = charge == TANK_CAPACITY || hp + charge >= max ? max : hp + charge;
	_gameWrite(core, PLAYER_HEALTH, (current & 0x80) | healed);
	_gameWrite(core, TANK_BASE + slot, TANK_OWNED);
	_gameWrite(core, TANK_BASE + 4, 0);
	// Move charged tanks ahead of empty ones, as the pause menu does.
	for (unsigned i = 0; i < 4; ++i) {
		if (_gameRead(core, TANK_BASE + i) != TANK_OWNED) continue;
		for (unsigned j = i + 1; j < 4; ++j) {
			const unsigned next = _gameRead(core, TANK_BASE + j);
			if (next <= TANK_OWNED) continue;
			_gameWrite(core, TANK_BASE + i, next);
			_gameWrite(core, TANK_BASE + j, TANK_OWNED);
			break;
		}
	}
}

static void _drawConfigPage(void) {
	enum MenuTexture index = inventory.simple ? MENU_SIMPLE : MENU_NORMAL;
	if (!inventoryRegions[index]) return;
	const Tex3DS_SubTexture* region = Tex3DS_GetSubTexture(inventoryRegions[index], 0);
	if (!region) return;
	_drawMenuQuad(index, 0, 0, 1, 1, 0, 0, 320, CONFIG_HEIGHT, 0xFFFFFFFF);
	C3D_Tex* texture = &inventoryTextures[index];
	ctrActivateTexture(texture);
	ctrAddRectEx(0xFFFFFFFF, CONFIG_LEFT, CONFIG_HEIGHT, CONFIG_WIDTH, -CONFIG_HEIGHT,
		region->left * texture->width, region->bottom * texture->height,
		region->width, region->height, 0);
	ctrFlushBatch();
}

static void _drawWeaponsPanel(void) {
	_drawMenuTexture(MENU_WEAPONS, 0);
	if (!inventory.canEscape) {
		_drawMenuQuad(MENU_WEAPONS, 209, 152, 30, 28, 209, 152, 30, 28, 0xFF686868);
		ctrFlushBatch();
	}
}

static void _drawWeapons(void) {
	_drawWeaponsPanel();
	_drawMenuRegion(MENU_TANKS, 10, 105, 100, 16, 208, 120);
	for (unsigned i = 0; i < 9; ++i) {
		if (!inventory.unlocked[i]) continue;
		const int x = WEAPON_X + (i % 3) * WEAPON_COLUMN_STEP;
		const int y = WEAPON_Y + (i / 3) * WEAPON_ROW_STEP;
		_drawMenuRegion(MENU_WEAPON_ICONS, x, y - WEAPON_Y + WEAPON_SHEET_Y,
			INVENTORY_ICON_SIZE, INVENTORY_ICON_SIZE, x, y);
		if (i) _drawInventoryNumber(inventory.ammo[i], x + 16, y + 33, 1);
		// Each 32x32 cell has a 30x28 icon inset by one pixel horizontally and two vertically.
		if (i == inventory.weapon) _menuSelection(x, y + 1, 32, 30, 1);
	}
	for (unsigned i = 0; i < 4; ++i) {
		if (!(inventory.tank[i] & TANK_OWNED)) continue;
		const int sx = 16 + (i % 2) * 48;
		const int sy = 14 + (i / 2) * 44;
		const int x = 210 + (i % 2) * 55;
		const int y = 21 + (i / 2) * 50;
		_drawMenuRegion(MENU_TANKS, sx, sy, 32, 32, x, y);
		const unsigned charge = inventory.tank[i] & 0x7F;
		const int fill = 2 * (charge < TANK_CAPACITY ? charge : TANK_CAPACITY);
		if (fill) {
			_menuRect(x + 9, y + 28 - fill, 14, fill, inventoryYellow);
			ctrFlushBatch();
		}
	}
}

static void _drawArmor(void) {
	static const struct { enum MenuTexture texture; unsigned mask; int x, y; } pieces[] = {
		{ MENU_BOOTS, 0x08, 33, 113 },
		{ MENU_ARMS,  0x02, 28,  78 },
		{ MENU_BODY,  0x04, 43,  55 },
		{ MENU_HELMET,0x01, 68,  25 }
	};
	_drawMenuTexture(MENU_ARMOR, 0);
	for (unsigned i = 0; i < sizeof(pieces) / sizeof(*pieces); ++i) {
		const enum MenuTexture index = pieces[i].texture;
		if (!(inventory.armor & pieces[i].mask) || !inventoryRegions[index]) continue;
		const Tex3DS_SubTexture* region = Tex3DS_GetSubTexture(inventoryRegions[index], 0);
		if (region) _drawMenuRegion(index, 0, 0, region->width, region->height, pieces[i].x, pieces[i].y);
	}
}

static void _drawKeysPage(struct GUIFont* font) {
	static const char* const bosses[] = {
		"Chill Penguin", "Spark Mandrill", "Armored Armadillo", "Storm Eagle",
		"Morph Moth", "Wheel Gator", "Magna Centipede", "Flame Stag"
	};
	GUIFontPrint(font, 160, 20, GUI_ALIGN_HCENTER, 0xFFFFFFFF, "Llaves");
	for (unsigned i = 0; i < 8; ++i) {
		const bool acquired = inventory.bossKeys & (1u << i);
		const int x = 10 + 160 * (i / 4);
		const int y = 28 + 29 * (i % 4);
		const uint32_t color = acquired ? _menuRgb555(inventory.bossKeyColors[i]) : 0xFF707070;
		_drawMenuQuad(MENU_KEYS_BUTTON, 0, 0, 30, 27, x, y, 30, 27, color);
		ctrFlushBatch();
		GUIFontPrint(font, x + 37, y + 17, GUI_ALIGN_LEFT, acquired ? 0xFFFFFFFF : 0xFF606060, bosses[i]);
	}
	for (unsigned i = 0; i < 2; ++i) {
		const bool acquired = inventory.sigmaKeys & (1u << i);
		const int x = 10 + 160 * i;
		const uint32_t color = acquired ? (i ? inventoryYellow : 0xFFFFBF6D) : 0xFF707070;
		_drawMenuQuad(MENU_SIGMA_LOGO, 0, 0, 99, 58, x, 148, 68, 40, color);
		ctrFlushBatch();
		GUIFontPrintf(font, x + 73, 172, GUI_ALIGN_LEFT, acquired ? 0xFFFFFFFF : 0xFF606060, "Sigma %u", i + 1);
	}
}

static void _drawZeroEnergy(int center, int y) {
	const int x = center - (3 * ZERO_CAPACITY - 1) / 2;
	for (unsigned unit = 0; unit < ZERO_CAPACITY; ++unit) {
		const int segment = x + 3 * (int) unit;
		if (unit < inventory.zeroEnergy) {
			_menuRect(segment, y, 2, 8, 0xFFBC6528);
			_menuRect(segment, y + 2, 2, 4, 0xFFFFFFFF);
		} else {
			_menuRect(segment, y, 2, 8, 0xFF654A22);
		}
	}
	ctrFlushBatch();
}

enum { CHECKPOINT_LEFT = 15, CHECKPOINT_WIDTH = 290, CHECKPOINT_Y = 94 };

static void _drawCheckpointPage(struct GUIFont* font) {
	_drawMenuTexture(MENU_LAUNCH_HEADER, 0);
	ctrFlushBatch();
	GUIFontPrint(font, 160, 34, GUI_ALIGN_HCENTER, 0xFF382011, "Checkpoints");
	if (!checkpointCount) {
		GUIFontPrint(font, 160, 100, GUI_ALIGN_HCENTER, 0xFF382011, "Disponible durante la fase");
		return;
	}

	_menuRect(CHECKPOINT_LEFT, CHECKPOINT_Y - 2, CHECKPOINT_WIDTH, 4, 0xFF623612);
	const uint32_t visited = visitedCheckpoints[checkpointStage];
	const int size = checkpointCount > 14 ? 7 : 13;
	for (unsigned i = 0; i < checkpointCount; ++i) {
		const int x = CHECKPOINT_LEFT + (2 * i + 1) * CHECKPOINT_WIDTH / (2 * checkpointCount);
		const uint32_t color = i == currentCheckpoint ? inventoryYellow :
			visited & (UINT32_C(1) << i) ? 0xFFFFFFFF : 0xFF816543;
		_menuRect(x - size / 2 - 1, CHECKPOINT_Y - size / 2 - 1, size + 2, size + 2, 0xFF623612);
		_menuRect(x - size / 2, CHECKPOINT_Y - size / 2, size, size, color);
	}
	ctrFlushBatch();
	GUIFontPrint(font, 160, 142, GUI_ALIGN_HCENTER, 0xFF382011, "Toca un punto visitado para volver");
}

static void _inventoryPanel(struct GUIFont* font) {
	_guiPrepare();
	_drawMenuTexture(MENU_BACKGROUND, 0);
	const bool stageLogAvailable = xtremeMode == 1 && selectedStage < XTREME_STAGE_LOG_COUNT;
	if (stageLogAvailable && stageLogOpen) {
		_drawMenuTexture(MENU_LAUNCH_HEADER, 0);
		ctrFlushBatch();
		GUIFontPrint(font, 160, 35, GUI_ALIGN_HCENTER, 0xFF382011, xtremeStageNames[selectedStage]);
		for (unsigned i = 0; i < stageLogCount; ++i) {
			GUIFontPrint(font, 16, 58 + i * 31, GUI_ALIGN_LEFT, 0xFF382011, stageLogRows[i].location);
			GUIFontPrint(font, 26, 72 + i * 31, GUI_ALIGN_LEFT, 0xFF382011, stageLogRows[i].reward);
		}
	} else switch (inventoryPage) {
	case PAGE_WEAPONS: _drawWeapons(); break;
	case PAGE_ARMOR:
		_drawArmor();
		if (xtremeMode == 1) _drawMenuRegion(MENU_SHOTOKAN, inventory.shotokan ? 32 : 0, 0, 32, 32, 272, 151);
		break;
	case PAGE_CONFIG:
		_drawConfigPage();
		break;
	case PAGE_ZERO:
		_drawWeaponsPanel();
		for (unsigned slot = 0; slot < 4; ++slot) {
			if (!(inventory.zeroSkills & (1u << slot))) continue;
			const int x = 32 + (slot % 2) * 48;
			const int y = 16 + (slot / 2) * 44;
			_drawMenuRegion(MENU_ZERO_ICONS, x, y, 32, 32, x, y + 18);
		}
		_drawZeroEnergy(72, inventory.zeroSkills & 0x0C ? 114 : 70);
		break;
	case PAGE_KEYS:
		_drawKeysPage(font);
		break;
	case PAGE_CHECKPOINTS:
		_drawCheckpointPage(font);
		break;
	}
	_drawMenuTexture(MENU_BAR, 196);
	if (!inventory.zeroSkills) _drawMenuRegion(MENU_BAR, 200, 0, 48, 44, 152, 196);
	const int buttonY = 206;
	static const int buttonX[] = {
		[PAGE_WEAPONS] = 16, [PAGE_ARMOR] = 64, [PAGE_CONFIG] = 112,
		[PAGE_ZERO] = 161, [PAGE_KEYS] = 208, [PAGE_CHECKPOINTS] = 256
	};
	if (xtremeMode == 1) _drawMenuRegion(MENU_KEYS_BUTTON, 0, 0, 30, 27, buttonX[PAGE_KEYS], buttonY);
	if (stageLogAvailable) {
		_drawMenuRegion(MENU_STAGE_LOG_BUTTON, 0, 0, 30, 27, buttonX[PAGE_CHECKPOINTS], buttonY);
	} else if (checkpointCount || inventoryPage == PAGE_CHECKPOINTS) {
		_drawMenuRegion(MENU_CHECKPOINTS_BUTTON, 0, 0, 30, 27, buttonX[PAGE_CHECKPOINTS], buttonY);
	}
	const enum InventoryPage activeTab = stageLogOpen ? PAGE_CHECKPOINTS : inventoryPage;
	_menuSelection(buttonX[activeTab] - 2, buttonY - 2, 34, 31, 2);
	_guiFinish();
}

static void _resetCamera(struct m3DSImageSource* imageSource) {
	if (!imageSource->cam) {
		return;
	}
	CAMU_SetSize(imageSource->cam, SIZE_QCIF, CONTEXT_A);
	CAMU_SetOutputFormat(imageSource->cam, OUTPUT_RGB_565, CONTEXT_A);
	CAMU_SetFrameRate(imageSource->cam, FRAME_RATE_30);
	CAMU_FlipImage(imageSource->cam, FLIP_NONE, CONTEXT_A);

	CAMU_SetNoiseFilter(imageSource->cam, true);
	CAMU_SetAutoExposure(imageSource->cam, false);
	CAMU_SetAutoWhiteBalance(imageSource->cam, false);
}

static void _setup(struct mGUIRunner* runner) {
	if (runner->core->platform(runner->core) == mPLATFORM_GB)
		checkpointRomCrc = ((const struct GB*) runner->core->board)->romCrc32;
	if (xtremeMode == 0 && runner->core->platform(runner->core) == mPLATFORM_GB) {
		struct GB* gb = runner->core->board;
		xtremeApplyRefillPatch(XTREME_SEED_DIRECTORY XTREME_REFILL_PATCH_NAME,
			gb->memory.rom, gb->memory.romSize, &gb->romCrc32);
	}
	if (core2) {
		mCoreConfigSetDefaultIntValue(&runner->config, "threadedVideo", 1);
		mCoreLoadForeignConfig(runner->core, &runner->config);
	}

	runner->core->setPeripheral(runner->core, mPERIPH_ROTATION, &rotation.d);
	runner->core->setPeripheral(runner->core, mPERIPH_IMAGE_SOURCE, &camera.d);
	if (hasSound != NO_SOUND) {
		runner->core->setAVStream(runner->core, &stream);
	}

	_map3DSKey(&runner->core->inputMap, KEY_A, GBA_KEY_A);
	_map3DSKey(&runner->core->inputMap, KEY_B, GBA_KEY_B);
	_map3DSKey(&runner->core->inputMap, KEY_START, GBA_KEY_START);
	_map3DSKey(&runner->core->inputMap, KEY_UP, GBA_KEY_UP);
	_map3DSKey(&runner->core->inputMap, KEY_DOWN, GBA_KEY_DOWN);
	_map3DSKey(&runner->core->inputMap, KEY_LEFT, GBA_KEY_LEFT);
	_map3DSKey(&runner->core->inputMap, KEY_RIGHT, GBA_KEY_RIGHT);
	_map3DSKey(&runner->core->inputMap, KEY_L, GBA_KEY_L);
	_map3DSKey(&runner->core->inputMap, KEY_R, GBA_KEY_R);

	memset(outputBuffer, 0, 256 * 224 * sizeof(color_t));
	runner->core->setVideoBuffer(runner->core, outputBuffer, 256);

	unsigned mode;
	if (mCoreConfigGetUIntValue(&runner->config, "screenMode", &mode) && mode < SM_MAX) {
		screenMode = mode;
	}
	if (mCoreConfigGetUIntValue(&runner->config, "filterMode", &mode) && mode < FM_MAX) {
		filterMode = mode;
		if (filterMode == FM_NEAREST) {
			C3D_TexSetFilter(&upscaleBufferTex, GPU_NEAREST, GPU_NEAREST);
		} else {
			C3D_TexSetFilter(&upscaleBufferTex, GPU_LINEAR, GPU_LINEAR);
		}
	}
	if (mCoreConfigGetUIntValue(&runner->config, "darkenMode", &mode) && mode < DM_MAX) {
		darkenMode = mode;
	}
	frameLimiter = true;

	runner->core->setAudioBufferSize(runner->core, AUDIO_SAMPLES);
}

static void _gameLoaded(struct mGUIRunner* runner) {
	if (seedToMark) {
		seedMarkFailed = !xtremeSeedMarkPlayed(XTREME_SEED_DIRECTORY, seedToMark);
		seedToMark = NULL;
	}
	switch (runner->core->platform(runner->core)) {
#ifdef M_CORE_GBA
		// TODO: Move these to callbacks
	case mPLATFORM_GBA:
		if (((struct GBA*) runner->core->board)->memory.hw.devices & HW_TILT) {
			HIDUSER_EnableAccelerometer();
		}
		if (((struct GBA*) runner->core->board)->memory.hw.devices & HW_GYRO) {
			HIDUSER_EnableGyroscope();
		}
		break;
#endif
#ifdef M_CORE_GB
	case mPLATFORM_GB:
		if (((struct GB*) runner->core->board)->memory.mbcType == GB_MBC7) {
			HIDUSER_EnableAccelerometer();
		}
		break;
#endif
	default:
		break;
	}
	osSetSpeedupEnable(true);

	double ratio = GBAAudioCalculateRatio(1, 268111856.f / 4481136.f, 1);
	blip_set_rates(runner->core->getAudioChannel(runner->core, 0), runner->core->frequency(runner->core), 32768 * ratio);
	blip_set_rates(runner->core->getAudioChannel(runner->core, 1), runner->core->frequency(runner->core), 32768 * ratio);
	_resetAudioQueue();
	unsigned mode;
	if (mCoreConfigGetUIntValue(&runner->config, "screenMode", &mode) && mode < SM_MAX) {
		screenMode = mode;
	}
	if (mCoreConfigGetUIntValue(&runner->config, "filterMode", &mode) && mode < FM_MAX) {
		filterMode = mode;
		if (filterMode == FM_NEAREST) {
			C3D_TexSetFilter(&upscaleBufferTex, GPU_NEAREST, GPU_NEAREST);
		} else {
			C3D_TexSetFilter(&upscaleBufferTex, GPU_LINEAR, GPU_LINEAR);
		}
	}
	if (mCoreConfigGetUIntValue(&runner->config, "darkenMode", &mode) && mode < DM_MAX) {
		darkenMode = mode;
	}
	if (mCoreConfigGetUIntValue(&runner->config, "camera", &mode)) {
		switch (mode) {
		case 0:
		default:
			mode = SELECT_NONE;
			break;
		case 1:
			mode = SELECT_IN1;
			break;
		case 2:
			mode = SELECT_OUT1;
			break;
		}
		if (mode != camera.cam) {
			camera.cam = mode;
			if (camera.buffer) {
				_resetCamera(&camera);
				CAMU_Activate(camera.cam);
			}
		}
	}

	int fakeBool;
	if (mCoreConfigGetIntValue(&runner->config, "interframeBlending", &fakeBool)) {
		interframeBlending = fakeBool;
	}

	if (mCoreConfigGetIntValue(&runner->config, "sgb.borderCrop", &fakeBool)) {
		sgbCrop = fakeBool;
	}
}

static void _gameUnloaded(struct mGUIRunner* runner) {
	_resetAudioQueue();
	osSetSpeedupEnable(false);
	frameLimiter = true;

	switch (runner->core->platform(runner->core)) {
#ifdef M_CORE_GBA
		// TODO: Move these to callbacks
	case mPLATFORM_GBA:
		if (((struct GBA*) runner->core->board)->memory.hw.devices & HW_TILT) {
			HIDUSER_DisableAccelerometer();
		}
		if (((struct GBA*) runner->core->board)->memory.hw.devices & HW_GYRO) {
			HIDUSER_DisableGyroscope();
		}
		break;
#endif
#ifdef M_CORE_GB
	case mPLATFORM_GB:
		if (((struct GB*) runner->core->board)->memory.mbcType == GB_MBC7) {
			HIDUSER_DisableAccelerometer();
		}
		break;
#endif
	default:
		break;
	}
}

static u32 _setupTex(int out, bool faded) {
	ctrActivateTexture(&outputTexture[out]);
	u32 color;
	if (!faded) {
		color = 0xFFFFFFFF;
		switch (darkenMode) {
		case DM_NATIVE:
		case DM_MAX:
			break;
		case DM_MULT_SCALE_BIAS:
			ctrTextureBias(0x070707);
			// Fall through
		case DM_MULT_SCALE:
			color = 0xFF707070;
			// Fall through
		case DM_MULT:
			ctrTextureMultiply();
			break;
		}
	} else {
		color = 0xFF484848;
		switch (darkenMode) {
		case DM_NATIVE:
		case DM_MAX:
			break;
		case DM_MULT_SCALE_BIAS:
			ctrTextureBias(0x030303);
			// Fall through
		case DM_MULT_SCALE:
			color = 0xFF303030;
			// Fall through
		case DM_MULT:
			ctrTextureMultiply();
			break;
		}

	}
	return color;
}

static void _drawTex(struct mCore* core, bool faded, bool both) {
	unsigned screen_w, screen_h;
	bool isWide = screenMode >= SM_PA_TOP && gfxIsWide();
	switch (screenMode) {
	case SM_PA_BOTTOM:
		C3D_FrameDrawOn(bottomScreen[doubleBuffer]);
		screen_w = 320;
		screen_h = 240;
		break;
	case SM_PA_TOP:
		C3D_FrameDrawOn(topScreen[doubleBuffer]);
		screen_w = isWide ? 800 : 400;
		screen_h = 240;
		break;
	default:
		C3D_FrameDrawOn(upscaleBuffer);
		screen_w = 512;
		screen_h = 512;
		break;
	}
	int wide = isWide ? 2 : 1;

	unsigned corew, coreh;
	core->desiredVideoDimensions(core, &corew, &coreh);

	int w = corew;
	int h = coreh;
	if (sgbCrop && w == 256 && h == 224) {
		w = GB_VIDEO_HORIZONTAL_PIXELS;
		h = GB_VIDEO_VERTICAL_PIXELS;
	}
	int aspectw = w;
	int aspecth = h;
	int gcd = reduceFraction(&aspecth, &aspectw);
	int x = 0;
	int y = 0;

	switch (screenMode) {
	case SM_PA_TOP:
	case SM_PA_BOTTOM:
		w = corew * wide;
		h = coreh;
		x = (screen_w - w) / 2;
		y = (screen_h - h) / 2;
		ctrSetViewportSize(screen_w, screen_h, true);
		break;
	case SM_AF_TOP:
	case SM_AF_BOTTOM:
	case SM_SF_TOP:
	case SM_SF_BOTTOM:
	default:
		if (filterMode == FM_LINEAR_1x) {
			w = corew;
			h = coreh;
		} else {
			w = corew * 2;
			h = coreh * 2;
		}
		ctrSetViewportSize(screen_w, screen_h, false);
		break;
	}

	uint32_t color = _setupTex(activeOutputTexture, faded);
	ctrAddRectEx(color, x, y, w, h, 0, 0, corew, coreh, 0);
	if (both) {
		color = _setupTex(activeOutputTexture ^ 1, faded);
		ctrAddRectEx(color & 0x7FFFFFFF, x, y, w, h, 0, 0, corew, coreh, 0);
	}
	ctrFlushBatch();

	int innerw = corew;
	int innerh = coreh;
	corew = w;
	coreh = h;
	screen_h = 240;
	if (screenMode < SM_PA_TOP) {
		C3D_FrameDrawOn(bottomScreen[doubleBuffer]);
		screen_w = 320;
	} else {
		C3D_FrameDrawOn(topScreen[doubleBuffer]);
		screen_w = isWide ? 800 : 400;
	}
	ctrSetViewportSize(screen_w, screen_h, true);

	float afw, afh;
	switch (screenMode) {
	default:
		return;
	case SM_AF_TOP:
	case SM_AF_BOTTOM:
		afw = screen_w / (float) aspectw;
		afh = screen_h / (float) aspecth;
		innerw *= wide;
		if (afw * aspecth > screen_h) {
			w = innerw * afh / gcd;
			h = innerh * afh / gcd;
		} else {
			h = innerh * afw / gcd;
			w = innerw * afw / gcd;
		}
		break;
	case SM_SF_TOP:
	case SM_SF_BOTTOM:
		w = screen_w;
		h = screen_h;
		break;
	}

	x = (screen_w - w) / 2;
	y = (screen_h - h) / 2;
	ctrActivateTexture(&upscaleBufferTex);
	ctrAddRectEx(0xFFFFFFFF, x, y, w, h, 0, 0, corew, coreh, 0);
	ctrFlushBatch();
}

static void _prepareForFrame(struct mGUIRunner* runner) {
	UNUSED(runner);
	activeOutputTexture ^= 1;
}

static void _drawFrame(struct mGUIRunner* runner, bool faded) {
	UNUSED(runner);
	C3D_Tex* tex = &outputTexture[activeOutputTexture];

	GSPGPU_FlushDataCache(outputBuffer, 256 * GBA_VIDEO_VERTICAL_PIXELS * 2);
	C3D_SyncDisplayTransfer(
			(u32*) outputBuffer, GX_BUFFER_DIM(256, GBA_VIDEO_VERTICAL_PIXELS),
			tex->data, GX_BUFFER_DIM(256, 256),
			GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB565) |
				GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB565) |
				GX_TRANSFER_OUT_TILED(1) | GX_TRANSFER_FLIP_VERT(1));

	if (hasSound == NO_SOUND) {
		blip_clear(runner->core->getAudioChannel(runner->core, 0));
		blip_clear(runner->core->getAudioChannel(runner->core, 1));
	}

	screenMode = SM_AF_TOP;
	_drawTex(runner->core, faded, interframeBlending);
	_inventoryPanel(runner->params.font);
}

static void _drawScreenshot(struct mGUIRunner* runner, const color_t* pixels, unsigned width, unsigned height, bool faded) {
	C3D_Tex* tex = &outputTexture[activeOutputTexture];

	if (!screenshotBuffer) {
		screenshotBuffer = linearMemAlign(256 * 224 * sizeof(color_t), 0x80);
	}
	unsigned y;
	for (y = 0; y < height; ++y) {
		memcpy(&screenshotBuffer[y * 256], &pixels[y * width], width * sizeof(color_t));
		memset(&screenshotBuffer[y * 256 + width], 0, (256 - width) * sizeof(color_t));
	}

	GSPGPU_FlushDataCache(screenshotBuffer, 256 * height * sizeof(color_t));
	C3D_SyncDisplayTransfer(
			(u32*) screenshotBuffer, GX_BUFFER_DIM(256, height),
			tex->data, GX_BUFFER_DIM(256, 256),
			GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB565) |
				GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB565) |
				GX_TRANSFER_OUT_TILED(1) | GX_TRANSFER_FLIP_VERT(1));

	_drawTex(runner->core, faded, false);
}

static uint16_t _pollGameInput(struct mGUIRunner* runner) {
	hidScanInput();
	uint32_t activeKeys = hidKeysHeld() & ~KEY_SELECT;
	if ((activeKeys & (KEY_L | KEY_R)) && inventory.simple && inventory.inStage &&
		_gameRead(runner->core, 0xD501) == 2 && !_gameRead(runner->core, STAGE_EXIT)) {
		activeKeys |= KEY_START;
	}
	uint16_t keys = mInputMapKeyBits(&runner->core->inputMap, _3DS_INPUT, activeKeys, 0);
	keys |= (activeKeys >> 24) & 0xF0;
	return keys;
}

static void _incrementScreenMode(struct mGUIRunner* runner) {
	UNUSED(runner);
	screenMode = (screenMode + 1) % SM_MAX;
	mCoreConfigSetUIntValue(&runner->config, "screenMode", screenMode);
}

static void _setFrameLimiter(struct mGUIRunner* runner, bool limit) {
	UNUSED(runner);
	if (frameLimiter == limit) {
		return;
	}
	frameLimiter = limit;
}

static bool _running(struct mGUIRunner* runner) {
	if (!aptMainLoop()) {
		return false;
	}
	hidScanInput();
	u32 pressed = hidKeysDown();
	if (pressed & KEY_X) {
		return false;
	}
	if (pressed & KEY_SELECT) xtremePaused = !xtremePaused;
	struct mCore* core = runner->core;
	const bool xtreme = core->platform(core) == mPLATFORM_GB &&
		core->rawRead32(core, 0x013F, 0) == 0x45364D42; // BM6E
	if (xtreme) {
		_readInventory(core);
		_trackCheckpoints(core);
		struct GB* gb = core->board;
		if (xtremeMode == 1) {
			for (unsigned i = 0; i < XTREME_STAGE_LOG_COUNT; ++i)
				stageLog.obtained[i] |= xtremeGbPickupEvents[i];
			xtremeLogFlush(&stageLog);
			memset(xtremeGbPickupEvents, 0, sizeof(xtremeGbPickupEvents));
		}
		const unsigned previousStage = selectedStage;
		selectedStage = xtremeSelectedStage(gb->memory.wram, gb->cpu->sp,
			_gameRead(core, 0xFFB2), _gameRead(core, 0xFFB1));
		if (previousStage != XTREME_NO_STAGE_LOG && selectedStage == XTREME_NO_STAGE_LOG) {
			inventoryPage = PAGE_WEAPONS;
		}
	}
	const bool stageLogAvailable = xtremeMode == 1 && selectedStage < XTREME_STAGE_LOG_COUNT;
	if (!stageLogAvailable) stageLogOpen = false;
	if (stageLogAvailable && inventoryPage == PAGE_CHECKPOINTS) inventoryPage = PAGE_WEAPONS;
	if (!inventory.zeroSkills && inventoryPage == PAGE_ZERO) inventoryPage = PAGE_WEAPONS;
	if (pressed & KEY_TOUCH) {
		touchPosition touch;
		hidTouchRead(&touch);
		if (touch.py >= 196 && touch.py < 240) {
			if (touch.px >= 8 && touch.px < 200) {
				enum InventoryPage page = (touch.px - 8) / 48;
				if (page != PAGE_ZERO || inventory.zeroSkills) {
					inventoryPage = page;
					stageLogOpen = false;
				}
			} else if (touch.px >= 200 && touch.px < 248 && xtremeMode == 1) {
				inventoryPage = PAGE_KEYS;
				stageLogOpen = false;
			} else if (touch.px >= 248 && touch.px < 296) {
				if (stageLogAvailable) {
					stageLogOpen = !stageLogOpen;
					if (!stageLogOpen) inventoryPage = PAGE_WEAPONS;
				} else if (checkpointCount) {
					inventoryPage = PAGE_CHECKPOINTS;
				}
			}
		} else if (xtreme && !stageLogAvailable) {
			if (inventoryPage == PAGE_CHECKPOINTS &&
				touch.px >= CHECKPOINT_LEFT && touch.px < CHECKPOINT_LEFT + CHECKPOINT_WIDTH &&
				touch.py >= CHECKPOINT_Y - 16 && touch.py < CHECKPOINT_Y + 16) {
				_visitCheckpoint(core, (touch.px - CHECKPOINT_LEFT) * checkpointCount / CHECKPOINT_WIDTH);
			} else if (inventoryPage == PAGE_CONFIG && touch.py >= 42 && touch.py < 78 &&
				((touch.px >= 72 && touch.px < 108) || (touch.px >= 213 && touch.px < 249))) {
				_gameWrite(core, CONTROL_MODE, !inventory.simple);
			} else if ((inventoryPage == PAGE_WEAPONS || inventoryPage == PAGE_ZERO) &&
				touch.px >= 205 && touch.py >= 149 && touch.py < 183) {
				_escapeStage(core);
			} else if (inventoryPage == PAGE_ZERO) {
				for (unsigned slot = 0; slot < 4; ++slot) {
					const unsigned x = 32 + (slot % 2) * 48;
					const unsigned y = 34 + (slot / 2) * 44;
					if (touch.px >= x && touch.px < x + 32 && touch.py >= y && touch.py < y + 32)
						_useZeroSkill(core, slot);
				}
			} else if (inventoryPage == PAGE_WEAPONS) {
				for (unsigned i = 0; i < 9; ++i) {
					const unsigned x = WEAPON_X + (i % 3) * WEAPON_COLUMN_STEP;
					const unsigned y = WEAPON_Y + (i / 3) * WEAPON_ROW_STEP;
					if (touch.px >= x && touch.px < x + INVENTORY_ICON_SIZE &&
						touch.py >= y && touch.py < y + INVENTORY_ICON_SIZE)
						_equipWeapon(core, i);
				}
				for (unsigned i = 0; i < 4; ++i) {
					const unsigned x = 210 + (i % 2) * 55;
					const unsigned y = 21 + (i / 2) * 50;
					if (touch.px >= x && touch.px < x + 32 && touch.py >= y && touch.py < y + 32)
						_useTank(core, i);
				}
			}
		}
	}
	if (xtreme && stageLogOpen) {
		const struct GB* gb = core->board;
		stageLogCount = xtremeLogRows(stageLogRows, selectedStage, gb->memory.wram,
			(const uint8_t*) gb->memory.rom, gb->memory.romSize, stageLog.obtained[selectedStage]);
	}
	if ((pressed & KEY_Y) && !(xtreme && (hidKeysHeld() & KEY_L))) _captureGameFrame(runner);
	if (xtreme && (pressed & (KEY_TOUCH | KEY_Y))) _readInventory(core);
	const u32 shoulders = pressed & (KEY_L | KEY_R);
	if (xtreme && !xtremePaused && !inventory.simple && inventory.inStage &&
		(shoulders == KEY_L || shoulders == KEY_R) && _gameRead(core, 0xD501) == 2 &&
		!_gameRead(core, STAGE_EXIT)) {
		uint16_t unlocked = 0;
		for (unsigned i = 0; i < 9; ++i) {
			if (inventory.unlocked[i]) unlocked |= 1u << i;
		}
		const unsigned id = xtremeNextWeapon(inventory.weapon, unlocked, shoulders == KEY_L ? -1 : 1);
		_equipWeapon(core, id);
		inventory.weapon = _gameRead(core, EQUIPPED_WEAPON);
	}

	return true;
}

static bool _isPaused(struct mGUIRunner* runner) {
	UNUSED(runner);
	return xtremePaused;
}

static uint32_t _pollInput(const struct mInputMap* map) {
	hidScanInput();
	int activeKeys = hidKeysHeld();
	return mInputMapKeyBits(map, _3DS_INPUT, activeKeys, 0);
}

static enum GUICursorState _pollCursor(unsigned* x, unsigned* y) {
	hidScanInput();
	if (!(hidKeysHeld() & KEY_TOUCH)) {
		return GUI_CURSOR_NOT_PRESENT;
	}
	touchPosition pos;
	hidTouchRead(&pos);
	*x = pos.px;
	*y = pos.py;
	return GUI_CURSOR_DOWN;
}

static void _sampleRotation(struct mRotationSource* source) {
	struct m3DSRotationSource* rotation = (struct m3DSRotationSource*) source;
	// Work around ctrulib getting the entries wrong
	rotation->accel = *(accelVector*) &hidSharedMem[0x48];
	rotation->gyro = *(angularRate*) &hidSharedMem[0x5C];
}

static int32_t _readTiltX(struct mRotationSource* source) {
	struct m3DSRotationSource* rotation = (struct m3DSRotationSource*) source;
	return rotation->accel.x << 18L;
}

static int32_t _readTiltY(struct mRotationSource* source) {
	struct m3DSRotationSource* rotation = (struct m3DSRotationSource*) source;
	return rotation->accel.y << 18L;
}

static int32_t _readGyroZ(struct mRotationSource* source) {
	struct m3DSRotationSource* rotation = (struct m3DSRotationSource*) source;
	return rotation->gyro.y << 17L; // Yes, y
}

static void _startRequestImage(struct mImageSource* source, unsigned w, unsigned h, int colorFormats) {
	UNUSED(colorFormats);
	struct m3DSImageSource* imageSource = (struct m3DSImageSource*) source;

	_resetCamera(imageSource);

	CAMU_SetTrimming(PORT_CAM1, true);
	CAMU_SetTrimmingParamsCenter(PORT_CAM1, w, h, 176, 144);
	CAMU_GetBufferErrorInterruptEvent(&imageSource->handles[1], PORT_CAM1);

	if (imageSource->bufferSize != w * h * 2 && imageSource->buffer) {
		free(imageSource->buffer);
		imageSource->buffer = NULL;
	}
	imageSource->bufferSize = w * h * 2;
	if (!imageSource->buffer) {
		imageSource->buffer = malloc(imageSource->bufferSize);
	}
	CAMU_GetMaxBytes(&imageSource->transferSize, w, h);
	CAMU_SetTransferBytes(PORT_CAM1, imageSource->transferSize, w, h);
	CAMU_Activate(imageSource->cam);
	CAMU_ClearBuffer(PORT_CAM1);
	CAMU_StartCapture(PORT_CAM1);

	if (imageSource->cam) {
		CAMU_SetReceiving(&imageSource->handles[0], imageSource->buffer, PORT_CAM1, imageSource->bufferSize, imageSource->transferSize);
	}
}

static void _stopRequestImage(struct mImageSource* source) {
	struct m3DSImageSource* imageSource = (struct m3DSImageSource*) source;

	free(imageSource->buffer);
	imageSource->buffer = NULL;
	svcCloseHandle(imageSource->handles[0]);
	svcCloseHandle(imageSource->handles[1]);

	CAMU_StopCapture(PORT_CAM1);
	CAMU_Activate(SELECT_NONE);
}


static void _requestImage(struct mImageSource* source, const void** buffer, size_t* stride, enum mColorFormat* colorFormat) {
	struct m3DSImageSource* imageSource = (struct m3DSImageSource*) source;

	if (!imageSource->cam) {
		memset(imageSource->buffer, 0, imageSource->bufferSize);
		*buffer = imageSource->buffer;
		*stride = 128;
		*colorFormat = mCOLOR_RGB565;
		return;
	}

	s32 i;
	svcWaitSynchronizationN(&i, imageSource->handles, 2, false, U64_MAX);

	if (i == 0) {
		*buffer = imageSource->buffer;
		*stride = 128;
		*colorFormat = mCOLOR_RGB565;
	} else {
		CAMU_ClearBuffer(PORT_CAM1);
		CAMU_StartCapture(PORT_CAM1);
	}

	svcCloseHandle(imageSource->handles[0]);
	CAMU_SetReceiving(&imageSource->handles[0], imageSource->buffer, PORT_CAM1, imageSource->bufferSize, imageSource->transferSize);
}

static void _postAudioBuffer(struct mAVStream* stream, blip_t* left, blip_t* right) {
	UNUSED(stream);
	if (hasSound == DSP_SUPPORTED) {
		int startId = bufferId;
		while (dspBuffer[bufferId].status == NDSP_WBUF_QUEUED || dspBuffer[bufferId].status == NDSP_WBUF_PLAYING) {
			bufferId = (bufferId + 1) & (DSP_BUFFERS - 1);
			if (bufferId == startId) {
				blip_clear(left);
				blip_clear(right);
				return;
			}
		}
		void* tmpBuf = dspBuffer[bufferId].data_pcm16;
		memset(&dspBuffer[bufferId], 0, sizeof(dspBuffer[bufferId]));
		dspBuffer[bufferId].data_pcm16 = tmpBuf;
		dspBuffer[bufferId].nsamples = AUDIO_SAMPLES;
		blip_read_samples(left, dspBuffer[bufferId].data_pcm16, AUDIO_SAMPLES, true);
		blip_read_samples(right, dspBuffer[bufferId].data_pcm16 + 1, AUDIO_SAMPLES, true);
		DSP_FlushDataCache(dspBuffer[bufferId].data_pcm16, AUDIO_SAMPLES * 2 * sizeof(int16_t));
		ndspChnWaveBufAdd(0, &dspBuffer[bufferId]);
	}
}

static const char selectorMusicPath[] = "sdmc:/3ds/xtreme-emulator/tema-zero.pcm";
static const char selectorMusicTemp[] = "sdmc:/3ds/xtreme-emulator/tema-zero.part";
static struct XtremeMusicCapture selectorCapture;
static unsigned selectorCaptureFrames;
static FILE* selectorMusic;
static bool selectorMusicTried;

static void _finishSelectorCapture(bool complete) {
	xtremeMusicStop(&selectorCapture);
	const bool closed = fclose(selectorCapture.output) == 0;
	selectorCapture.output = NULL;
	if (closed && complete && rename(selectorMusicTemp, selectorMusicPath) == 0) {
		selectorMusic = fopen(selectorMusicPath, "rb");
		if (selectorMusic) _resetAudioQueue();
	} else {
		remove(selectorMusicTemp);
	}
}

static void _stopSelectorMusic(void) {
	if (selectorCapture.output) _finishSelectorCapture(false);
	if (selectorMusic) {
		_resetAudioQueue();
		fclose(selectorMusic);
		selectorMusic = NULL;
	}
	selectorMusicTried = false;
}

static void _updateSelectorMusic(void) {
	if (hasSound != DSP_SUPPORTED || !audioLeft) return;
	if (!selectorMusicTried) {
		selectorMusicTried = true;
		selectorMusic = fopen(selectorMusicPath, "rb");
		if (selectorMusic) {
			_resetAudioQueue();
		} else {
			FILE* output = fopen(selectorMusicTemp, "wb");
			if (output) {
				if (xtremeMusicStart(&selectorCapture, xtremePaths[0], output)) {
					selectorCaptureFrames = 0;
				} else {
					fclose(output);
					selectorCapture.output = NULL;
					remove(selectorMusicTemp);
				}
			}
		}
	}
	for (unsigned i = 0; i < 6 && selectorCapture.core; ++i) {
		enum XtremeMusicResult result = xtremeMusicFrame(&selectorCapture);
		if (++selectorCaptureFrames > 2400 || result != XTREME_MUSIC_CAPTURING) {
			_finishSelectorCapture(result == XTREME_MUSIC_COMPLETE);
		}
	}
	if (!selectorMusic) return;

	for (unsigned i = 0; i < DSP_BUFFERS; ++i) {
		ndspWaveBuf* wave = &dspBuffer[bufferId];
		if (wave->status == NDSP_WBUF_QUEUED || wave->status == NDSP_WBUF_PLAYING) return;
		int16_t* pcm = wave->data_pcm16;
		size_t frames = fread(pcm, 2 * sizeof(*pcm), AUDIO_SAMPLES, selectorMusic);
		if (frames < AUDIO_SAMPLES && feof(selectorMusic) && fseek(selectorMusic, 0, SEEK_SET) == 0) {
			frames += fread(pcm + 2 * frames, 2 * sizeof(*pcm), AUDIO_SAMPLES - frames, selectorMusic);
		}
		if (frames < AUDIO_SAMPLES) {
			_stopSelectorMusic();
			selectorMusicTried = true;
			return;
		}

		memset(wave, 0, sizeof(*wave));
		wave->data_pcm16 = pcm;
		wave->nsamples = AUDIO_SAMPLES;
		DSP_FlushDataCache(pcm, AUDIO_SAMPLES * 2 * sizeof(*pcm));
		ndspChnWaveBufAdd(0, wave);
		bufferId = (bufferId + 1) & (DSP_BUFFERS - 1);
	}
}

static enum GUIKeyboardStatus _keyboardRun(struct GUIKeyboardParams* keyboard) {
	SwkbdState swkbd;
	swkbdInit(&swkbd, SWKBD_TYPE_NORMAL, 2, keyboard->maxLen);
	swkbdSetInitialText(&swkbd, keyboard->result);
	if (keyboard->multiline) {
		swkbdSetFeatures(&swkbd, SWKBD_MULTILINE);
	}

	SwkbdButton button = swkbdInputText(&swkbd,  keyboard->result, sizeof( keyboard->result));
	if (button == SWKBD_BUTTON_CONFIRM) {
		return GUI_KEYBOARD_DONE;
	} else {
		return GUI_KEYBOARD_CANCEL;
	}
}

THREAD_ENTRY _core2Test(void* context) {
	UNUSED(context);
}

enum RandomizerPage { RANDOMIZER_CLOSED, RANDOMIZER_OPTIONS, RANDOMIZER_PALETTE, RANDOMIZER_CUSTOM_GEAR, RANDOMIZER_SEEDS };
static enum RandomizerPage randomizerPage;
static struct XtremeRandomizer randomizerSettings = { .options = 7, .gear = RANDOMIZER_GEAR_NORMAL };
static struct XtremeRandomizer randomizerDefaults;
static bool randomizerPalettesLoaded;
static unsigned randomizerPalette;
static unsigned randomizerColor;
static struct XtremeSeeds seedList;
static char selectedSeedPath[SEED_PATH_SIZE];
static char randomizerError[96];
static char generatedRandomizer[96];
static uint8_t* randomizerSource;
static struct XtremeGeneratedRom randomizerResult;
static bool generatedOk;
static bool randomizerSaved;
static Thread randomizerThread;
static uint64_t generationEntropy;
static uint64_t generationStarted;
static enum { GENERATION_IDLE, GENERATION_PREPARE, GENERATION_RUN, GENERATION_SAVE, GENERATION_FINISH } generationPhase;

static const char* const randomizerOptions[] = {
	"Objetos", "Capsulas", "Recompensas de jefes", "Jefes bloqueados",
	"Progresion completa", "Textos de objetos", "Debilidades de jefes"
};
static const char* const randomizerGear[RANDOMIZER_GEAR_COUNT] = { "Ninguno", "Normal", "Generoso", "Custom" };
static const char* const randomizerPalettes[] = {
	"X-Buster", "Shotgun Ice", "Electric Spark", "Storm Tornado", "Rolling Shield",
	"Spin Wheel", "Magnet Mine", "Silk Shot", "Speed Burner"
};

static void _generateRandomizer(void* unused) {
	UNUSED(unused);
	generatedOk = xtremeGenerateRandomizer(randomizerSource, &randomizerSettings, generationEntropy,
		&randomizerResult, randomizerError, sizeof(randomizerError));
}

static void _clearRandomizerResult(void) {
	free(randomizerSource);
	free(randomizerResult.data);
	free(randomizerResult.seed);
	randomizerSource = NULL;
	randomizerResult = (struct XtremeGeneratedRom) {0};
}

static bool _ensureRandomizerPalettes(void) {
	if (!xtremeReadPalettes(xtremePaths[0], &randomizerDefaults)) {
		snprintf(randomizerError, sizeof(randomizerError), "Falta vanilla.gbc en la SD");
		return false;
	}
	if (!randomizerPalettesLoaded) {
		memcpy(randomizerSettings.colors, randomizerDefaults.colors, sizeof(randomizerSettings.colors));
		randomizerPalettesLoaded = true;
	}
	return true;
}

static void _updateRandomizerGeneration(void) {
	switch (generationPhase) {
	case GENERATION_PREPARE:
		if (_ensureRandomizerPalettes()) {
			randomizerSource = xtremeReadRandomizerRom(xtremePaths[0]);
			if (randomizerSource) {
				s32 priority = 0x30;
				svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
				// Yield to the selector whenever it can draw the next frame.
				if (priority < 0x3F) ++priority;
				randomizerThread = threadCreate(_generateRandomizer, NULL, 0x40000, priority, 0, false);
			}
			if (!randomizerThread) {
				snprintf(randomizerError, sizeof(randomizerError), "%s",
					randomizerSource ? "No se pudo iniciar el generador" : "Se requiere una ROM limpia de 1 MiB");
				_clearRandomizerResult();
			}
		}
		generationPhase = randomizerThread ? GENERATION_RUN : GENERATION_FINISH;
		break;
	case GENERATION_RUN:
		// A nonblocking wait can return a positive informational timeout.
		if (threadJoin(randomizerThread, 0) == 0) {
			threadFree(randomizerThread);
			randomizerThread = NULL;
			generationPhase = GENERATION_SAVE;
		}
		break;
	case GENERATION_SAVE:
		if (generatedOk && !xtremeWriteRandomizer(&randomizerResult, generationEntropy,
			generatedRandomizer, sizeof(generatedRandomizer))) {
			generatedOk = false;
			snprintf(randomizerError, sizeof(randomizerError), "No se pudo guardar la ROM");
		}
		_clearRandomizerResult();
		if (generatedOk) {
			FILE* file = fopen("/3ds/xtreme-emulator/randomizer-last.txt", "w");
			if (file) {
				fputs(strrchr(generatedRandomizer, '/') + 1, file);
				fclose(file);
			}
			randomizerSaved = true;
		}
		generationPhase = GENERATION_FINISH;
		break;
	case GENERATION_FINISH:
		if (osGetTime() - generationStarted >= 650) generationPhase = GENERATION_IDLE;
		break;
	case GENERATION_IDLE:
		break;
	}
}

static const uint32_t randomizerInk = 0xFF421E0A;
static const uint32_t randomizerControl = 0xFFE8F19D;
static const uint32_t randomizerBlue = 0xFFAB5300;

struct RandomizerButton {
	int x, y, width, height;
};

static const struct RandomizerButton palettesButton = { 14, 170, 92, 23 };
static const struct RandomizerButton generateButton = { 114, 170, 92, 23 };
static const struct RandomizerButton playButton = { 214, 170, 92, 23 };
static const struct RandomizerButton seedBackButton = { 14, 203, 92, 30 };
static const struct RandomizerButton seedDeleteButton = { 114, 203, 92, 30 };
static const struct RandomizerButton seedPlayButton = { 214, 203, 92, 30 };
static const struct RandomizerButton seedPrevButton = { 14, 169, 75, 24 };
static const struct RandomizerButton seedNextButton = { 231, 169, 75, 24 };
static const struct RandomizerButton optionsBackButton = { 14, 204, 78, 28 };
static const struct RandomizerButton gearBackButton = { 104, 204, 112, 28 };
static const struct RandomizerButton paletteBackButton = { 14, 204, 114, 28 };
static const struct RandomizerButton restoreButton = { 162, 204, 144, 28 };
static const struct RandomizerButton gearButton = { 14, 144, 192, 23 };
static const struct RandomizerButton modifyButton = { 222, 144, 84, 23 };

static bool _randomizerHit(const struct RandomizerButton* button, touchPosition touch) {
	return touch.px >= button->x && touch.px < button->x + button->width &&
		touch.py >= button->y && touch.py < button->y + button->height;
}

static void _randomizerButton(struct GUIFont* font, const struct RandomizerButton* button,
		const char* label, bool back) {
	const int x = button->x, y = button->y, w = button->width, h = button->height;
	_menuRect(x, y, w, h, randomizerInk);
	_menuRect(x + 1, y + 1, w - 2, h - 2, 0xFFE6E6E6);
	_menuRect(x + 2, y + 2, w - 4, h - 4, back ? randomizerBlue : randomizerControl);
	ctrFlushBatch();
	GUIFontPrint(font, x + w / 2, y + h / 2 + 5, GUI_ALIGN_HCENTER,
		back ? 0xFFFFFFFF : randomizerInk, label);
}

static void _drawRandomizerSurface(void) {
	_drawMenuTexture(MENU_BACKGROUND, 0);
	_drawMenuQuad(MENU_BAR, 200, 0, 1, 1, 0, 196, 320, 44, 0xFFFFFFFF);
	ctrFlushBatch();
}

enum {
	LAUNCH_LEFT = 32, LAUNCH_WIDTH = 256, LAUNCH_HEIGHT = 47,
	LAUNCH_VANILLA_Y = 46, LAUNCH_RANDOMIZER_Y = 103
};

static void _drawLaunchFrame(void) {
	_drawMenuTexture(MENU_BACKGROUND, 0);
	_drawMenuTexture(MENU_LAUNCH_HEADER, 0);
	_drawMenuQuad(MENU_BAR, 200, 0, 1, 1, 0, 196, 320, 44, 0xFFFFFFFF);
	ctrFlushBatch();
}

static void _drawLaunchButton(struct GUIFont* font, int y, const char* label,
		enum MenuTexture icon, int sx, int sy, int width, int height) {
	const uint32_t navy = 0xFF421E0A;
	_menuRect(LAUNCH_LEFT, y + 3, LAUNCH_WIDTH, LAUNCH_HEIGHT, navy);
	_menuRect(LAUNCH_LEFT, y, LAUNCH_WIDTH, LAUNCH_HEIGHT, 0xFFE6E6E6);
	_menuRect(LAUNCH_LEFT + 2, y + 2, LAUNCH_WIDTH - 4, LAUNCH_HEIGHT - 4, 0xFF795334);
	_menuRect(LAUNCH_LEFT + 4, y + 4, LAUNCH_WIDTH - 8, LAUNCH_HEIGHT - 8, navy);
	ctrFlushBatch();
	_drawMenuRegion(icon, sx, sy, width, height, LAUNCH_LEFT + 14, y + (LAUNCH_HEIGHT - height) / 2);
	GUIFontPrint(font, LAUNCH_LEFT + LAUNCH_WIDTH / 2, y + 28, GUI_ALIGN_HCENTER, 0xFFFFFFFF, label);
	GUIFontPrint(font, LAUNCH_LEFT + LAUNCH_WIDTH - 20, y + 28, GUI_ALIGN_HCENTER, inventoryYellow, ">");
}

static void _drawLaunchLogo(void) {
	const unsigned scaleX = gfxIsWide() ? 2 : 1;
	C3D_FrameDrawOn(topScreen[doubleBuffer]);
	ctrSetViewportSize(400 * scaleX, 240, true);
	_drawMenuQuad(MENU_LAUNCH_LOGO, 0, 0, 360, 164, 20 * scaleX, 38, 360 * scaleX, 164, 0xFFFFFFFF);
	ctrFlushBatch();
}

static void _drawLauncher(struct GUIFont* font, const char* missingRom) {
	_drawLaunchFrame();
	_drawLaunchButton(font, LAUNCH_VANILLA_Y, "Jugar Vanilla",
		MENU_WEAPON_ICONS, WEAPON_X, WEAPON_SHEET_Y, 32, 32);
	_drawLaunchButton(font, LAUNCH_RANDOMIZER_Y, "Randomizer", MENU_KEYS_BUTTON, 0, 0, 30, 27);
	if (missingRom) {
		GUIFontPrint(font, 160, 190, GUI_ALIGN_HCENTER, 0xFF421E0A, "No se pudo abrir la ROM en la SD");
		GUIFontPrint(font, 160, 214, GUI_ALIGN_HCENTER, 0xFFFFFFFF, missingRom);
	} else {
		if (R_FAILED(audioInitResult)) {
			GUIFontPrintf(font, 160, 173, GUI_ALIGN_HCENTER, randomizerInk,
				"Audio NDSP: %08lX", (unsigned long) (uint32_t) audioInitResult);
		} else if (hasSound == NO_SOUND) {
			GUIFontPrint(font, 160, 173, GUI_ALIGN_HCENTER, randomizerInk, "Audio: memoria insuficiente");
		} else if (selectorCapture.core) {
			GUIFontPrint(font, 160, 173, GUI_ALIGN_HCENTER, randomizerInk, "Extrayendo musica...");
		}
		GUIFontPrint(font, 160, 223, GUI_ALIGN_HCENTER, 0xFFFFFFFF, "B: salir");
	}
}

static void _drawRandomizerLoading(struct GUIFont* font) {
	_drawLaunchFrame();
	GUIFontPrint(font, 160, 63, GUI_ALIGN_HCENTER, randomizerInk,
		generationPhase == GENERATION_SAVE ? "Guardando ROM..." : "Generando partida...");
	enum { SEGMENTS = 12, FIRST_SEGMENT_X = 78, SEGMENT_STEP = 14, SEGMENT_WIDTH = 10, RUNNER_WIDTH = 32 };
	const uint64_t step = (osGetTime() - generationStarted) / 160;
	const unsigned active = step % SEGMENTS;
	const int runnerX = FIRST_SEGMENT_X + SEGMENT_STEP * active + (SEGMENT_WIDTH - RUNNER_WIDTH) / 2;
	_drawMenuQuad(MENU_RUNNING_X, RUNNER_WIDTH * (step & 1), 0, RUNNER_WIDTH, 26,
		runnerX, 88, RUNNER_WIDTH, 26, randomizerInk);
	ctrFlushBatch();
	_menuRect(72, 114, 176, 20, 0xFF421E0A);
	for (unsigned i = 0; i < SEGMENTS; ++i) {
		const unsigned distance = (active + SEGMENTS - i) % SEGMENTS;
		const uint32_t color = distance == 0 ? inventoryYellow : distance < 3 ? 0xFFBD9839 : 0xFF795334;
		_menuRect(FIRST_SEGMENT_X + SEGMENT_STEP * i, 118, SEGMENT_WIDTH, 12, color);
	}
	ctrFlushBatch();
}


static void _drawSeedList(struct GUIFont* font) {
	_drawRandomizerSurface();
	GUIFontPrint(font, 160, 22, GUI_ALIGN_HCENTER, randomizerInk, "Semillas del Randomizer");
	if (seedList.confirmDelete) {
		const struct XtremeSeed* seed = &seedList.entries[seedList.selected];
		GUIFontPrint(font, 160, 77, GUI_ALIGN_HCENTER, randomizerInk, "Borrar esta semilla?");
		GUIFontPrint(font, 160, 104, GUI_ALIGN_HCENTER, randomizerInk, seed->title);
		GUIFontPrint(font, 160, 128, GUI_ALIGN_HCENTER, randomizerInk, seed->file);
		GUIFontPrint(font, 160, 155, GUI_ALIGN_HCENTER, randomizerInk, "Se borraran la partida y los checkpoints");
		_randomizerButton(font, &seedBackButton, "Cancelar", true);
		_randomizerButton(font, &seedPlayButton, "Confirmar", true);
		return;
	}
	_randomizerButton(font, &seedBackButton, "Volver", true);
	if (seedList.count) {
		const size_t first = seedList.selected / SEED_ROWS * SEED_ROWS;
		for (size_t i = first; i < seedList.count && i < first + SEED_ROWS; ++i) {
			const struct XtremeSeed* seed = &seedList.entries[i];
			const int y = SEED_ROW_TOP + (i - first) * SEED_ROW_STEP;
			const bool selected = i == seedList.selected;
			const uint32_t text = selected ? 0xFFFFFFFF : randomizerInk;
			_menuRect(14, y, 292, 25, selected ? randomizerBlue : randomizerControl);
			const bool latest = !strcmp(seed->file, seedList.lastPlayed);
			if (latest) _menuRect(200, y + 4, 103, 17, randomizerInk);
			ctrFlushBatch();
			GUIFontPrint(font, 22, y + 11, GUI_ALIGN_LEFT, text, seed->title);
			GUIFontPrint(font, 22, y + 23, GUI_ALIGN_LEFT, text, seed->file);
			if (latest) GUIFontPrint(font, 251, y + 17, GUI_ALIGN_HCENTER, inventoryYellow, "Ultima jugada");
		}
		if (first) _randomizerButton(font, &seedPrevButton, "<", false);
		if (first + SEED_ROWS < seedList.count) _randomizerButton(font, &seedNextButton, ">", false);
		GUIFontPrintf(font, 160, 181, GUI_ALIGN_HCENTER, randomizerInk, "%zu / %zu",
			first / SEED_ROWS + 1, (seedList.count - 1) / SEED_ROWS + 1);
		_randomizerButton(font, &seedDeleteButton, "Borrar", true);
		_randomizerButton(font, &seedPlayButton, "Jugar", true);
	} else {
		GUIFontPrint(font, 160, 98, GUI_ALIGN_HCENTER, randomizerInk, "No hay semillas guardadas.");
	}
	if (seedList.status) GUIFontPrint(font, 160, 195, GUI_ALIGN_HCENTER, randomizerInk, seedList.status);
}

static void _drawRandomizerOptions(struct GUIFont* font) {
	_drawRandomizerSurface();
	GUIFontPrint(font, 160, 22, GUI_ALIGN_HCENTER, randomizerInk, "Randomizer");
	for (unsigned i = 0; i < sizeof(randomizerOptions) / sizeof(*randomizerOptions); ++i) {
		const bool enabled = randomizerSettings.options & (1u << i);
		_menuRect(14, 30 + 16 * i, 292, 15, randomizerControl);
		_menuRect(232, 31 + 16 * i, 52, 13, enabled ? randomizerBlue : 0xFFE0D6A0);
		ctrFlushBatch();
		GUIFontPrint(font, 24, 43 + 16 * i, GUI_ALIGN_LEFT, randomizerInk, randomizerOptions[i]);
		GUIFontPrint(font, 258, 44 + 16 * i, GUI_ALIGN_HCENTER,
			enabled ? 0xFFFFFFFF : randomizerInk, enabled ? "Si" : "No");
	}
	_menuRect(gearButton.x, gearButton.y, gearButton.width, gearButton.height, randomizerControl);
	ctrFlushBatch();
	GUIFontPrintf(font, 24, 160, GUI_ALIGN_LEFT, randomizerInk, "Equipo inicial: %s", randomizerGear[randomizerSettings.gear]);
	if (randomizerSettings.gear == RANDOMIZER_GEAR_CUSTOM)
		_randomizerButton(font, &modifyButton, "Mod", false);
	_randomizerButton(font, &palettesButton, "Paletas", false);
	_randomizerButton(font, &generateButton, "Generar", false);
	_randomizerButton(font, &playButton, "Jugar", false);
	_randomizerButton(font, &optionsBackButton, "Volver", true);
	if (*randomizerError) {
		size_t length = strcspn(randomizerError, "\r\n");
		while (length && GUIFontSpanCountWidth(font, randomizerError, length) > 204) --length;
		GUIFontPrintf(font, 104, 223, GUI_ALIGN_LEFT, 0xFFF2E7FF, "%.*s", (int) length, randomizerError);
	} else if (randomizerSaved) {
		GUIFontPrint(font, 205, 223, GUI_ALIGN_HCENTER, inventoryYellow, "ROM generada. Toca Jugar.");
	}
}

// Match the order returned by getStartingGearGroups in the Randomizer.
static const char* const randomizerGearItems[] = {
	"Casco", "Brazos", "Cuerpo", "Botas",
	"Shotgun Ice", "Electric Spark", "Rolling Shield", "Storm Tornado",
	"Silk Shot", "Spin Wheel", "Magnet Mine", "Speed Burner",
	"Zero 1", "Zero 2", "Zero 3", "Zero 4"
};

static unsigned _customGearIndex(unsigned column, unsigned row) {
	if (column) return 4 + row;
	return row < 4 ? row : 8 + row;
}

static void _drawCustomGear(struct GUIFont* font) {
	_drawRandomizerSurface();
	GUIFontPrint(font, 160, 23, GUI_ALIGN_HCENTER, randomizerInk, "Equipo inicial Custom");
	for (unsigned column = 0; column < 2; ++column) {
		for (unsigned row = 0; row < 8; ++row) {
			const unsigned item = _customGearIndex(column, row);
			const bool enabled = randomizerSettings.customGear & (1u << item);
			const int x = 14 + 160 * column;
			const int y = 49 + 17 * row;
			_menuRect(x - 4, y - 13, 148, 16, randomizerControl);
			ctrFlushBatch();
			const uint32_t color = enabled ? randomizerBlue : randomizerInk;
			GUIFontPrint(font, x, y, GUI_ALIGN_LEFT, color, enabled ? "[X]" : "[ ]");
			GUIFontPrint(font, x + 25, y, GUI_ALIGN_LEFT, color, randomizerGearItems[item]);
		}
	}
	_randomizerButton(font, &gearBackButton, "Volver", true);
}

static void _drawRandomizerPalette(struct GUIFont* font) {
	_drawRandomizerSurface();
	GUIFontPrint(font, 160, 22, GUI_ALIGN_HCENTER, randomizerInk, "Paletas");
	GUIFontPrint(font, 160, 48, GUI_ALIGN_HCENTER, randomizerInk, randomizerPalettes[randomizerPalette]);
	GUIFontPrint(font, 34, 48, GUI_ALIGN_HCENTER, randomizerInk, "<");
	GUIFontPrint(font, 286, 48, GUI_ALIGN_HCENTER, randomizerInk, ">");
	for (unsigned i = 0; i < RANDOMIZER_COLORS; ++i) {
		const int x = 54 + i * 54;
		_menuRect(x, 60, 28, 25, _menuRgb555(randomizerSettings.colors[randomizerPalette][i]));
		if (i == randomizerColor) _menuSelection(x - 2, 58, 32, 29, 2);
	}
	ctrFlushBatch();
	const uint16_t color = randomizerSettings.colors[randomizerPalette][randomizerColor];
	static const char* const channels[] = { "Rojo", "Verde", "Azul" };
	static const uint32_t bars[] = { 0xFF4E53FA, 0xFF57D74D, 0xFFF6A74B };
	for (unsigned channel = 0; channel < 3; ++channel) {
		const int y = 103 + 27 * channel;
		const unsigned value = (color >> (5 * channel)) & 31;
		_menuRect(93, y, 192, 10, 0xFF473D33);
		_menuRect(93, y, 6 * (value + 1), 10, bars[channel]);
		ctrFlushBatch();
		GUIFontPrint(font, 22, y + 10, GUI_ALIGN_LEFT, randomizerInk, channels[channel]);
		GUIFontPrintf(font, 289, y + 10, GUI_ALIGN_LEFT, randomizerInk, "%u", value);
	}
	_randomizerButton(font, &paletteBackButton, "Volver", true);
	_randomizerButton(font, &restoreButton, "Restaurar paleta", false);
}

static void _palettePreviewRect(int x, int y, int width, int height, uint32_t color) {
	// ctrAddRectEx clips positive-width quads starting at x >= 400.
	if (x >= 400) _menuRect(x + width, y, -width, height, color);
	else _menuRect(x, y, width, height, color);
}

static void _drawRandomizerPalettePreview(void) {
	const unsigned scaleX = gfxIsWide() ? 2 : 1;
	const uint16_t* palette = randomizerSettings.colors[randomizerPalette];
	uint32_t colors[4];
	for (unsigned i = 1; i < 4; ++i) colors[i] = _menuRgb555(palette[i]);
	C3D_FrameDrawOn(topScreen[doubleBuffer]);
	ctrSetViewportSize(400 * scaleX, 240, true);
	_menuRect(0, 0, 400 * scaleX, 240, 0xFF776552);
	xtremeDrawPalettePreview(colors, scaleX, _palettePreviewRect);
	ctrFlushBatch();
}

static void _randomizerPaletteInput(u32 pressed, u32 held, touchPosition touch) {
	if (pressed & KEY_B) {
		randomizerPage = RANDOMIZER_OPTIONS;
		return;
	}
	if (pressed & KEY_LEFT || (pressed & KEY_TOUCH && touch.py >= 27 && touch.py < 52 && touch.px < 70)) {
		randomizerPalette = (randomizerPalette + RANDOMIZER_PALETTES - 1) % RANDOMIZER_PALETTES;
	} else if (pressed & KEY_RIGHT || (pressed & KEY_TOUCH && touch.py >= 27 && touch.py < 52 && touch.px >= 250)) {
		randomizerPalette = (randomizerPalette + 1) % RANDOMIZER_PALETTES;
	} else if (pressed & KEY_TOUCH && touch.py >= 56 && touch.py < 89 && touch.px >= 48 && touch.px < 264) {
		randomizerColor = (touch.px - 48) / 54;
	} else if (held & KEY_TOUCH && touch.px >= 93 && touch.px < 285) {
		for (unsigned channel = 0; channel < 3; ++channel) {
			const unsigned y = 98 + 27 * channel;
			if (touch.py < y || touch.py >= y + 20) continue;
			const unsigned shift = 5 * channel;
			const unsigned value = (touch.px - 93) / 6;
			uint16_t* color = &randomizerSettings.colors[randomizerPalette][randomizerColor];
			*color = (*color & ~(31u << shift)) | (value << shift);
		}
	}
	if (pressed & KEY_TOUCH) {
		if (_randomizerHit(&paletteBackButton, touch)) randomizerPage = RANDOMIZER_OPTIONS;
		if (_randomizerHit(&restoreButton, touch))
			memcpy(randomizerSettings.colors[randomizerPalette], randomizerDefaults.colors[randomizerPalette],
				sizeof(randomizerSettings.colors[0]));
	}
}


int main() {
	rotation.d.sample = _sampleRotation;
	rotation.d.readTiltX = _readTiltX;
	rotation.d.readTiltY = _readTiltY;
	rotation.d.readGyroZ = _readGyroZ;

	stream.videoDimensionsChanged = 0;
	stream.postVideoFrame = 0;
	stream.postAudioFrame = 0;
	stream.postAudioBuffer = _postAudioBuffer;

	camera.d.startRequestImage = _startRequestImage;
	camera.d.stopRequestImage = _stopRequestImage;
	camera.d.requestImage = _requestImage;
	camera.buffer = NULL;
	camera.bufferSize = 0;
	camera.cam = SELECT_IN1;

	ptmuInit();
	mcuHwcInit();
	camInit();

	audioInitResult = ndspInit();
	if (R_SUCCEEDED(audioInitResult)) {
		audioLeft = linearMemAlign(AUDIO_SAMPLES * DSP_BUFFERS * 2 * sizeof(int16_t), 0x80);
		if (audioLeft) {
			hasSound = DSP_SUPPORTED;
			ndspSetOutputMode(NDSP_OUTPUT_STEREO);
			ndspSetOutputCount(1);
			ndspChnReset(0);
			ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
			ndspChnSetInterp(0, NDSP_INTERP_NONE);
			ndspChnSetRate(0, 0x8000);
			_resetAudioQueue();
		} else {
			ndspExit();
		}
	}


	gfxInit(GSP_BGR8_OES, GSP_BGR8_OES, true);
	gfxSetWide(false);

	if (!_initGpu()) {
		outputTexture[0].data = 0;
		_cleanup();
		return 1;
	}

	C3D_TexSetWrap(&upscaleBufferTex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	C3D_TexSetFilter(&upscaleBufferTex, GPU_LINEAR, GPU_LINEAR);

	int i;
	for (i = 0; i < 2; ++i) {
		if (!C3D_TexInitVRAM(&outputTexture[i], 256, 256, GPU_RGB565)) {
			_cleanup();
			return 1;
		}
		C3D_TexSetWrap(&outputTexture[i], GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
		C3D_TexSetFilter(&outputTexture[i], GPU_NEAREST, GPU_NEAREST);
		void* outputTextureEnd = (u8*)outputTexture[i].data + 256 * 256 * 2;

		// Zero texture data to make sure no garbage around the border interferes with filtering
		GX_MemoryFill(outputTexture[i].data, 0x0000, outputTextureEnd,
			GX_FILL_16BIT_DEPTH | GX_FILL_TRIGGER, NULL, 0, NULL, 0);
		gspWaitForPSC0();
	}

	struct GUIFont* font = GUIFontCreate();

	if (!font) {
		_cleanup();
		return 1;
	}
	const struct { const void* data; size_t size; } menuFiles[MENU_TEXTURE_COUNT] = {
		{ xtreme_background, xtreme_background_size },
		{ xtreme_launch_header, xtreme_launch_header_size },
		{ xtreme_launch_logo, xtreme_launch_logo_size },
		{ xtreme_running_x, xtreme_running_x_size },
		{ xtreme_weapons, xtreme_weapons_size },
		{ xtreme_armor, xtreme_armor_size },
		{ xtreme_shotokan, xtreme_shotokan_size },
		{ xtreme_config_normal, xtreme_config_normal_size },
		{ xtreme_config_simple, xtreme_config_simple_size },
		{ xtreme_bar, xtreme_bar_size },
		{ xtreme_keys_button, xtreme_keys_button_size },
		{ xtreme_checkpoints_button, xtreme_checkpoints_button_size },
		{ xtreme_stage_log_button, xtreme_stage_log_button_size },
		{ xtreme_sigma_logo, xtreme_sigma_logo_size },
		{ xtreme_zero_icons, xtreme_zero_icons_size },
		{ xtreme_weapon_icons, xtreme_weapon_icons_size },
		{ xtreme_tanks, xtreme_tanks_size },
		{ xtreme_helmet, xtreme_helmet_size },
		{ xtreme_body, xtreme_body_size },
		{ xtreme_arms, xtreme_arms_size },
		{ xtreme_boots, xtreme_boots_size },
	};
	for (unsigned i = 0; i < MENU_TEXTURE_COUNT; ++i) {
		inventoryRegions[i] = Tex3DS_TextureImport(menuFiles[i].data, menuFiles[i].size,
			&inventoryTextures[i], NULL, false);
		if (inventoryRegions[i]) {
			C3D_TexSetFilter(&inventoryTextures[i], GPU_NEAREST, GPU_NEAREST);
			C3D_TexFlush(&inventoryTextures[i]);
		}
	}
	outputBuffer = linearMemAlign(256 * 224 * sizeof(color_t), 0x80);

	struct mGUIRunner runner = {
		.params = {
			320, 240,
			font, "/",
			_drawStart, _drawEnd,
			_pollInput, _pollCursor,
			_batteryState,
			_guiPrepare, _guiFinish,
			_keyboardRun,
		},
		.keySources = (struct GUIInputKeys[]) {
			{
				.name = "3DS Input",
				.id = _3DS_INPUT,
				.keyNames = (const char*[]) {
					"A",
					"B",
					"Select",
					"Start",
					"D-Pad Right",
					"D-Pad Left",
					"D-Pad Up",
					"D-Pad Down",
					"R",
					"L",
					"X",
					"Y",
					0,
					0,
					"ZL",
					"ZR",
					0,
					0,
					0,
					0,
					0,
					0,
					0,
					0,
					"C-Stick Right",
					"C-Stick Left",
					"C-Stick Up",
					"C-Stick Down",
				},
				.nKeys = 28
			},
			{ .id = 0 }
		},
		.configExtra = (struct GUIMenuItem[]) {
			{
				.title = "Screen mode",
				.data = GUI_V_S("screenMode"),
				.submenu = 0,
				.state = SM_PA_TOP,
				.validStates = (const char*[]) {
					"Pixel-Accurate/Bottom",
					"Aspect-Ratio Fit/Bottom",
					"Stretched/Bottom",
					"Pixel-Accurate/Top",
					"Aspect-Ratio Fit/Top",
					"Stretched/Top",
				},
				.nStates = 6
			},
			{
				.title = "Filtering",
				.data = GUI_V_S("filterMode"),
				.submenu = 0,
				.state = FM_LINEAR_2x,
				.validStates = (const char*[]) {
					NULL, // Disable choosing nearest neighbor; it always looks bad
					"Bilinear (smoother)",
					"Bilinear (pixelated)",
				},
				.nStates = 3
			},
			{
				.title = "Screen darkening",
				.data = GUI_V_S("darkenMode"),
				.submenu = 0,
				.state = DM_NATIVE,
				.validStates = (const char*[]) {
					"None",
					"Dark",
					"Very dark",
					"Grayed",
				},
				.nStates = 4
			},
			{
				.title = "Camera",
				.data = GUI_V_S("camera"),
				.submenu = 0,
				.state = 1,
				.validStates = (const char*[]) {
					"None",
					"Inner",
					"Outer",
				},
				.nStates = 3
			}
		},
		.nConfigExtra = 4,
		.setup = _setup,
		.teardown = 0,
		.gameLoaded = _gameLoaded,
		.gameUnloaded = _gameUnloaded,
		.prepareForFrame = _prepareForFrame,
		.disableSaveStates = true,
		.isPaused = _isPaused,
		.drawFrame = _drawFrame,
		.drawScreenshot = _drawScreenshot,
		.paused = _gameUnloaded,
		.unpaused = _gameLoaded,
		.incrementScreenMode = _incrementScreenMode,
		.setFrameLimiter = _setFrameLimiter,
		.pollGameInput = _pollGameInput,
		.running = _running
	};

	runner.autosave.running = true;
	MutexInit(&runner.autosave.mutex);
	ConditionInit(&runner.autosave.cond);

	APT_SetAppCpuTimeLimit(20);
	runner.autosave.thread = threadCreate(mGUIAutosaveThread, &runner.autosave, 0x4000, 0x1F, 1, true);

	Thread thread2;
	if (ThreadCreate(&thread2, _core2Test, NULL) == 0) {
		core2 = true;
		ThreadJoin(&thread2);
	}

	mGUIInit(&runner, "3ds");

	_map3DSKey(&runner.params.keyMap, KEY_B, GUI_INPUT_BACK);
	_map3DSKey(&runner.params.keyMap, KEY_A, GUI_INPUT_SELECT);
	_map3DSKey(&runner.params.keyMap, KEY_UP, GUI_INPUT_UP);
	_map3DSKey(&runner.params.keyMap, KEY_DOWN, GUI_INPUT_DOWN);
	_map3DSKey(&runner.params.keyMap, KEY_LEFT, GUI_INPUT_LEFT);
	_map3DSKey(&runner.params.keyMap, KEY_RIGHT, GUI_INPUT_RIGHT);
	_map3DSKey(&runner.params.keyMap, KEY_CSTICK_UP, mGUI_INPUT_INCREASE_BRIGHTNESS);
	_map3DSKey(&runner.params.keyMap, KEY_CSTICK_DOWN, mGUI_INPUT_DECREASE_BRIGHTNESS);

	const char* missingRom = NULL;
	while (aptMainLoop()) {
		hidScanInput();
		u32 pressed = hidKeysDown();
		u32 held = hidKeysHeld();
		touchPosition touch = {0};
		if (held & KEY_TOUCH) hidTouchRead(&touch);
		int mode = -1;
		const char* gamePath = NULL;
		bool selectedSeed = false;
		if (generationPhase != GENERATION_IDLE) {
			_updateRandomizerGeneration();
		} else if (randomizerPage == RANDOMIZER_PALETTE) {
			_randomizerPaletteInput(pressed, held, touch);
		} else if (randomizerPage == RANDOMIZER_CUSTOM_GEAR) {
			if ((pressed & KEY_B) || ((pressed & KEY_TOUCH) && _randomizerHit(&gearBackButton, touch))) {
				randomizerPage = RANDOMIZER_OPTIONS;
			} else if ((pressed & KEY_TOUCH) && touch.py >= 36 && touch.py < 172 &&
				((touch.px >= 10 && touch.px < 158) || (touch.px >= 170 && touch.px < 318))) {
				randomizerSettings.customGear ^= 1u << _customGearIndex(touch.px >= 160, (touch.py - 36) / 17);
			}
		} else if (randomizerPage == RANDOMIZER_SEEDS) {
			const enum XtremeSeedAction action = xtremeSeedsInput(&seedList, pressed, touch.px, touch.py);
			if (action == SEED_BACK) randomizerPage = RANDOMIZER_OPTIONS;
			if (action == SEED_PLAY && xtremeSeedPath(&seedList, selectedSeedPath)) {
				selectedSeed = true;
				mode = 1;
				gamePath = selectedSeedPath + sizeof("sdmc:") - 1;
			}
		} else if (randomizerPage == RANDOMIZER_OPTIONS) {
			if ((pressed & KEY_B) || ((pressed & KEY_TOUCH) && _randomizerHit(&optionsBackButton, touch))) {
				randomizerPage = RANDOMIZER_CLOSED;
			} else if ((pressed & KEY_A) || ((pressed & KEY_TOUCH) && _randomizerHit(&playButton, touch))) {
				randomizerError[0] = 0;
				randomizerSaved = false;
				xtremeSeedsOpen(&seedList, XTREME_SEED_DIRECTORY);
				randomizerPage = RANDOMIZER_SEEDS;
			} else if (pressed & KEY_TOUCH) {
				if (touch.px >= 14 && touch.px < 306 && touch.py >= 30 && touch.py < 142 &&
					(touch.py - 30) % 16 < 15) {
					randomizerSettings.options ^= 1u << ((touch.py - 30) / 16);
				} else if (_randomizerHit(&gearButton, touch)) {
					randomizerSettings.gear = (randomizerSettings.gear + 1) % RANDOMIZER_GEAR_COUNT;
				} else if (randomizerSettings.gear == RANDOMIZER_GEAR_CUSTOM && _randomizerHit(&modifyButton, touch)) {
					randomizerPage = RANDOMIZER_CUSTOM_GEAR;
				} else if (_randomizerHit(&palettesButton, touch)) {
					randomizerError[0] = 0;
					if (_ensureRandomizerPalettes()) randomizerPage = RANDOMIZER_PALETTE;
				} else if (_randomizerHit(&generateButton, touch)) {
					randomizerError[0] = 0;
					randomizerSaved = false;
					generationStarted = osGetTime();
					generationEntropy = svcGetSystemTick() ^ (generationStarted << 19);
					generationPhase = GENERATION_PREPARE;
				}
			}
		} else if (pressed & KEY_B) {
			break;
		} else if (pressed & KEY_TOUCH) {
			if (touch.px >= LAUNCH_LEFT && touch.px < LAUNCH_LEFT + LAUNCH_WIDTH) {
				if (touch.py >= LAUNCH_VANILLA_Y && touch.py < LAUNCH_VANILLA_Y + LAUNCH_HEIGHT) mode = 0;
				else if (touch.py >= LAUNCH_RANDOMIZER_Y && touch.py < LAUNCH_RANDOMIZER_Y + LAUNCH_HEIGHT) {
					randomizerPage = RANDOMIZER_OPTIONS;
					randomizerError[0] = 0;
				}
			}
		}
		if (mode >= 0) {
			if (!gamePath) gamePath = xtremePaths[mode];
			struct VFile* rom = VFileOpen(gamePath, O_RDONLY);
			if (rom) {
				rom->close(rom);
				missingRom = NULL;
				xtremeMode = mode;
				inventoryPage = PAGE_WEAPONS;
				memset(&inventory, 0, sizeof(inventory));
				memset(visitedCheckpoints, 0, sizeof(visitedCheckpoints));
				memset(savedCheckpoints, 0, sizeof(savedCheckpoints));
				checkpointPath[0] = '\0';
				checkpointSlots = (struct XtremeSlots) { .active = XTREME_NO_SLOT };
				checkpointSlot = XTREME_NO_SLOT;
				memset(&stageLog, 0, sizeof(stageLog));
				memset(xtremeGbPickupEvents, 0, sizeof(xtremeGbPickupEvents));
				selectedStage = XTREME_NO_STAGE_LOG;
				stageLogOpen = false;
				checkpointCount = 0;
				inventoryDigitsReady = false;
				xtremePaused = false;
				captureStatus[0] = 0;
				_stopSelectorMusic();
				seedToMark = selectedSeed ? gamePath : NULL;
				seedMarkFailed = false;
				mGUIRun(&runner, gamePath);
				if (selectedSeed) {
					const bool loaded = !seedToMark;
					seedToMark = NULL;
					xtremeSeedsOpen(&seedList, XTREME_SEED_DIRECTORY);
					if (!loaded) seedList.status = "No se pudo abrir la ROM.";
					else if (seedMarkFailed) seedList.status = "No se pudo guardar la ultima jugada.";
				}
				_saveCheckpoints();
				xtremeLogFlush(&stageLog);
				xtremeMode = -1;
				continue;
			}
			if (selectedSeed) {
				xtremeSeedsOpen(&seedList, XTREME_SEED_DIRECTORY);
				seedList.status = "No se pudo abrir la ROM.";
			}
			missingRom = gamePath;
			if (mode == 1) snprintf(randomizerError, sizeof(randomizerError), "Genera una semilla o copia randomizer.gbc");
		}
		const bool selectingMode = generationPhase == GENERATION_IDLE && randomizerPage == RANDOMIZER_CLOSED;
		if (selectingMode) _updateSelectorMusic();
		else _stopSelectorMusic();

		_drawStart();
		if (selectingMode) _drawLaunchLogo();
		else if (generationPhase == GENERATION_IDLE && randomizerPage == RANDOMIZER_PALETTE)
			_drawRandomizerPalettePreview();
		_guiPrepare();
		if (generationPhase != GENERATION_IDLE) {
			_drawRandomizerLoading(font);
		} else if (randomizerPage == RANDOMIZER_OPTIONS) {
			_drawRandomizerOptions(font);
		} else if (randomizerPage == RANDOMIZER_SEEDS) {
			_drawSeedList(font);
		} else if (randomizerPage == RANDOMIZER_PALETTE) {
			_drawRandomizerPalette(font);
		} else if (randomizerPage == RANDOMIZER_CUSTOM_GEAR) {
			_drawCustomGear(font);
		} else {
			_drawLauncher(font, missingRom);
		}
		_guiFinish();
		_drawEnd();
	}
	_stopSelectorMusic();
	if (randomizerThread) {
		threadJoin(randomizerThread, UINT64_MAX);
		threadFree(randomizerThread);
	}
	_clearRandomizerResult();
	xtremeSeedsClose(&seedList);
	mGUIDeinit(&runner);

	_cleanup();
	return 0;
}
