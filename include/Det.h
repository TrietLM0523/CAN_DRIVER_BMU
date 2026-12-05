#ifndef DET_H
#define DET_H
#include "Std_Types.h"
typedef struct { uint32 count; uint16 module; uint8 instance, api, error; } Det_Event;
extern volatile Det_Event Det_Last, Det_Runtime;
Std_ReturnType Det_ReportError(uint16 module, uint8 instance, uint8 api, uint8 error);
Std_ReturnType Det_ReportRuntimeError(uint16 module, uint8 instance, uint8 api, uint8 error);
#endif
