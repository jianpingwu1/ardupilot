/*
    ChibiOS - Copyright (C) 2006..2016 Giovanni Di Sirio

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

/*
  GD32H73x/75x drivers configuration.

  The clock-tree, bus-prescaler and IRQ-priority values below are copied
  from modules/ChibiOS/demos/GD32/GD32H7_FreeRunning/cfg/mcuconf.h, a
  working ChibiOS demo for the same 600MHz-from-25MHz-HXTAL configuration
  used by GD32H759I_EVAL/hwdef.dat (see GD32_HXTALCLK/GD32_PLL0_* below).

  Unlike the demo, this file does NOT hardcode per-driver *_USE_* enable
  macros (e.g. GD32_SERIAL_USE_USART0): those are meant to be driven by
  the board's own hwdef.h, with the LLD headers' own "#ifndef" fallbacks
  applying to anything a board does not set.
*/

#pragma once

#define GD32H73x_75x_MCUCONF

/*
 * General settings.
 */
#define GD32_NO_INIT                        FALSE

/*
 * Memory attributes settings.
 * GD32_NOCACHE_MPU_REGION/_RBAR/_RASR default (in hal_lld.h) to MPU_REGION_6
 * / 0x30000000 / 16K, i.e. SRAM0 only. SRAM0 and SRAM1 are physically
 * contiguous, so we override RASR to 32K to cover them with a single MPU region.
 * The per-board hwdef.dat previously had a separate GD32_NOCACHE_MPU_REGION_1
 * covering SRAM1 -- no longer needed.
 */
#define GD32_NOCACHE_ENABLE                 TRUE
#define GD32_NOCACHE_RASR                   MPU_RASR_SIZE_32K

// DMA-safe RAM is non-cacheable, as SRAM4 is on STM32H7
#ifdef GD32_DMA_RAM_BASE
#define GD32_NOCACHE_MPU_REGION_1           MPU_REGION_5
#define GD32_NOCACHE_MPU_REGION_1_BASE      GD32_DMA_RAM_BASE
#define GD32_NOCACHE_MPU_REGION_1_SIZE      MPU_RASR_SIZE_64K
#endif

/*
 * Oscillators settings.
 * GD32_HXTALCLK is derived from the board's OSCILLATOR_HZ, written by
 * chibios_hwdef.py for every board.
 */
#define GD32_LXTAL_ENABLED                  FALSE
#define GD32_IRC32K_ENABLED                 FALSE

/*
 * Clock tree static settings, reproducing the vendor
 * system_clock_600m_hxtal() reference configuration (600MHz SYSCLK).
 */
#define GD32_SYSCLK_SRC                     GD32_SYSCLKSRC_PLL0P
#define GD32_IRC64MDIV                      GD32_IRC64MDIV_DIV1
#define GD32_PLLSRC                         GD32_PLLSRC_HXTAL

/*
 * PLL0 settings, targeting a 600MHz VCO/SYSCLK (P = 1) with VCOin kept in
 * the 4-8MHz range. Only the crystal frequencies actually used by a board
 * are enabled here; a new crystal needs its own verified PSC/N branch.
 */
#if GD32_HXTALCLK == 25000000U
// PLL0: VCOin=25MHz/5=5MHz, VCO=5MHz*120=600MHz (SYSCLK).
// PLL1: VCOin=5MHz, VCO=5MHz*96=480MHz, CK_PLL1Q=480/10=48MHz (USB).
// PLL2: VCOin=5MHz, VCO=5MHz*60=300MHz, CK_PLL2R=300/10=30MHz (I2C0-3).
#define GD32_PLL0_PSC                       5U
#define GD32_PLL0_N                         120U

#define GD32_PLL1_PSC                       5U
#define GD32_PLL1_N                         96U

