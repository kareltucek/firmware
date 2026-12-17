#ifndef __LED_RIPPLE_H__
#define __LED_RIPPLE_H__

// Includes:

    #include <stdbool.h>
    #include <stdint.h>
    #include "key_action.h"

// Typedefs:

    typedef enum {
        RippleBase_PerKey,
        RippleBase_Off,
        RippleBase_Constant,
        RippleBase_Functional,
    } ripple_base_t;

    typedef enum {
        RippleColorMode_Rgb,
        RippleColorMode_Cycle,
        RippleColorMode_Key,
        RippleColorMode_Invert,
        RippleColorMode_Blank,
        RippleColorMode_Highlight,
    } ripple_color_mode_t;

    typedef enum {
        RippleBlendMode_Mix,
        RippleBlendMode_Add,
        RippleBlendMode_Override,
    } ripple_blend_mode_t;

    typedef struct {
        uint8_t fps;
        uint8_t speed;
        uint8_t radius;
        uint8_t width;
        bool decay;
        ripple_base_t base;
        ripple_color_mode_t colorMode;
        ripple_blend_mode_t blend;
        rgb_t rgb;
        uint8_t hueStep;
        uint8_t baseBrightness;
        uint8_t rippleBrightness;
    } ripple_config_t;

// Functions:

    void LedRipple_OnKeyPress(uint8_t slotId, uint8_t keyId);
    void LedRipple_OnTick(void);
    void LedRipple_Reset(void);
    void LedRipple_RenderKey(uint8_t slotId, uint8_t keyId, const rgb_t* baseColor, rgb_t* outColor);
    bool LedRipple_HasActiveRipples(void);
    void LedRipple_ScheduleNextTickIfNeeded(void);

#endif
