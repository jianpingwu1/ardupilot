/*
 * This file is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This file is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 * Modified for use in AP_HAL by Andrew Tridgell and Siddharth Bharat Purohit
 */

#include "hal.h"
#include "usbcfg.h"
#include "stm32_util.h"
#include "flash.h"
#include "watchdog.h"


/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

/**
 * @brief   STM32 GPIO static initialization data.
 */
#if defined(STM32F100_MCUCONF) || defined(STM32F103_MCUCONF) || defined(STM32F105_MCUCONF)

const PALConfig pal_default_config =
{
  {VAL_GPIOA_ODR, VAL_GPIOA_CRL, VAL_GPIOA_CRH},
  {VAL_GPIOB_ODR, VAL_GPIOB_CRL, VAL_GPIOB_CRH},
  {VAL_GPIOC_ODR, VAL_GPIOC_CRL, VAL_GPIOC_CRH},
  {VAL_GPIOD_ODR, VAL_GPIOD_CRL, VAL_GPIOD_CRH},
  {VAL_GPIOE_ODR, VAL_GPIOE_CRL, VAL_GPIOE_CRH},
};

#elif defined(GD32H7)

/**
 * @brief   Type of GD32 GPIO port setup.
 * @note    GD32's GPIOv1 LLD uses flat register-macro access (GPIO_CTL(),
 *          GPIO_OMODE(), ...), so the field names here match GD32's own register names.
 */
typedef struct {
  uint32_t              ctl;
  uint32_t              omode;
  uint32_t              ospd;
  uint32_t              pud;
  uint32_t              octl;
  uint32_t              afsel0;
  uint32_t              afsel1;
} gpio_setup_t;

/**
 * @brief   Type of GD32 GPIO initialization data.
 */
typedef struct {
#if GD32_HAS_GPIOA || defined(__DOXYGEN__)
  gpio_setup_t          PAData;
#endif
#if GD32_HAS_GPIOB || defined(__DOXYGEN__)
  gpio_setup_t          PBData;
#endif
#if GD32_HAS_GPIOC || defined(__DOXYGEN__)
  gpio_setup_t          PCData;
#endif
#if GD32_HAS_GPIOD || defined(__DOXYGEN__)
  gpio_setup_t          PDData;
#endif
#if GD32_HAS_GPIOE || defined(__DOXYGEN__)
  gpio_setup_t          PEData;
#endif
#if GD32_HAS_GPIOF || defined(__DOXYGEN__)
  gpio_setup_t          PFData;
#endif
#if GD32_HAS_GPIOG || defined(__DOXYGEN__)
  gpio_setup_t          PGData;
#endif
#if GD32_HAS_GPIOH || defined(__DOXYGEN__)
  gpio_setup_t          PHData;
#endif
#if GD32_HAS_GPIOI || defined(__DOXYGEN__)
  gpio_setup_t          PIData;
#endif
#if GD32_HAS_GPIOJ || defined(__DOXYGEN__)
  gpio_setup_t          PJData;
#endif
#if GD32_HAS_GPIOK || defined(__DOXYGEN__)
  gpio_setup_t          PKData;
#endif
} gpio_config_t;

/**
 * @brief   GD32 GPIO static initialization data.
 */