#define GD32_PLL2_PSC                       5U
#define GD32_PLL2_N                         60U
#elif GD32_HXTALCLK == 8000000U
// PLL0: VCOin=8MHz/2=4MHz, VCO=4MHz*150=600MHz (SYSCLK).
// PLL1: VCOin=4MHz, VCO=4MHz*120=480MHz, CK_PLL1Q=480/10=48MHz (USB).
// PLL2: VCOin=4MHz, VCO=4MHz*80=320MHz, CK_PLL2R=320/10=32MHz (I2C0-3).
#define GD32_PLL0_PSC                       2U
#define GD32_PLL0_N                         150U

#define GD32_PLL1_PSC                       2U
#define GD32_PLL1_N                         120U

#define GD32_PLL2_PSC                       2U
#define GD32_PLL2_N                         80U
#else
#error "Now GD32H7 PLL0 settings are only verified for 8MHz/25MHz crystals"
#endif

#define GD32_PLL0_ENABLED                   TRUE
#define GD32_PLL0_P                         1U
#define GD32_PLL0_Q                         2U
#define GD32_PLL0_R                         2U
#define GD32_PLL0VCOSEL                     RCU_PLL0VCO_192M_836M
#define GD32_PLL0_P_ENABLED                 TRUE
#define GD32_PLL0_Q_ENABLED                 TRUE
#define GD32_PLL0_R_ENABLED                 FALSE

/*
 * PLL1 feeds the USB 48MHz domain via CK_PLL1Q.
 * VCOin = HXTAL/PSC = 25MHz/5 = 5MHz; VCO = 5MHz*96 = 480MHz;
 * CK_PLL1Q = 480MHz/10 = 48MHz (PSC=1 default from hal_usb_lld.h).
 */
#define GD32_PLL1_ENABLED                   TRUE
#define GD32_PLL1_P                         2U
#define GD32_PLL1_Q                         10U
#define GD32_PLL1_R                         2U
#define GD32_PLL1VCOSEL                     RCU_PLL1VCO_192M_836M
#define GD32_PLL1_P_ENABLED                 FALSE
#define GD32_PLL1_Q_ENABLED                 TRUE
#define GD32_PLL1_R_ENABLED                 FALSE

/*
 * PLL2 feeds I2C0-3's kernel clock (GD32_I2CxSEL) via CK_PLL2R, so I2C_TIMING
 * stays fixed across HXTAL choices; see I2CDevice.cpp's HAL_I2C_GD32H7_100/400_TIMINGR.
 */
#define GD32_PLL2_ENABLED                   TRUE
#define GD32_PLL2_P                         2U
#define GD32_PLL2_Q                         2U
#define GD32_PLL2_R                         10U
#define GD32_PLL2VCOSEL                     RCU_PLL2VCO_192M_836M
#define GD32_PLL2_P_ENABLED                 FALSE
#define GD32_PLL2_Q_ENABLED                 FALSE
#define GD32_PLL2_R_ENABLED                 TRUE

/*
 * Bus prescalers.
 * AHB = SYSCLK/2 = 300MHz, APB1 = 150MHz, APB2 = 300MHz, APB3/APB4 = 150MHz.
 */
#define GD32_AHBPSC                         GD32_AHBPSC_DIV2
#define GD32_APB1PSC                        GD32_APBPSC_DIV2
#define GD32_APB2PSC                        GD32_APBPSC_DIV1
#define GD32_APB3PSC                        GD32_APBPSC_DIV2
#define GD32_APB4PSC                        GD32_APBPSC_DIV2

/* RTC clock source, in RCU_BDCTL. */
#define GD32_RTCSRC                         RCU_RTCSRC_NONE

/*
 * USART kernel clock sources.
 * Only USART0/1/2/5 have a selectable kernel clock, UART3/4/6/7 are
 * permanently clocked from CK_APB1.
 */
#define GD32_USART0SEL                      GD32_USARTSRC_APB
#define GD32_USART1SEL                      GD32_USARTSRC_APB
#define GD32_USART2SEL                      GD32_USARTSRC_APB
#define GD32_USART5SEL                      GD32_USARTSRC_APB

