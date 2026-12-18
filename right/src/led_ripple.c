#include "led_ripple.h"
#include "config_manager.h"
#include "config_parser/parse_config.h"
#include "device.h"
#include "event_scheduler.h"
#include "keymap.h"
#include "layer.h"
#include "layer_switcher.h"
#include "ledmap.h"
#include "slot.h"
#include "timer.h"

#define RIPPLE_MAX_ACTIVE 8

typedef struct {
    uint8_t x;
    uint8_t y;
} key_pos_t;

typedef struct {
    bool active;
    uint8_t originX;
    uint8_t originY;
    uint32_t startTime;
    rgb_t color;
    ripple_color_mode_t colorMode;
} ripple_wave_t;

static ripple_wave_t activeRipples[RIPPLE_MAX_ACTIVE];
static uint8_t nextRippleSlot = 0;
static uint8_t cycleHue = 0;

// Physical key coordinates in 1/16u units (1u = 16). { 0, 0 } marks keys without a position.
#if DEVICE_IS_UHK80_RIGHT || DEVICE_IS_UHK80_LEFT

// UHK80 halves animate independently, so each half only knows its own keys.
// Taken from the key centers of Agent's uhk80-right/layout.svg and uhk80-left/layout-iso.svg.
static const key_pos_t KeyPositions[SLOT_COUNT][MAX_KEY_COUNT_PER_MODULE] = {
#if DEVICE_IS_UHK80_RIGHT
    [SlotId_RightKeyboardHalf] = {
        // 0-6: 7, 8, 9, 0, -, =, Backspace
        {  16, 24 }, {  32, 24 }, {  48, 24 }, {  64, 24 }, {  80, 24 }, {  96, 24 }, { 116, 24 },
        // 7-14: Y, U, I, O, P, [, ], Backslash
        {   8, 40 }, {  24, 40 }, {  40, 40 }, {  56, 40 }, {  72, 40 }, {  88, 40 }, { 104, 40 }, { 120, 40 },
        // 15-21: H, J, K, L, ;, ', Enter
        {  12, 56 }, {  28, 56 }, {  44, 56 }, {  60, 56 }, {  76, 56 }, {  92, 56 }, { 114, 56 },
        // 22-27: N, M, ,, ., /, Right Shift
        {  20, 72 }, {  36, 72 }, {  52, 72 }, {  68, 72 }, {  84, 72 }, { 102, 72 },
        // 28-34: Right Space, Right Fn, Right Alt, Right Super, Right Control, Right Mod, Right Fn2
        {  16, 88 }, {  40, 88 }, {  62, 88 }, {  82, 88 }, { 102, 88 }, {  12, 104 }, {  36, 104 },
        // 35-43: F7-F12, Print, Insert, Pause
        {  16,  8 }, {  32,  8 }, {  48,  8 }, {  64,  8 }, {  80,  8 }, {  96,  8 }, { 116,  8 }, { 136,  8 }, { 152,  8 },
        // 44-49: (unnamed), Delete, Home, Page Up, End, Page Down
        { 136, 24 }, { 152, 24 }, { 136, 40 }, { 152, 40 }, { 136, 56 }, { 152, 56 },
        // 50-55: Previous, Up, Next, Left, Down, Right
        { 120, 72 }, { 136, 72 }, { 152, 72 }, { 120, 88 }, { 136, 88 }, { 152, 88 },
    },
#endif
#if DEVICE_IS_UHK80_LEFT
    [SlotId_LeftKeyboardHalf] = {
        // 0-6: `, 1, 2, 3, 4, 5, 6
        {   8, 24 }, {  24, 24 }, {  40, 24 }, {  56, 24 }, {  72, 24 }, {  88, 24 }, { 104, 24 },
        // 7-12: Tab, Q, W, E, R, T
        {  12, 40 }, {  32, 40 }, {  48, 40 }, {  64, 40 }, {  80, 40 }, {  96, 40 },
        // 13-18: Mouse, A, S, D, F, G
        {  14, 56 }, {  36, 56 }, {  52, 56 }, {  68, 56 }, {  84, 56 }, { 100, 56 },
        // 19-25: Left Shift, ISO Key, Z, X, C, V, B
        {  10, 72 }, {  28, 72 }, {  44, 72 }, {  60, 72 }, {  76, 72 }, {  92, 72 }, { 108, 72 },
        // 26-32: Left Control, Left Super, Left Alt, Left Fn, Left Mod, Left Space, Left Fn2
        {  10, 88 }, {  30, 88 }, {  50, 88 }, {  72, 88 }, {  96, 88 }, { 100, 104 }, {  79, 104 },
        // 33-39: Escape, F1-F6
        {   8,  8 }, {  24,  8 }, {  40,  8 }, {  56,  8 }, {  72,  8 }, {  88,  8 }, { 104,  8 },
    },

    // Keycluster, below the left half's thumb keys as on the UHK60.
    [SlotId_LeftModule] = {
        {  96, 120 }, {  84, 120 }, { 108, 120 },
    },
#endif
};

