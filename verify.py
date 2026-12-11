"""Clean compile/link the TV1 project and Unity variants with the team's S32DS tools."""
from pathlib import Path
import argparse
import os
import subprocess
import sys

driver = Path(__file__).resolve().parent
root = driver.parent
s32 = Path(os.environ.get('S32DS_HOME', root.parent / 'S32_VER3.4'))
project = root / 'S32_Projects/S32K144_Button_RGB'
toolroot = s32 / 'S32DS/build_tools/gcc_v6.3/gcc-6.3-arm32-eabi'
gcc = toolroot / 'bin/arm-none-eabi-gcc.exe'
out = driver / 'build'
out.mkdir(exist_ok=True)
tests = driver / 'tests'
sources = sorted((driver / 'src').glob('*.c'))
common = ['-std=gnu99', '-g3', '-Wall', '-Wextra', '-Werror', '-I'+str(driver/'include'), '-I'+str(project/'include')]
unit = ['-DUNITY_INCLUDE_CONFIG_H', '-I'+str(tests), '-I'+str(tests/'unity')]
suite = [tests/'test_driver.c', tests/'unity/unity.c']
cpu = ['-mcpu=cortex-m4','-mthumb','-mfloat-abi=hard','-mfpu=fpv4-sp-d16']
runtime = ['-specs=nosys.specs', '--sysroot='+str(toolroot/'arm-none-eabi/newlib')]
startup = project/'Project_Settings/Startup_Code'
script = project/'Project_Settings/Linker_Files/S32K144_64_flash.ld'

def run(log, args, cwd=root):
    args = list(map(str,args))
    log.write('> '+subprocess.list2cmdline(args)+'\n')
    result = subprocess.run(args, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    msg = result.stdout.decode(errors='replace')
    log.write(msg)
    log.flush()
    if result.returncode:
        sys.exit(msg or 'Failed: '+args[0])
    return msg

def build_target(name):
    folder = out/name
    folder.mkdir(exist_ok=True)
    with (folder/'build.log').open('w',encoding='utf-8') as log:
        objects = []
        ram = name == 'loopback-ram'
        loop = ram or name == 'loopback'
        inputs = [startup/'startup_S32K144.S', startup/'startup.c', startup/'system_S32K144.c',
                  *sources, *(suite if loop else [project/'src/main.c'])]
        elf = folder/(name+'.elf')
        for path in [elf, folder/(name+'.map'), *(folder/(p.stem+'.o') for p in inputs)]:
            if path.exists(): path.unlink()
        run(log,[gcc,'--version'])
        for src in inputs:
            obj = folder/(src.stem+'.o')
            options = (['-g3', '-I'+str(project/'include')] + ([] if ram else ['-DSTART_FROM_FLASH'])
                       if src.suffix=='.S' else common)
            run(log,[gcc,*cpu,*runtime,*options,'-DCPU_S32K144HFT0VLLT',
                     *(unit+['-DCAN_TARGET_TEST'] if loop else []),'-c',src,'-o',obj])
            objects.append(obj)
        linker = script.with_name('S32K144_64_ram.ld') if ram else script
        run(log,[gcc,*cpu,*runtime,'-T',linker,'-Wl,-Map,'+str(elf.with_suffix('.map')),
                 '-n','-o',elf,*objects])
        print(run(log,[gcc.with_name('arm-none-eabi-size.exe'),elf]).strip())
        symbols = run(log,[gcc.with_name('arm-none-eabi-nm.exe'),'-n',elf])
        for sym in ['Reset_Handler','main','Can_Write','Can_Init','Can_State','CanIf_Trace',
                    'Test_Result' if loop else 'Sched_Run']:
            if not any(line.endswith(' '+sym) for line in symbols.splitlines()):
                sys.exit('Missing ELF symbol '+sym)

def host():
    with (out/'host.log').open('w',encoding='utf-8') as log:
        for version in [0,1]:
            for det in [0,1]:
                exe = out/f'host_v{version}d{det}.exe'
                if exe.exists(): exe.unlink()
                run(log,['gcc',*common,*unit,'-DCAN_HOST_TEST',f'-DCAN_VERSION_INFO_API={version}',
                         f'-DCAN_DEV_ERROR_DETECT={det}',f'-DCAN_WAKEUP_FUNCTIONALITY_API={version}',
                         *(s for s in sources if s.name!='Board.c'),*suite,tests/'register_model.c','-o',exe])
                print(f'VERSION={version} DET={det}:',run(log,[exe]).strip().splitlines()[-2:])
                if not version:
                    symbols=run(log,['nm',exe])
                    if 'Can_CheckWakeup' in symbols or 'Can_GetVersionInfo' in symbols:
                        sys.exit('Disabled service still linked')

if __name__ == '__main__':
    p=argparse.ArgumentParser()
    p.add_argument('target',choices=['all','bmu','loopback','loopback-ram','host','peer'],default='all',nargs='?')
    target=p.parse_args().target
    for name in (('loopback-ram',) if target == 'loopback-ram' else ('bmu','loopback','host','peer')):
        if target not in ('all',name): continue
        if name=='host': host()
        elif name=='peer':
            from build_peer import build_peer
            build_peer(root,out,run)
        else: build_target(name)

