#include "touch-menu.h"
#include "inventory.h"
#include "xtreme-controls.h"
#include "xtreme-palette-preview.h"
#include <citro2d.h>
#include <stdio.h>
#include <string.h>
#include "xtreme_arms.h"
#include "xtreme_armor.h"
#include "xtreme_shotokan.h"
#include "xtreme_background.h"
#include "xtreme_bar.h"
#include "xtreme_body.h"
#include "xtreme_boots.h"
#include "xtreme_config_normal.h"
#include "xtreme_config_simple.h"
#include "xtreme_helmet.h"
#include "xtreme_keys_button.h"
#include "xtreme_checkpoints_button.h"
#include "xtreme_stage_log_button.h"
#include "xtreme_tanks.h"
#include "xtreme_weapon_icons.h"
#include "xtreme_weapons.h"
#include "xtreme_zero_icons.h"
#include "xtreme_launch_header.h"
#include "xtreme_launch_logo.h"
#include "xtreme_running_x.h"

enum Page { WEAPONS, ARMOR, CONFIG, ZERO, KEYS, CHECKPOINTS };
enum Asset { BACKGROUND, BAR, WEAPON_PANEL, WEAPON_ICONS, ARMOR_PANEL, SHOTOKAN, BOOTS, ARMS, BODY, HELMET, TANKS,
    ZERO_ICONS, KEY_ICON, CHECKPOINT_ICON, STAGE_LOG_ICON, HEADER, LOGO, RUNNING_X, CONFIG_NORMAL, CONFIG_SIMPLE, ASSET_COUNT };
static C2D_SpriteSheet sheets[ASSET_COUNT];
static C2D_TextBuf textBuffer;
static C3D_RenderTarget* bottom;
static C3D_RenderTarget* topLogo;
static enum Page page;
static bool dirty, randomizerMode, lastPaused, topAttached, previewVisible;
static struct Inventory last;
static struct CheckpointView lastCheckpoints;
static unsigned lastSelectedStage;
static bool stageLogOpen, wasSelectingStage;
extern void xtreme_gambatte_set_weapon_graphics(const uint8_t* colors, const uint8_t* tiles,
    size_t size, const uint8_t* projectileColors);

static bool loadSheet(enum Asset id, const unsigned char* data, size_t size) {
    sheets[id] = C2D_SpriteSheetLoadFromMem(data, size);
    return sheets[id] != NULL;
}

bool touchMenuInit(void) {
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return false;
    if (!C2D_Init(512)) { C3D_Fini(); return false; }
    bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    topLogo = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, -1);
    textBuffer = C2D_TextBufNew(1024);
#define LOAD(id, asset) loadSheet(id, asset, asset##_size)
    if (!bottom || !topLogo || !textBuffer || !(LOAD(BACKGROUND, xtreme_background) && LOAD(BAR, xtreme_bar) &&
        LOAD(WEAPON_PANEL, xtreme_weapons) && LOAD(WEAPON_ICONS, xtreme_weapon_icons) &&
        LOAD(ARMOR_PANEL, xtreme_armor) && LOAD(SHOTOKAN, xtreme_shotokan) &&
        LOAD(BOOTS, xtreme_boots) && LOAD(ARMS, xtreme_arms) &&
        LOAD(BODY, xtreme_body) && LOAD(HELMET, xtreme_helmet) && LOAD(TANKS, xtreme_tanks) &&
        LOAD(ZERO_ICONS, xtreme_zero_icons) && LOAD(KEY_ICON, xtreme_keys_button) &&
        LOAD(CHECKPOINT_ICON, xtreme_checkpoints_button) && LOAD(STAGE_LOG_ICON, xtreme_stage_log_button) &&
        LOAD(HEADER, xtreme_launch_header) && LOAD(LOGO, xtreme_launch_logo) &&
        LOAD(RUNNING_X, xtreme_running_x) && LOAD(CONFIG_NORMAL, xtreme_config_normal) &&
        LOAD(CONFIG_SIMPLE, xtreme_config_simple))) {
        touchMenuFree();
        return false;
    }
