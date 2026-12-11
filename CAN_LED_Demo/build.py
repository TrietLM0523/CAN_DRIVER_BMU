"""Build the two CAN LED firmwares using the projects' startup files and libraries."""
import argparse
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

demo = Path(__file__).resolve().parent
root = demo.parent


def build(name, gcc, flags, sources, linker_script, link_flags):
    folder = demo / 'build' / name
    folder.mkdir(parents=True, exist_ok=True)
    elf = folder / (name + '.elf')
    elf.unlink(missing_ok=True)
    with (folder / 'build.log').open('w', encoding='utf-8') as log:
        def run(args):
            args = list(map(str, args))
            log.write('> ' + subprocess.list2cmdline(args) + '\n')
            log.flush()
            subprocess.run(args, check=True, stdout=log, stderr=subprocess.STDOUT)

        with TemporaryDirectory(dir=folder) as tmp:
            objects = []
            for src in sources:
                obj = Path(tmp) / (src.stem + '.o')
                run([gcc, *flags, '-c', src, '-o', obj])
                objects.append(obj)
            result = Path(tmp) / elf.name
            run([gcc, *flags, '-T', linker_script, *objects, *link_flags, '-o', result])
            run([gcc.with_name('arm-none-eabi-size.exe'), result])
            result.replace(elf)
    print(elf, flush=True)


def s32(loopback=False, temperature=False):
    s32ds = Path(os.environ.get('S32DS_HOME', root.parent / 'S32_VER3.4'))
    toolchain = s32ds / 'S32DS/build_tools/gcc_v6.3/gcc-6.3-arm32-eabi'
    project = root / 'S32_Projects/S32K144_Button_RGB'
    driver = root / 'BMU_CAN_44'
    settings = project / 'Project_Settings'
    startup = settings / 'Startup_Code'
    sources = [startup / s for s in ('startup_S32K144.S', 'startup.c', 'system_S32K144.c')]
    sources += [driver / 'src' / s for s in ('Board.c', 'Can.c', 'Can_Cfg.c', 'Can_FlexCan.c', 'Det.c')]
    sources.append(demo / 's32k144' / ('temperature.c' if temperature else 'main.c'))
    flags = ['-mcpu=cortex-m4', '-mthumb', '-mfloat-abi=hard', '-mfpu=fpv4-sp-d16',
             '-g3', '-std=gnu99', '-Wall', '-Wextra', '-Werror', '-DCPU_S32K144HFT0VLLT',
             '--sysroot=' + str(toolchain / 'arm-none-eabi/newlib'),
             '-I' + str(project / 'include'), '-I' + str(driver / 'include')]
    link_flags = ['-specs=nosys.specs', '-n']
    if temperature:
        sources.append(driver / 'src/Can_Ext.c')
        sources.append(driver / 'src/CanIf_Stub.c')
        sources.append(demo / 's32k144/protection.c')
        sources.append(demo / 's32k144/console.c')
        link_flags.append('-lm')
        flags.append('-I' + str(root / 'STM32_Projects/STM32_LED_CAN/Core/Inc'))
        flags.append('-DCANIF_APPLICATION_CALLBACKS')
    if loopback:
        sources.append(demo / 'tests/s32_loopback.c')
        link_flags += ['-Wl,--wrap=Can_Init', '-Wl,--wrap=Can_MainFunction_Read']
    else:
        flags.append('-DSTART_FROM_FLASH')
    memory = 'ram' if loopback else 'flash'
    script = settings / 'Linker_Files' / f'S32K144_64_{memory}.ld'
    target = 's32-loopback' if loopback else ('s32-temperature' if temperature else 's32k144')
    build(target, toolchain / 'bin/arm-none-eabi-gcc.exe',
          flags, sources, script, link_flags)


def stm32():
    gcc = os.environ.get('STM32_GCC')
    if not gcc:
        matches = sorted(Path('C:/ST').glob('STM32CubeIDE*/STM32CubeIDE/plugins/'
                                            '*gnu-tools-for-stm32*/tools/bin/arm-none-eabi-gcc.exe'))
        if not matches:
            raise SystemExit('Set STM32_GCC to the STM32CubeIDE arm-none-eabi-gcc.exe')
        gcc = matches[-1]
    project = root / 'STM32_Projects/STM32_LED_CAN'
    core = project / 'Core'
    hal = project / 'Drivers/STM32F1xx_HAL_Driver'
    cmsis = project / 'Drivers/CMSIS'
    sources = [demo / 'stm32f103/main.c', core / 'Startup/startup_stm32f103c8tx.s',
               core / 'Src/system_stm32f1xx.c', core / 'Src/stm32f1xx_hal_msp.c',
               core / 'Src/syscalls.c']
    sources += [hal / 'Src' / (name + '.c') for name in (
        'stm32f1xx_hal', 'stm32f1xx_hal_can', 'stm32f1xx_hal_rcc', 'stm32f1xx_hal_gpio',
        'stm32f1xx_hal_cortex')]
    flags = ['-mcpu=cortex-m3', '-mthumb', '-mfloat-abi=soft', '-DSTM32F103xB',
             '-DUSE_HAL_DRIVER', '-std=gnu11', '-g3', '-Og', '-Wall', '-Wextra',
             '-ffunction-sections', '-fdata-sections']
    flags += ['-I' + str(p) for p in (core / 'Inc', hal / 'Inc', hal / 'Inc/Legacy',
                                       cmsis / 'Include', cmsis / 'Device/ST/STM32F1xx/Include')]
    build('stm32f103', Path(gcc), flags, sources, project / 'STM32F103C8TX_FLASH.ld',
          ['--specs=nano.specs', '--specs=nosys.specs', '-Wl,--gc-sections'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('target', nargs='?', default='all',
                        choices=['all', 's32k144', 'stm32f103', 's32-loopback', 's32-temperature'])
    target = parser.parse_args().target
    if target in ('all', 's32k144', 's32-loopback', 's32-temperature'):
        s32(target == 's32-loopback', target == 's32-temperature')
    if target in ('all', 'stm32f103'):
        stm32()