/* I2C kernel clock sources. */
#define GD32_I2C0SEL                        GD32_I2CSRC_PLL2R
#define GD32_I2C1SEL                        GD32_I2CSRC_PLL2R
#define GD32_I2C2SEL                        GD32_I2CSRC_PLL2R
#define GD32_I2C3SEL                        GD32_I2CSRC_PLL2R

/*
 * ADC driver system settings.
 * ADC0 and ADC1 share a single NVIC vector, ADC2 has its own.
 */
#define GD32_IRQ_ADC0_1_PRIORITY            10
#define GD32_IRQ_ADC2_PRIORITY              10

/*
 * Synchronous clock mode derives CK_ADC from HCLK (300MHz / 16 = 18.75MHz), so
 * no PLL1P/PLL2R kernel clock is needed and GD32_ADC01SEL/GD32_ADC2SEL stay
 * irrelevant. The CK_ADC limits are 72MHz on ADC0/ADC1 and 80MHz on ADC2.
 */
#define GD32_ADC_ADC0_CLOCK_MODE            SYNC_HCLK_DIV16
#define GD32_ADC_ADC1_CLOCK_MODE            SYNC_HCLK_DIV16
#define GD32_ADC_ADC2_CLOCK_MODE            SYNC_HCLK_DIV16

#define GD32_ADC_ADC0_DMA_PRIORITY          2
#define GD32_ADC_ADC1_DMA_PRIORITY          2
#define GD32_ADC_ADC2_DMA_PRIORITY          2

/*
 * ADC2 is always enabled because the internal temperature, VREFINT and
 * VBAT channels are reachable through it only. hwdef.h may have turned it
 * on already if the board also has ADC2 pins.
 */
#ifndef GD32_ADC_USE_ADC2
#define GD32_ADC_USE_ADC2                   TRUE
#endif

/*
 * EXTI settings (required by PAL pad-event support).
 */
#define GD32_IRQ_EXTI0_PRIORITY             6
#define GD32_IRQ_EXTI1_PRIORITY             6
#define GD32_IRQ_EXTI2_PRIORITY             6
#define GD32_IRQ_EXTI3_PRIORITY             6
#define GD32_IRQ_EXTI4_PRIORITY             6
#define GD32_IRQ_EXTI5_9_PRIORITY           6
#define GD32_IRQ_EXTI10_15_PRIORITY         6

/*
 * ST driver system settings.
 * Select TIMER23 as the free running ST source (OSAL_ST_MODE_FREERUNNING).
 * Requires CH_CFG_ST_TIMEDELTA!=0 in chconf.h.
 *
 * ST needs a 32-bit counter with at least one capture/compare channel
 * (hal_st_lld.h #errors when ST_LLD_NUM_ALARMS < 1), which on this family
 * means TIMER1/4/22/23 only -- TIMER5/6/50/51 have no channels.
 * TIMER23 is picked because it brings out no pins usable for motor PWM,
 * leaving TIMER1/TIMER4 free for RCOutput.
 */
#define GD32_ST_IRQ_PRIORITY                8
#ifndef GD32_ST_USE_TIMER
#define GD32_ST_USE_TIMER                   23
#endif

/*
 * TIMER vector priorities.
 * Required unconditionally for all 21 instances because gd32_isr.c
 * always #includes every gd32_timerNN.inc dispatch file, regardless of
 * which driver (GPT/PWM/ICU/ST) actually uses a given timer.
 */