#else

// Fits in uint8_t: x in [0..228], y in [0..80], max diagonal ~242.
static const key_pos_t KeyPositions[SLOT_COUNT][MAX_KEY_COUNT_PER_MODULE] = {
    // SlotId_RightKeyboardHalf
    {
        // Row 1 (y = 0): 7, 8, 9, 0, -, =, Backspace
        { 120,  0 }, { 136,  0 }, { 152,  0 }, { 168,  0 }, { 184,  0 }, { 200,  0 }, { 224,  0 },
        // Row 2 (y = 16): Y, U, I, O, P, [, ], Backslash
        { 112, 16 }, { 128, 16 }, { 144, 16 }, { 160, 16 }, { 176, 16 }, { 192, 16 }, { 208, 16 }, { 228, 16 },
        // Row 3 (y = 32): H, J, K, L, ;, ', Enter
        { 116, 32 }, { 132, 32 }, { 148, 32 }, { 164, 32 }, { 180, 32 }, { 196, 32 }, { 224, 32 },
        // Row 4 (y = 48): N, M, ,, ., /, Right Shift
        { 124, 48 }, { 140, 48 }, { 156, 48 }, { 172, 48 }, { 188, 48 }, { 220, 48 },
        // Row 5 (y = 64): Right Space, Right Fn, Right Alt, Right Super, Right Control
        { 136, 64 }, { 164, 64 }, { 184, 64 }, { 204, 64 }, { 224, 64 },
        // Row 6 (y = 64): Right Mod
        { 116, 64 },
    },

    // SlotId_LeftKeyboardHalf
    {
        // Row 1 (y = 0): `, 1, 2, 3, 4, 5, 6
        {   8,  0 }, {  24,  0 }, {  40,  0 }, {  56,  0 }, {  72,  0 }, {  88,  0 }, { 104,  0 },
        // Row 2 (y = 16): Tab, Q, W, E, R, T
        {  12, 16 }, {  32, 16 }, {  48, 16 }, {  64, 16 }, {  80, 16 }, {  96, 16 },
        // Row 3 (y = 32): Mouse, A, S, D, F, G
        {  12, 32 }, {  36, 32 }, {  52, 32 }, {  68, 32 }, {  84, 32 }, { 100, 32 },
        // Row 4 (y = 48): Left Shift, ISO Key, Z, X, C, V, B
        {  16, 48 }, {  28, 48 }, {  44, 48 }, {  60, 48 }, {  76, 48 }, {  92, 48 }, { 108, 48 },
        // Row 5 (y = 64): Left Control, Left Super, Left Alt, Left Fn, Left Mod
        {   8, 64 }, {  28, 64 }, {  48, 64 }, {  68, 64 }, {  88, 64 },
        // Row 6 (y = 64): Left Space
        { 104, 64 },
    },

    // SlotId_LeftModule (keycluster)
    {
        {  96, 80 }, {  84, 80 }, { 108, 80 },
    },

    // SlotId_RightModule
    {
        { 132, 80 },
    },
};