static const gpio_config_t gpio_default_config = {
#if GD32_HAS_GPIOA
  {VAL_GPIOA_CTL, VAL_GPIOA_OMODE, VAL_GPIOA_OSPD, VAL_GPIOA_PUD,
   VAL_GPIOA_OCTL, VAL_GPIOA_AFSEL0, VAL_GPIOA_AFSEL1},
#endif
#if GD32_HAS_GPIOB
  {VAL_GPIOB_CTL, VAL_GPIOB_OMODE, VAL_GPIOB_OSPD, VAL_GPIOB_PUD,
   VAL_GPIOB_OCTL, VAL_GPIOB_AFSEL0, VAL_GPIOB_AFSEL1},
#endif
#if GD32_HAS_GPIOC
  {VAL_GPIOC_CTL, VAL_GPIOC_OMODE, VAL_GPIOC_OSPD, VAL_GPIOC_PUD,
   VAL_GPIOC_OCTL, VAL_GPIOC_AFSEL0, VAL_GPIOC_AFSEL1},
#endif
#if GD32_HAS_GPIOD
  {VAL_GPIOD_CTL, VAL_GPIOD_OMODE, VAL_GPIOD_OSPD, VAL_GPIOD_PUD,
   VAL_GPIOD_OCTL, VAL_GPIOD_AFSEL0, VAL_GPIOD_AFSEL1},
#endif
#if GD32_HAS_GPIOE
  {VAL_GPIOE_CTL, VAL_GPIOE_OMODE, VAL_GPIOE_OSPD, VAL_GPIOE_PUD,
   VAL_GPIOE_OCTL, VAL_GPIOE_AFSEL0, VAL_GPIOE_AFSEL1},
#endif
#if GD32_HAS_GPIOF
  {VAL_GPIOF_CTL, VAL_GPIOF_OMODE, VAL_GPIOF_OSPD, VAL_GPIOF_PUD,
   VAL_GPIOF_OCTL, VAL_GPIOF_AFSEL0, VAL_GPIOF_AFSEL1},
#endif
#if GD32_HAS_GPIOG
  {VAL_GPIOG_CTL, VAL_GPIOG_OMODE, VAL_GPIOG_OSPD, VAL_GPIOG_PUD,
   VAL_GPIOG_OCTL, VAL_GPIOG_AFSEL0, VAL_GPIOG_AFSEL1},
#endif
#if GD32_HAS_GPIOH
  {VAL_GPIOH_CTL, VAL_GPIOH_OMODE, VAL_GPIOH_OSPD, VAL_GPIOH_PUD,
   VAL_GPIOH_OCTL, VAL_GPIOH_AFSEL0, VAL_GPIOH_AFSEL1},
#endif
#if GD32_HAS_GPIOI
  {VAL_GPIOI_CTL, VAL_GPIOI_OMODE, VAL_GPIOI_OSPD, VAL_GPIOI_PUD,
   VAL_GPIOI_OCTL, VAL_GPIOI_AFSEL0, VAL_GPIOI_AFSEL1},
#endif
#if GD32_HAS_GPIOJ
  {VAL_GPIOJ_CTL, VAL_GPIOJ_OMODE, VAL_GPIOJ_OSPD, VAL_GPIOJ_PUD,
   VAL_GPIOJ_OCTL, VAL_GPIOJ_AFSEL0, VAL_GPIOJ_AFSEL1},
#endif
#if GD32_HAS_GPIOK
  {VAL_GPIOK_CTL, VAL_GPIOK_OMODE, VAL_GPIOK_OSPD, VAL_GPIOK_PUD,
   VAL_GPIOK_OCTL, VAL_GPIOK_AFSEL0, VAL_GPIOK_AFSEL1}
#endif
};

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

static void gpio_init(ioportid_t gpiop, const gpio_setup_t *config) {

  GPIO_OMODE(gpiop)  = config->omode;
  GPIO_OSPD(gpiop)   = config->ospd;
  GPIO_PUD(gpiop)    = config->pud;
  GPIO_OCTL(gpiop)   = config->octl;
  GPIO_AFSEL0(gpiop) = config->afsel0;
  GPIO_AFSEL1(gpiop) = config->afsel1;
  GPIO_CTL(gpiop)    = config->ctl;
}

