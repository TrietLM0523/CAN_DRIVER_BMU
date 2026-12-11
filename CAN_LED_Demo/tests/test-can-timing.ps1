# I03/I04 on the real bus. BenchStats is recorded by the running STM32.
$ErrorActionPreference = 'Stop'
$mode = Join-Path $PSScriptRoot '../set-cell-mode.ps1'
$elf = (Resolve-Path "$PSScriptRoot/../../STM32_Projects/STM32_LED_CAN/Debug/STM32_LED_CAN.elf").Path
$plugins = 'C:/ST/STM32CubeIDE*/STM32CubeIDE/plugins'
$nm = (Get-Item "$plugins/*gnu-tools-for-stm32*/tools/bin/arm-none-eabi-nm.exe" | Select-Object -Last 1).FullName
$prog = (Get-Item "$plugins/*cubeprogrammer*/tools/bin/STM32_Programmer_CLI.exe" | Select-Object -Last 1).FullName
$symbol = & $nm -S $elf | Select-String '^([a-fA-F0-9]{8}) 0000001c b BenchStats$'
if (!$symbol) { throw 'Build and flash the matching STM32_LED_CAN ELF first' }
$addr = '0x' + $symbol.Matches[0].Groups[1].Value
try {
    & $mode balanced | Out-Null
    if ($LASTEXITCODE) { throw 'Failed to select balanced' }
    Start-Sleep -Milliseconds 250
    & $mode rtt | Out-Null
    if ($LASTEXITCODE) { throw 'Failed to start timing test' }
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        Start-Sleep -Seconds 5
        $lines = & $prog -c port=SWD mode=HOTPLUG freq=1000 -r32 $addr 28
        if ($LASTEXITCODE) { throw 'SWD read failed' }
        $words = @(foreach ($line in $lines) {
            if ($line -match '^0x[0-9A-Fa-f]+\s*:\s*(.*)$') {
                foreach ($w in ($Matches[1].Trim() -split '\s+')) { [Convert]::ToUInt32($w,16) }
            }
        })
        if ($words.Count -ne 7) { throw 'Unexpected BenchStats layout' }
    } while ($words[4] -lt 1000 -and $timer.Elapsed.TotalSeconds -lt 115)
    $sent,$echoes,$lost,$rtt,$count,$min,$max=$words
    Write-Output "I03 intervals=$count minMs=$min maxMs=$max; I04 sent=$sent echoes=$echoes lost=$lost maxRttMs=$rtt"
    if ($sent -ne 1000 -or $echoes -ne 1000 -or $lost -ne 0 -or $rtt -ge 12 -or
        $count -ne 1000 -or $min -lt 95 -or $max -gt 105) { throw 'CAN timing outside I03/I04 acceptance limits' }
} finally {
    & $mode adc | Out-Null
    if ($LASTEXITCODE) { throw 'Could not restore ADC mode' }
}
