#ifndef COMSTACK_TYPES_H
#define COMSTACK_TYPES_H
#include "Std_Types.h"
#include "ComStack_Cfg.h"
typedef struct PduInfoType{
    uint8* SduDataPtr;
    uint8* MetaDataPtr;
    PduLengthType SduLength;
}PduInfoType;

#endif