static void gd32_gpio_init(void) {

  /* Enabling GPIO-related clocks. */
#if GD32_HAS_GPIOA
  rcuEnableGPIOA(true);
  rcuResetGPIOA();
#endif
#if GD32_HAS_GPIOB
  rcuEnableGPIOB(true);
  rcuResetGPIOB();
#endif
#if GD32_HAS_GPIOC
  rcuEnableGPIOC(true);
  rcuResetGPIOC();
#endif
#if GD32_HAS_GPIOD
  rcuEnableGPIOD(true);
  rcuResetGPIOD();
#endif
#if GD32_HAS_GPIOE
  rcuEnableGPIOE(true);
  rcuResetGPIOE();
#endif
#if GD32_HAS_GPIOF
  rcuEnableGPIOF(true);
  rcuResetGPIOF();
#endif
#if GD32_HAS_GPIOG
  rcuEnableGPIOG(true);
  rcuResetGPIOG();
#endif
#if GD32_HAS_GPIOH
  rcuEnableGPIOH(true);
  rcuResetGPIOH();
#endif
#if GD32_HAS_GPIOI
  rcuEnableGPIOI(true);
  rcuResetGPIOI();
#endif
#if GD32_HAS_GPIOJ
  rcuEnableGPIOJ(true);
  rcuResetGPIOJ();
#endif
#if GD32_HAS_GPIOK
  rcuEnableGPIOK(true);
  rcuResetGPIOK();
#endif

  /* Initializing all the defined GPIO ports.*/
#if GD32_HAS_GPIOA
  gpio_init(GPIOA, &gpio_default_config.PAData);
#endif
#if GD32_HAS_GPIOB
  gpio_init(GPIOB, &gpio_default_config.PBData);
#endif
#if GD32_HAS_GPIOC
  gpio_init(GPIOC, &gpio_default_config.PCData);
#endif
#if GD32_HAS_GPIOD
  gpio_init(GPIOD, &gpio_default_config.PDData);
#endif
#if GD32_HAS_GPIOE
  gpio_init(GPIOE, &gpio_default_config.PEData);
#endif
#if GD32_HAS_GPIOF
  gpio_init(GPIOF, &gpio_default_config.PFData);
#endif
#if GD32_HAS_GPIOG
  gpio_init(GPIOG, &gpio_default_config.PGData);
#endif
#if GD32_HAS_GPIOH
  gpio_init(GPIOH, &gpio_default_config.PHData);
#endif
#if GD32_HAS_GPIOI
  gpio_init(GPIOI, &gpio_default_config.PIData);
#endif
#if GD32_HAS_GPIOJ
  gpio_init(GPIOJ, &gpio_default_config.PJData);
#endif
#if GD32_HAS_GPIOK
  gpio_init(GPIOK, &gpio_default_config.PKData);
#endif
}

#else //Other than STM32F1/F3 series

/**
 * @brief   Type of STM32 GPIO port setup.
 */
typedef struct {
  uint32_t              moder;
  uint32_t              otyper;
  uint32_t              ospeedr;
  uint32_t              pupdr;
  uint32_t              odr;
  uint32_t              afrl;
  uint32_t              afrh;
} gpio_setup_t;

/**
 * @brief   Type of STM32 GPIO initialization data.
 */
typedef struct {
#if STM32_HAS_GPIOA || defined(__DOXYGEN__)
  gpio_setup_t          PAData;
#endif
#if STM32_HAS_GPIOB || defined(__DOXYGEN__)
  gpio_setup_t          PBData;
#endif
#if STM32_HAS_GPIOC || defined(__DOXYGEN__)
  gpio_setup_t          PCData;
#endif
#if STM32_HAS_GPIOD || defined(__DOXYGEN__)
  gpio_setup_t          PDData;
#endif
#if STM32_HAS_GPIOE || defined(__DOXYGEN__)
  gpio_setup_t          PEData;
#endif
#if STM32_HAS_GPIOF || defined(__DOXYGEN__)
  gpio_setup_t          PFData;
#endif
#if STM32_HAS_GPIOG || defined(__DOXYGEN__)
  gpio_setup_t          PGData;
#endif
#if STM32_HAS_GPIOH || defined(__DOXYGEN__)
  gpio_setup_t          PHData;
#endif
#if STM32_HAS_GPIOI || defined(__DOXYGEN__)
  gpio_setup_t          PIData;
#endif
#if STM32_HAS_GPIOJ || defined(__DOXYGEN__)
  gpio_setup_t          PJData;
#endif
#if STM32_HAS_GPIOK || defined(__DOXYGEN__)
  gpio_setup_t          PKData;
#endif
} gpio_config_t;

/**
 * @brief   STM32 GPIO static initialization data.
 */