#undef LOAD
    C2D_Prepare();
    touchMenuEnd();
    return true;
}

void touchMenuBegin(bool randomizer) {
    if (!bottom) return;
    // consoleInit uses RGB565 and a single buffer. Match Citro2D's RGB8 transfer.
    gfxSetScreenFormat(GFX_BOTTOM, GSP_BGR8_OES);
    gfxSetDoubleBuffering(GFX_BOTTOM, true);
    C3D_RenderTargetSetOutput(bottom, GFX_BOTTOM, GFX_LEFT,
        GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8));
    randomizerMode = randomizer;
    page = WEAPONS;
    lastSelectedStage = XTREME_NO_STAGE_LOG;
    stageLogOpen = false;
    wasSelectingStage = false;
    memset(&last, 0, sizeof(last));
    memset(&lastCheckpoints, 0, sizeof(lastCheckpoints));
    dirty = true;
}

void touchMenuEnd(void) {
    if (!bottom) return;
    C3D_FrameSync();
    C3D_RenderTargetDetachOutput(bottom);
}

void touchMenuFree(void) {
    for (unsigned i = 0; i < ASSET_COUNT; ++i) if (sheets[i]) C2D_SpriteSheetFree(sheets[i]);
    if (textBuffer) C2D_TextBufDelete(textBuffer);
    if (bottom) C3D_RenderTargetDelete(bottom);
    if (topLogo) C3D_RenderTargetDelete(topLogo);
    bottom = NULL;
    C2D_Fini();
    C3D_Fini();
}

static void image(enum Asset id, int x, int y) {
    C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheets[id], 0), x, y, 0.5f, NULL, 1, 1);
}

static void cropTinted(enum Asset id, int sx, int sy, int w, int h, int x, int y, const C2D_ImageTint* tint) {
    C2D_Image base = C2D_SpriteSheetGetImage(sheets[id], 0);
    const Tex3DS_SubTexture region = {
        .width = w, .height = h,
        .left = base.subtex->left + sx / (float) base.tex->width,
        .right = base.subtex->left + (sx + w) / (float) base.tex->width,
        .top = base.subtex->top - sy / (float) base.tex->height,
        .bottom = base.subtex->top - (sy + h) / (float) base.tex->height,
    };
    const C2D_Image clipped = { base.tex, &region };
    C2D_DrawImageAt(clipped, x, y, 0.5f, tint, 1, 1);
}

static void crop(enum Asset id, int sx, int sy, int w, int h, int x, int y) {
    cropTinted(id, sx, sy, w, h, x, y, NULL);
}

static void label(const char* text, int x, int y, float size, uint32_t color) {
    C2D_Text label;
    C2D_TextParse(&label, textBuffer, text);
    C2D_TextOptimize(&label);
    C2D_DrawText(&label, C2D_WithColor, x, y, 0.5f, size, size, color);
}

static void rect(int x, int y, int w, int h, uint32_t color) {
    C2D_DrawRectSolid(x, y, 0.5f, w, h, color);
}

static void border(int x, int y, int w, int h) {
    const uint32_t gold = C2D_Color32(255, 232, 44, 255);
    rect(x, y, w, 2, gold);
    rect(x, y + h - 2, w, 2, gold);
    rect(x, y, 2, h, gold);
    rect(x + w - 2, y, 2, h, gold);
}

static void drawWeaponsPanel(bool canEscape) {
    image(WEAPON_PANEL, 0, 0);
    if (!canEscape) {
        // The Escape icon is in the panel texture, immediately left of its label.
        C2D_ImageTint dim;
        C2D_PlainImageTint(&dim, C2D_Color32(0, 0, 0, 255), 0.45f);
        cropTinted(WEAPON_PANEL, 209, 152, 30, 28, 209, 152, &dim);
    }
}

