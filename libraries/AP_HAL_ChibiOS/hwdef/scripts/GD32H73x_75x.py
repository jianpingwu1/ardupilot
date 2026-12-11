#!/usr/bin/env python3

# flake8: noqa
'''
MCU description table for the GD32H73X_75X family. Module name must
match the chip-family macro required by
modules/ChibiOS/os/common/ext/GD/GD32H73x_75x/gd32h73x_75x.h and
modules/ChibiOS/os/hal/ports/GD32/GD32H73x_75x/gd32_registry.h.

Targets the GD32H759xM ("xM" 2MB flash) variant used by the
GD32H759I_EVAL board.

KNOWN LIMITATIONS (see repo memory for details; this is a
configure-only bring-up, not yet verified as a working build):
 - AltFunction_map below covers USART/UART/SPI/I2C/CAN/TIMER pins,
   transcribed verbatim from the official "GD32H759XX Datasheet
   (Revision 2.0)" pin-AF table (via Zephyr's hal_gigadevice
   pinconfigs/gd32h759xx.yml). TIMER entries keep GD32's own native
   naming (TIMERn 0-based, CH0..CH3 0-based, MCHy/ETI/BRKINz) rather
   than being translated to ArduPilot's TIMn/CH1..CH4 - hwdef.dat for
   this board must therefore also write pins as TIMERn_CHy (see
   chibios_hwdef.py's is_gd32 branches in valid_type()/parse_timer()/
   write_PWM_config(), which understand this form directly). The GD32
   TIMER LLD (LLD/TIMERv1) is now wired into platform.mk, so
   HAL_USE_PWM is left to write_PWM_config() rather than being forced
   FALSE here.
   QUADSPI/OCTOSPI/ETH/MCO pins are also omitted, since no LLD for them
   for them is wired into platform.mk yet. Any pin function outside this
   set raises "Unknown pin function" in chibios_hwdef.py
   until it's added.
 - chibios_hwdef.py's write_UART_config() hardcodes a fixed
   SERIAL_USE_* macro prefix, so the GD32 SERIAL LLD (which checks
   GD32_SERIAL_USE_*) won't see the console UART enabled from
   SERIAL_ORDER alone. hwdef.dat works around this with an explicit
   'define GD32_SERIAL_USE_USART0 TRUE' line.
 - chibios_hwdef.py's generic_pin register helpers always emit
   VAL_GPIOx_MODER/OTYPER/OSPEEDR/PUPDR/AFRL/AFRH macros into board.h.
   The GD32 GPIOv1 LLD (hal_pal_lld.h/.c) instead expects flat REG32
   macros (GPIO_CTL/GPIO_OMODE/GPIO_OSPD/GPIO_PUD/GPIO_OCTL/
   GPIO_AFSEL0/1), so board.h won't match the driver until
   chibios_hwdef.py grows a GD32-specific vtypes/generic_pin branch.
'''

# additional build information for ChibiOS
build = {
    "CHIBIOS_STARTUP_MK"  : "os/common/startup/ARMCMx/compilers/GCC/mk/startup_gd32h73x_75x.mk",
    "CHIBIOS_PLATFORM_MK" : "os/hal/ports/GD32/GD32H73x_75x/platform.mk"
    }

