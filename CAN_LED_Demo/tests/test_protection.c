#include <assert.h>
#include <stdio.h>
#include "../s32k144/protection.h"

static BatteryProtection p;
static uint8_t cellSeq, envSeq;
static uint32_t now;

static void env(int t, unsigned status)
{
    uint8_t d[8] = {(uint8_t)((uint16_t)t >> 8), (uint8_t)t, 0x13, 0x88, status, 0, envSeq, 0};
    d[7] = ThermalCan_Crc(ENV_CAN_ID, d);
    assert(Protection_Env(&p, d, now));
    envSeq = (envSeq + 1u) % 15u;
}

static void cells(unsigned a, unsigned b)
{
    uint16_t mv[] = {a, b, 3400, 3400};
    uint8_t d[8];
    CellCan_Pack(mv, d);
    d[6] = cellSeq;
    d[7] = ThermalCan_Crc(CELL_CAN_ID, d);
    assert(Protection_Cells(&p, d, now));
    cellSeq = (cellSeq + 1u) % 15u;
}

static void sample(unsigned a, unsigned b, int t, bool start, bool reset)
{
    now += 100;
    cells(a, b);
    if (now % 500 == 0 || !p.env.seen) env(t, 0);
    Protection_Tick(&p, now, true, start, reset);
}

static void init(void)
{
    p = (BatteryProtection){.info = true};
    cellSeq = envSeq = now = 0;
    sample(3400, 3400, 2500, false, false);
    assert(p.state == BMU_STANDBY && !p.contactorClosed);
    sample(3400, 3400, 2500, true, false);
    assert(p.state == BMU_PRECHARGE && !p.contactorClosed);
    for (int i = 0; i < 5; ++i) sample(3400, 3400, 2500, false, false);
    assert(p.state == BMU_ACTIVE && p.contactorClosed);
}

int main(void)
{
    init();
    sample(3500, 3400, 2500, false, false); assert(!p.flags);
    sample(3501, 3400, 2500, false, false); assert(p.flags == WARN_BALANCE);
    sample(3450, 3400, 2500, false, false); assert(p.flags == WARN_BALANCE);
    sample(3449, 3400, 2500, false, false); assert(!p.flags);
    sample(4150, 3000, 2500, false, false); assert(p.flags == WARN_BALANCE);
    sample(4151, 2999, 2500, false, false); assert(p.flags == (WARN_BALANCE | WARN_HIGH | WARN_LOW));
    sample(4100, 3050, 2500, false, false); assert((p.flags & 3u) == 3u);
    sample(4099, 3051, 2500, false, false); assert((p.flags & 3u) == 0u);
    for (int i=0; i<2; ++i) sample(4250, 2800, 2500, false, false);
    assert(p.state == BMU_WARNING && p.contactorClosed);
    sample(4260, 3400, 2500, false, false);
    sample(3400, 4260, 2500, false, false); assert(p.contactorClosed);
    sample(3400, 4260, 2500, false, false); assert(p.state == BMU_FAULT && !p.contactorClosed);
    assert(p.latched == WARN_HIGH);
    for (int i=0; i<25; ++i) sample(4100, 3400, 2500, true, true);
    assert(p.state == BMU_FAULT);
    for (int i=0; i<20; ++i) sample(4099, 3400, 2500, true, true);
    assert(p.state == BMU_FAULT);
    sample(4099, 3400, 2500, true, false); assert(p.state == BMU_FAULT);
    sample(4099, 3400, 2500, true, true); assert(p.state == BMU_STANDBY && !p.contactorClosed);
    init();
    sample(2799, 3400, 2500, false, false); assert(p.contactorClosed);
    sample(2799, 3400, 2500, false, false); assert(!p.contactorClosed && p.latched == WARN_LOW);
    init();
    Protection_Tick(&p, now+299, true, false, false); assert(p.contactorClosed);
    Protection_Tick(&p, now+300, true, false, false); assert(!p.contactorClosed && p.latched == WARN_CAN);
    init();
    uint8_t bad[8] = {0};
    for (int i=0; i<3; ++i) {
        assert(!Protection_Cells(&p,bad,now));
        Protection_Tick(&p,now,true,false,false);
        assert(p.contactorClosed == (i<2));
    }
    assert(p.latched == WARN_E2E);
    init();
    env(2800,0); assert(!p.hot);
    env(2801,0); assert(p.hot);
    env(5500,0); assert(!p.heatTrip);
    env(5501,0); Protection_Tick(&p,now,true,false,false);
    assert(p.latched == WARN_HOT && !p.contactorClosed);
    env(5000,0); assert(p.heatTrip);
    env(4999,0); assert(!p.heatTrip);
    init();
    for (int i=0; i<3; ++i) {
        env(0,1); Protection_Tick(&p,now,true,false,false);
        assert(p.contactorClosed == (i<2));
    }
    assert(p.latched == WARN_SENSOR);
    init();
    sample(3400, 3600, 2500, false, false);
    assert(p.balanceMask == 2);
    sample(3450, 3449, 2500, false, false);
    assert(!p.balanceMask);
    init();
    uint8_t humid[8] = {0x09,0xc4,0x23,0x28,0,0,envSeq,0}; /* 25 C / 90% RH */
    humid[7] = ThermalCan_Crc(ENV_CAN_ID, humid);
    assert(Protection_Env(&p,humid,now));
    envSeq=(envSeq+1u)%15u;
    Protection_Tick(&p,now,true,false,false);
    assert(p.condensation && p.fanPercent == 50 && (p.flags & WARN_DEW));
    env(3500,0); Protection_Tick(&p,now,true,false,false);
    assert(!p.condensation && p.fanPercent == 30);
    env(4000,0); Protection_Tick(&p,now,true,false,false); assert(p.fanPercent == 65);
    env(4500,0); Protection_Tick(&p,now,true,false,false); assert(p.fanPercent == 100);
    init();
    sample(1000,3400,2500,false,false);
    assert(p.latched == WARN_SENSOR && !p.contactorClosed);
    puts("PASS voltage boundaries, hysteresis, imbalance, U20, low voltage, latch, buttons, timeout, E2E, temperature and sensor faults");
}