static void drawWeapons(const struct Inventory* inv) {
    drawWeaponsPanel(inv->canEscape);
    crop(TANKS, 10, 105, 100, 16, 208, 120);
    for (unsigned i = 0; i < 9; ++i) {
        if (!(inv->weapons & (1u << i))) continue;
        const int x = 31 + 48 * (i % 3), y = 33 + 45 * (i / 3);
        crop(WEAPON_ICONS, x, y - 20, 32, 32, x, y);
        if (i == inv->weapon) border(x, y + 1, 32, 30);
        if (i) {
            char count[8];
            snprintf(count, sizeof(count), "%u", inv->ammo[i]);
            label(count, x + 9, y + 30, 0.43f, C2D_Color32(12, 43, 78, 255));
        }
    }
    for (unsigned i = 0; i < 4; ++i) {
        if (!(inv->tanks[i] & 0x80)) continue;
        const int x = 210 + 55 * (i % 2), y = 21 + 50 * (i / 2);
        crop(TANKS, 16 + 48 * (i % 2), 14 + 44 * (i / 2), 32, 32, x, y);
        const unsigned energy = inv->tanks[i] & 0x7F;
        const int fill = 2 * (energy > 12 ? 12 : energy);
        if (fill) rect(x + 9, y + 28 - fill, 14, fill, C2D_Color32(255, 232, 44, 255));
    }
}

static void drawArmor(unsigned armor, bool shotokan) {
    image(ARMOR_PANEL, 0, 0);
    if (armor & 8) image(BOOTS, 33, 113);
    if (armor & 2) image(ARMS, 28, 78);
    if (armor & 4) image(BODY, 43, 55);
    if (armor & 1) image(HELMET, 68, 25);
    if (randomizerMode) crop(SHOTOKAN, shotokan ? 32 : 0, 0, 32, 32, 272, 151);
}

static void drawZero(const struct Inventory* inv) {
    drawWeaponsPanel(inv->canEscape);
    for (unsigned i = 0; i < 4; ++i) {
        if (!(inv->zero & (1u << i))) continue;
        const int x = 32 + 48 * (i % 2), y = 16 + 44 * (i / 2);
        crop(ZERO_ICONS, x, y, 32, 32, x, y + 18);
    }
    for (unsigned i = 0; i < 28; ++i) {
        const uint32_t color = i < inv->zeroEnergy ? C2D_Color32(255, 220, 43, 255) : C2D_Color32(32, 58, 76, 255);
        rect(32 + 3 * i, 124, 2, 8, color);
    }
}

static void drawKeys(const struct Inventory* inv) {
    static const char* const bosses[] = { "Chill Penguin", "Spark Mandrill", "Armored Armadillo", "Storm Eagle",
        "Morph Moth", "Wheel Gator", "Magna Centipede", "Flame Stag", "Sigma 1", "Sigma 2" };
    const unsigned owned = inv->keys | (inv->sigma << 8);
    for (unsigned i = 0; i < 10; ++i) {
        const int x = 12 + 155 * (i & 1), y = 15 + 29 * (i / 2);
        const bool acquired = owned & (1u << i);
        label(acquired ? "+" : "-", x, y, 0.55f, acquired ? C2D_Color32(255, 219, 43, 255) : C2D_Color32(55, 83, 111, 255));
        label(bosses[i], x + 16, y + 1, 0.47f, C2D_Color32(14, 47, 83, 255));
    }
}

static bool hit(touchPosition p, unsigned x, unsigned y, unsigned w, unsigned h) {
    return p.px >= x && p.px < x + w && p.py >= y && p.py < y + h;
}

enum { CHECKPOINT_LEFT = 15, CHECKPOINT_WIDTH = 290, CHECKPOINT_Y = 94 };
static void centered(const char* string, int x, int y, float scale, uint32_t color);

