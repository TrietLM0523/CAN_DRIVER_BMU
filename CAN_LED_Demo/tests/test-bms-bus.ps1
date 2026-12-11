# Two-board bench: STM32 ST-LINK and S32 OpenSDA VCOM. Leaves STM32 in ADC mode.
param([string]$Port='COM8', [ValidateRange(1,100)][int]$Repetitions=1,
      [ValidateRange(1,100)][int]$FirstRound=1)
$ErrorActionPreference = 'Stop'
$setMode = Join-Path $PSScriptRoot '../set-cell-mode.ps1'
$serial = [IO.Ports.SerialPort]::new($Port,115200,'None',8,'One')
$serial.ReadTimeout = 900
function Set-Stimulus([string]$Mode) {
    & $setMode $Mode | Out-Null
    if ($LASTEXITCODE) { throw "ST-LINK failed to set $Mode" }
    $serial.DiscardInBuffer()
}
function Wait-State([string]$Name, [scriptblock]$Match, [int]$Timeout=7500) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $last = 'no complete JSON record'
    $lastRecord = 0
    $pending = ''
    while ($timer.ElapsedMilliseconds -lt $Timeout) {
        $pending += $serial.ReadExisting()
        while (($end = $pending.IndexOf("`n")) -ge 0) {
            $line = $pending.Substring(0,$end)
            $pending = $pending.Substring($end+1)
            try { $row = $line | ConvertFrom-Json -ErrorAction Stop }
            catch { continue }
            if ($null -eq $row.ms -or $row.mv.Count -ne 4) { continue }
            $lastRecord = $timer.ElapsedMilliseconds
            $last = $row | ConvertTo-Json -Depth 3 -Compress
            if (& $Match $row) {
                Write-Output ("PASS {0} {1}" -f $Name,$last)
                return
            }
        }
        if ($timer.ElapsedMilliseconds - $lastRecord -gt 1700) {
            $serial.Close()
            $serial.Open()
            $serial.WriteLine('STATUS')
            $lastRecord = $timer.ElapsedMilliseconds
            $pending = ''
        }
        Start-Sleep -Milliseconds 20
    }
    throw "Timeout waiting for $Name. Last BMU record: $last"
}
function Enter-Standby {
    Set-Stimulus balanced
    Start-Sleep -Milliseconds 4000
    $serial.DiscardInBuffer()
    $serial.WriteLine('RESET')
    Wait-State 'reset to STANDBY' { param($r) $r.state -eq 2 -and !$r.closed }
}
try {
    $serial.Open()
    Set-Stimulus hot
    Wait-State 'establish initial latched fault' { param($r) $r.state -eq 6 }
    Enter-Standby
    $serial.WriteLine('START')
    Wait-State 'precharge to closed' { param($r) $r.closed -eq 1 }
    Set-Stimulus humid
    Wait-State '90% RH' { param($r) ($r.flags -band 128) -and $r.fan -ge 50 }
    Set-Stimulus charge
    Wait-State 'C2 balance mask' { param($r) $r.balance -eq 2 -and $r.closed }
    Wait-State 'C2 high fault' { param($r) $r.state -eq 6 -and ($r.flags -band 1) -and !$r.closed } 12000
    $serial.WriteLine('RESET')
    Wait-State 'unsafe RESET rejected' { param($r) $r.state -eq 6 -and $r.mv[1] -gt 4250 }
    Enter-Standby
    Set-Stimulus discharge
    Wait-State 'C2 low fault' { param($r) $r.state -eq 6 -and ($r.flags -band 2) } 12000
    Enter-Standby
    Set-Stimulus hot
    Wait-State '60 C fault' { param($r) $r.state -eq 6 -and ($r.flags -band 4) -and $r.fan -eq 100 }
    foreach ($round in $FirstRound..($FirstRound + $Repetitions - 1)) {
        $faults = [ordered]@{missing=16; crc=64; replay=64; invalid=8; short=16; sensor=8; alarm=8}
        foreach ($item in $faults.GetEnumerator()) {
            Enter-Standby
            $serial.WriteLine('START')
            Wait-State 'closed before fault injection' { param($r) $r.closed -eq 1 }
            Set-Stimulus $item.Key
            Wait-State "$round $($item.Key)" { param($r) $r.state -eq 6 -and !$r.closed -and ($r.flags -band $item.Value) }
        }
        Enter-Standby
        $serial.WriteLine('START')
        Wait-State 'closed before listen-only' { param($r) $r.closed -eq 1 }
        Set-Stimulus listen
        Wait-State "$round listen-only, missing ACK" { param($r) $r.state -eq 6 -and !$r.closed -and ($r.flags -band 16) -and $r.tec -ge 128 -and $r.can -eq 1 } 2500
    }
    Enter-Standby
} finally {
    try {
        & $setMode adc | Out-Null
        if ($LASTEXITCODE) { throw 'Could not restore ADC mode' }
    } finally { $serial.Dispose() }
}