#endif

static rgb_t hueToRgb(uint8_t hue)
{
    uint8_t region = hue / 43;
    uint8_t remainder = (uint8_t)((hue - (region * 43)) * 6);

    switch (region) {
        case 0:
            return (rgb_t){ 255, remainder, 0 };
        case 1:
            return (rgb_t){ (uint8_t)(255 - remainder), 255, 0 };
        case 2:
            return (rgb_t){ 0, 255, remainder };
        case 3:
            return (rgb_t){ 0, (uint8_t)(255 - remainder), 255 };
        case 4:
            return (rgb_t){ remainder, 0, 255 };
        default:
            return (rgb_t){ 255, 0, (uint8_t)(255 - remainder) };
    }
}

static uint16_t isqrt32(uint32_t n)
{
    uint32_t res = 0;
    uint32_t bit = 1UL << 16;

    while (bit > n) {
        bit >>= 2;
    }

    while (bit != 0) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }

    return (uint16_t)res;
}

static uint8_t clampU8(int32_t value)
{
    if (value < 0) {
        return 0;
    }
    if (value > 255) {
        return 255;
    }
    return (uint8_t)value;
}

static uint32_t getFramePeriodMs(void)
{
    uint8_t fps = Cfg.Ripple.fps;
    if (fps < 1) {
        fps = 1;
    } else if (fps > 60) {
        fps = 60;
    }
    uint32_t period = 1000 / fps;
    return period < 16 ? 16 : period;
}

static void pruneExpiredRipples(uint32_t now)
{
    uint32_t speed = Cfg.Ripple.speed > 0 ? Cfg.Ripple.speed : 1;
    uint32_t maxDist = (uint32_t)Cfg.Ripple.radius + (uint32_t)Cfg.Ripple.width;

    for (uint8_t i = 0; i < RIPPLE_MAX_ACTIVE; i++) {
        if (!activeRipples[i].active) {
            continue;
        }
        uint32_t elapsed = now - activeRipples[i].startTime;
        uint32_t waveRadius = (elapsed * speed) / 1000;
        if (waveRadius > maxDist) {
            activeRipples[i].active = false;
        }
    }
}

void LedRipple_Reset(void)
{
    for (uint8_t i = 0; i < RIPPLE_MAX_ACTIVE; i++) {
        activeRipples[i].active = false;
    }
    nextRippleSlot = 0;
    EventScheduler_Unschedule(EventSchedulerEvent_RippleUpdate);
}

bool LedRipple_HasActiveRipples(void)
{
    pruneExpiredRipples(Timer_GetCurrentTime());
    for (uint8_t i = 0; i < RIPPLE_MAX_ACTIVE; i++) {
        if (activeRipples[i].active) {
            return true;
        }
    }
    return false;
}

void LedRipple_ScheduleNextTickIfNeeded(void)
{
    if (Ledmap_GetEffectiveBacklightMode() != BacklightingMode_Ripple) {
        EventScheduler_Unschedule(EventSchedulerEvent_RippleUpdate);
        return;
    }

    if (LedRipple_HasActiveRipples()) {
        EventScheduler_Reschedule(
            Timer_GetCurrentTime() + getFramePeriodMs(),
            EventSchedulerEvent_RippleUpdate,
            "LedRipple - frame tick"
        );
    } else {
        EventScheduler_Unschedule(EventSchedulerEvent_RippleUpdate);
    }
}

void LedRipple_OnTick(void)
{
    if (Ledmap_GetEffectiveBacklightMode() != BacklightingMode_Ripple) {
        EventScheduler_Unschedule(EventSchedulerEvent_RippleUpdate);
        return;
    }

    EventVector_Set(EventVector_LedMapUpdateNeeded);
}