static void drawCheckpoints(const struct CheckpointView* view) {
    const uint32_t ink = C2D_Color32(10, 30, 66, 255);
    image(HEADER, 0, 0);
    centered("Checkpoints", 160, 25, 0.62f, ink);
    if (!view->count) return;
    rect(CHECKPOINT_LEFT, CHECKPOINT_Y - 2, CHECKPOINT_WIDTH, 4, ink);
    const unsigned size = view->count > 14 ? 7 : 13;
    for (unsigned i = 0; i < view->count; ++i) {
        const int x = CHECKPOINT_LEFT + (2 * i + 1) * CHECKPOINT_WIDTH / (2 * view->count);
        const uint32_t color = i == view->current ? C2D_Color32(255, 232, 44, 255) :
            (view->visited & (UINT32_C(1) << i)) ? C2D_Color32(255, 255, 255, 255) : C2D_Color32(80, 135, 157, 255);
        rect(x - size / 2 - 1, CHECKPOINT_Y - size / 2 - 1, size + 2, size + 2, ink);
        rect(x - size / 2, CHECKPOINT_Y - size / 2, size, size, color);
    }
    centered(view->canJump ? "Toca un punto visitado" : "Cambio temporalmente deshabilitado",
        160, 132, 0.49f, ink);
}

static void equipWeapon(const struct InventoryGame* game, unsigned weapon) {
    uint8_t palette[8];
    if (!inventoryEquip(game, weapon, palette)) return;
    struct ProjectileGraphics projectile;
    const bool decoded = inventoryReadProjectile(game, weapon, &projectile);
    xtreme_gambatte_set_weapon_graphics(palette, projectile.tiles,
        decoded ? projectile.size : 0, projectile.palette);
    dirty = true;
}

void touchMenuCycleWeapon(const struct InventoryGame* game, int direction) {
    const struct Inventory inv = inventoryRead(game->ram, game->ramSize);
    equipWeapon(game, xtremeNextWeapon(inv.weapon, inv.weapons, direction));
}

bool touchMenuInput(touchPosition position, const struct InventoryGame* game, struct Checkpoints* history) {
    if (!bottom) return false;
    const bool stageLogAvailable = randomizerMode && history->selectedStage < XTREME_STAGE_LOG_COUNT;
    if (position.py >= 196) {
        if (stageLogAvailable && position.px >= 248 && position.px < 296) {
            stageLogOpen = !stageLogOpen;
            if (!stageLogOpen) page = WEAPONS;
            dirty = true;
            return false;
        }
        enum Page next = page;
        if (position.px < 54) next = WEAPONS;
        else if (position.px < 103) next = ARMOR;
        else if (position.px < 151) next = CONFIG;
        else if (position.px >= 151 && position.px < 201 && inventoryRead(game->ram, game->ramSize).zero) next = ZERO;
        else if (position.px >= 201 && position.px < 248 && randomizerMode) next = KEYS;
        else if (position.px >= 248 && position.px < 296 && checkpointsView(history, game).count) next = CHECKPOINTS;
        if (next != page || (stageLogOpen && position.px < 248)) {
            page = next;
            stageLogOpen = false;
            dirty = true;
        }
        return false;
    }
    if (stageLogAvailable) return false;
    if (page == CONFIG) {
        if (hit(position, 72, 42, 36, 36) || hit(position, 213, 42, 36, 36)) {
            inventoryToggleControls(game);
            dirty = true;
        }
        return false;
    }
    if (page == CHECKPOINTS) {
        const struct CheckpointView view = checkpointsView(history, game);
        if (!view.count || !hit(position, CHECKPOINT_LEFT, CHECKPOINT_Y - 16, CHECKPOINT_WIDTH, 32)) return false;
        const unsigned checkpoint = (position.px - CHECKPOINT_LEFT) * view.count / CHECKPOINT_WIDTH;
        if (!checkpointsJump(history, game, checkpoint)) return false;
        dirty = true;
        return true;
    }
    if ((page == WEAPONS || page == ZERO) && hit(position, 205, 149, 115, 34)) {
        if (inventoryEscape(game)) dirty = true;
        return false;
    }
    if (page == ZERO) {
        for (unsigned i = 0; i < 4; ++i) {
            if (hit(position, 32 + 48 * (i % 2), 34 + 44 * (i / 2), 32, 32)) {
                if (inventoryUseZero(game, i)) dirty = true;
                return false;
            }
        }
    }
    if (page != WEAPONS) return false;
    for (unsigned i = 0; i < 9; ++i) {
        if (hit(position, 31 + 48 * (i % 3), 33 + 45 * (i / 3), 32, 32)) {
            equipWeapon(game, i);
            return false;
        }
    }
    for (unsigned i = 0; i < 4; ++i) {
        const int x = 210 + 55 * (i % 2), y = 21 + 50 * (i / 2);
        if (position.px >= x && position.px < x + 32 && position.py >= y && position.py < y + 32) {
            if (inventoryUseTank(game->ram, game->ramSize, i)) dirty = true;
            return false;
        }
    }
    return false;
}

