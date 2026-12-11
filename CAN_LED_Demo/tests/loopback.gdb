# Start the S32DS PEmicro OpenSDA GDB server on localhost:7546 first.
# Use exclusively with the s32-loopback SRAM ELF.
set pagination off
set confirm off
target remote localhost:7546
monitor reset
load
set $pc = Reset_Handler
thbreak LedTestFinished
continue
p S32Led
p/x LedPinSamples
p LedInjectErrors
printf "Ready RGB pins = %#x, idle RGB pins = %#x\n", LedReadyPins, LedIdlePins
set $ok = S32Led.rxCount == 4 && S32Led.txConfirmed == 4 && S32Led.lastRxId == 0x110 && S32Led.lastDlc == 1 && S32Led.lastByte == 255 && S32Led.lastConfirmedHandle == 255 && S32Led.busOff == 0 && S32Led.replyDropped == 0 && LedInjectErrors == 0
set $ok = $ok && LedPinSamples[0] == 0x8000 && LedPinSamples[1] == 0x10000 && LedPinSamples[2] == 0x10000 && LedPinSamples[3] == 0x10000 && LedPinSamples[4] == 1 && LedPinSamples[5] == 0x8000
set $ok = $ok && LedReadyPins == 0x18001 && LedIdlePins == 0
printf "LED loopback checks passed = %d\n", $ok
monitor reset
detach
if !$ok
  quit 1
end
quit
