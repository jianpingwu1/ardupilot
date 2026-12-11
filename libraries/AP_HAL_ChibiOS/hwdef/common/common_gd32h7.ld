/*
    ChibiOS - Copyright (C) 2006..2015 Giovanni Di Sirio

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
    this file is included by the board specific ldscript.ld which is
    generated from hwdef.dat

    GD32H7 runs from internal flash, but that flash refills a 32 byte cache
    line in about 317 core cycles, roughly 30x slower than STM32H7. Hot code
    is therefore relocated into ITCM and AXI SRAM at boot, using the same
    four area crt0 mechanism the external flash boards use.

    Derived from common_extf.ld. The differences are: default_flash is
    internal flash, the vector table stays in flash instead of being copied
    to RAM, and the ChibiOS DMA driver object is gd32_dma rather than
    stm32_dma.
*/

/* RAM region to be used for fast code. */
REGION_ALIAS("FASTCODE_RAM", flashram)

/* stacks live in ram0 next to the heap, as on the STM32 boards, so that all
   of flashram is available for .ramfunc. DTCM is not an option here:
   __early_init() zeroes all of it for ECC, destroying any stack placed there. */
/* RAM region to be used for Main stack. This stack accommodates the processing
   of all exceptions and interrupts*/
REGION_ALIAS("MAIN_STACK_RAM", ram0);

/* RAM region to be used for the process stack. This is the stack used by
   the main() function.*/
REGION_ALIAS("PROCESS_STACK_RAM", ram0);

/* RAM region to be used for data segment.*/
REGION_ALIAS("DATA_RAM", ram0);

/* RAM region to be used for BSS segment.*/
REGION_ALIAS("BSS_RAM", ram0);

/* RAM region to be used for the default heap.*/
REGION_ALIAS("HEAP_RAM", ram0);

/* The ChibiOS crt code looks at all of the __ramx_xxxx__ sections
   it will copy from __ramx_init_text__ to __ramx_init__ until __ramx_clear__ is hit
   it will then clear from __ramx_clear__ to __ramx_no_init__
   the number of areas actually used is determined by CRT0_AREAS_NUMBER
 */

/* AXI */
__ram0_start__          = ORIGIN(ram0);
__ram0_size__           = LENGTH(ram0);
__ram0_end__            = __ram0_start__ + __ram0_size__;

/* AXI for RAM functions */
__ram1_start__          = ORIGIN(flashram);
__ram1_size__           = LENGTH(flashram);
__ram1_end__            = __ram1_start__ + __ram1_size__;

/* DTCM */
__ram2_start__          = ORIGIN(dataram);
__ram2_size__           = LENGTH(dataram);
__ram2_end__            = __ram2_start__ + __ram2_size__;

/* ITCM for RAM functions */
__ram3_start__          = ORIGIN(instram);
__ram3_size__           = LENGTH(instram);
__ram3_end__            = __ram3_start__ + __ram3_size__;

ENTRY(Reset_Handler)