void touchMenuDraw(const struct InventoryGame* game, const struct Checkpoints* history, bool paused) {
    if (!bottom) return;
    const bool selectingStage = history->selectedStage != XTREME_NO_STAGE_LOG;
    if (wasSelectingStage && !selectingStage) {
        page = WEAPONS;
        stageLogOpen = false;
        dirty = true;
    }
    wasSelectingStage = selectingStage;
    const unsigned visibleStage = randomizerMode && history->selectedStage < XTREME_STAGE_LOG_COUNT
        ? history->selectedStage : XTREME_NO_STAGE_LOG;
    struct Inventory inv = inventoryReadGame(game);
    const struct CheckpointView checkpoints = checkpointsView(history, game);
    const bool checkpointsChanged = !!checkpoints.count != !!lastCheckpoints.count ||
        (page == CHECKPOINTS && (checkpoints.stage != lastCheckpoints.stage ||
        checkpoints.current != lastCheckpoints.current || checkpoints.visited != lastCheckpoints.visited ||
        checkpoints.canJump != lastCheckpoints.canJump));
    const bool changed = inv.weapon != last.weapon || inv.armor != last.armor || inv.zero != last.zero ||
        (page == ARMOR && randomizerMode && inv.shotokan != last.shotokan) ||
        inv.zeroEnergy != last.zeroEnergy || inv.keys != last.keys || inv.sigma != last.sigma ||
        inv.weapons != last.weapons || inv.canEscape != last.canEscape || inv.simple != last.simple ||
        memcmp(inv.tanks, last.tanks, sizeof(inv.tanks)) || memcmp(inv.ammo, last.ammo, sizeof(inv.ammo));
    if (!dirty && !changed && !checkpointsChanged && paused == lastPaused &&
        lastSelectedStage == visibleStage) return;
    if (!C3D_FrameBegin(C3D_FRAME_NONBLOCK)) return;
    if (page == ZERO && !inv.zero) page = WEAPONS;
    C2D_TextBufClear(textBuffer);
    C2D_TargetClear(bottom, C2D_Color32(0, 0, 0, 255));
    C2D_SceneBegin(bottom);
    image(BACKGROUND, 0, 0);
    lastSelectedStage = visibleStage;
    const bool stageLogAvailable = visibleStage < XTREME_STAGE_LOG_COUNT;
    if (stageLogAvailable && page == CHECKPOINTS) page = WEAPONS;
    if (!stageLogAvailable) stageLogOpen = false;
    if (stageLogOpen) {
        const uint32_t ink = C2D_Color32(17, 32, 56, 255);
        struct XtremeLogRow rows[4];
        const unsigned count = xtremeLogRows(rows, lastSelectedStage, game->ram, game->rom,
            game->romSize, history->stageLog.obtained[lastSelectedStage]);
        image(HEADER, 0, 0);
        label(xtremeStageNames[lastSelectedStage], 18, 22, 0.70f, ink);
        for (unsigned i = 0; i < count; ++i) {
            label(rows[i].location, 18, 50 + i * 32, 0.48f, ink);
            label(rows[i].reward, 26, 64 + i * 32, 0.56f, ink);
        }
    } else switch (page) {
    case WEAPONS: drawWeapons(&inv); break;
    case ARMOR: drawArmor(inv.armor, inv.shotokan); break;
    case CONFIG:
        rect(0, 0, 320, 196, C2D_Color32(0, 104, 181, 255));
        C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheets[inv.simple ? CONFIG_SIMPLE : CONFIG_NORMAL], 0),
            29, 0, 0.5f, NULL, 261.0f / 320, 196.0f / 240);
        break;
    case ZERO: drawZero(&inv); break;
    case KEYS: drawKeys(&inv); break;
    case CHECKPOINTS: drawCheckpoints(&checkpoints); break;
    }
    image(BAR, 0, 196);
    // Keep the original bar artwork and cover only actions still unavailable.
    if (!inv.zero) crop(BAR, 246, 0, 48, 44, 152, 196);
    if (randomizerMode) image(KEY_ICON, 208, 206);
    if (stageLogAvailable) image(STAGE_LOG_ICON, 256, 206);
    else if (checkpoints.count || page == CHECKPOINTS) image(CHECKPOINT_ICON, 256, 206);
    static const unsigned tab[] = { 16, 64, 112, 161, 208, 256 };
    border(tab[stageLogOpen ? CHECKPOINTS : page] - 2, 204, 34, 31);
    if (paused) label("PAUSA", 287, 209, 0.34f, C2D_Color32(255, 255, 255, 255));
    C3D_FrameEnd(0);
    last = inv;
    lastCheckpoints = checkpoints;
    lastPaused = paused;
    dirty = false;
}