#define GD32_IRQ_TIMER0_UP_PRIORITY         7
#define GD32_IRQ_TIMER0_CC_PRIORITY         7
#define GD32_IRQ_TIMER1_PRIORITY            7
#define GD32_IRQ_TIMER2_PRIORITY            7
#define GD32_IRQ_TIMER3_PRIORITY            7
#define GD32_IRQ_TIMER4_PRIORITY            7
#define GD32_IRQ_TIMER5_DAC_UDR_PRIORITY    7
#define GD32_IRQ_TIMER6_PRIORITY            7
#define GD32_IRQ_TIMER7_UP_PRIORITY         7
#define GD32_IRQ_TIMER7_CC_PRIORITY         7
#define GD32_IRQ_TIMER14_PRIORITY           7
#define GD32_IRQ_TIMER15_PRIORITY           7
#define GD32_IRQ_TIMER16_PRIORITY           7
#define GD32_IRQ_TIMER22_PRIORITY           7
#define GD32_IRQ_TIMER23_PRIORITY           7
#define GD32_IRQ_TIMER30_PRIORITY           7
#define GD32_IRQ_TIMER31_PRIORITY           7
#define GD32_IRQ_TIMER40_PRIORITY           7
#define GD32_IRQ_TIMER41_PRIORITY           7
#define GD32_IRQ_TIMER42_PRIORITY           7
#define GD32_IRQ_TIMER43_PRIORITY           7
#define GD32_IRQ_TIMER44_PRIORITY           7
#define GD32_IRQ_TIMER50_PRIORITY           7
#define GD32_IRQ_TIMER51_PRIORITY           7

/*
 * USART/UART vector priorities.
 * Required unconditionally for all eight instances because gd32_isr.c
 * always compiles the dispatch layer, regardless of which driver
 * (SERIAL or UART) is actually selected by a board's hwdef.h.
 */
#define GD32_IRQ_USART0_PRIORITY            12
#define GD32_IRQ_USART1_PRIORITY            12
#define GD32_IRQ_USART2_PRIORITY            12
#define GD32_IRQ_UART3_PRIORITY             12
#define GD32_IRQ_UART4_PRIORITY             12
#define GD32_IRQ_USART5_PRIORITY            12
#define GD32_IRQ_UART6_PRIORITY             12
#define GD32_IRQ_UART7_PRIORITY             12

/*
 * USBHS vector priorities.
 * Required unconditionally because gd32_isr.c always compiles the
 * dispatch layer (gd32_usbhsN.inc), even if USB is disabled by a board.
 */
#define GD32_IRQ_USBHS0_PRIORITY            14
#define GD32_IRQ_USBHS1_PRIORITY            14


/*
 * SDC driver system settings.
 */
#define GD32_SDC_SDIO_UNALIGNED_SUPPORT     TRUE
#define GD32_SDC_SDIO_WRITE_TIMEOUT         1000
#define GD32_SDC_SDIO_READ_TIMEOUT          1000
#define GD32_SDC_SDIO_DATA_TIMEOUT          2000
#define GD32_SDC_SDIO_CLOCK_DELAY           10
#define GD32_SDC_SDIO_PWRSAV                TRUE
#define GD32_IRQ_SDIO0_PRIORITY             9
#define GD32_IRQ_SDIO1_PRIORITY             9

#define GD32_SDC_SDIO_CMD_TIMEOUT           0x0000FFFF
#define SDC_INIT_RETRY                      30

// limit SDIO clock to 50MHz by default
#ifndef GD32_SDC_MAX_CLOCK
#define GD32_SDC_MAX_CLOCK                  50000000
#endif

/* FatFS disk I/O backend device (fatfs_diskio.c default is SDCD1) */
#ifndef FATFS_HAL_DEVICE
#if defined(GD32_SDC_USE_SDIO1) && (GD32_SDC_USE_SDIO1 == TRUE)
#define FATFS_HAL_DEVICE                    SDCD1
#else
#define FATFS_HAL_DEVICE                    SDCD0
#endif
#endif

#define GD32_IRQ_SPI0_PRIORITY              10
#define GD32_IRQ_SPI1_PRIORITY              10
#define GD32_IRQ_SPI2_PRIORITY              10
#define GD32_IRQ_SPI3_PRIORITY              10
#define GD32_IRQ_SPI4_PRIORITY              10
#define GD32_IRQ_SPI5_PRIORITY              10