static const gpio_config_t gpio_default_config = {
#if STM32_HAS_GPIOA
  {VAL_GPIOA_MODER, VAL_GPIOA_OTYPER, VAL_GPIOA_OSPEEDR, VAL_GPIOA_PUPDR,
   VAL_GPIOA_ODR,   VAL_GPIOA_AFRL,   VAL_GPIOA_AFRH},
#endif
#if STM32_HAS_GPIOB
  {VAL_GPIOB_MODER, VAL_GPIOB_OTYPER, VAL_GPIOB_OSPEEDR, VAL_GPIOB_PUPDR,
   VAL_GPIOB_ODR,   VAL_GPIOB_AFRL,   VAL_GPIOB_AFRH},
#endif
#if STM32_HAS_GPIOC
  {VAL_GPIOC_MODER, VAL_GPIOC_OTYPER, VAL_GPIOC_OSPEEDR, VAL_GPIOC_PUPDR,
   VAL_GPIOC_ODR,   VAL_GPIOC_AFRL,   VAL_GPIOC_AFRH},
#endif
#if STM32_HAS_GPIOD
  {VAL_GPIOD_MODER, VAL_GPIOD_OTYPER, VAL_GPIOD_OSPEEDR, VAL_GPIOD_PUPDR,
   VAL_GPIOD_ODR,   VAL_GPIOD_AFRL,   VAL_GPIOD_AFRH},
#endif
#if STM32_HAS_GPIOE
  {VAL_GPIOE_MODER, VAL_GPIOE_OTYPER, VAL_GPIOE_OSPEEDR, VAL_GPIOE_PUPDR,
   VAL_GPIOE_ODR,   VAL_GPIOE_AFRL,   VAL_GPIOE_AFRH},
#endif
#if STM32_HAS_GPIOF
  {VAL_GPIOF_MODER, VAL_GPIOF_OTYPER, VAL_GPIOF_OSPEEDR, VAL_GPIOF_PUPDR,
   VAL_GPIOF_ODR,   VAL_GPIOF_AFRL,   VAL_GPIOF_AFRH},
#endif
#if STM32_HAS_GPIOG
  {VAL_GPIOG_MODER, VAL_GPIOG_OTYPER, VAL_GPIOG_OSPEEDR, VAL_GPIOG_PUPDR,
   VAL_GPIOG_ODR,   VAL_GPIOG_AFRL,   VAL_GPIOG_AFRH},
#endif
#if STM32_HAS_GPIOH
  {VAL_GPIOH_MODER, VAL_GPIOH_OTYPER, VAL_GPIOH_OSPEEDR, VAL_GPIOH_PUPDR,
   VAL_GPIOH_ODR,   VAL_GPIOH_AFRL,   VAL_GPIOH_AFRH},
#endif
#if STM32_HAS_GPIOI
  {VAL_GPIOI_MODER, VAL_GPIOI_OTYPER, VAL_GPIOI_OSPEEDR, VAL_GPIOI_PUPDR,
   VAL_GPIOI_ODR,   VAL_GPIOI_AFRL,   VAL_GPIOI_AFRH},
#endif
#if STM32_HAS_GPIOJ
  {VAL_GPIOJ_MODER, VAL_GPIOJ_OTYPER, VAL_GPIOJ_OSPEEDR, VAL_GPIOJ_PUPDR,
   VAL_GPIOJ_ODR,   VAL_GPIOJ_AFRL,   VAL_GPIOJ_AFRH},
#endif
#if STM32_HAS_GPIOK
  {VAL_GPIOK_MODER, VAL_GPIOK_OTYPER, VAL_GPIOK_OSPEEDR, VAL_GPIOK_PUPDR,
   VAL_GPIOK_ODR,   VAL_GPIOK_AFRL,   VAL_GPIOK_AFRH}
#endif
};

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

static void gpio_init(stm32_gpio_t *gpiop, const gpio_setup_t *config) {

  gpiop->OTYPER  = config->otyper;
  gpiop->OSPEEDR = config->ospeedr;
  gpiop->PUPDR   = config->pupdr;
  gpiop->ODR     = config->odr;
  gpiop->AFRL    = config->afrl;
  gpiop->AFRH    = config->afrh;
  gpiop->MODER   = config->moder;
}