# MCU parameters
mcu = {
    # 96-bit unique ID base address; no CMSIS UID_BASE macro exists for
    # this MCU, so it must be given explicitly. Confirmed from the
    # GD32H7xx reference manual: UNIQUE_ID[31:0] at 0x1FF0F7E8.
    'UDID_START' : 0x1FF0F7E8,

    # ram map, as list of (address, size-kb, flags)
    # memory layout taken from the ChibiOS linker script
    # os/common/startup/ARMCMx/compilers/GCC/ld/GD32H759xM.ld
    #
    # flags: 1=DMA_OK, 2=FAST, 4=AXI_BUS, 8=ETH_SAFE
    # Mirrors STM32H743xx.py's pattern (clean functional isolation):
    #  - AXI_BUS (4): main AXI-SRAM for SDMMC IDMA / FS op (filesystem_op)
    #  - DMA_OK  (1): dedicated 64K block for I2C/SPI/USART DMA buffers,
    #    isolated from the main pool to prevent heap fragmentation
    #    from small-block DMA allocations starving SDMMC's large 4-32K
    #    bouncebuffer requests.
    #  - SRAM0+1 nocache merged (32K), reserved for ENET DMA buffer
    #    (via mem_is_dma_safe FS path / malloc_eth_safe on future ENET enable).
    # On GD32H7 (unlike STM32H743), SDMMC and other DMA masters can all
    # physically address AXI-SRAM, so this partitioning is a software
    # fragmentation-isolation choice, not a hardware-addressability constraint.
    'RAM_MAP' : [
        (0x24000000,           768, 4), # AXI-SRAM main, AXI_BUS only (SDIO)
        (0x240C0000,            64, 1), # DMA reserve, 64K, DMA_OK (I2C/SPI/USART)
        (0x20000000,           128, 2), # DTCM-RAM, tightly coupled, fast, no DMA
        (0x00000400,            63, 2), # ITCM-RAM (first 1k removed, keep address 0 unused)
        (0x30000000,            32, 8), # SRAM0+SRAM1, ETH_SAFE (ENET, nocache via merged MPU region 6)
    ],

    # heap map used when hot code is relocated into ITCM and AXI SRAM.
    # ITCM, the top 448K of AXI-SRAM and the top 32K of DTCM are handed to
    # the linker as instram/flashram/dataram, so they must not also be
    # handed to the heap. 320 + 64 + 448 = 832K, the full AXI-SRAM.
    # dataram is only for bulk tables that would otherwise thrash the 16K
    # D-Cache (the Copter LogStructure table). DTCM carries a wait state and
    # bypasses the cache, so hot small data stays in AXI-SRAM instead.
    # The sum is 512K, above the HAL_MEM_CLASS_500 threshold.
    'RAM_MAP_RAMCODE' : [
        (0x24000000,           320, 4), # AXI-SRAM main, AXI_BUS only (SDIO)
        (0x24050000,            64, 1), # DMA reserve, 64K, DMA_OK (I2C/SPI/USART)
        (0x20000000,            96, 2), # DTCM-RAM lower part, top 32K is dataram
        (0x30000000,            32, 8), # SRAM0+SRAM1, ETH_SAFE (ENET, nocache via merged MPU region 6)
    ],

    # Put DTCM first for the bootloader. DTCM is tightly coupled and is never
    # held in the D-cache, so the RAM_RESERVE_START app/bootloader comms area
    # at the start of ram0 survives the software reset that re-enters the
    # bootloader. AXI-SRAM would lose it in dirty cache lines.
    #
    # This costs nothing in DMA reach: the bootloader only runs the
    # interrupt-driven SERIAL LLD and the FIFO-copy USB LLD, neither of which
    # touches RAM from a DMA master.
    'RAM_MAP_BOOTLOADER' : [
        (0x20000000,           128, 2), # DTCM-RAM, never cached, no DMA
        (0x24000000,           768, 4), # AXI-SRAM main
        (0x240C0000,            64, 1), # DMA reserve, 64K, DMA_OK
        (0x00000400,            63, 2), # ITCM-RAM (first 1k removed)
        (0x30000000,            32, 8), # SRAM0+SRAM1, ETH_SAFE
    ],
    # GD32H7 internal flash refills a 32 byte cache line in about 317 core
    # cycles, roughly 30x slower than STM32H7. Hot code is relocated into
    # ITCM and AXI SRAM at boot, as the external flash STM32H7 boards do.
    'INSTRUCTION_RAM' : (0x00000400,  63), # ITCM, first 1k left unused
    'FLASH_RAM'       : (0x24060000, 448), # AXI-SRAM top 448K for .ramfunc
    'DATA_RAM'        : (0x20018000,  32), # DTCM top 32K for .ramdata
    'LINKER_CONFIG'   : 'common_gd32h7.ld',

    # GD32_SYSCLK = 600MHz (see repo memory: GD32H7 clock-tree work)
    'EXPECTED_CLOCK' : 600000000,

    # Cortex-M7 core with hardware double-precision FPU
    'CORTEX'    : 'cortex-m7',
    'CPU_FLAGS' : '-mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard',

    'DEFINES' : {
        'HAL_HAVE_HARDWARE_DOUBLE' : '1',
        'GD32MCU' : '1',
        'GD32H7' : '1',
        'GD32H73X_75X' : '1',
        'HAL_WITH_MCU_MONITORING' : '1',
    }
}

# GPIOI does not exist on GD32H73x/75x (confirmed in
# modules/ChibiOS/os/hal/ports/GD32/GD32H73x_75x/gd32_registry.h)
pincount = {
    'A': 16,
    'B': 16,
    'C': 16,
    'D': 16,
    'E': 16,
    'F': 16,
    'G': 16,
    'H': 16,
    'J': 16,
    'K': 16
}

# no DMA map as we will dynamically allocate DMA channels using the DMAMUX
DMA_Map = None

