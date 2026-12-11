# GD32 ArduPilot 支持（GD32H7）

本分支在 ArduPilot 4.6.3 上增加了兆易创新 GD32H7 系列支持。

| 项             | 值                                                                                                     |
| -------------- | ------------------------------------------------------------------------------------------------------ |
| 主仓库         | `https://github.com/jianpingwu1/ardupilot.git`                                                       |
| 开发分支       | `gd32-ardupilot-4.6.3`                                                                               |
| ChibiOS 子模块 | `https://github.com/jianpingwu1/ChibiOS.git`（`modules/ChibiOS`，分支 `gd32h7-ardupilot-4.6.3`） |
| 上游基线       | ArduPilot 4.6.3（`https://github.com/ArduPilot/ardupilot.git`）                                      |

本分支为自维护分支，暂不向上游提交。

## 1. 快速开始

### 1.1 环境

推荐 Ubuntu 20.04 / 22.04（64 位），需要能访问 github.com 和 firmware.ardupilot.org。

```bash
sudo apt update
sudo apt install -y git python3 python3-pip
```

### 1.2 拉取代码并切换分支

```bash
git clone --recurse-submodules -b gd32-ardupilot-4.6.3 https://github.com/jianpingwu1/ardupilot.git
cd ardupilot
```

或分步：

```bash
git clone https://github.com/jianpingwu1/ardupilot.git
cd ardupilot
git checkout gd32-ardupilot-4.6.3
git submodule update --init --recursive
```

检查：

```bash
git branch --show-current                # gd32-ardupilot-4.6.3
git submodule status modules/ChibiOS     # 提交号前不应有 + 或 -
```

- `-`：子模块没有初始化，重新执行 `git submodule update --init --recursive`；
- `+`：检出的提交与主仓固定的不一致，执行 `git submodule update --init modules/ChibiOS`。

### 1.3 安装依赖和交叉编译器

在仓库根目录执行：

```bash
Tools/environment_install/install-prereqs-ubuntu.sh -y
. ~/.profile
```

这是 ArduPilot 官方的安装脚本，本分支没有修。脚本会：

- 安装构建工具和 Python 包（`empy==3.3.4`、`pymavlink`、`intelhex` 等）；
- 从 firmware.ardupilot.org 下载 `gcc-arm-none-eabi-10-2020-q4-major` 到 `/opt`（waf 要求 g++ 不低于 10.2.1）；
- 把交叉编译器路径写入 `~/.profile`，并把当前用户加入 `dialout` 组（访问串口），加入后需要重新登录才生效。

检查：

```bash
arm-none-eabi-gcc --version
python3 -c "import em; print(em.__version__)"
```

### 1.4 编译 bootloader

bootloader 先于固件编译；固件构建时如果在 `Tools/bootloaders/<板名>_bl.bin` 找到它，会自动生成带 bootloader 的完整镜像。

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

也可以用脚本一次完成（参数是板名通配符，使用 `--no-submodule-update --Werror`）：

```bash
python3 Tools/scripts/build_bootloaders.py 'GD32H757_HAIXIN-bdshot'
```

修改了 `hwdef-bl.dat`，或 `hwdef.dat` 里与存储相关的定义（`STORAGE_FLASH_PAGE`、`AP_FLASH_STORAGE_PAGE_MULT`）后，要重新编译 bootloader。

### 1.5 编译 Copter

```bash
./waf configure --board GD32H757_HAIXIN-bdshot
./waf copter
```

- 必须重新 `configure`，且不能带 `--bootloader`。bootloader 和固件共用 `build/<板名>/` 目录。
- 切换板型或修改 `hwdef.dat` 后要重新 `configure`；只改代码时直接 `./waf copter`。
- 常用选项：`--no-submodule-update`（不更新子模块）、`--debug`（调试符号）、`-j N`（并行）。

### 1.6 产物与烧录

产物在 `build/<板名>/bin/`：

| 文件                       | 说明                                                                                               |
| -------------------------- | -------------------------------------------------------------------------------------------------- |
| `arducopter`             | ELF，含调试符号                                                                                    |
| `arducopter.bin`         | 仅应用固件                                                                                         |
| `arducopter.apj`         | 通过 bootloader 升级的固件包，用地面站或 `Tools/scripts/uploader.py` 上传                        |
| `arducopter_with_bl.hex` | bootloader 与应用合并的完整镜像，用调试器烧录；仅当 `Tools/bootloaders/<板名>_bl.bin` 存在时生成 |

- 首次烧录（板上没有 bootloader）：用 SWD 调试器烧录 `arducopter_with_bl.hex`。
- 日常升级：地面站里选自定义固件，选 `arducopter.apj`。
- 终端出现 `Not embedding bootloader` 表示缺少对应的 bootloader，先按 1.4 编译。

## 2. 代码结构

| 位置                                                        | 内容                                                            |
| ----------------------------------------------------------- | --------------------------------------------------------------- |
| `libraries/AP_HAL_ChibiOS/hwdef/<板名>/`                  | 板级定义：`hwdef.dat`（固件）、`hwdef-bl.dat`（bootloader） |
| `libraries/AP_HAL_ChibiOS/hwdef/scripts/GD32H73x_75x.py`  | GD32H7 MCU 表和引脚复用（AF）表                                 |
| `libraries/AP_HAL_ChibiOS/hwdef/scripts/chibios_hwdef.py` | hwdef 生成器，含 GD32 分支（CAN、PWM、DMA、PAL 宏等）           |
| `libraries/AP_HAL_ChibiOS/hwdef/scripts/dma_resolver.py`  | DMA 流的静态分配                                                |
| `libraries/AP_HAL_ChibiOS/hwdef/common/`                  | 公共链接脚本（`common_gd32h7.ld`）、启动与板级代码            |
| `modules/ChibiOS/os/hal/ports/GD32/`                      | ChibiOS 的 GD32 HAL 移植（`GD32H73x_75x`、`LLD/*`）         |
| `Tools/AP_Bootloader/`                                    | bootloader                                                      |

注意`hwdef.dat` 的引脚写法：GD32 的外设编号从 0 开始（`USART0`、`I2C0`、`CAN0`、`TIMER0` 等），定时器通道用 `TIMERn_CHy`（`CH0..CH3`）。

## 4. 常见问题

| 现象                                          | 处理                                                 |
| --------------------------------------------- | ---------------------------------------------------- |
| 子模块目录为空                                | `git submodule update --init --recursive`          |
| 子模块 URL 仍是 `ArduPilot/ChibiOS`         | `git submodule sync --recursive` 后重新 `update` |
| `ModuleNotFoundError: No module named 'em'` | `python3 -m pip install empy==3.3.4`               |
| `arm-none-eabi-gcc: command not found`      | 没有交叉编译器，或没有执行 `. ~/.profile`          |
| 改了 `hwdef.dat` 但构建没变化               | 没有重新 `./waf configure --board <板名>`          |

上游 ArduPilot 通用的构建说明见 [BUILD.md](BUILD.md)。
