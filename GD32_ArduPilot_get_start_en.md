# GD32 ArduPilot Support (GD32H7)

This branch adds support for the GigaDevice GD32H7 series to ArduPilot 4.6.3.

| Item               | Value                                                                                                   |
| ------------------ | ------------------------------------------------------------------------------------------------------- |
| Main repository    | `https://github.com/jianpingwu1/ardupilot.git`                                                        |
| Development branch | `gd32-ardupilot-4.6.3`                                                                                |
| ChibiOS submodule  | `https://github.com/jianpingwu1/ChibiOS.git` (`modules/ChibiOS`, branch `gd32h7-ardupilot-4.6.3`) |
| Upstream baseline  | ArduPilot 4.6.3 (`https://github.com/ArduPilot/ardupilot.git`)                                        |

This is a self-maintained branch and is not being submitted upstream for now.

## 1. Getting Started

### 1.1 Environment

Ubuntu 20.04 / 22.04 (64-bit) is recommended. Access to github.com and firmware.ardupilot.org is required.

```bash
sudo apt update
sudo apt install -y git python3 python3-pip
```

### 1.2 Clone the Code and Switch Branch

```bash
git clone --recurse-submodules -b gd32-ardupilot-4.6.3 https://github.com/jianpingwu1/ardupilot.git
cd ardupilot
```

Or step by step:

```bash
git clone https://github.com/jianpingwu1/ardupilot.git
cd ardupilot
git checkout gd32-ardupilot-4.6.3
git submodule update --init --recursive
```

Check:

```bash
git branch --show-current                # gd32-ardupilot-4.6.3
git submodule status modules/ChibiOS     # no + or - before the commit hash
```

- `-`: the submodule is not initialized; run `git submodule update --init --recursive` again.
- `+`: the checked-out commit differs from the one pinned by the main repository; run `git submodule update --init modules/ChibiOS`.

### 1.3 Install Dependencies and the Cross Compiler

Run from the repository root:

```bash
Tools/environment_install/install-prereqs-ubuntu.sh -y
. ~/.profile
```

This is the official ArduPilot install script and is not modified in this branch. The script:

- installs build tools and Python packages (`empy==3.3.4`, `pymavlink`, `intelhex`, etc.);
- downloads `gcc-arm-none-eabi-10-2020-q4-major` from firmware.ardupilot.org into `/opt` (waf requires g++ 10.2.1 or later);
- adds the cross compiler path to `~/.profile` and adds the current user to the `dialout` group (serial port access); log in again for the group change to take effect.

Check:

```bash
arm-none-eabi-gcc --version
python3 -c "import em; print(em.__version__)"
```

### 1.4 Build the Bootloader

Build the bootloader before the firmware. If the firmware build finds `Tools/bootloaders/<board>_bl.bin`, it also produces a combined image that includes the bootloader.

```bash
BOARD=GD32H757_HAIXIN-bdshot

./waf configure --board $BOARD --bootloader
./waf clean
./waf bootloader

cp build/$BOARD/bin/AP_Bootloader.bin    Tools/bootloaders/${BOARD}_bl.bin
cp build/$BOARD/bootloader/AP_Bootloader Tools/bootloaders/${BOARD}_bl.elf
python3 Tools/scripts/bin2hex.py --offset 0x08000000 \
    Tools/bootloaders/${BOARD}_bl.bin Tools/bootloaders/${BOARD}_bl.hex
```

Alternatively, use the script to do it in one step (the argument is a board-name wildcard; the script uses `--no-submodule-update --Werror`):

```bash
python3 Tools/scripts/build_bootloaders.py 'GD32H757_HAIXIN-bdshot'
```

Rebuild the bootloader after changing `hwdef-bl.dat`, or the storage-related definitions in `hwdef.dat` (`STORAGE_FLASH_PAGE`, `AP_FLASH_STORAGE_PAGE_MULT`).

### 1.5 Build Copter

```bash
./waf configure --board GD32H757_HAIXIN-bdshot
./waf copter
```

- You must run `configure` again, without `--bootloader`. The bootloader and the firmware share the `build/<board>/` directory.
- Run `configure` again after switching boards or changing `hwdef.dat`; after code-only changes, `./waf copter` is enough.
- Common options: `--no-submodule-update` (do not update submodules), `--debug` (debug symbols), `-j N` (parallel jobs).

### 1.6 Outputs and Flashing

Outputs are in `build/<board>/bin/`:

| File                       | Description                                                                                                                         |
| -------------------------- | ----------------------------------------------------------------------------------------------------------------------------------- |
| `arducopter`             | ELF with debug symbols                                                                                                              |
| `arducopter.bin`         | Application firmware only                                                                                                           |
| `arducopter.apj`         | Firmware package for upgrading through the bootloader, uploaded with a ground station or `Tools/scripts/uploader.py`              |
| `arducopter_with_bl.hex` | Combined bootloader and application image, flashed with a debugger; generated only when `Tools/bootloaders/<board>_bl.bin` exists |

- First flash (no bootloader on the board): flash `arducopter_with_bl.hex` with an SWD debugger.
- Routine upgrades: in the ground station, choose custom firmware and select `arducopter.apj`.
- If the build prints `Not embedding bootloader`, the bootloader for this board is missing; build it as described in 1.4.

## 2. Code Layout

| Location                                                    | Contents                                                                   |
| ----------------------------------------------------------- | -------------------------------------------------------------------------- |
| `libraries/AP_HAL_ChibiOS/hwdef/<board>/`                 | Board definitions: `hwdef.dat` (firmware), `hwdef-bl.dat` (bootloader) |
| `libraries/AP_HAL_ChibiOS/hwdef/scripts/GD32H73x_75x.py`  | GD32H7 MCU table and pin alternate-function (AF) table                     |
| `libraries/AP_HAL_ChibiOS/hwdef/scripts/chibios_hwdef.py` | hwdef generator, with GD32 branches (CAN, PWM, DMA, PAL macros, etc.)      |
| `libraries/AP_HAL_ChibiOS/hwdef/scripts/dma_resolver.py`  | Static DMA stream allocation                                               |
| `libraries/AP_HAL_ChibiOS/hwdef/common/`                  | Common linker script (`common_gd32h7.ld`), startup and board code        |
| `modules/ChibiOS/os/hal/ports/GD32/`                      | ChibiOS GD32 HAL port (`GD32H73x_75x`, `LLD/*`)                        |
| `Tools/AP_Bootloader/`                                    | Bootloader                                                                 |

Note the pin naming in `hwdef.dat`: GD32 peripheral numbers start at 0 (`USART0`, `I2C0`, `CAN0`, `TIMER0`, etc.), and timer channels are written as `TIMERn_CHy` (`CH0..CH3`).

## 3. Troubleshooting

| Symptom                                             | Fix                                                                  |
| --------------------------------------------------- | -------------------------------------------------------------------- |
| Submodule directory is empty                        | `git submodule update --init --recursive`                          |
| Submodule URL still points to `ArduPilot/ChibiOS` | `git submodule sync --recursive`, then `update` again            |
| `ModuleNotFoundError: No module named 'em'`       | `python3 -m pip install empy==3.3.4`                               |
| `arm-none-eabi-gcc: command not found`            | The cross compiler is not installed, or `. ~/.profile` was not run |
| `hwdef.dat` changed but the build output did not  | `./waf configure --board <board>` was not run again                |

For general upstream ArduPilot build instructions, see [BUILD.md](BUILD.md).
