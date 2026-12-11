param(
    [Parameter(Mandatory)]
    [ValidateSet('adc','charge','discharge','balanced','hot','humid','missing','crc','replay','short','alarm','rtt','invalid','sensor','listen')]
    [string]$Mode
)
$ErrorActionPreference = 'Stop'
$elf = (Resolve-Path (Join-Path $PSScriptRoot '../STM32_Projects/STM32_LED_CAN/Debug/STM32_LED_CAN.elf')).Path
$plugins = 'C:/ST/STM32CubeIDE*/STM32CubeIDE/plugins'
$nm = (Get-Item "$plugins/*gnu-tools-for-stm32*/tools/bin/arm-none-eabi-nm.exe" | Select-Object -Last 1).FullName
$prog = (Get-Item "$plugins/*cubeprogrammer*/tools/bin/STM32_Programmer_CLI.exe" | Select-Object -Last 1).FullName
$symbol = & $nm -S $elf | Select-String '^([0-9a-fA-F]{8}) 00000001 B CellSimMode$'
if (-not $symbol) { throw 'Build the STM32_LED_CAN Debug ELF with CellSimMode first.' }
$address = '0x' + $symbol.Matches[0].Groups[1].Value
$values = @{adc='0x00'; charge='0x01'; discharge='0x02'; balanced='0x03'; hot='0x04'; humid='0x05'; missing='0x06'; crc='0x07'; replay='0x08'; short='0x09'; alarm='0x0a'; rtt='0x0b'; invalid='0x0c'; sensor='0x0d'; listen='0x0e'}
& $prog -c port=SWD mode=HOTPLUG freq=1000 -w8 $address $values[$Mode] -r8 $address 1
exit $LASTEXITCODE