// On the UHK80 left half, this runs in the key scanner and module threads. Races with rendering are accepted: they can only glitch a frame or drop a wave.
void LedRipple_OnKeyPress(uint8_t slotId, uint8_t keyId)
{
    if (Ledmap_GetEffectiveBacklightMode() != BacklightingMode_Ripple) {
        return;
    }
    if (slotId >= SLOT_COUNT || keyId >= MAX_KEY_COUNT_PER_MODULE) {
        return;
    }

    key_pos_t pos = KeyPositions[slotId][keyId];
    if (pos.x == 0 && pos.y == 0) {
        return;
    }

    ripple_wave_t* wave = &activeRipples[nextRippleSlot];
    nextRippleSlot = (uint8_t)((nextRippleSlot + 1) % RIPPLE_MAX_ACTIVE);

    wave->active = true;
    wave->originX = pos.x;
    wave->originY = pos.y;
    wave->startTime = Timer_GetCurrentTime();
    wave->colorMode = Cfg.Ripple.colorMode;

    switch (Cfg.Ripple.colorMode) {
        case RippleColorMode_Cycle:
            wave->color = hueToRgb(cycleHue);
            cycleHue = (uint8_t)(cycleHue + Cfg.Ripple.hueStep);
            break;
        case RippleColorMode_Key:
            if (PerKeyRgbPresent || CurrentKeymap[ActiveLayer][slotId][keyId].colorOverridden) {
                wave->color = CurrentKeymap[ActiveLayer][slotId][keyId].color;
            } else {
                wave->color = Cfg.Ripple.rgb;
            }
            break;
        case RippleColorMode_Blank:
            wave->color = (rgb_t){ 0, 0, 0 };
            break;
        case RippleColorMode_Highlight:
        case RippleColorMode_Invert:
        case RippleColorMode_Rgb:
        default:
            wave->color = Cfg.Ripple.rgb;
            break;
    }

    EventVector_Set(EventVector_LedMapUpdateNeeded);
    EventVector_WakeMain();
}