// limit ISR count per byte
#define GD32_I2C_ISR_LIMIT                 6

/*
 * I2C driver system settings.
 */
#ifndef GD32_I2C_USE_DMA
#define GD32_I2C_USE_DMA                    FALSE
#endif
#define GD32_I2C_BUSY_TIMEOUT               2
#define GD32_IRQ_I2C0_PRIORITY              10
#define GD32_IRQ_I2C1_PRIORITY              10
#define GD32_IRQ_I2C2_PRIORITY              10
#define GD32_IRQ_I2C3_PRIORITY              10
#define GD32_I2C_I2C0_DMA_PRIORITY          3
#define GD32_I2C_I2C1_DMA_PRIORITY          3
#define GD32_I2C_I2C2_DMA_PRIORITY          3
#define GD32_I2C_I2C3_DMA_PRIORITY          3

/*
 * CAN kernel clock sources.
 * CK_APB2 is must be used.
 */
#define GD32_CAN0SEL                        GD32_CANSRC_APB2
#define GD32_CAN1SEL                        GD32_CANSRC_APB2
#define GD32_CAN2SEL                        GD32_CANSRC_APB2

/*
 * CAN driver system settings.
 * ArduPilot drives CAN through its own AP_HAL::CANIface implementation, so
 * the ChibiOS CAN LLD stays disabled unless a board explicitly asks for it.
 */
#ifndef GD32_CAN_USE_CAN0
#define GD32_CAN_USE_CAN0                   FALSE
#endif
#ifndef GD32_CAN_USE_CAN1
#define GD32_CAN_USE_CAN1                   FALSE
#endif
#ifndef GD32_CAN_USE_CAN2
#define GD32_CAN_USE_CAN2                   FALSE
#endif

/* Each CAN instance owns 7 separate NVIC vectors. */
#define GD32_IRQ_CAN0_WKUP_PRIORITY         10
#define GD32_IRQ_CAN0_MSG_PRIORITY          10
#define GD32_IRQ_CAN0_BUSOFF_PRIORITY       10
#define GD32_IRQ_CAN0_ERR_PRIORITY          10
#define GD32_IRQ_CAN0_FASTERR_PRIORITY      10
#define GD32_IRQ_CAN0_TEC_PRIORITY          10
#define GD32_IRQ_CAN0_REC_PRIORITY          10

#define GD32_IRQ_CAN1_WKUP_PRIORITY         10
#define GD32_IRQ_CAN1_MSG_PRIORITY          10
#define GD32_IRQ_CAN1_BUSOFF_PRIORITY       10
#define GD32_IRQ_CAN1_ERR_PRIORITY          10
#define GD32_IRQ_CAN1_FASTERR_PRIORITY      10
#define GD32_IRQ_CAN1_TEC_PRIORITY          10
#define GD32_IRQ_CAN1_REC_PRIORITY          10

#define GD32_IRQ_CAN2_WKUP_PRIORITY         10
#define GD32_IRQ_CAN2_MSG_PRIORITY          10
#define GD32_IRQ_CAN2_BUSOFF_PRIORITY       10
#define GD32_IRQ_CAN2_ERR_PRIORITY          10
#define GD32_IRQ_CAN2_FASTERR_PRIORITY      10
#define GD32_IRQ_CAN2_TEC_PRIORITY          10
#define GD32_IRQ_CAN2_REC_PRIORITY          10

/*
 * DMA driver system settings.
 * Total number of streams shared by DMA0 and DMA1, do not change unless
 * targeting a device with a different DMA layout.
 */
#define GD32_DMA_STREAMS                    16U


/**
 * @brief   Slave mode API enable switch.
 * @note    The low level driver must support this capability.
 */
#if !defined(I2C_ENABLE_SLAVE_MODE)
#define I2C_ENABLE_SLAVE_MODE               FALSE
#endif