SECTIONS
{
    . = 0;
    _text = .;

    /* Vector table stays in flash, CRT0_INIT_VECTORS is FALSE */
    vectors : ALIGN(1024) SUBALIGN(16)
    {
        KEEP(*(.vectors))
    } > default_flash

    constructors : ALIGN(4) SUBALIGN(4)
    {
        __init_array_base__ = .;
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array))
        __init_array_end__ = .;
    } > default_flash

    destructors : ALIGN(4) SUBALIGN(4)
    {
        __fini_array_base__ = .;
        KEEP(*(.fini_array))
        KEEP(*(SORT(.fini_array.*)))
        __fini_array_end__ = .;
    } > default_flash

    /* INSTRUCTION_RAM area is fast-access ITCM used for RAM-based code, 64k on GD32H7 */
    .fastramfunc : ALIGN(4) SUBALIGN(4)
    {
        . = ALIGN(4);
        __ram3_init_text__ = LOADADDR(.fastramfunc);
        __ram3_init__ = .;
        /* ChibiOS won't boot unless some of these are excluded.
           board.o must stay in flash, __early_init() zeroes ITCM. */
        EXCLUDE_FILE (*vectors.o *crt0_v7m.o *crt1.o *board.o *chprintf.o)
        /* performance critical sections of ChibiOS */
        *libch.a:ch*.*(.text*)
        *libch.a:nvic.*(.text*)
        *libch.a:bouncebuffer.*(.text*)
        *libch.a:stm32_util.*(.text*)
        *libch.a:gd32_dma.*(.text*)
        *libch.a:memstreams.*(.text*)
        *libch.a:malloc.*(.text*)
        *libch.a:hrt.*(.text*)
        /* Measured: moving the SD-card and PAL paths out of ITCM cost 31us per
           loop, so everything else here stays. pwm is deliberately not excluded,
           pwmEnableChannel() sits on the motors_output path. hal_lld.o must stay
           in flash, __early_init() calls gd32_lld_early_init() before crt0 has
           filled ITCM. */
        *libch.a:hal*.*(EXCLUDE_FILE (*hal_lld.o *hal_adc*.o *hal_icu*.o *hal_eicu*.o *hal_gpt*.o *hal_can*.o) .text*)
        /* a selection of performance critical functions driven CPUInfo results */
        lib/lib*.a:Semaphores.*(.text*)
        lib/lib*.a:AP_Math.*(.text*)
        lib/lib*.a:vector3.*(.text*)
        lib/lib*.a:matrix3.*(.text*)
        /* Moving these out of the cacheable AXI-SRAM frees I-Cache for the EKF,
           which measurably gained more than these files did themselves.
           They also match in .ramfunc below, but .fastramfunc is placed first
           so ld claims them here. Take .text only, rodata stays in .ramfunc. */
        lib/lib*.a:AP_MotorsMatrix.*(.text*)
        lib/lib*.a:AP_MotorsMulticopter.*(.text*)
        lib/lib*.a:AP_Motors_Class.*(.text*)
        lib/lib*.a:AP_Motors_Thrust_Linearization.*(.text*)
        lib/lib*.a:AC_PID*.*(.text*)
        /* only used on debug builds, release links libc_nano instead */
        *libg_nano.a:*memset*(.text*)
        *libg_nano.a:*memcpy*(.text*)
        *libm.a:*(.text*)
        *libc_nano.a:*memcpy*(.text*)
        /* memset must stay in flash. crt1.c's __init_ram_areas() zeroing loop is
           turned into a memset() call by -Os, and it runs for areas 0..2 before
           ITCM (area 3) has been filled. */
        *libgcc.a:*(.text*)
        *(.fastramfunc)
        . = ALIGN(4);
    } > instram AT > default_flash

    .ram3 (NOLOAD) : ALIGN(4)
    {
        . = ALIGN(4);
        __ram3_clear__ = .;
        . = ALIGN(4);
        __ram3_noinit__ = .;
        . = ALIGN(4);
        __ram3_free__ = .;
        . = ALIGN(4);
    } > instram

    /* FLASH_RAM area is primarily used for RAM-based code and data, 384k allocation on GD32H7 */
    .ramfunc : ALIGN(4) SUBALIGN(4)
    {
        . = ALIGN(4);
        __ram1_init_text__ = LOADADDR(.ramfunc);
        __ram1_init__ = .;
        /* ChibiOS won't boot unless these are excluded */
        EXCLUDE_FILE (*vectors.o *crt0_v7m.o *crt1.o *board.o)
        /* a selection of larger performance critical functions */
        lib/lib*.a:*Filter.*(.text* .rodata*)
        lib/lib*.a:*Filter2p.*(.text* .rodata*)
        lib/lib*.a:SPIDevice.*(.text* .rodata*)
        lib/lib*.a:I2CDevice.*(.text* .rodata*)
        lib/lib*.a:UARTDriver.*(.text* .rodata*)
        lib/lib*.a:Util.*(.text* .rodata*)
        lib/lib*.a:Device.*(.text* .rodata*)
        lib/lib*.a:Scheduler.*(.text* .rodata*)
        lib/lib*.a:AP_Scheduler.*(.text* .rodata*)
        lib/lib*.a:shared_dma.*(.text* .rodata*)
        lib/lib*.a:RingBuffer.*(.text* .rodata*)
        lib/lib*.a:crc.*(.text* .rodata*)
        /* the loop-rate paths below take .text only; their rodata is collected
           at the end of this section so that the code stays contiguous. */
        lib/lib*.a:matrixN.*(.text*)
        lib/lib*.a:matrix_alg.*(.text*)
        lib/lib*.a:AP_NavEKF3*.*(.text*)
        lib/lib*.a:AP_NavEKF_*.*(.text*)
        lib/lib*.a:EKF*.*(.text*)
        /* AP_AHRS is the entry point into the EKF, keep it next to it */
        lib/lib*.a:AP_AHRS*.*(.text*)
        /* IMU front end, backend and only the IMU drivers fitted to GD32H7 boards,
           add new drivers here. Of tempcal only the per-sample const correct_*()
           path is hot, its learning code and the logging/ExternalAHRS files are not. */
        lib/lib*.a:AP_InertialSensor.*(.text*)
        lib/lib*.a:AP_InertialSensor_Backend.*(.text*)
        lib/lib*.a:AP_InertialSensor_Invensensev3.*(.text*)
        lib/lib*.a:AP_InertialSensor_BMI088.*(.text*)
        lib/lib*.a:AP_InertialSensor_tempcal.*(.text._ZNK22AP_InertialSensor_TCal*)
        lib/lib*.a:AC_AttitudeControl*.*(.text*)
        lib/lib*.a:AC_PID*.*(.text*)
        /* multicopter output path, the frames we do not build are left in flash */
        lib/lib*.a:AP_MotorsMatrix.*(.text*)
        lib/lib*.a:AP_MotorsMulticopter.*(.text*)
        lib/lib*.a:AP_Motors_Class.*(.text*)
        lib/lib*.a:AP_Motors_Thrust_Linearization.*(.text*)
        lib/lib*.a:AC_PosControl*.*(.text*)
        lib/lib*.a:AC_WPNav*.*(.text* .rodata*)
        lib/lib*.a:AC_Loiter.*(.text* .rodata*)
        lib/lib*.a:AP_InertialNav.*(.text* .rodata*)
        lib/lib*.a:SCurve.*(.text* .rodata*)
        /* AP_Math and AP_Common members the AP_Math.* pattern cannot reach.
           location.cpp and Location.cpp are two different files, the archive
           member match is case sensitive so both spellings are needed. */
        lib/lib*.a:location.*(.text* .rodata*)
        lib/lib*.a:control.*(.text* .rodata*)
        lib/lib*.a:Location.*(.text* .rodata*)
        /* EKF3 frame bookkeeping, the accessors are already inlined into the EKF */
        lib/lib*.a:AP_DAL*.*(.text*)
        /* the trailing wildcard is needed to reach RC_Channels.cpp, the archive
           member match is anchored so RC_Channel.* alone misses it */
        lib/lib*.a:RC_Channel*.*(.text* .rodata*)
        /* SRV_Channels sits between AP_Motors and RCOutput on the output path */
        lib/lib*.a:SRV_Channel*.*(.text* .rodata*)
        lib/lib*.a:RCInput.*(.text* .rodata*)
        /* RCININT edge ISR path only, EICU setup code stays in flash */
        *libch.a:hal_eicu_lld.o(.text.eicu_lld_serve_interrupt)
        lib/lib*.a:SoftSigReaderInt.*(.text*)
        lib/lib*.a:RCOutput.*(.text* .rodata*)
        /* RCOutput_bdshot is not reached by RCOutput.* above. Its per-frame functions are
           marked __RAMFUNC__ in the source, take its decode tables here. */
        lib/lib*.a:RCOutput_bdshot.*(.rodata*)
        /* bdshot telemetry update, called per frame per channel from the rcout thread */
        lib/lib*.a:AP_ESC_Telem.*(.text._ZN12AP_ESC_Telem10update_rpmEhff .text._ZN12AP_ESC_Telem17update_telem_dataEhRKN20AP_ESC_Telem_Backend13TelemetryDataEt)
        lib/lib*.a:AP_ESC_Telem_Backend.*(.text._ZN20AP_ESC_Telem_Backend10update_rpmEhff .text._ZN20AP_ESC_Telem_Backend17update_telem_dataEhRKNS_13TelemetryDataEt)
        lib/lib*.a:AP_Compass_Backend.*(.text* .rodata*)
        /* sensor front ends only, the individual drivers stay in flash because
           only one of each is ever probed and they are not on the fast path */
        lib/lib*.a:AP_Baro.*(.text* .rodata*)
        lib/lib*.a:AP_Baro_Backend.*(.text* .rodata*)
        lib/lib*.a:AP_Baro_atmosphere.*(.text* .rodata*)
        /* AP_RangeFinder and AP_SurfaceDistance are left in flash: no GD32H7
           board wires a rangefinder yet, so surface tracking never runs. */
        lib/lib*.a:AP_GPS.*(.text* .rodata*)
        lib/lib*.a:AP_RCProtocol_Backend.*(.text* .rodata*)
        lib/lib*.a:AP_RCProtocol.*(.text* .rodata*)
        lib/lib*.a:AP_RCProtocol_CRSF.*(.text* .rodata*)
        lib/lib*.a:AP_RCTelemetry.*(.text* .rodata*)
        lib/lib*.a:AP_CRSF_Telem.*(.text* .rodata*)
        lib/lib*.a:vector2.*(.text* .rodata*)
        lib/lib*.a:quaternion.*(.text* .rodata*)
        lib/lib*.a:polygon.*(.text* .rodata*)
        lib/lib*.a:flash.*(.text* .rodata*) /* flash ops in RAM so that both banks can be erased */
        /* AP_Logger::periodic_tasks() runs at loop rate. Only the SD-card
           backend is taken; AP_Logger_MAVLink* is log download, not hot. */
        lib/lib*.a:LogFile.*(.text*)
        lib/lib*.a:AP_Logger.*(.text*)
        lib/lib*.a:AP_Logger_Backend.*(.text*)
        lib/lib*.a:AP_Logger_File.*(.text*)
        lib/lib*.a:LoggerMessageWriter.*(.text*)
        /* GCS::update_send()/update_receive() both run at loop rate.
           GCS_MAVLink rodata holds the message CRC table, hit on every packet. */
        lib/lib*.a:GCS_Common.*(.text*)
        lib/lib*.a:GCS_MAVLink.*(.text* .rodata*)
        lib/lib*.a:MAVLink_routing.*(.text*)
        /* vehicle objects are not archived, they keep their directory prefix.
           Copter.* takes text only, its rodata task table lives in .ramdata. */
        ArduCopter/Copter.*(.text*)
        /* Log.* rodata is the LogStructure table, consulted on every log write;
           it is large so it goes to .ramdata rather than here. */
        ArduCopter/Log.*(.text*)
        ArduCopter/GCS_Mavlink.*(.text*)
        ArduCopter/mode.*(.text* .rodata*)
        ArduCopter/mode_stabilize.*(.text* .rodata*)
        ArduCopter/mode_althold.*(.text* .rodata*)
        ArduCopter/mode_loiter.*(.text* .rodata*)
        ArduCopter/Attitude.*(.text* .rodata*)
        ArduCopter/inertia.*(.text* .rodata*)
        ArduCopter/motors.*(.text* .rodata*)
        ArduCopter/land_detector.*(.text* .rodata*)
        ArduCopter/crash_check.*(.text* .rodata*)
        ArduCopter/sensors.*(.text* .rodata*)
        /* read_radio() dominates rc_loop(), RC_Channel* alone does not reach it */
        ArduCopter/radio.*(.text* .rodata*)
        /* update_home_from_EKF() runs every loop */
        ArduCopter/commands.*(.text* .rodata*)
        /* AP_Vehicle rodata is the scheduler task table, it goes to .ramdata */
        lib/lib*.a:AP_Vehicle.*(.text*)
        /* AC_PrecLand is left in flash: no GD32H7 board has a landing target
           sensor, so it never runs. */
        lib/lib*.a:GCS_Param.*(.text* .rodata*)
        lib/lib*.a:GCS_Signing.*(.text* .rodata*)
        lib/lib*.a:GCS_Fence.*(.text* .rodata*)
        lib/lib*.a:GCS_Rally.*(.text* .rodata*)
        ArduCopter/ekf_check.*(.text* .rodata*)
        /* rodata of the loop-rate paths, grouped after all text. It must stay
           in cacheable AXI-SRAM: DTCM has a wait state and bypasses the
           D-Cache, which measurably slowed the PID and motor output paths. */
        lib/lib*.a:matrixN.*(.rodata*)
        lib/lib*.a:matrix_alg.*(.rodata*)
        lib/lib*.a:AP_NavEKF3*.*(.rodata*)
        lib/lib*.a:AP_NavEKF_*.*(.rodata*)
        lib/lib*.a:EKF*.*(.rodata*)
        lib/lib*.a:AP_AHRS*.*(.rodata*)
        lib/lib*.a:AP_InertialSensor.*(.rodata*)
        lib/lib*.a:AP_InertialSensor_Backend.*(.rodata*)
        lib/lib*.a:AP_InertialSensor_Invensensev3.*(.rodata*)
        lib/lib*.a:AP_InertialSensor_BMI088.*(.rodata*)
        lib/lib*.a:AP_DAL*.*(.rodata*)
        lib/lib*.a:AC_AttitudeControl*.*(.rodata*)
        lib/lib*.a:AC_PID*.*(.rodata*)
        lib/lib*.a:AC_PosControl*.*(.rodata*)
        lib/lib*.a:AP_MotorsMatrix.*(.rodata*)
        lib/lib*.a:AP_MotorsMulticopter.*(.rodata*)
        lib/lib*.a:AP_Motors_Class.*(.rodata*)
        lib/lib*.a:AP_Motors_Thrust_Linearization.*(.rodata*)
        *(.ramfunc*)
        . = ALIGN(4);
    } > flashram AT > default_flash

    .ram1 (NOLOAD) : ALIGN(4)
    {
        . = ALIGN(4);
        __ram1_clear__ = .;
        . = ALIGN(4);
        __ram1_noinit__ = .;
        . = ALIGN(4);
        __ram1_free__ = .;
        . = ALIGN(4);
    } > flashram

    /* DATA_RAM area is DTCM primarily used for RAM-based data, e.g. vtables */
    .ramdata : ALIGN(4)
    {
        . = ALIGN(4);
        __ram2_init_text__ = LOADADDR(.ramdata);
        __ram2_init__ = .;
        /* ChibiOS won't boot unless these are excluded */
        EXCLUDE_FILE (*vectors.o *crt0_v7m.o *crt1.o *board.o)
        /* performance critical sections of ChibiOS */
        *libch.a:ch*.*(.rodata*)
        *libch.a:nvic.*(.rodata*)
        *libch.a:bouncebuffer.*(.rodata*)
        *libch.a:stm32_util.*(.rodata*)
        *libch.a:gd32_dma.*(.rodata*)
        *libch.a:memstreams.*(.rodata*)
        *libch.a:malloc.*(.rodata*)
        *libch.a:hrt.*(.rodata*)
        /* same exclusions as .fastramfunc above */
        *libch.a:hal*.*(EXCLUDE_FILE (*hal_lld.o *hal_adc*.o *hal_icu*.o *hal_eicu*.o *hal_gpt*.o *hal_can*.o) .rodata*)
        /* a selection of performance critical functions driven CPUInfo results */
        lib/lib*.a:Semaphores.*(.rodata*)
        lib/lib*.a:AP_Math.*(.rodata*)
        lib/lib*.a:vector3.*(.rodata*)
        lib/lib*.a:matrix3.*(.rodata*)
        *libm.a:*(.rodata*)
        /* bulk tables that would otherwise thrash the 16K D-Cache; small hot
           rodata is deliberately left in cacheable AXI-SRAM instead. */
        lib/lib*.a:AP_Logger.*(.rodata*)
        lib/lib*.a:AP_Logger_Backend.*(.rodata*)
        lib/lib*.a:AP_Logger_File.*(.rodata*)
        lib/lib*.a:LoggerMessageWriter.*(.rodata*)
        lib/lib*.a:GCS_Common.*(.rodata*)
        /* scheduler task table, walked on every loop iteration */
        AntennaTracker/Tracker.*(.rodata*)
        /* AP_Vehicle.cpp is archived, the directory-prefixed form never matched it */
        lib/lib*.a:AP_Vehicle.*(.rodata*)
        ArduCopter/Copter.*(.rodata*)
        ArduCopter/Log.*(.rodata*)
        ArduCopter/GCS_Mavlink.*(.rodata*)
        ArduPlane/ArduPlane.*(.rodata*)
        ArduSub/ArduSub.*(.rodata*)
        Blimp/Blimp.*(.rodata*)
        Rover/Rover.*(.rodata*)
        *(.ramdata*)
        . = ALIGN(4);
    } > dataram AT > default_flash

    .ram2 (NOLOAD) : ALIGN(4)
    {
        . = ALIGN(4);
        __ram2_clear__ = .;
        . = ALIGN(4);
        __ram2_noinit__ = .;
        . = ALIGN(4);
        __ram2_free__ = .;
        . = ALIGN(4);
    } > dataram

    .text : ALIGN(4) SUBALIGN(4)
    {
        /* we want app_descriptor near the start of flash so a false
           positive isn't found by the bootloader (eg. ROMFS) */
        KEEP(*libch.a:vectors.o);
        KEEP(*libch.a:crt0_v7m.o);
        KEEP(*libch.a:crt1.o);
        KEEP(*libch.a:board.o);
        KEEP(*(.apsec_data));
        KEEP(*(.app_descriptor));
        *(.text)
        *(.text.*)
        *(.rodata)
        *(.rodata.*)
        *(.glue_7t)
        *(.glue_7)
        *(.gcc*)
    } > default_flash

    .ARM.extab :
    {
        *(.ARM.extab* .gnu.linkonce.armextab.*)
    } > default_flash

    .ARM.exidx : {
        __exidx_start = .;
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
        __exidx_end = .;
     } > default_flash

    .eh_frame_hdr :
    {
        *(.eh_frame_hdr)
    } > default_flash

    .eh_frame : ONLY_IF_RO
    {
        *(.eh_frame)
    } > default_flash

    .textalign : ONLY_IF_RO
    {
        . = ALIGN(8);
    } > default_flash

    /* Legacy symbol, not used anywhere.*/
    . = ALIGN(4);
    PROVIDE(_etext = .);

    /* Special section for exceptions stack.*/
    .mstack :
    {
        . = ALIGN(8);
        __main_stack_base__ = .;
        . += __main_stack_size__;
        . = ALIGN(8);
        __main_stack_end__ = .;
    } > MAIN_STACK_RAM

    /* Special section for process stack.*/
    .pstack :
    {
        __process_stack_base__ = .;
        __main_thread_stack_base__ = .;
        . += __process_stack_size__;
        . = ALIGN(8);
        __process_stack_end__ = .;
        __main_thread_stack_end__ = .;
    } > PROCESS_STACK_RAM

    .data : ALIGN(4)
    {
        . = ALIGN(4);
        PROVIDE(_textdata = LOADADDR(.data));
        PROVIDE(_data = .);
        __textdata_base__ = LOADADDR(.data);
        __data_base__ = .;
        *(.data)
        *(.data.*)
        *(.ramtext)
        . = ALIGN(4);
        PROVIDE(_edata = .);
        __data_end__ = .;
    } > DATA_RAM AT > default_flash

    .bss (NOLOAD) : ALIGN(4)
    {
        . = ALIGN(4);
        __bss_base__ = .;
        *(.bss)
        *(.bss.*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end__ = .;
        PROVIDE(end = .);
    } > BSS_RAM

    .ram0_init : ALIGN(4)
    {
        . = ALIGN(4);
        __ram0_init_text__ = LOADADDR(.ram0_init);
        __ram0_init__ = .;
        *(.ram0_init)
        *(.ram0_init.*)
        . = ALIGN(4);
    } > ram0 AT > default_flash

    .ram0 (NOLOAD) : ALIGN(4)
    {
        . = ALIGN(4);
        __ram0_clear__ = .;
        *(.ram0_clear)
        *(.ram0_clear.*)
        . = ALIGN(4);
        __ram0_noinit__ = .;
        *(.ram0)
        *(.ram0.*)
        . = ALIGN(4);
        __ram0_free__ = .;
    } > ram0

    /* The default heap uses the (statically) unused part of a RAM section.*/
    .heap (NOLOAD) :
    {
        . = ALIGN(8);
        __heap_base__ = .;
        . = ORIGIN(HEAP_RAM) + LENGTH(HEAP_RAM);
        __heap_end__ = .;
    } > HEAP_RAM

    /* The crash log uses the unused part of a flash section.*/
    .crash_log (NOLOAD) :
    {
        . = ALIGN(32);
        __crash_log_base__ = .;
        . = ORIGIN(default_flash) + LENGTH(default_flash);
        __crash_log_end__ = .;
    } > default_flash
}
