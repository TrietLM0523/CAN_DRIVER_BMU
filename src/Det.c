#include "Det.h"
volatile Det_Event Det_Last, Det_Runtime;
static Std_ReturnType record(volatile Det_Event *log, uint16 m, uint8 i, uint8 a, uint8 e)
{
    log->module = m;
    log->instance = i;
    log->api = a;
    log->error = e;
    ++log->count;
    return E_OK;
}
Std_ReturnType Det_ReportError(uint16 m, uint8 i, uint8 a, uint8 e)
{
    return record(&Det_Last, m, i, a, e);
}
Std_ReturnType Det_ReportRuntimeError(uint16 m, uint8 i, uint8 a, uint8 e)
{
    return record(&Det_Runtime, m, i, a, e);
}