static void centered(const char* string, int x, int y, float scale, uint32_t color) {
    C2D_Text text;
    C2D_TextParse(&text, textBuffer, string);
    C2D_TextOptimize(&text);
    C2D_DrawText(&text, C2D_WithColor | C2D_AlignCenter, x, y, 0.5f, scale, scale, color);
}

static const char* const optionNames[] = {
    "Objetos", "Capsulas", "Recompensas de jefes", "Jefes bloqueados",
    "Progresion completa", "Textos de objetos", "Debilidades de jefes"
};
static const char* const gearNames[] = { "Ninguno", "Normal", "Generoso", "Custom" };
static const char* const paletteNames[] = {
    "X-Buster", "Shotgun Ice", "Electric Spark", "Storm Tornado", "Rolling Shield",
    "Spin Wheel", "Magnet Mine", "Silk Shot", "Speed Burner"
};
static const char* const gearItems[] = {
    "Casco", "Brazos", "Cuerpo", "Botas", "Shotgun Ice", "Electric Spark",
    "Rolling Shield", "Storm Tornado", "Silk Shot", "Spin Wheel", "Magnet Mine",
    "Speed Burner", "Zero 1", "Zero 2", "Zero 3", "Zero 4"
};
#define INK C2D_Color32(10, 30, 66, 255)
#define WHITE C2D_Color32(255, 255, 255, 255)
#define SKY C2D_Color32(157, 241, 232, 255)
#define BLUE C2D_Color32(0, 83, 171, 255)
#define GOLD C2D_Color32(255, 232, 44, 255)

static void button(int x, int y, int w, int h, const char* text, bool blue) {
    rect(x, y, w, h, INK);
    rect(x + 1, y + 1, w - 2, h - 2, WHITE);
    rect(x + 2, y + 2, w - 4, h - 4, blue ? BLUE : SKY);
    centered(text, x + w / 2, y + (h - 14) / 2, 0.50f, blue ? WHITE : INK);
}

static void drawLaunchOptions(const struct LaunchView* view) {
    centered("Randomizer", 160, 5, 0.58f, INK);
    for (unsigned i = 0; i < sizeof(optionNames) / sizeof(*optionNames); ++i) {
        const int y = 28 + 16 * i;
        const bool on = view->settings.options & (1u << i);
        rect(14, y, 292, 15, SKY);
        rect(232, y + 1, 52, 13, on ? BLUE : SKY);
        label(optionNames[i], 24, y, 0.46f, INK);
        centered(on ? "Si" : "No", 258, y, 0.46f, on ? WHITE : INK);
    }
    char gear[36];
    snprintf(gear, sizeof(gear), "Equipo inicial: %s", gearNames[view->settings.gear]);
    button(14, 144, 192, 23, gear, false);
    if (view->settings.gear == RANDOMIZER_GEAR_CUSTOM) button(222, 144, 84, 23, "Mod", false);
    button(14, 170, 92, 23, "Paletas", false);
    button(114, 170, 92, 23, "Generar", false);
    button(214, 170, 92, 23, "Jugar", false);
    button(14, 204, 78, 28, "Volver", true);
}