AltFunction_map = {
    # format: "PIN:FUNCTION" : AFNUM
    # All entries transcribed verbatim from gd32h759xx.yml (GD32H759XX
    # Datasheet Rev 2.0, 176-pin "I" package).
    "PA0:SDIO1_CMD"           : 9,
    "PA0:SPI5_NSS"            : 5,
    "PA0:TIMER14_BRKIN0"      : 4,
    "PA0:TIMER1_CH0"          : 1,
    "PA0:TIMER1_ETI"          : 1,
    "PA0:TIMER4_CH0"          : 2,
    "PA0:TIMER7_ETI"          : 3,
    "PA0:UART3_TX"            : 8,
    "PA0:USART1_CTS"          : 7,
    "PA1:TIMER14_MCH0"        : 4,
    "PA1:TIMER1_CH1"          : 1,
    "PA1:TIMER4_CH1"          : 2,
    "PA1:UART3_RX"            : 8,
    "PA1:USART1_DE"           : 7,
    "PA1:USART1_RTS"          : 7,
    "PA2:TIMER14_CH0"         : 4,
    "PA2:TIMER1_CH2"          : 1,
    "PA2:TIMER4_CH2"          : 2,
    "PA2:USART1_TX"           : 7,
    "PA3:TIMER14_CH1"         : 4,
    "PA3:TIMER1_CH3"          : 1,
    "PA3:TIMER4_CH3"          : 2,
    "PA3:USART1_RX"           : 7,
    "PA4:SPI0_NSS"            : 5,
    "PA4:SPI2_NSS"            : 6,
    "PA4:SPI5_NSS"            : 8,
    "PA4:TIMER4_ETI"          : 2,
    "PA4:USART1_CK"           : 7,
    "PA5:SPI0_SCK"            : 5,
    "PA5:SPI5_SCK"            : 8,
    "PA5:TIMER1_CH0"          : 1,
    "PA5:TIMER1_ETI"          : 1,
    "PA5:TIMER7_MCH0"         : 3,
    "PA6:SPI0_MISO"           : 5,
    "PA6:SPI5_MISO"           : 8,
    "PA6:TIMER0_BRKIN0"       : 1,
    "PA6:TIMER2_CH0"          : 2,
    "PA6:TIMER7_BRKIN0"       : 3,
    "PA7:SPI0_MOSI"           : 5,
    "PA7:SPI5_MOSI"           : 8,
    "PA7:TIMER0_MCH0"         : 1,
    "PA7:TIMER2_CH1"          : 2,
    "PA7:TIMER7_MCH0"         : 3,
    "PA8:I2C2_SCL"            : 4,
    "PA8:TIMER0_CH0"          : 1,
    "PA8:TIMER7_BRKIN2"       : 3,
    "PA8:UART6_RX"            : 11,
    "PA8:USART0_CK"           : 7,
    "PA9:I2C2_SMBA"           : 4,
    "PA9:SPI1_SCK"            : 5,
    "PA9:TIMER0_CH1"          : 1,
    "PA9:USART0_TX"           : 7,
    "PA10:TIMER0_CH2"         : 1,
    "PA10:USART0_RX"          : 7,
    "PA13:CAN0_RX"            : 9,
    "PA13:JTMS-SWDIO"         : 0,
    "PA13:SPI1_NSS"           : 5,
    "PA13:TIMER0_BRKIN1"      : 1,
    "PA13:TIMER7_BRKIN1"      : 3,
    "PA13:UART3_RX"           : 6,
    "PA13:USART0_CTS"         : 7,
    "PA14:CAN0_TX"            : 9,
    "PA14:JTCK-SWCLK"         : 0,
    "PA14:SPI1_SCK"           : 5,
    "PA14:TIMER0_BRKIN2"      : 12,
    "PA14:UART3_TX"           : 6,
    "PA14:USART0_DE"          : 7,
    "PA14:USART0_RTS"         : 7,
    "PA15:SPI0_NSS"           : 5,
    "PA15:SPI2_NSS"           : 6,
    "PA15:SPI5_NSS"           : 7,
    "PA15:TIMER1_CH0"         : 1,
    "PA15:TIMER1_ETI"         : 1,
    "PA15:UART3_DE"           : 8,
    "PA15:UART3_RTS"          : 8,
    "PA15:UART6_TX"           : 11,
    "PB0:TIMER0_MCH1"         : 1,
    "PB0:TIMER2_CH2"          : 2,
    "PB0:TIMER7_MCH1"         : 3,
    "PB0:UART3_CTS"           : 8,
    "PB1:TIMER0_MCH2"         : 1,
    "PB1:TIMER2_CH3"          : 2,
    "PB1:TIMER7_MCH2"         : 3,
    "PB2:SPI2_MOSI"           : 7,
    "PB2:TIMER22_ETI"         : 13,
    "PB3:SDIO1_D2"            : 9,
    "PB3:SPI0_SCK"            : 5,
    "PB3:SPI2_SCK"            : 6,
    "PB3:SPI5_SCK"            : 8,
    "PB3:TIMER1_CH1"          : 1,
    "PB3:TIMER23_ETI"         : 14,
    "PB3:UART6_RX"            : 11,
    "PB4:SDIO1_D3"            : 9,
    "PB4:SPI0_MISO"           : 5,
    "PB4:SPI1_NSS"            : 7,
    "PB4:SPI2_MISO"           : 6,
    "PB4:SPI5_MISO"           : 8,
    "PB4:TIMER15_BRKIN0"      : 1,
    "PB4:TIMER2_CH0"          : 2,
    "PB4:UART6_TX"            : 11,
    "PB5:CAN1_RX"             : 9,
    "PB5:I2C0_SMBA"           : 4,
    "PB5:I2C3_SMBA"           : 6,
    "PB5:SPI0_MOSI"           : 5,
    "PB5:SPI2_MOSI"           : 7,
    "PB5:SPI5_MOSI"           : 8,
    "PB5:TIMER16_BRKIN0"      : 1,
    "PB5:TIMER2_CH1"          : 2,
    "PB5:UART4_RX"            : 14,
    "PB6:CAN1_TX"             : 9,
    "PB6:I2C0_SCL"            : 4,
    "PB6:I2C3_SCL"            : 6,
    "PB6:TIMER15_MCH0"        : 1,
    "PB6:TIMER3_CH0"          : 2,
    "PB6:UART4_TX"            : 14,
    "PB6:USART0_TX"           : 7,
    "PB7:I2C0_SDA"            : 4,
    "PB7:I2C3_SDA"            : 6,
    "PB7:TIMER16_MCH0"        : 1,
    "PB7:TIMER3_CH1"          : 2,
    "PB7:USART0_RX"           : 7,
    "PB8:CAN0_RX"             : 9,
    "PB8:I2C0_SCL"            : 4,
    "PB8:I2C3_SCL"            : 6,
    "PB8:SDIO0_CKIN"          : 7,
    "PB8:SDIO0_D4"            : 12,
    "PB8:SDIO1_D4"            : 10,
    "PB8:TIMER15_CH0"         : 1,
    "PB8:TIMER3_CH2"          : 2,
    "PB8:UART3_RX"            : 8,
    "PB9:CAN0_TX"             : 9,
    "PB9:I2C0_SDA"            : 4,
    "PB9:I2C3_SDA"            : 6,
    "PB9:I2C3_SMBA"           : 11,
    "PB9:SDIO0_CMDDIR"        : 7,
    "PB9:SDIO0_D5"            : 12,
    "PB9:SDIO1_D5"            : 10,
    "PB9:SPI1_NSS"            : 5,
    "PB9:TIMER16_CH0"         : 1,
    "PB9:TIMER3_CH3"          : 2,
    "PB9:UART3_TX"            : 8,
    "PB10:I2C1_SCL"           : 4,
    "PB10:SPI1_SCK"           : 5,
    "PB10:TIMER1_CH2"         : 1,
    "PB10:USART2_TX"          : 7,
    "PB11:I2C1_SDA"           : 4,
    "PB11:TIMER1_CH3"         : 1,
    "PB11:USART2_RX"          : 7,
    "PB12:CAN1_RX"            : 9,
    "PB12:I2C1_SMBA"          : 4,
    "PB12:SPI1_NSS"           : 5,
    "PB12:TIMER0_BRKIN0"      : 1,
    "PB12:UART4_RX"           : 14,
    "PB12:USART2_CK"          : 7,
    "PB13:CAN1_TX"            : 9,
    "PB13:SDIO0_D0"           : 12,
    "PB13:SPI1_SCK"           : 5,
    "PB13:TIMER0_MCH0"        : 1,
    "PB13:UART4_TX"           : 14,
    "PB13:USART2_CTS"         : 7,
    "PB14:SDIO1_D0"           : 9,
    "PB14:SPI1_MISO"          : 5,
    "PB14:TIMER0_MCH1"        : 1,
    "PB14:TIMER7_MCH1"        : 3,
    "PB14:UART3_DE"           : 8,
    "PB14:UART3_RTS"          : 8,
    "PB14:USART0_TX"          : 4,
    "PB14:USART2_DE"          : 7,
    "PB14:USART2_RTS"         : 7,
    "PB15:SDIO1_D1"           : 9,
    "PB15:SPI1_MOSI"          : 5,
    "PB15:TIMER0_MCH2"        : 1,
    "PB15:TIMER7_MCH2"        : 3,
    "PB15:UART3_CTS"          : 8,
    "PB15:USART0_RX"          : 4,
    "PC0:TIMER40_CH0"         : 7,
    "PC1:SDIO1_CK"            : 9,
    "PC1:SPI1_MOSI"           : 5,
    "PC1:TIMER40_MCH0"        : 7,
    "PC2:SPI1_MISO"           : 5,
    "PC3:SPI1_MOSI"           : 5,
    "PC4:SDIO1_CKIN"          : 10,
    "PC4:TIMER41_CH0"         : 7,
    "PC5:TIMER41_MCH0"        : 7,
    "PC6:SDIO0_DAT0DIR"       : 8,
    "PC6:SDIO0_D6"            : 12,
    "PC6:SDIO1_D6"            : 10,
    "PC6:TIMER0_BRKIN1"       : 1,
    "PC6:TIMER2_CH0"          : 2,
    "PC6:TIMER7_CH0"          : 3,
    "PC6:USART5_TX"           : 7,
    "PC7:SDIO0_DAT123DIR"     : 8,
    "PC7:SDIO0_D7"            : 12,
    "PC7:SDIO1_D7"            : 10,
    "PC7:TIMER0_CH3"          : 1,
    "PC7:TIMER2_CH1"          : 2,
    "PC7:TIMER7_CH1"          : 3,
    "PC7:USART5_RX"           : 7,
    "PC8:SDIO0_D0"            : 12,
    "PC8:TIMER2_CH2"          : 2,
    "PC8:TIMER7_CH2"          : 3,
    "PC8:UART4_DE"            : 8,
    "PC8:UART4_RTS"           : 8,
    "PC8:USART5_CK"           : 7,
    "PC9:I2C2_SDA"            : 4,
    "PC9:SDIO0_D1"            : 12,
    "PC9:TIMER0_MCH3"         : 1,
    "PC9:TIMER2_CH3"          : 2,
    "PC9:TIMER7_CH3"          : 3,
    "PC9:UART4_CTS"           : 8,
    "PC10:SDIO0_D2"           : 12,
    "PC10:SPI2_SCK"           : 6,
    "PC10:TIMER0_CH3"         : 1,
    "PC10:UART3_TX"           : 8,
    "PC10:USART2_TX"          : 7,
    "PC11:SDIO0_D3"           : 12,
    "PC11:SPI2_MISO"          : 6,
    "PC11:TIMER0_ETI"         : 1,
    "PC11:UART3_RX"           : 8,
    "PC11:USART2_RX"          : 7,
    "PC12:SDIO0_CK"           : 12,
    "PC12:SPI2_MOSI"          : 6,
    "PC12:SPI5_SCK"           : 5,
    "PC12:TIMER14_CH0"        : 2,
    "PC12:UART4_TX"           : 8,
    "PC12:USART2_CK"          : 7,
    "PD0:CAN0_RX"             : 9,
    "PD0:TIMER7_CH2"          : 2,
    "PD0:UART3_RX"            : 8,
    "PD1:CAN0_TX"             : 9,
    "PD1:UART3_TX"            : 8,
    "PD2:SDIO0_CMD"           : 12,
    "PD2:TIMER14_BRKIN0"      : 4,
    "PD2:TIMER2_ETI"          : 2,
    "PD2:UART4_RX"            : 8,
    "PD3:SPI1_SCK"            : 5,
    "PD3:USART1_CTS"          : 7,
    "PD4:TIMER7_MCH3"         : 3,
    "PD4:USART1_DE"           : 7,
    "PD4:USART1_RTS"          : 7,
    "PD5:TIMER7_CH3"          : 3,
    "PD5:USART1_TX"           : 7,
    "PD6:SDIO1_CK"            : 11,
    "PD6:SPI2_MOSI"           : 5,
    "PD6:USART1_RX"           : 7,
    "PD7:SDIO1_CMD"           : 11,
    "PD7:SPI0_MOSI"           : 5,
    "PD7:USART1_CK"           : 7,
    "PD8:USART2_TX"           : 7,
    "PD9:USART2_RX"           : 7,
    "PD10:USART2_CK"          : 7,
    "PD11:I2C3_SMBA"          : 4,
    "PD11:TIMER40_CH1"        : 0,
    "PD11:TIMER7_MCH3"        : 3,
    "PD11:USART2_CTS"         : 7,
    "PD12:CAN2_RX"            : 5,
    "PD12:I2C3_SCL"           : 4,
    "PD12:TIMER3_CH0"         : 2,
    "PD12:TIMER41_CH1"        : 0,
    "PD12:USART2_DE"          : 7,
    "PD12:USART2_RTS"         : 7,
    "PD13:CAN2_TX"            : 5,
    "PD13:I2C3_SDA"           : 4,
    "PD13:TIMER3_CH1"         : 2,
    "PD13:TIMER42_CH1"        : 0,
    "PD14:SPI3_IO2"           : 5,
    "PD14:TIMER3_CH2"         : 2,
    "PD14:TIMER43_CH1"        : 0,
    "PD14:UART7_CTS"          : 8,
    "PD15:SPI3_IO3"           : 5,
    "PD15:TIMER3_CH3"         : 2,
    "PD15:TIMER44_CH1"        : 0,
    "PD15:UART7_DE"           : 8,
    "PD15:UART7_RTS"          : 8,
    "PE0:TIMER3_ETI"          : 2,
    "PE0:UART7_RX"            : 8,
    "PE1:UART7_TX"            : 8,
    "PE2:SPI3_SCK"            : 5,
    "PE3:TIMER14_BRKIN0"      : 4,
    "PE4:SPI3_NSS"            : 5,
    "PE4:TIMER0_BRKIN1"       : 1,
    "PE4:TIMER14_MCH0"        : 4,
    "PE5:SPI3_MISO"           : 5,
    "PE5:TIMER14_CH0"         : 4,
    "PE6:SPI3_MOSI"           : 5,
    "PE6:TIMER0_BRKIN2"       : 1,
    "PE6:TIMER14_CH1"         : 4,
    "PE7:TIMER0_ETI"          : 1,
    "PE7:UART6_RX"            : 7,
    "PE8:TIMER0_MCH0"         : 1,
    "PE8:UART6_TX"            : 7,
    "PE9:SPI3_IO2"            : 5,
    "PE9:TIMER0_CH0"          : 1,
    "PE9:UART6_DE"            : 7,
    "PE9:UART6_RTS"           : 7,
    "PE10:SPI3_IO3"           : 5,
    "PE10:TIMER0_MCH1"        : 1,
    "PE10:UART6_CTS"          : 7,
    "PE11:SPI3_NSS"           : 5,
    "PE11:TIMER0_CH1"         : 1,
    "PE12:SPI3_SCK"           : 5,
    "PE12:TIMER0_MCH2"        : 1,
    "PE13:SPI3_MISO"          : 5,
    "PE13:TIMER0_CH2"        : 1,
    "PE14:SPI3_MOSI"          : 5,
    "PE14:TIMER0_CH3"         : 1,
    "PE15:TIMER0_BRKIN0"      : 1,
    "PF0:I2C1_SDA"            : 4,
    "PF0:TIMER22_CH0"         : 13,
    "PF1:I2C1_SCL"            : 4,
    "PF1:TIMER22_CH1"         : 13,
    "PF2:I2C1_SMBA"           : 4,
    "PF2:TIMER22_CH2"         : 13,
    "PF3:TIMER22_CH3"         : 13,
    "PF4:SDIO1_D0"            : 10,
    "PF4:TIMER0_MCH1"         : 1,
    "PF4:TIMER7_MCH1"         : 3,
    "PF4:UART3_DE"            : 8,
    "PF4:UART3_RTS"           : 8,
    "PF4:USART0_TX"           : 4,
    "PF4:USART2_DE"           : 7,
    "PF4:USART2_RTS"          : 7,
    "PF5:SDIO1_D1"            : 10,
    "PF5:TIMER0_MCH2"         : 1,
    "PF5:TIMER7_MCH2"         : 3,
    "PF5:UART3_CTS"           : 8,
    "PF5:USART0_RX"           : 4,
    "PF6:CAN2_RX"             : 2,
    "PF6:SPI4_NSS"            : 5,
    "PF6:TIMER15_CH0"         : 1,
    "PF6:TIMER22_CH0"         : 13,
    "PF6:UART6_RX"            : 7,
    "PF7:CAN2_TX"             : 2,
    "PF7:SPI4_SCK"            : 5,
    "PF7:TIMER16_CH0"         : 1,
    "PF7:TIMER22_CH1"         : 13,
    "PF7:UART6_TX"            : 7,
    "PF8:SPI4_MISO"           : 5,
    "PF8:TIMER15_MCH0"        : 1,
    "PF8:TIMER22_CH2"         : 13,
    "PF8:UART6_DE"            : 7,
    "PF8:UART6_RTS"           : 7,
    "PF9:SPI4_MOSI"           : 5,
    "PF9:TIMER16_MCH0"        : 1,
    "PF9:TIMER22_CH3"         : 13,
    "PF9:UART6_CTS"           : 7,
    "PF10:TIMER15_BRKIN0"     : 1,
    "PF11:SPI4_MOSI"          : 5,
    "PF11:TIMER23_CH0"        : 14,
    "PF12:TIMER23_CH1"        : 14,
    "PF13:I2C3_SMBA"          : 4,
    "PF13:TIMER23_CH2"        : 14,
    "PF14:I2C3_SCL"           : 4,
    "PF14:SPI4_IO2"           : 5,
    "PF14:TIMER23_CH3"        : 14,
    "PF15:I2C3_SDA"           : 4,
    "PF15:SPI4_IO3"           : 5,
    "PG0:TIMER31_CH0"         : 4,
    "PG1:TIMER31_CH1"         : 4,
    "PG2:SPI1_MISO"           : 5,
    "PG2:TIMER0_BRKIN1"       : 1,
    "PG2:TIMER23_ETI"         : 14,
    "PG2:TIMER31_CH2"         : 4,
    "PG2:TIMER7_BRKIN0"       : 3,
    "PG3:SPI1_MOSI"           : 5,
    "PG3:TIMER22_ETI"         : 13,
    "PG3:TIMER31_CH3"         : 4,
    "PG3:TIMER7_BRKIN2"       : 3,
    "PG4:TIMER0_BRKIN2"       : 1,
    "PG4:TIMER31_ETI"         : 4,
    "PG4:TIMER7_BRKIN1"       : 3,
    "PG5:TIMER0_ETI"          : 1,
    "PG5:TIMER30_CH0"         : 4,
    "PG6:TIMER16_BRKIN0"      : 1,
    "PG6:TIMER30_CH1"         : 4,
    "PG7:TIMER30_CH2"         : 4,
    "PG7:USART5_CK"           : 7,
    "PG8:SPI5_NSS"            : 5,
    "PG8:TIMER30_CH3"         : 4,
    "PG8:TIMER7_ETI"          : 3,
    "PG8:USART5_DE"           : 7,
    "PG8:USART5_RTS"          : 7,
    "PG9:CAN2_TX"             : 2,
    "PG9:SDIO1_D0"            : 11,
    "PG9:SPI0_MISO"           : 5,
    "PG9:TIMER30_ETI"         : 4,
    "PG9:TIMER7_BRKIN1"       : 3,
    "PG9:USART5_RX"           : 7,
    "PG10:CAN2_RX"            : 2,
    "PG10:SDIO1_D1"           : 11,
    "PG10:SPI0_NSS"           : 5,
    "PG11:SDIO1_D2"           : 10,
    "PG11:SPI0_SCK"           : 5,
    "PG12:SDIO1_D3"           : 10,
    "PG12:SPI5_MISO"          : 5,
    "PG12:TIMER22_CH0"        : 13,
    "PG12:USART5_DE"          : 7,
    "PG12:USART5_RTS"         : 7,
    "PG13:SDIO1_D6"           : 10,
    "PG13:SPI5_SCK"           : 5,
    "PG13:TIMER22_CH1"        : 13,
    "PG13:TIMER44_CH0"        : 8,
    "PG13:USART5_CTS"         : 7,
    "PG14:SDIO1_D7"           : 10,
    "PG14:SPI5_MOSI"          : 5,
    "PG14:TIMER22_CH2"        : 13,
    "PG14:TIMER44_MCH0"       : 8,
    "PG14:USART5_TX"          : 7,
    "PG15:TIMER44_BRKIN0"     : 8,
    "PG15:USART5_CTS"         : 7,
    "PH2:TIMER40_CH0"         : 7,
    "PH3:TIMER40_MCH0"        : 7,
    "PH4:I2C1_SCL"            : 4,
    "PH4:TIMER40_BRKIN0"      : 7,
    "PH5:I2C1_SDA"            : 4,
    "PH5:SPI4_NSS"            : 5,
    "PH5:TIMER41_CH0"         : 7,
    "PH6:I2C1_SMBA"           : 4,
    "PH6:SPI4_SCK"            : 5,
    "PH6:TIMER41_MCH0"        : 7,
    "PH7:I2C2_SCL"            : 4,
    "PH7:SPI4_MISO"           : 5,
    "PH7:TIMER41_BRKIN0"      : 7,
    "PH8:I2C2_SDA"            : 4,
    "PH8:SPI4_IO2"            : 5,
    "PH8:TIMER42_CH0"         : 7,
    "PH8:TIMER4_ETI"          : 2,
    "PH9:I2C2_SMBA"           : 4,
    "PH9:SPI4_IO3"            : 5,
    "PH9:TIMER42_MCH0"        : 7,
    "PH10:I2C3_SMBA"          : 4,
    "PH10:TIMER42_BRKIN0"     : 7,
    "PH10:TIMER4_CH0"         : 2,
    "PH11:I2C3_SCL"           : 4,
    "PH11:TIMER43_CH0"        : 7,
    "PH11:TIMER4_CH1"         : 2,
    "PH12:I2C3_SDA"           : 4,
    "PH12:TIMER43_MCH0"       : 7,
    "PH12:TIMER4_CH2"         : 2,
    "PH13:CAN0_TX"            : 9,
    "PH13:TIMER43_BRKIN0"     : 7,
    "PH13:TIMER7_MCH0"        : 3,
    "PH13:UART3_TX"           : 8,
    "PH14:CAN0_RX"            : 9,
    "PH14:TIMER7_MCH1"        : 3,
    "PH14:UART3_RX"           : 8,
    "PH15:TIMER7_MCH2"        : 3,
    "PJ8:SPI4_IO2"            : 5,
    "PJ8:TIMER0_MCH2"         : 1,
    "PJ8:TIMER7_CH0"          : 3,
    "PJ8:UART7_TX"            : 8,
    "PJ9:SPI4_IO3"            : 5,
    "PJ9:TIMER0_CH2"          : 1,
    "PJ9:TIMER7_MCH0"         : 3,
    "PJ9:UART7_RX"            : 8,
    "PJ10:SPI4_MOSI"          : 5,
    "PJ10:TIMER0_MCH1"        : 1,
    "PJ10:TIMER7_CH1"         : 3,
    "PJ11:SPI4_MISO"          : 5,
    "PJ11:TIMER0_CH1"         : 1,
    "PJ11:TIMER7_MCH1"        : 3,
    "PK0:SPI4_SCK"            : 5,
    "PK0:TIMER0_MCH0"         : 1,
    "PK0:TIMER7_CH2"          : 3,
    "PK1:SPI4_NSS"            : 5,
    "PK1:TIMER0_CH0"          : 1,
    "PK1:TIMER7_MCH2"         : 3,
    "PK2:TIMER0_BRKIN0"       : 1,
    "PK2:TIMER7_BRKIN0"       : 3,
}

