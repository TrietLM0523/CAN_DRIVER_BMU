# Rebuild the actual Eclipse Debug_FLASH configuration. Keep the user's IDE workspace free.
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$env:S32DS_HOME = Join-Path $repo 'S32_VER3.4'
$ide = Join-Path $env:S32DS_HOME 'eclipse'
$toolDir = Join-Path $env:S32DS_HOME 'S32DS/build_tools'
$env:Path = (Join-Path $toolDir 'gcc_v6.3/gcc-6.3-arm32-eabi/bin') + ';' +
            (Join-Path $toolDir 'msys32/usr/bin') + ';' + $env:Path
$project = (Resolve-Path (Join-Path $env:S32DS_HOME 'Workspace/S32K144_Button_RGB')).Path
$buildDir = [IO.Path]::GetFullPath((Join-Path $project 'Debug_FLASH'))
if ($buildDir -ne (Join-Path $project 'Debug_FLASH') -or !$project.StartsWith($repo+'\')) {
    throw 'Unexpected clean build directory'
}
$ideConfig = New-Item -Force -ItemType Directory (Join-Path $env:TEMP 's32ds-tv1-config')
$ideWorkspace = Join-Path $env:TEMP 's32ds-tv1-build-ws'
Copy-Item "$ide/configuration/config.ini" (Join-Path $ideConfig 'config.ini') -Force
$logs = New-Item -Force -ItemType Directory (Join-Path $PSScriptRoot 'build')
$log = Join-Path $logs 'ide-build.log'
$options = @('--launcher.ini',"$ide/s32ds.ini",'-configuration',$ideConfig.FullName,
    '-vm',"$env:S32DS_HOME/jre/bin/javaw.exe",'-nosplash','--launcher.suppressErrors',
    '-consoleLog','-application','org.eclipse.cdt.managedbuilder.core.headlessbuild',
    '-data',$ideWorkspace,'-import',$project,'-cleanBuild','S32K144_Button_RGB/Debug_FLASH',
    '-vmargs',"-Dorg.eclipse.equinox.simpleconfigurator.configUrl=file:/$($ide.Replace('\','/'))/configuration/org.eclipse.equinox.simpleconfigurator/bundles.info",
    "-Dosgi.sharedConfiguration.area=$ide/configuration")
$start = [DateTime]::UtcNow
$ErrorActionPreference = 'Continue' # Windows PowerShell represents native stderr as ErrorRecord
& "$ide/eclipsec.exe" @options 2>&1 | Out-File -Encoding utf8 $log
$rc = $LASTEXITCODE
$ErrorActionPreference = 'Stop'
$elf = Get-Item (Join-Path $buildDir 'S32K144_Button_RGB.elf')
if ($rc -ne 0 -or $elf.LastWriteTimeUtc -lt $start -or
    !(Select-String -Quiet -Path $log -SimpleMatch 'Finished building target: S32K144_Button_RGB.elf')) {
    throw "Clean link failed. See $log"
}
$bin = Join-Path $toolDir 'gcc_v6.3/gcc-6.3-arm32-eabi/bin'
$proof = Join-Path $logs 'target-symbols.log'
(Get-FileHash -Algorithm SHA256 $elf.FullName).Hash | Out-File $proof -Encoding utf8
$symbols = & "$bin/arm-none-eabi-nm.exe" -n $elf.FullName
foreach ($api in @('Can_GetControllerRxErrorCounter','Can_GetControllerTxErrorCounter',
                   'Can_SetBaudrate','Can_GetVersionInfo','Can_CheckWakeup','Can_DeInit',
                   'Can_Ext_SetLoopback','CanIf_TxConfirmation','Sched_Run','SysTick_Handler')) {
    if (!($symbols -match " T ${api}$")) { throw "Missing target API $api" }
}
$symbols | Select-String ' (Can_\w+|CanIf_\w+|Bmu_\w+|Det_\w+|Sched_Run|Flex_Load|finishMode|SysTick_Handler|Reset_Handler|main|_start)$' |
    ForEach-Object Line | Out-File -Append $proof -Encoding utf8
& "$bin/arm-none-eabi-objdump.exe" -d $elf.FullName | Select-String 'bl\s.*<(Can_Init|Sched_Run|Can_MainFunction_\w+|CanIf_Transmit|Can_Ext_SendRemote|main|_start)>' |
    ForEach-Object Line | Out-File -Append $proof -Encoding utf8
Write-Output $elf.FullName