static uint32_t rgb555(uint16_t color) {
    const unsigned r = color & 31, g = (color >> 5) & 31, b = (color >> 10) & 31;
    return C2D_Color32((r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2), 255);
}

static void drawLaunchPalettes(const struct LaunchView* view) {
    centered("Paletas", 160, 5, 0.58f, INK);
    centered(paletteNames[view->palette], 160, 31, 0.53f, INK);
    button(17, 26, 34, 24, "<", false);
    button(268, 26, 34, 24, ">", false);
    for (unsigned i = 0; i < RANDOMIZER_COLORS; ++i) {
        const uint16_t color = view->settings.colors[view->palette][i];
        const int x = 54 + 54 * i;
        rect(x, 60, 28, 25, rgb555(color));
        if (i == view->color) border(x - 2, 58, 32, 29);
    }
    static const char* const channels[] = { "Rojo", "Verde", "Azul" };
    static const uint32_t fills[] = { 0xFF4E53FA, 0xFF57D74D, 0xFFF6A74B };
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned value = (view->settings.colors[view->palette][view->color] >> (5 * i)) & 31;
        const int y = 103 + 27 * i;
        label(channels[i], 22, y - 3, 0.49f, INK);
        rect(93, y, 192, 10, INK);
        rect(93, y, 6 * (value + 1), 10, fills[i]);
    }
    button(14, 204, 102, 28, "Volver", true);
    button(162, 204, 144, 28, "Restaurar paleta", false);
}

static void drawLaunchGear(const struct LaunchView* view) {
    centered("Equipo inicial Custom", 160, 5, 0.58f, INK);
    for (unsigned column = 0; column < 2; ++column) {
        for (unsigned row = 0; row < 8; ++row) {
            const unsigned item = column ? 4 + row : row < 4 ? row : 8 + row;
            const bool on = view->settings.customGear & (1u << item);
            const int x = 10 + 160 * column, y = 36 + 17 * row;
            rect(x, y, 148, 16, SKY);
            label(on ? "[X]" : "[ ]", x + 3, y, 0.45f, on ? BLUE : INK);
            label(gearItems[item], x + 29, y, 0.45f, INK);
        }
    }
    button(104, 204, 112, 28, "Volver", true);
}

static void drawSeeds(const struct XtremeSeeds* list) {
    centered("Semillas del Randomizer", 160, 6, 0.58f, INK);
    if (list->confirmDelete) {
        const struct XtremeSeed* seed = &list->entries[list->selected];
        centered("Borrar esta semilla?", 160, 63, 0.60f, INK);
        centered(seed->title, 160, 90, 0.59f, INK);
        centered(seed->file, 160, 114, 0.43f, INK);
        centered("Se borraran la partida y los checkpoints", 160, 143, 0.44f, INK);
        button(14, 203, 92, 30, "Cancelar", true);
        button(214, 203, 92, 30, "Confirmar", true);
        return;
    }
    button(14, 203, 92, 30, "Volver", true);
    if (list->count) {
        const size_t first = list->selected / SEED_ROWS * SEED_ROWS;
        for (size_t i = first; i < list->count && i < first + SEED_ROWS; ++i) {
            const struct XtremeSeed* seed = &list->entries[i];
            const int y = SEED_ROW_TOP + (i - first) * SEED_ROW_STEP;
            rect(14, y, 292, 25, i == list->selected ? BLUE : SKY);
            const uint32_t text = i == list->selected ? WHITE : INK;
            label(seed->title, 22, y + 1, 0.50f, text);
            label(seed->file, 22, y + 12, 0.38f, text);
            if (!strcmp(seed->file, list->lastPlayed)) {
                rect(202, y + 4, 100, 17, INK);
                centered("Ultima jugada", 252, y + 5, 0.42f, GOLD);
            }
        }
        if (first) button(14, 169, 75, 24, "<", false);
        if (first + SEED_ROWS < list->count) button(231, 169, 75, 24, ">", false);
        char page[40];
        snprintf(page, sizeof(page), "%zu / %zu", first / SEED_ROWS + 1, (list->count - 1) / SEED_ROWS + 1);
        centered(page, 160, 173, 0.45f, INK);
        button(114, 203, 92, 30, "Borrar", true);
        button(214, 203, 92, 30, "Jugar", true);
    } else {
        centered("No hay semillas guardadas.", 160, 82, 0.54f, INK);
    }
    if (list->status) centered(list->status, 160, 185, 0.36f, INK);
}