static void stm32_gpio_init(void) {

  /* Enabling GPIO-related clocks, the mask comes from the
     registry header file.*/
#if defined(STM32H7)
#if !EXT_FLASH_SIZE_MB // if we have external flash resetting GPIO might disable all comms with it
  rccResetAHB4(STM32_GPIO_EN_MASK);
#endif
  rccEnableAHB4(STM32_GPIO_EN_MASK, true);
#elif defined(STM32F3)
  rccResetAHB(STM32_GPIO_EN_MASK);
  rccEnableAHB(STM32_GPIO_EN_MASK, true);
#elif defined(STM32G4) || defined(STM32L4) || defined(STM32L4PLUS)
  rccResetAHB2(STM32_GPIO_EN_MASK);
  rccEnableAHB2(STM32_GPIO_EN_MASK, true);
#else
  rccResetAHB1(STM32_GPIO_EN_MASK);
  rccEnableAHB1(STM32_GPIO_EN_MASK, true);
#endif

  /* Initializing all the defined GPIO ports.*/
#if STM32_HAS_GPIOA
  gpio_init(GPIOA, &gpio_default_config.PAData);
#endif
#if STM32_HAS_GPIOB
  gpio_init(GPIOB, &gpio_default_config.PBData);
#endif
#if STM32_HAS_GPIOC
  gpio_init(GPIOC, &gpio_default_config.PCData);
#endif
#if STM32_HAS_GPIOD
  gpio_init(GPIOD, &gpio_default_config.PDData);
#endif
#if STM32_HAS_GPIOE
  gpio_init(GPIOE, &gpio_default_config.PEData);
#endif
#if STM32_HAS_GPIOF
  gpio_init(GPIOF, &gpio_default_config.PFData);
#endif
#if STM32_HAS_GPIOG
  gpio_init(GPIOG, &gpio_default_config.PGData);
#endif
#if STM32_HAS_GPIOH
  gpio_init(GPIOH, &gpio_default_config.PHData);
#endif
#if STM32_HAS_GPIOI
  gpio_init(GPIOI, &gpio_default_config.PIData);
#endif
#if STM32_HAS_GPIOJ
  gpio_init(GPIOJ, &gpio_default_config.PJData);
#endif
#if STM32_HAS_GPIOK
  gpio_init(GPIOK, &gpio_default_config.PKData);
#endif
}

#endif //!STM32F100_MCUCONF

/**
 * @brief   Early initialization code.
 * @details This initialization must be performed just after stack setup
 *          and before any other initialization.
 *
 * You must not rely on: 1) BSS variables being cleared 2) DATA Variables being initialized 3) RAM functions to be in RAM
 * You can rely on: 1) const variables or tables 2) flash code 3) automatic variables
 */
void __early_init(void) {
#if defined(GD32H7)
  /* GD32's clock tree is brought up later, from hal_lld_init() (see
     GD32H73x_75x/hal_lld.c gd32_clock_init()). */
  gd32_gpio_init();

  // ensure ITCM and DTCM are enabled. These could be disabled by the px4
  // bootloader
  SCB->ITCMCR |= 1; // ITCM enable
  SCB->DTCMCR |= 1; // DTCM enable

  /*
   * GD32H7 ships with ITCM and DTCM ECC enabled by option byte, so every
   * TCM word must be written once before it can be read. crt0 only writes
   * the .fastramfunc and .ramdata sections, leaving the rest uninitialised.
   *
   * volatile stops gcc turning these loops into memset() calls, which the
   * linker places in ITCM, i.e. in the memory being initialised here.
   * Stacks live in AXI SRAM, so zeroing DTCM is safe.
   */
#if !defined(HAL_BOOTLOADER_BUILD)
  {
    volatile uint32_t *p;
    for (p = (volatile uint32_t *)0x00000000U;
         p < (volatile uint32_t *)0x00010000U; p++) {
      *p = 0; // ITCM, 64K
    }
    for (p = (volatile uint32_t *)0x20000000U;
         p < (volatile uint32_t *)0x20020000U; p++) {
      *p = 0; // DTCM, 128K
    }
  }
#endif

  /*
   * Cortex-M7 can speculatively prefetch into GD32H7's unclocked
   * OSPI/EXMC external-memory space, stalling the AHB bus forever.
   * Mirrors GD32H73x_75x_Firmware_Library/Template/main.c's mpu_config().
   */
  gd32_lld_early_init();

  // disable cache on configured regions so they can be used for DMA
  // this requires some coordination with the memory map in the MCU configuration script
#ifdef GD32_NOCACHE_MPU_REGION_1
  mpuConfigureRegion(GD32_NOCACHE_MPU_REGION_1,
                     GD32_NOCACHE_MPU_REGION_1_BASE,
                     MPU_RASR_ATTR_AP_RW_RW |
                     MPU_RASR_ATTR_NON_CACHEABLE |
                     GD32_NOCACHE_MPU_REGION_1_SIZE |
                     MPU_RASR_ENABLE);
#endif
#ifdef GD32_NOCACHE_MPU_REGION_2
  mpuConfigureRegion(GD32_NOCACHE_MPU_REGION_2,
                     GD32_NOCACHE_MPU_REGION_2_BASE,
                     MPU_RASR_ATTR_AP_RW_RW |
                     MPU_RASR_ATTR_NON_CACHEABLE |
                     GD32_NOCACHE_MPU_REGION_2_SIZE |
                     MPU_RASR_ENABLE);
#endif

#else
#if !defined(STM32F1)
  stm32_gpio_init();
#endif
#if !HAL_XIP_ENABLED || defined(HAL_FORCE_CLOCK_INIT)
  // if running from external flash then the clocks must not be reset - instead rely on the bootloader to setup
  stm32_clock_init();
#endif
#endif
#if defined(HAL_DISABLE_DCACHE)
  SCB_DisableDCache();
#endif
#if defined(STM32H7)

  // ensure ITCM and DTCM are enabled. These could be disabled by the px4
  // bootloader
  SCB->ITCMCR |= 1; // ITCM enable
  SCB->DTCMCR |= 1; // DTCM enable

#ifdef STM32_NOCACHE_MPU_REGION_1
  // disable cache on configured regions so they can be used for DMA
  // this requires some coordination with the memory map in the MCU configuration script
  mpuConfigureRegion(STM32_NOCACHE_MPU_REGION_1,
                     STM32_NOCACHE_MPU_REGION_1_BASE,
                     MPU_RASR_ATTR_AP_RW_RW |
                     MPU_RASR_ATTR_NON_CACHEABLE |
                     STM32_NOCACHE_MPU_REGION_1_SIZE |
                     MPU_RASR_ENABLE);
#endif
#ifdef STM32_NOCACHE_MPU_REGION_2
  mpuConfigureRegion(STM32_NOCACHE_MPU_REGION_2,
                     STM32_NOCACHE_MPU_REGION_2_BASE,
                     MPU_RASR_ATTR_AP_RW_RW |
                     MPU_RASR_ATTR_NON_CACHEABLE |
                     STM32_NOCACHE_MPU_REGION_2_SIZE |
                     MPU_RASR_ENABLE);
#endif
#if defined(DUAL_CORE)
  stm32_disable_cm4_core(); // disable second core
#endif
#endif
}

