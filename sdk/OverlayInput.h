#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Optional export on the host module. No change to RF_DualHost or page ABI.
enum { RF_OVERLAY_INPUT_V1 = 1 };
typedef struct RF_OverlayPad {
    uint32_t connected;
    uint16_t buttons; // XInput button bits, before game input suppression
    uint8_t leftTrigger, rightTrigger;
    int16_t leftX, leftY, rightX, rightY;
} RF_OverlayPad;

typedef struct RF_OverlayInput {
    uint32_t size, version;
    // Begin from a menu action on the game thread. Zero means unavailable.
    uint64_t (*begin)(void);
    // Sample on the drawing thread once per visible frame. Zero means the
    // session ended. A disconnected controller is still a valid session.
    int (*sample)(uint64_t token, RF_OverlayPad* pad);
    // Check ownership without renewing it. End on close or rendering failure.
    int (*active)(uint64_t token);
    void (*end)(uint64_t token);
} RF_OverlayInput;
typedef const RF_OverlayInput* (*RF_GetOverlayInputFn)(uint32_t version);

#ifdef __cplusplus
}
#endif
