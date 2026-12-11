#include "unity.h"
#include "Can_Ext.h"
#include "CanIf_Can.h"
#include "Det.h"
#include "S32K144.h"
#include "Bmu_Sched.h"
#include "Board.h"
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#ifdef CAN_HOST_TEST
extern CAN_Type Can_TestRegs;
extern Board_RgbColor Test_LedColor;
extern bool Test_HoldAck, Test_ClockOK;
extern void Test_Complete(unsigned);
#define REG (&Can_TestRegs)
#else
#define REG CAN0
volatile char Test_Output[4096];
volatile unsigned Test_OutputLength;
volatile int Test_Result = -1;
void Test_PutChar(int c)
{
    if (Test_OutputLength < sizeof Test_Output-1u) Test_Output[Test_OutputLength++] = (char)c;
}
#endif
static uint8 bytes[] = {0x80,0x12,0x34,0x56,0x78,0x9a,0xbc,0xef};
static Can_PduType pdu;
static bool initialized;
void setUp(void)
{
    pdu = (Can_PduType){0xa5,8u,0x110u,bytes};
    memset((void *)&CanIf_Trace, 0, sizeof CanIf_Trace);
    memset((void *)&Det_Last, 0, sizeof Det_Last);
}
void tearDown(void)
{
    if (!initialized) return;
    Can_ControllerStateType mode;
    Can_MainFunction_Mode();
    if (Can_GetControllerMode(0u, &mode) == E_OK && mode != CAN_CS_STOPPED) {
        (void)Can_SetControllerMode(0u, CAN_CS_STOPPED);
        Can_MainFunction_Mode();
    }
    Can_DeInit();
    initialized = false;
}
static void init(void)
{
    Can_Init(&Can_ConfigSets[0]);
    initialized = true;
    Can_ControllerStateType mode;
    TEST_ASSERT_EQUAL(E_OK, Can_GetControllerMode(0u, &mode));
    TEST_ASSERT_EQUAL(CAN_CS_STOPPED, mode);
}
static void start(void)
{
    init();
    TEST_ASSERT_EQUAL(E_OK, Can_Ext_SetLoopback(0u, 1u));
    TEST_ASSERT_EQUAL(E_OK, Can_SetControllerMode(0u, CAN_CS_STARTED));
    Can_MainFunction_Mode();
}
static void pollCompletion(void)
{
#ifdef CAN_HOST_TEST
    Test_Complete(8u);
#endif
    for (unsigned i = 0; i < 100000u && !CanIf_Trace.txCount; ++i) {
        Can_MainFunction_Read();
        Can_MainFunction_Write();
    }
    Can_MainFunction_Read();
    TEST_ASSERT_EQUAL(1u, CanIf_Trace.txCount);
}
static void det(uint8 sid, uint8 err)
{
#if CAN_DEV_ERROR_DETECT == STD_ON
    TEST_ASSERT_EQUAL(CAN_MODULE_ID, Det_Last.module);
    TEST_ASSERT_EQUAL(sid, Det_Last.api);
    TEST_ASSERT_EQUAL(err, Det_Last.error);
#else
    (void)sid; (void)err;
    TEST_ASSERT_EQUAL(0u, Det_Last.count);
#endif
}
static void U01_WriteUninit(void) { TEST_ASSERT_EQUAL(E_NOT_OK, Can_Write(5u,&pdu)); det(6,5); }
static void U02_InitNull(void) { Can_Init(NULL); det(0,1); }
static void U03_InitTwice(void) { init(); Can_Init(&Can_ConfigSets[0]); det(0,6); }
static void U04_InitStopped(void) { init(); TEST_ASSERT_BITS_HIGH(CAN_MCR_FRZACK_MASK,REG->MCR); }
static void U05_StartIndication(void)
{
    start();
    Can_MainFunction_Mode();
    TEST_ASSERT_EQUAL(1u,CanIf_Trace.modeCount);
    TEST_ASSERT_EQUAL(CAN_CS_STARTED,CanIf_Trace.lastMode);
    TEST_ASSERT_BITS_LOW(CAN_MCR_NOTRDY_MASK,REG->MCR);
}
static void U06_InvalidSleep(void) { start(); TEST_ASSERT_EQUAL(E_NOT_OK,Can_SetControllerMode(0,CAN_CS_SLEEP)); det(3,6); }
static void U07_InvalidController(void) { init(); TEST_ASSERT_EQUAL(E_NOT_OK,Can_SetControllerMode(5,CAN_CS_STARTED)); det(3,4); }
static void U08_InvalidHth(void) { start(); TEST_ASSERT_EQUAL(E_NOT_OK,Can_Write(0,&pdu)); det(6,2); TEST_ASSERT_EQUAL(E_NOT_OK,Can_Write(99,&pdu)); det(6,2); }
static void U09_NullPdu(void) { start(); TEST_ASSERT_EQUAL(E_NOT_OK,Can_Write(5,NULL)); det(6,1); pdu.sdu=NULL; TEST_ASSERT_EQUAL(E_NOT_OK,Can_Write(5,&pdu)); det(6,1); }
static void U10_LongPdu(void) { start(); pdu.length=9; TEST_ASSERT_EQUAL(E_NOT_OK,Can_Write(5,&pdu)); det(6,3); }
static void U11_Busy(void)
{
    start();
    TEST_ASSERT_EQUAL(E_OK,Can_Write(5,&pdu));
    pdu.swPduHandle=3u; pdu.id=0x111u; pdu.length=1u;
    TEST_ASSERT_EQUAL(CAN_BUSY,Can_Write(5,&pdu));
    TEST_ASSERT_EQUAL_HEX32(0x110ul<<18,REG->RAMn[33]);
    TEST_ASSERT_EQUAL_HEX32(0x80123456u,REG->RAMn[34]);
    pollCompletion();
    TEST_ASSERT_EQUAL(0xa5u,CanIf_Trace.lastConfirmed);
}
static void U12_LoopbackBytes(void)
{
    start();
    TEST_ASSERT_EQUAL(E_OK,Can_Write(5,&pdu));
    pollCompletion();
    Can_MainFunction_Read();
    TEST_ASSERT_EQUAL(1u,CanIf_Trace.rxCalls);
    TEST_ASSERT_EQUAL(0x110u,CanIf_Trace.rx[1].id);
    TEST_ASSERT_EQUAL(8u,CanIf_Trace.rx[1].dlc);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(bytes,(const uint8 *)CanIf_Trace.rx[1].data,8);
}
static void U13_TxConfirmation(void)
{
    start();
    TEST_ASSERT_EQUAL(E_OK,Can_Write(5,&pdu));
    TEST_ASSERT_EQUAL(0u,CanIf_Trace.txCount);
    pollCompletion(); Can_MainFunction_Write();
    TEST_ASSERT_EQUAL(1u,CanIf_Trace.txCount);
    TEST_ASSERT_EQUAL(0xa5u,CanIf_Trace.lastConfirmed);
}
static void U14_Filter(void)
{
    start(); pdu.id=0x111u;
    TEST_ASSERT_EQUAL(E_OK,Can_Write(5,&pdu)); pollCompletion();
    TEST_ASSERT_EQUAL(0u,CanIf_Trace.rxCalls);
}
static void U15_ErrorActive(void) { init(); Can_ErrorStateType s; TEST_ASSERT_EQUAL(E_OK,Can_GetControllerErrorState(0,&s)); TEST_ASSERT_EQUAL(CAN_ERRORSTATE_ACTIVE,s); }
static void U16_DeinitStarted(void) { start(); Can_DeInit(); det(0x10,6); }
static void configuration(void)
{
    init();
    const uint16 ids[]={0x50,0x110,0x120,0x300,0x7e0,0x200,0x210,0x7e8,0x300};
    const unsigned mbs[]={0,1,2,3,4,8,9,10,11};
    TEST_ASSERT_EQUAL(9u,Can_ConfigSets[0].hwObjectCount);
    for(unsigned i=0;i<9;++i) {
        TEST_ASSERT_EQUAL(mbs[i],Can_ConfigSets[0].hwObjects[i].mailbox);
        TEST_ASSERT_EQUAL(i,Can_ConfigSets[0].hwObjects[i].handle);
        TEST_ASSERT_EQUAL_HEX32((uint32)ids[i]<<18,REG->RAMn[4*mbs[i]+1]);
        TEST_ASSERT_EQUAL_HEX32(UINT32_MAX,REG->RXIMR[mbs[i]]);
    }
    TEST_ASSERT_EQUAL(E_NOT_OK,Can_SetBaudrate(0,1)); det(0xf,7);
    TEST_ASSERT_EQUAL(E_OK,Can_SetBaudrate(0,CAN_BAUDRATE_500K));
    TEST_ASSERT_EQUAL_HEX32(0x00690006u|CAN_CTRL1_BOFFREC_MASK,REG->CTRL1);
    TEST_ASSERT_BITS_LOW(CAN_MCR_RFEN_MASK|CAN_MCR_FDEN_MASK,REG->MCR);
#if CAN_WAKEUP_FUNCTIONALITY_API == STD_ON
    TEST_ASSERT_EQUAL(E_NOT_OK,Can_CheckWakeup(0));
#endif
#if CAN_VERSION_INFO_API == STD_ON
    Std_VersionInfoType v;
    Can_GetVersionInfo(&v);
    TEST_ASSERT_EQUAL(80u,v.moduleID);
    TEST_ASSERT_EQUAL(CAN_SW_MINOR_VERSION,v.sw_minor_version);
    Can_GetVersionInfo(NULL); det(7,1);
#endif
    TEST_ASSERT_EQUAL(E_OK,Can_SetControllerMode(0,CAN_CS_SLEEP));
    TEST_ASSERT_EQUAL(E_OK,Can_SetControllerMode(0,CAN_CS_STOPPED));
    Can_DeInit(); init();
}
#ifdef CAN_HOST_TEST
static void pendingBusOff(void)
{
    start();
    TEST_ASSERT_EQUAL(E_OK,Can_Write(5,&pdu));
    REG->ESR1 = CAN_ESR1_BOFFINT_MASK | CAN_ESR1_FLTCONF(2u);
    Test_Complete(8u);  /* stale success bit concurrent with bus-off */
    Can_MainFunction_Write();
    Test_HoldAck = true;
    Can_MainFunction_BusOff();
    TEST_ASSERT_EQUAL(0u,CanIf_Trace.busOffCount);
    Test_HoldAck = false;
    Can_MainFunction_Mode(); Can_MainFunction_BusOff(); Can_MainFunction_Mode();
    TEST_ASSERT_EQUAL(1u,CanIf_Trace.busOffCount);
    Can_ControllerStateType s;
    TEST_ASSERT_EQUAL(E_OK,Can_GetControllerMode(0,&s));
    TEST_ASSERT_EQUAL(CAN_CS_STOPPED,s);
    TEST_ASSERT_EQUAL(0u,CanIf_Trace.txCount);
    TEST_ASSERT_EQUAL(8u,REG->RAMn[32]>>24);
    REG->ESR1=0u;
    TEST_ASSERT_EQUAL(E_OK,Can_SetControllerMode(0,CAN_CS_STARTED));
    Can_MainFunction_Write();
    TEST_ASSERT_EQUAL(0u,CanIf_Trace.txCount);
    TEST_ASSERT_EQUAL(E_OK,Can_Write(5,&pdu));
}
static void countersAndIrq(void)
{
    init(); REG->ECR=0x7d93u;
    uint8 tec,rec;
    TEST_ASSERT_EQUAL(E_OK,Can_GetControllerTxErrorCounter(0,&tec)); TEST_ASSERT_EQUAL(0x93,tec);
    TEST_ASSERT_EQUAL(E_OK,Can_GetControllerRxErrorCounter(0,&rec)); TEST_ASSERT_EQUAL(0x7d,rec);
    tec=rec=0u;
    TEST_ASSERT_EQUAL(E_OK,Can_Ext_GetErrorCounters(0,&tec,&rec));
    TEST_ASSERT_EQUAL(0x93,tec); TEST_ASSERT_EQUAL(0x7d,rec);
    TEST_ASSERT_EQUAL(E_NOT_OK,Can_GetControllerRxErrorCounter(0,NULL)); det(0x30,1);
    REG->IMASK1=0x100u; REG->CTRL1|=CAN_CTRL1_BOFFMSK_MASK;
    Can_DisableControllerInterrupts(0); Can_DisableControllerInterrupts(0);
    Can_EnableControllerInterrupts(0); TEST_ASSERT_EQUAL(0u,REG->IMASK1);
    TEST_ASSERT_BITS_LOW(CAN_CTRL1_BOFFMSK_MASK,REG->CTRL1);
    Can_EnableControllerInterrupts(0); TEST_ASSERT_EQUAL(0x100u,REG->IMASK1);
    TEST_ASSERT_BITS_HIGH(CAN_CTRL1_BOFFMSK_MASK,REG->CTRL1);
}
static void lateAck(void)
{
    init(); Test_HoldAck=true;
    TEST_ASSERT_EQUAL(E_NOT_OK,Can_SetControllerMode(0,CAN_CS_STARTED));
    Can_MainFunction_Mode(); TEST_ASSERT_EQUAL(0u,CanIf_Trace.modeCount);
    Test_HoldAck=false; Can_MainFunction_Mode();
    TEST_ASSERT_EQUAL(CAN_CS_STARTED,CanIf_Trace.lastMode);
}
static void remoteResponse(void)
{
    start(); TEST_ASSERT_EQUAL(E_OK,Can_Ext_SendRemote(27u));
    TEST_ASSERT_EQUAL_HEX32(0x0c100000u,REG->RAMn[44]);
    TEST_ASSERT_EQUAL_HEX32(0x300ul<<18,REG->RAMn[45]);
    Test_Complete(11u); Can_MainFunction_Write();
    TEST_ASSERT_EQUAL(27u,CanIf_Trace.lastConfirmed);
    /* Normal response via MB3, then an early reply captured by MB11. */
    for (unsigned turn=0;turn<2;++turn) {
        unsigned mb=turn ? 11u : 3u;
        if (turn) { TEST_ASSERT_EQUAL(E_OK,Can_Ext_SendRemote(28u)); Test_Complete(11u); }
        REG->RAMn[4*mb]=0x02080000u;
        REG->RAMn[4*mb+2]=0x01020435u; REG->RAMn[4*mb+3]=0x44556677u;
        REG->IFLAG1|=1u<<mb;
        Can_MainFunction_Read(); Can_MainFunction_Write();
        TEST_ASSERT_EQUAL(0x300u,CanIf_Trace.rx[3].id);
        TEST_ASSERT_EQUAL(0x77u,CanIf_Trace.rx[3].data[7]);
        TEST_ASSERT_EQUAL(turn+1u,CanIf_Trace.rx[3].count);
    }
    TEST_ASSERT_EQUAL(2u,CanIf_Trace.txCount);
}
static void rxValidation(void)
{
    start(); REG->IFLAG1=0x80000002u;
    REG->RAMn[4]=0x03080000u; Can_MainFunction_Read();
    TEST_ASSERT_EQUAL_HEX32(0x80000002u,REG->IFLAG1);
    REG->RAMn[4]=0x06080000u; Can_MainFunction_Read();
    TEST_ASSERT_EQUAL_HEX32(0x80000000u,REG->IFLAG1);
    TEST_ASSERT_EQUAL(1u,CanIf_Trace.rxCalls);
    TEST_ASSERT_EQUAL(CAN_E_DATALOST,Det_Runtime.error);
    const uint32 badCs[]={0x02090000u,0x02180000u,0x02280000u};
    for(unsigned i=0;i<3;++i) {
        REG->RAMn[4]=badCs[i]; REG->IFLAG1|=2; Can_MainFunction_Read();
    }
    TEST_ASSERT_EQUAL(1u,CanIf_Trace.rxCalls);
    REG->RAMn[4]=0x02060000u; REG->IFLAG1|=2; Can_MainFunction_Read();
    TEST_ASSERT_EQUAL(1u,CanIf_Trace.rejected);
}
static void initFailureAndRetry(void)
{
    Test_ClockOK = false;
    Can_Init(&Can_ConfigSets[0]);
    Test_ClockOK = true;
    det(0u,CAN_E_INIT_FAILED);
    Can_ControllerStateType mode;
    TEST_ASSERT_EQUAL(E_NOT_OK,Can_GetControllerMode(0u,&mode));
    init();
}
static void emptyDataAndReinit(void)
{
    start();
    pdu.length=0;
    TEST_ASSERT_EQUAL(E_OK,Can_Write(5,&pdu));
    TEST_ASSERT_EQUAL_HEX32(0x0c000000u,REG->RAMn[32]);
    Can_MainFunction_Write(); TEST_ASSERT_EQUAL(0u,CanIf_Trace.txCount);
    TEST_ASSERT_EQUAL(E_OK,Can_SetControllerMode(0,CAN_CS_STOPPED));
    Can_DeInit();
    TEST_ASSERT_BITS_HIGH(CAN_MCR_LPMACK_MASK,REG->MCR);
    start();
    TEST_ASSERT_EQUAL(E_OK,Can_Write(5,&pdu));
    pollCompletion();
}
static void rgbHeartbeat(void)
{
    init();
    Sched_Run(10u);
    TEST_ASSERT_EQUAL(BOARD_RGB_RED, Test_LedColor);
    TEST_ASSERT_EQUAL(E_OK, Can_SetControllerMode(0u, CAN_CS_STARTED));
    TEST_ASSERT_EQUAL(E_OK, Can_Write(5u, &pdu));
    for (unsigned ms = 11u; ms <= 500u; ++ms) {
        Sched_Run(ms);
        if (ms == 20u) TEST_ASSERT_EQUAL(BOARD_RGB_BLUE, Test_LedColor);
    }
    TEST_ASSERT_EQUAL(BOARD_RGB_OFF, Test_LedColor);
    Test_Complete(8u);
    for (unsigned ms = 501u; ms <= 2000u; ++ms) {
        Sched_Run(ms);
        if (ms == 1000u) TEST_ASSERT_EQUAL(BOARD_RGB_GREEN, Test_LedColor);
    }
    TEST_ASSERT_EQUAL(BOARD_RGB_BLUE, Test_LedColor);
}
static void schedulerAndRecovery(void)
{
    start();
    TEST_ASSERT_EQUAL(E_OK,Can_Write(5,&pdu));
    Test_Complete(8u);
    for(unsigned ms=1;ms<5;++ms) Sched_Run(ms);
    TEST_ASSERT_EQUAL(0u,CanIf_Trace.txCount);
    Sched_Run(5);
    TEST_ASSERT_EQUAL(1u,CanIf_Trace.txCount);
    TEST_ASSERT_EQUAL(1u,CanIf_Trace.rx[1].count);
    TEST_ASSERT_EQUAL(E_OK,Can_Write(5,&pdu)); /* still TX_ONCE at bus-off */
    REG->ECR=0x247fu;
    REG->ESR1=CAN_ESR1_BOFFINT_MASK|CAN_ESR1_FLTCONF(2u);
    for(unsigned ms=6;ms<10;++ms) Sched_Run(ms);
    TEST_ASSERT_EQUAL(0u,CanIf_Trace.busOffCount);
    Sched_Run(10);
    TEST_ASSERT_EQUAL(BOARD_RGB_RED, Test_LedColor);
    TEST_ASSERT_EQUAL(1u,CanIf_Trace.busOffCount);
    TEST_ASSERT_EQUAL(0x24u,Bmu_Rec);
    TEST_ASSERT_EQUAL(0x7fu,Bmu_Tec);
    TEST_ASSERT_EQUAL(8u,REG->RAMn[32]>>24);
    /* Clear the simulated fault. The application still waits its full delay. */
    REG->ESR1=0;
    for(unsigned ms=11;ms<110;++ms) Sched_Run(ms);
    TEST_ASSERT_BITS_HIGH(CAN_MCR_FRZACK_MASK,REG->MCR);
    Sched_Run(110);
    TEST_ASSERT_BITS_LOW(CAN_MCR_FRZACK_MASK,REG->MCR);
    TEST_ASSERT_EQUAL(1u,CanIf_Trace.txCount);
    /* Three consecutive failures without a successful Tx use 100/100/100/1000 ms. */
    unsigned now=110;
    const unsigned delays[]={100,100,1000};
    for(unsigned i=0;i<3;++i) {
        REG->ESR1=CAN_ESR1_BOFFINT_MASK|CAN_ESR1_FLTCONF(2u);
        for(unsigned k=0;k<10;++k) Sched_Run(++now);
        REG->ESR1=0u;
        for(unsigned k=1;k<delays[i];++k) Sched_Run(++now);
        TEST_ASSERT_BITS_HIGH(CAN_MCR_FRZACK_MASK,REG->MCR);
        Sched_Run(++now);
        TEST_ASSERT_BITS_LOW(CAN_MCR_FRZACK_MASK,REG->MCR);
    }
    while (now%100u) Sched_Run(++now);
    TEST_ASSERT_EQUAL_HEX32(0x200ul<<18,REG->RAMn[33]);
    TEST_ASSERT_EQUAL_HEX32(0x0c080000u,REG->RAMn[32]);
}
#endif
int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(U01_WriteUninit); RUN_TEST(U02_InitNull); RUN_TEST(U03_InitTwice); RUN_TEST(U04_InitStopped);
    RUN_TEST(U05_StartIndication); RUN_TEST(U06_InvalidSleep); RUN_TEST(U07_InvalidController);
    RUN_TEST(U08_InvalidHth); RUN_TEST(U09_NullPdu); RUN_TEST(U10_LongPdu); RUN_TEST(U11_Busy);
    RUN_TEST(U12_LoopbackBytes); RUN_TEST(U13_TxConfirmation); RUN_TEST(U14_Filter);
    RUN_TEST(U15_ErrorActive); RUN_TEST(U16_DeinitStarted); RUN_TEST(configuration);
#ifdef CAN_HOST_TEST
    RUN_TEST(pendingBusOff); RUN_TEST(countersAndIrq); RUN_TEST(lateAck); RUN_TEST(remoteResponse); RUN_TEST(rxValidation);
    RUN_TEST(initFailureAndRetry); RUN_TEST(emptyDataAndReinit); RUN_TEST(rgbHeartbeat); RUN_TEST(schedulerAndRecovery);
    return UNITY_END();
#else
    Test_Result = UNITY_END();
    for (;;) {}
#endif
}
