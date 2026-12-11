# Start the S32DS PEmicro server on port 7548, then run GDB with loopback-ram.elf.
set confirm off
set pagination off
set remotetimeout 25
target remote localhost:7548
monitor reset
load
set $pc = Reset_Handler
thbreak main
continue
watch -location Test_Result
continue
set $result = Test_Result
printf "%s\n", (char *)Test_Output
printf "Test_Result=%d\n", $result
delete
monitor reset
detach
if $result != 0
  quit 1
end
quit