void __late_init(void) {
  halInit();
  chSysInit();

  /*
   * Initialize RNG
   */
#if HAL_USE_HW_RNG && defined(RNG)
  rccEnableAHB2(RCC_AHB2ENR_RNGEN, 0);
  RNG->CR |= RNG_CR_IE;
  RNG->CR |= RNG_CR_RNGEN;
#endif

  stm32_watchdog_save_reason();
#ifndef HAL_BOOTLOADER_BUILD
  stm32_watchdog_clear_reason();
#endif
#if CH_CFG_USE_HEAP == TRUE
  malloc_init();
#endif
#ifdef HAL_USB_PRODUCT_ID
  setup_usb_strings();
#endif

#ifdef HAL_FLASH_SET_NRST_MODE
  // ensure NRST_MODE is set correctly
  stm32_flash_set_NRST_MODE(HAL_FLASH_SET_NRST_MODE);
#endif
}

#if HAL_USE_SDC || defined(__DOXYGEN__)
/**
 * @brief   SDC card detection.
 */
bool sdc_lld_is_card_inserted(SDCDriver *sdcp) {
    (void)sdcp;
    return true;
}

/**
 * @brief   SDC card write protection detection.
 */
bool sdc_lld_is_write_protected(SDCDriver *sdcp) {

  (void)sdcp;
  return false;
}
#endif /* HAL_USE_SDC */

#if HAL_USE_MMC_SPI || defined(__DOXYGEN__)
/**
 * @brief   MMC_SPI card detection.
 */
bool mmc_lld_is_card_inserted(MMCDriver *mmcp) {
  (void)mmcp;
  /* TODO: Fill the implementation.*/
  return true;
}

/**
 * @brief   MMC_SPI card write protection detection.
 */
bool mmc_lld_is_write_protected(MMCDriver *mmcp) {
  (void)mmcp;
  /* TODO: Fill the implementation.*/
  return false;
}
#endif

/**
 * @brief   Board-specific initialization code.
 * @todo    Add your board-specific code, if any.
 */
void boardInit(void) {
  HAL_BOARD_INIT_HOOK_CALL
}
