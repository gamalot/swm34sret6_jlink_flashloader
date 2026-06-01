# SWM34SRET6 J-Link Open Flashloader

J-Link flash loader for Synwit SWM34SRET6 internal flash.

## Build

Prerequisites:

- CMake 3.20 or newer
- Ninja build tool
- GNU Arm Embedded Toolchain (`arm-none-eabi-gcc`)

Check tool versions:

```bash
cmake --version
ninja --version
arm-none-eabi-gcc --version
```

```bash
cmake -S . -B build
cmake --build build -j
```

Output files:

- `build/SWM34SRET6_JLinkFlashLoader.elf`

## Flash geometry used by this loader

- Flash base: `0x00000000`
- Flash size: `512 KB`
- Sector size: `4 KB`
- Programming granularity: `16 bytes` (ROM IAP requirement)

## How to use with J-Link

1. Put `JLinkDevices.xml` and `SWM34SRET6_JLinkFlashLoader.elf` in the same folder under the SEGGER `JLinkDevices` directory.
2. Restart J-Link software so the custom device entry `SWM34SRET6` is reloaded.
3. Select device `SWM34SRET6` in J-Link Commander or your IDE.
4. Program your application image (`.hex` or `.bin`) as usual.

## J-Link Commander screenshot
![J-Link Commander Screenshot](jlink-commander-screenshot.png)