void LedRipple_RenderKey(uint8_t slotId, uint8_t keyId, const rgb_t* baseColor, rgb_t* outColor)
{
    *outColor = *baseColor;

    if (slotId >= SLOT_COUNT || keyId >= MAX_KEY_COUNT_PER_MODULE) {
        return;
    }

    key_pos_t pos = KeyPositions[slotId][keyId];
    if (pos.x == 0 && pos.y == 0) {
        return;
    }

    uint32_t now = Timer_GetCurrentTime();
    uint32_t speed = Cfg.Ripple.speed > 0 ? Cfg.Ripple.speed : 1;
    uint32_t maxRadius = Cfg.Ripple.radius > 0 ? Cfg.Ripple.radius : 1;
    uint32_t halfWidth = Cfg.Ripple.width > 0 ? Cfg.Ripple.width : 1;

    int32_t r = ((int32_t)baseColor->red * Cfg.Ripple.baseBrightness) / 255;
    int32_t g = ((int32_t)baseColor->green * Cfg.Ripple.baseBrightness) / 255;
    int32_t b = ((int32_t)baseColor->blue * Cfg.Ripple.baseBrightness) / 255;

    for (uint8_t i = 0; i < RIPPLE_MAX_ACTIVE; i++) {
        ripple_wave_t* wave = &activeRipples[i];
        if (!wave->active) {
            continue;
        }

        uint32_t elapsed = now - wave->startTime;
        uint32_t waveRadius = (elapsed * speed) / 1000;
        if (waveRadius > maxRadius + halfWidth) {
            wave->active = false;
            continue;
        }

        int32_t dx = (int32_t)pos.x - (int32_t)wave->originX;
        int32_t dy = (int32_t)pos.y - (int32_t)wave->originY;
        uint32_t dist = isqrt32((uint32_t)(dx * dx + dy * dy));

        uint32_t delta = dist > waveRadius ? (dist - waveRadius) : (waveRadius - dist);
        if (delta >= halfWidth) {
            continue;
        }

        // Triangular ring profile: 255 at exact wave front, 0 at +/- halfWidth
        uint32_t intensity = ((halfWidth - delta) * 255) / halfWidth;

        // Optional linear fade as the wave approaches maxRadius
        if (Cfg.Ripple.decay) {
            if (waveRadius >= maxRadius) {
                continue;
            }
            uint32_t life = ((maxRadius - waveRadius) * 255) / maxRadius;
            intensity = (intensity * life) / 255;
        }

        if (intensity == 0) {
            continue;
        }

        if (wave->colorMode == RippleColorMode_Blank) {
            uint32_t keep = 255 - intensity;
            r = (r * (int32_t)keep) / 255;
            g = (g * (int32_t)keep) / 255;
            b = (b * (int32_t)keep) / 255;
        } else if (wave->colorMode == RippleColorMode_Highlight) {
            int32_t hiR = ((int32_t)baseColor->red * Cfg.Ripple.rippleBrightness) / 255;
            int32_t hiG = ((int32_t)baseColor->green * Cfg.Ripple.rippleBrightness) / 255;
            int32_t hiB = ((int32_t)baseColor->blue * Cfg.Ripple.rippleBrightness) / 255;
            r = (r * (int32_t)(255 - intensity) + hiR * (int32_t)intensity) / 255;
            g = (g * (int32_t)(255 - intensity) + hiG * (int32_t)intensity) / 255;
            b = (b * (int32_t)(255 - intensity) + hiB * (int32_t)intensity) / 255;
        } else if (wave->colorMode == RippleColorMode_Invert) {
            int32_t invR = ((255 - (int32_t)baseColor->red) * Cfg.Ripple.rippleBrightness) / 255;
            int32_t invG = ((255 - (int32_t)baseColor->green) * Cfg.Ripple.rippleBrightness) / 255;
            int32_t invB = ((255 - (int32_t)baseColor->blue) * Cfg.Ripple.rippleBrightness) / 255;
            r = (r * (int32_t)(255 - intensity) + invR * (int32_t)intensity) / 255;
            g = (g * (int32_t)(255 - intensity) + invG * (int32_t)intensity) / 255;
            b = (b * (int32_t)(255 - intensity) + invB * (int32_t)intensity) / 255;
        } else {
            int32_t wr = ((int32_t)wave->color.red * Cfg.Ripple.rippleBrightness) / 255;
            int32_t wg = ((int32_t)wave->color.green * Cfg.Ripple.rippleBrightness) / 255;
            int32_t wb = ((int32_t)wave->color.blue * Cfg.Ripple.rippleBrightness) / 255;
            switch (Cfg.Ripple.blend) {
                case RippleBlendMode_Add:
                    r += (wr * (int32_t)intensity) / 255;
                    g += (wg * (int32_t)intensity) / 255;
                    b += (wb * (int32_t)intensity) / 255;
                    break;
                case RippleBlendMode_Override:
                    r = (wr * (int32_t)intensity) / 255;
                    g = (wg * (int32_t)intensity) / 255;
                    b = (wb * (int32_t)intensity) / 255;
                    break;
                case RippleBlendMode_Mix:
                default:
                    r = (r * (int32_t)(255 - intensity) + wr * (int32_t)intensity) / 255;
                    g = (g * (int32_t)(255 - intensity) + wg * (int32_t)intensity) / 255;
                    b = (b * (int32_t)(255 - intensity) + wb * (int32_t)intensity) / 255;
                    break;
            }
        }
    }

    outColor->red = clampU8(r);
    outColor->green = clampU8(g);
    outColor->blue = clampU8(b);
}
