#ifndef CAN_CFG_H
#define CAN_CFG_H
#include "Std_Types.h"
#ifndef CAN_VERSION_INFO_API
#define CAN_VERSION_INFO_API STD_ON
#endif
#ifndef CAN_DEV_ERROR_DETECT
#define CAN_DEV_ERROR_DETECT STD_ON
#endif
/* The BMS exposes CheckWakeup, but has no wakeup source. */
#ifndef CAN_WAKEUP_FUNCTIONALITY_API
#define CAN_WAKEUP_FUNCTIONALITY_API STD_ON
#endif
#define CAN_CONFIG_SET_COUNT 1u
#define CAN_HW_OBJECT_COUNT 9u
#define CAN_BAUDRATE_500K 0u
#endif
