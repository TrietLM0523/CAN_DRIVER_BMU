#include "Can.h"

static const Can_ControllerConfigType Can_FlexCan0Config = {
    .controllerId = 0u,
    .baudrateKbps = 500u,
    .clockHz      = 8000000u,
    .bitTiming   = {
        .prescaler = 1u,
        .propSegTq = 7u,
        .phaseSeg1Tq = 6u,
        .phaseSeg2Tq = 2u,
        .rjwTq = 2u
    }
};

/* FPT_BMS.pdf section 6.1, page 18. All objects use standard 11-bit IDs.
 * HTH 8 is reserved for the project's remote-frame extension. */
static const Can_HwObjectConfigType Can_HwObjects[CAN_HW_OBJECT_COUNT] = {
    { 0u, CAN_HRH,  0u, 0x050u, CAN_FRAME_DATA },
    { 1u, CAN_HRH,  1u, 0x110u, CAN_FRAME_DATA },
    { 2u, CAN_HRH,  2u, 0x120u, CAN_FRAME_DATA },
    { 3u, CAN_HRH,  3u, 0x300u, CAN_FRAME_DATA },
    { 4u, CAN_HRH,  4u, 0x7E0u, CAN_FRAME_DATA },
    { 5u, CAN_HTH,  8u, 0x200u, CAN_FRAME_DATA },
    { 6u, CAN_HTH,  9u, 0x210u, CAN_FRAME_DATA },
    { 7u, CAN_HTH, 10u, 0x7E8u, CAN_FRAME_DATA },
    { 8u, CAN_HTH, 11u, 0x300u, CAN_FRAME_REMOTE }
};

const Can_ConfigType Can_ConfigSets[CAN_CONFIG_SET_COUNT] = {
    {
        .controller = &Can_FlexCan0Config,
        .hwObjects = Can_HwObjects,
        .hwObjectCount = CAN_HW_OBJECT_COUNT
    }
};
