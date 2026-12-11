#pragma once

/* Your layer exports should depend on AP_HAL.h ONLY. */
#include <AP_HAL/AP_HAL.h>

/**
 * Umbrella header for AP_HAL_Empty module.
 * The module header exports singleton instances which must conform the
 * AP_HAL::HAL interface. It may only expose implementation details (class
 * names, headers) via the Empty namespace.
 * The class implementing AP_HAL::HAL should be called HAL_Empty and exist
 * in the global namespace. There should be a single const instance of the
 * HAL_Empty class called AP_HAL_Empty, instantiated in the HAL_Empty_Class.cpp
 * and exported as `extern const HAL_Empty AP_HAL_Empty;` in HAL_Empty_Class.h
 *
 * All declaration and compilation should be guarded by CONFIG_HAL_BOARD macros.
 * In this case, we're using CONFIG_HAL_BOARD == HAL_BOARD_EMPTY.
 * When creating a new HAL, declare a new HAL_BOARD_ in AP_HAL/AP_HAL_Boards.h
 */

#include "HAL_ChibiOS_Class.h"

#if defined(GD32H7)
/*
 * Shared ChibiOS HAL code (UARTDriver.cpp, RCOutput*.cpp, shared_dma.cpp,
 * SoftSigReader.cpp) hardcodes the STM32_* DMA macro/type names with no
 * GD32 branch. Alias them to the equivalent real GD32_* macros/types
 * (gd32_dma.h, gd32_dmamux.h) so that code compiles unchanged.
 *
 * Note: dma_resolver.py-generated hwdef.h DMA stream/DMAMUX defines are
 * NOT aliased here -- that generator now emits vendor-correct GD32_*
 * macro names directly for GD32 MCUs (see dma_stream_id()/dmamux_channel()
 * in dma_resolver.py), so no STM32_DMA_STREAM_ID / STM32_DMAMUX1_USART0_*
 * alias is needed.
 */
#define STM32_DMA_ADVANCED GD32_DMA_ADVANCED
#define STM32_DMA_SUPPORTS_DMAMUX GD32_DMA_SUPPORTS_DMAMUX
typedef gd32_dma_stream_t stm32_dma_stream_t;
typedef gd32_dmaisr_t stm32_dmaisr_t;

/*
 * GD32's DMAv2 CHXCTL bit-flag names differ from STM32's SxCR (used by
 * UARTDriver.cpp/RCOutput*.cpp/SoftSigReader.cpp to build "dmamode"
 * values); each pair below is the same bit position, confirmed against
 * gd32h73x_75x_dma.h.
 */
#define STM32_DMA_CR_DMEIE       GD32_DMA_CTL_SDEIE
#define STM32_DMA_CR_TEIE        GD32_DMA_CTL_TAEIE
#define STM32_DMA_CR_TCIE        GD32_DMA_CTL_FTFIE
#define STM32_DMA_CR_EN          GD32_DMA_CTL_CHEN
#define STM32_DMA_CR_DIR_P2M     GD32_DMA_CTL_DIR_P2M
#define STM32_DMA_CR_DIR_M2P     GD32_DMA_CTL_DIR_M2P
#define STM32_DMA_CR_MINC        GD32_DMA_CTL_MNAGA
#define STM32_DMA_CR_PSIZE_HWORD GD32_DMA_CTL_PWIDTH_HWORD
#define STM32_DMA_CR_PSIZE_WORD  GD32_DMA_CTL_PWIDTH_WORD
#define STM32_DMA_CR_MSIZE_BYTE  GD32_DMA_CTL_MWIDTH_BYTE
#define STM32_DMA_CR_MSIZE_HWORD GD32_DMA_CTL_MWIDTH_HWORD
#define STM32_DMA_CR_MSIZE_WORD  GD32_DMA_CTL_MWIDTH_WORD
#define STM32_DMA_CR_PL(n)       GD32_DMA_CTL_PRIO(n)
/* GD32H7 always has DMAMUX and no CHSEL field; STM32 reduces this to 0U
 * too when DMAMUX is present (channel routing is via dmaSetRequestSource()). */
#define STM32_DMA_CR_CHSEL(n)    0U

/* Same name-mapping for DMAv2 INTF (interrupt flag) bits, used by
 * UARTDriver.cpp's tx_complete() and RCOutput_bdshot.cpp's DMA handlers. */
#define STM32_DMA_ISR_FEIF       GD32_DMA_ISR_FEIF
#define STM32_DMA_ISR_DMEIF      GD32_DMA_ISR_SDEIF
#define STM32_DMA_ISR_TEIF       GD32_DMA_ISR_TAEIF
#define STM32_DMA_ISR_HTIF       GD32_DMA_ISR_HTIF
#define STM32_DMA_ISR_TCIF       GD32_DMA_ISR_TCIF
#endif


