#ifndef CAN_H
#define CAN_H

#include "Can_GeneralTypes.h"
#include "Can_Cfg.h"

#define CAN_MODULE_ID 80u
#define CAN_INSTANCE_ID 0u
#define CAN_VENDOR_ID 0u

#define CAN_SW_MAJOR_VERSION 0u
#define CAN_SW_MINOR_VERSION 1u
#define CAN_SW_PATCH_VERSION 0u

#define CAN_GET_VERSION_INFO_SID 0x07u
#define CAN_E_PARAM_POINTER 0x01u

/* Project configuration layout; SWS_Can_00413 permits HW-specific contents. */
typedef struct
{
    uint16 prescaler;  /* Actual divider, not PRESDIV encoding. */
    uint8 propSegTq;
    uint8 phaseSeg1Tq;
    uint8 phaseSeg2Tq;
    uint8 rjwTq;
} Can_BitTimingConfigType;

typedef enum { CAN_HRH, CAN_HTH } Can_ObjectType;
typedef enum { CAN_FRAME_DATA, CAN_FRAME_REMOTE } Can_FrameType;

typedef struct
{
    Can_HwHandleType handle;
    Can_ObjectType objectType;
    uint8 mailbox;
    Can_IdType canId; /* Standard 11-bit ID; not shifted into a register. */
    Can_FrameType frameType; /* REMOTE is a project extension, not Can_Write. */
} Can_HwObjectConfigType;

typedef struct
{
    uint8 controllerId;
    uint16 baudrateKbps;
    uint32 clockHz; /* Expected PE clock; board setup must supply this clock. */
    Can_BitTimingConfigType bitTiming;
} Can_ControllerConfigType;

typedef struct
{
    const Can_ControllerConfigType *controller;
    const Can_HwObjectConfigType *hwObjects;
    uint8 hwObjectCount;
} Can_ConfigType;

extern const Can_ConfigType Can_ConfigSets[];

void Can_Init(const Can_ConfigType *Config);
void Can_DeInit(void);
Std_ReturnType Can_SetControllerMode(uint8 controller, Can_ControllerStateType mode);
Std_ReturnType Can_GetControllerMode(uint8 controller, Can_ControllerStateType *mode);
Std_ReturnType Can_GetControllerErrorState(uint8 controller, Can_ErrorStateType *state);
Std_ReturnType Can_GetControllerRxErrorCounter(uint8 controller, uint8 *rec);
Std_ReturnType Can_GetControllerTxErrorCounter(uint8 controller, uint8 *tec);
Std_ReturnType Can_SetBaudrate(uint8 controller, uint16 configId);
void Can_DisableControllerInterrupts(uint8 controller);
void Can_EnableControllerInterrupts(uint8 controller);
Std_ReturnType Can_Write(Can_HwHandleType hth, const Can_PduType *pdu);
void Can_MainFunction_Read(void);
void Can_MainFunction_Write(void);
void Can_MainFunction_BusOff(void);
void Can_MainFunction_Mode(void);
#if CAN_WAKEUP_FUNCTIONALITY_API == STD_ON
Std_ReturnType Can_CheckWakeup(uint8 controller);
#endif

#define CAN_E_PARAM_HANDLE       0x02u
#define CAN_E_PARAM_DATA_LENGTH  0x03u
#define CAN_E_PARAM_CONTROLLER   0x04u
#define CAN_E_UNINIT             0x05u
#define CAN_E_TRANSITION         0x06u
#define CAN_E_PARAM_BAUDRATE     0x07u
#define CAN_E_INIT_FAILED        0x09u
#define CAN_E_DATALOST           0x01u /* runtime */

#if CAN_VERSION_INFO_API == STD_ON
void Can_GetVersionInfo(Std_VersionInfoType *versioninfo);
#endif

#endif /* CAN_H */
