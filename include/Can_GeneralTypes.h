#ifndef CAN_GENERALTYPES_H
#define CAN_GENERALTYPES_H
#include "ComStack_Types.h"

#define CAN_BUSY ((Std_ReturnType)0x02u)

typedef uint32 Can_IdType;      // Standard32Bit -- 0..0x400007FF Extended32Bit -- 0..0xDFFFFFFF
typedef uint8 Can_HwHandleType; // Standard -- 0..0x0FF Extended -- 0..0xFFFF
/* BMS dùng các handle từ 0 đến 8. */
typedef enum
{
    CAN_ERRORSTATE_ACTIVE,
    CAN_ERRORSTATE_PASSIVE,
    CAN_ERRORSTATE_BUSOFF
} Can_ErrorStateType;

typedef enum
{
    CAN_CS_UNINIT = 0x00,
    CAN_CS_STARTED = 0x01,
    CAN_CS_STOPPED = 0x02,
    CAN_CS_SLEEP = 0x03
} Can_ControllerStateType;

typedef struct Can_PduType
{
    PduIdType swPduHandle;
    uint8 length;
    Can_IdType id;
    uint8 *sdu;
} Can_PduType;
typedef struct Can_HwType
{
    Can_IdType CanId;
    Can_HwHandleType Hoh;
    uint8 ControllerId;
} Can_HwType;
#endif