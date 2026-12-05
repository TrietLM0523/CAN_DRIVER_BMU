#include "Can_Ext.h"
#include "Can_FlexCan.h"
#include "Can_Internal.h"
#include <stddef.h>

Std_ReturnType Can_Ext_GetErrorCounters(uint8 c, uint8 *tec, uint8 *rec)
{
    Can_ControllerStateType mode;
    if (!tec || !rec || Can_GetControllerMode(c, &mode) != E_OK) return E_NOT_OK;
    uint32 snapshot = Flex_Counters();
    *tec = (uint8)snapshot;
    *rec = (uint8)(snapshot >> 8);
    return E_OK;
}
Std_ReturnType Can_Ext_SetLoopback(uint8 c, uint8 enabled)
{
    if (enabled > 1u || !Can_CanConfigure(c, 0x81u)) return E_NOT_OK;
    Flex_Loopback(enabled != 0u);
    return E_OK;
}
Std_ReturnType Can_Ext_SendRemote(PduIdType handle)
{
    Can_PduType request = {handle, 0u, Can_ConfigSets[0].hwObjects[8].canId, NULL};
    return Can_Submit(8u, &request, true);
}
