"""Rebuild the STM32CubeIDE sources listed by the existing STM32F103 project."""
def build_peer(root, out, run):
    import os
    from pathlib import Path
    gcc = os.environ.get('STM32_GCC')
    if not gcc:
        installed = sorted(Path('C:/ST').glob('STM32CubeIDE*/STM32CubeIDE/plugins/*gnu-tools-for-stm32*/tools/bin/arm-none-eabi-gcc.exe'))
        if not installed:
            raise SystemExit('Set STM32_GCC to the CubeIDE arm-none-eabi-gcc.exe')
        gcc = installed[-1]
    gcc = Path(gcc)
    project = root/'STM32_Projects/STM32_LED_CAN'
    folder = out/'peer'
    folder.mkdir(exist_ok=True)
    elf = folder/'stm32-peer.elf'
    inputs = []
    for line in (project/'Debug/objects.list').read_text().splitlines():
        obj = project/line.strip('"')
        source = obj.with_suffix('.s' if obj.parent.name=='Startup' else '.c')
        inputs.append(source)
    flags = ['-mcpu=cortex-m3','-mthumb','-mfloat-abi=soft','-DSTM32F103xB','-DUSE_HAL_DRIVER',
             '-std=gnu11','-g3','-Os','-ffunction-sections','-fdata-sections']
    for inc in ['Core/Inc','Drivers/STM32F1xx_HAL_Driver/Inc','Drivers/STM32F1xx_HAL_Driver/Inc/Legacy',
                'Drivers/CMSIS/Include','Drivers/CMSIS/Device/ST/STM32F1xx/Include']:
        flags.append('-I'+str(project/inc))
    objects = [folder/(s.stem+'.o') for s in inputs]
    for path in [elf,*objects]:
        if path.exists(): path.unlink()
    with (folder/'build.log').open('w',encoding='utf-8') as log:
        for src,obj in zip(inputs,objects):
            run(log,[gcc,*flags,'-c',src,'-o',obj])
        run(log,[gcc,*flags[:3],'-T',project/'STM32F103C8TX_FLASH.ld','-Wl,--gc-sections',
                 '--specs=nano.specs','--specs=nosys.specs',*objects,'-o',elf])
        print(run(log,[gcc.with_name('arm-none-eabi-size.exe'),elf]).strip())