# ADC channel maps: format is PIN : ADC_CHAN.
# GD32H7 has 3 ADC instances, 0-based named ADC0/ADC1/ADC2 (confirmed
# from gd32h73x_75x.h: ADC0_1_IRQn=18 shared, ADC2_IRQn=127 standalone).
# The channel numbering follows the STM32H7 scheme, NOT the GD32F4 one -
# cross-checked against modules/ChibiOS/testhal/GD32/multi/ADC (PA3 =
# ADC_CHANNEL_IN15) and betaflight's src/platform/GD32/adc_gd32h7xx.c,
# whose adcTagMap[] spells out the H7 vs F4 difference per pin.
# Channels 17/18/19 on ADC2 are the internal VBAT/temperature/VREFINT
# sources, so they carry no pin. Channels with no pin on a given instance
# get a unique "N/A<n>" placeholder key which no hwdef.dat pin can match.

ADC0_map = {
    "PF11" : 2,
    "PA6"  : 3,
    "PC4"  : 4,
    "PB1"  : 5,
    "PF12" : 6,
    "PA7"  : 7,
    "PC5"  : 8,
    "PB0"  : 9,
    "PC0"  : 10,
    "PC1"  : 11,
    "N/A12" : 12,
    "N/A13" : 13,
    "PA2"  : 14,
    "PA3"  : 15,
    "PA0"  : 16,
    "PA1"  : 17,
    "PA4"  : 18,
    "PA5"  : 19,
}

ADC1_map = {
    "PF13" : 2,
    "PA6"  : 3,
    "PC4"  : 4,
    "PB1"  : 5,
    "PF14" : 6,
    "PA7"  : 7,
    "PC5"  : 8,
    "PB0"  : 9,
    "PC0"  : 10,
    "PC1"  : 11,
    "N/A12" : 12,
    "N/A13" : 13,
    "PA2"  : 14,
    "PA3"  : 15,
    "N/A16" : 16,
    "N/A17" : 17,
    "PA4"  : 18,
    "PA5"  : 19,
}

# ADC2 additionally owns channels 0 and 1, which no other instance has,
# and the internal sources on 17 (VBAT/4), 18 (temperature) and 19 (VREFINT).
ADC2_map = {
    "PC2"  : 0,
    "PC3"  : 1,
    "PF9"  : 2,
    "PF7"  : 3,
    "PF5"  : 4,
    "PF3"  : 5,
    "PF10" : 6,
    "PF8"  : 7,
    "PF6"  : 8,
    "PF4"  : 9,
    "PC0"  : 10,
    "PC1"  : 11,
    "PH2"  : 13,
    "PH3"  : 14,
    "PH4"  : 15,
    "PH5"  : 16,
}