bool touchMenuLaunch(const struct LaunchView* view) {
    const bool preview = view->page == LAUNCH_PALETTES;
    if (!topAttached) {
        gfxSetScreenFormat(GFX_TOP, GSP_BGR8_OES);
        C3D_RenderTargetSetOutput(topLogo, GFX_TOP, GFX_LEFT,
            GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8));
    }
    if (!C3D_FrameBegin(C3D_FRAME_NONBLOCK)) return false;
    C2D_TextBufClear(textBuffer);
    if (!topAttached || preview || previewVisible) {
        C2D_TargetClear(topLogo, preview ? C2D_Color32(82, 101, 119, 255) : C2D_Color32(0, 0, 0, 255));
        C2D_SceneBegin(topLogo);
        if (preview) {
            const uint16_t* palette = view->settings.colors[view->palette];
            uint32_t colors[4];
            for (unsigned i = 1; i < 4; ++i) colors[i] = rgb555(palette[i]);
            xtremeDrawPalettePreview(colors, 1, rect);
        } else {
            image(LOGO, 20, 38);
        }
        topAttached = true;
        previewVisible = preview;
    }
    C2D_TargetClear(bottom, C2D_Color32(0, 0, 0, 255));
    C2D_SceneBegin(bottom);
    image(BACKGROUND, 0, 0);
    rect(0, 196, 320, 44, BLUE);
    if (view->page == LAUNCH_HOME || view->page == LAUNCH_LOADING) image(HEADER, 0, 0);
    switch (view->page) {
    case LAUNCH_HOME:
        button(32, 46, 256, 47, "Jugar Vanilla", true);
        button(32, 103, 256, 47, "Randomizer", true);
        crop(WEAPON_ICONS, 31, 13, 32, 32, 46, 54);
        image(KEY_ICON, 47, 111);
        centered("START: salir", 160, 208, 0.48f, WHITE);
        if (view->status && *view->status) centered(view->status, 160, 165, 0.42f, INK);
        break;
    case LAUNCH_OPTIONS:
        drawLaunchOptions(view);
        if (view->status && *view->status) centered(view->status, 204, 211, 0.41f, GOLD);
        break;
    case LAUNCH_PALETTES: drawLaunchPalettes(view); break;
    case LAUNCH_GEAR: drawLaunchGear(view); break;
    case LAUNCH_SEEDS: drawSeeds(view->seeds); break;
    case LAUNCH_LOADING: {
        centered("Generando partida...", 160, 49, 0.55f, INK);
        const unsigned step = view->animation % 12;
        crop(RUNNING_X, 32 * (view->animation & 1), 0, 32, 26, 67 + 14 * step, 88);
        rect(72, 114, 176, 20, INK);
        for (unsigned i = 0; i < 12; ++i) rect(78 + 14 * i, 118, 10, 12, i == step ? GOLD : BLUE);
        break;
    }
    }
    C3D_FrameEnd(0);
    return true;
}

void touchMenuLeaveLauncher(void) {
    if (C3D_FrameBegin(0)) C3D_FrameEnd(0);
    C3D_RenderTargetDetachOutput(topLogo);
    topAttached = false;
    previewVisible = false;
    gfxSetScreenFormat(GFX_TOP, GSP_RGB565_OES);
}
