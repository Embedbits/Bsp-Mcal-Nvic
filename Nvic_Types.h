/**
 * \defgroup Nvic Nvic
 * \brief Nvic module
 */

/**
 * \author Mr.Nobody
 * \file Nvic_Types.h
 * \ingroup Nvic
 * \brief Nested Vector Interrupt Controller (NVIC) module global types definition
 *
 * This file contains the types definitions used across the module and are
 * available for other modules through Port file.
 *
 */

#ifndef NVIC_NVIC_TYPES_H
#define NVIC_NVIC_TYPES_H
/* ============================== INCLUDES ================================== */
#include "stdint.h"                         /* Module types definition        */
#include "Stm32.h"                          /* MCU core functionality         */
/* ========================== SYMBOLIC CONSTANTS ============================ */

/** Null pointer definition */
#define NVIC_NULL_PTR                   ( ( void* ) 0u )

/** STM32C0 (Cortex-M0+) uses 2 Bits for the Priority Levels. Cortex-M0+ has
 *  no priority grouping - all priority bits are pre-emption priority. */
#define NVIC_PRIO_BITS                  ( 2u )

/* ========================== EXPORTED MACROS =============================== */

/* ============================== TYPEDEFS ================================== */

/** \brief Type signaling major version of SW module */
typedef uint8_t nvic_MajorVersion_t;


/** \brief Type signaling minor version of SW module */
typedef uint8_t nvic_MinorVersion_t;


/** \brief Type signaling patch version of SW module */
typedef uint8_t nvic_PatchVersion_t;


/** \brief Type signaling actual version of SW module */
typedef struct
{
    nvic_MajorVersion_t Major; /**< Major version */
    nvic_MinorVersion_t Minor; /**< Minor version */
    nvic_PatchVersion_t Patch; /**< Patch version */
}   nvic_ModuleVersion_t;


/** Function status enumeration */
typedef enum
{
    NVIC_FUNCTION_INACTIVE = 0u, /**< Function status is inactive */
    NVIC_FUNCTION_ACTIVE         /**< Function status is active   */
}   nvic_FunctionState_t;


/** Flag states enumeration */
typedef enum
{
    NVIC_FLAG_INACTIVE = 0u, /**< Inactive flag state */
    NVIC_FLAG_ACTIVE         /**< Active flag state   */
}   nvic_FlagState_t;


/** Type defining interrupt service routines callback's */
typedef void ( *nvic_IsrCallback_t )( void );


/** Type defining interrupt priority
 * The range of priorities is defined by count of bits by symbolic constant
 * \ref NVIC_PRIO_BITS For STM32C0 is the range 0-3
 */
typedef uint32_t nvic_IrqPrio_t;


/** Enumeration list of IRQ states */
typedef enum
{
    NVIC_IRQ_INACTIVE = 0u, /**< Interrupt vector is inactive */
    NVIC_IRQ_ACTIVE         /**< Interrupt vector is active   */
}   nvic_IrqFlag_t;


/** Enumeration used to set interrupt vector state */
typedef enum
{
    NVIC_REQUEST_ERROR = 0u, /**< Processing request failed  */
    NVIC_REQUEST_OK,         /**< Processing request succeed */
}   nvic_RequestState_t;


/**
 * \enum nvic_PeriphIrqList_t
 * \brief Enumeration list of peripheral interrupt callback's
 *
 * Value of the item is position of the interrupt in the vector table (IRQn).
 * Interrupt lines not available on the selected device are not defined, shared
 * vector positions (RCC / RCC_CRS, DMAMUX1 / DMAMUX1 with DMA1 channels 4 - 7 on
 * different STM32C0 devices) are named according to the selected device.
 * Positions 17 and 18 are reserved on all STM32C0 devices.
 */
typedef enum
{
    NVIC_PERIPH_IRQ_WWDG                   =   0u, /**< Window WatchDog Interrupt                                    */
#if defined(PWR_CR2_PVM_VDDIO2)
    NVIC_PERIPH_IRQ_PVM_VDDIO2             =   1u, /**< VDDIO2 monitor interrupt (EXTI line 34)                      */
#endif
    NVIC_PERIPH_IRQ_RTC                    =   2u, /**< RTC interrupt through the EXTI line 19 & 21                  */
    NVIC_PERIPH_IRQ_FLASH                  =   3u, /**< FLASH global Interrupt                                       */
#if defined(CRS)
    NVIC_PERIPH_IRQ_RCC_CRS                =   4u, /**< RCC global Interrupt + CRS global interrupt                  */
#else
    NVIC_PERIPH_IRQ_RCC                    =   4u, /**< RCC global Interrupt                                         */
#endif
    NVIC_PERIPH_IRQ_EXTI0_1                =   5u, /**< EXTI 0 and 1 Interrupts                                      */
    NVIC_PERIPH_IRQ_EXTI2_3                =   6u, /**< EXTI Line 2 and 3 Interrupts                                 */
    NVIC_PERIPH_IRQ_EXTI4_15               =   7u, /**< EXTI Line 4 to 15 Interrupts                                 */
#if defined(USB_DRD_FS)
    NVIC_PERIPH_IRQ_USB_DRD_FS             =   8u, /**< USB Dual Role global interrupt (combined with EXTI 33)       */
#endif
    NVIC_PERIPH_IRQ_DMA1_CHANNEL1          =   9u, /**< DMA1 Channel 1 Interrupt                                     */
    NVIC_PERIPH_IRQ_DMA1_CHANNEL2_3        =  10u, /**< DMA1 Channel 2 and Channel 3 Interrupts                      */
#if defined(DMA1_Channel6)
    NVIC_PERIPH_IRQ_DMAMUX1_DMA1_CH4_5_6_7 =  11u, /**< DMAMUX and DMA1 Channel 4 to Channel 7 Interrupts            */
#elif defined(DMA1_Channel4)
    NVIC_PERIPH_IRQ_DMAMUX1_DMA1_CH4_5     =  11u, /**< DMAMUX and DMA1 Channel 4 to Channel 5 Interrupts            */
#else
    NVIC_PERIPH_IRQ_DMAMUX1                =  11u, /**< DMAMUX Interrupts                                            */
#endif
    NVIC_PERIPH_IRQ_ADC1                   =  12u, /**< ADC1 Interrupts                                              */
    NVIC_PERIPH_IRQ_TIM1_BRK_UP_TRG_COM    =  13u, /**< TIM1 Break, Update, Trigger and Commutation Interrupts       */
    NVIC_PERIPH_IRQ_TIM1_CC                =  14u, /**< TIM1 Capture Compare Interrupt                               */
#if defined(TIM2)
    NVIC_PERIPH_IRQ_TIM2                   =  15u, /**< TIM2 global Interrupt                                        */
#endif
    NVIC_PERIPH_IRQ_TIM3                   =  16u, /**< TIM3 global Interrupt                                        */
    NVIC_PERIPH_IRQ_TIM14                  =  19u, /**< TIM14 global Interrupt                                       */
#if defined(TIM15)
    NVIC_PERIPH_IRQ_TIM15                  =  20u, /**< TIM15 global Interrupt                                       */
#endif
    NVIC_PERIPH_IRQ_TIM16                  =  21u, /**< TIM16 global Interrupt                                       */
    NVIC_PERIPH_IRQ_TIM17                  =  22u, /**< TIM17 global Interrupt                                       */
    NVIC_PERIPH_IRQ_I2C1                   =  23u, /**< I2C1 Interrupt (combined with EXTI 23)                       */
#if defined(I2C2)
    NVIC_PERIPH_IRQ_I2C2                   =  24u, /**< I2C2 Interrupt                                               */
#endif
    NVIC_PERIPH_IRQ_SPI1                   =  25u, /**< SPI1 Interrupt                                               */
#if defined(SPI2)
    NVIC_PERIPH_IRQ_SPI2                   =  26u, /**< SPI2 Interrupt                                               */
#endif
    NVIC_PERIPH_IRQ_USART1                 =  27u, /**< USART1 Interrupt                                             */
    NVIC_PERIPH_IRQ_USART2                 =  28u, /**< USART2 Interrupt                                             */
#if defined(USART3)
    NVIC_PERIPH_IRQ_USART3_4               =  29u, /**< USART3/4 global interrupt (combined with EXTI 28)            */
#endif
#if defined(FDCAN1)
    NVIC_PERIPH_IRQ_FDCAN1_IT0             =  30u, /**< FDCAN1 global Interrupt 0                                    */
    NVIC_PERIPH_IRQ_FDCAN1_IT1             =  31u, /**< FDCAN1 global Interrupt 1                                    */
#endif
    NVIC_PERIPH_IRQ_SIZE                           /**< Count of peripheral Interrupts (last IRQn of the device + 1) */
}   nvic_PeriphIrqList_t;


/**
 * \brief Cortex-M IRQ list. The index is exception number decremented by 1 to
 *        have StackPointer separated (comments contain exception number).
 *
 * \note  Exceptions 4 - 10, 12 and 13 are reserved on Cortex-M0+ (no MemManage,
 *        BusFault, UsageFault and DebugMonitor exceptions). Faults are escalated
 *        to HardFault.
 */
typedef enum
{
    NVIC_CORE_IRQ_RESET              = 0u,  /**< 1 Reset vector                          */
    NVIC_CORE_IRQ_NMI                = 1u,  /**< 2 Cortex-M0+ Non Maskable Interrupt     */
    NVIC_CORE_IRQ_HARDFAULT          = 2u,  /**< 3 Cortex-M0+ Hard Fault Interrupt       */
    NVIC_CORE_IRQ_SVCALL             = 10u, /**< 11 Cortex-M0+ SV Call Interrupt         */
    NVIC_CORE_IRQ_PENDSV             = 13u, /**< 14 Cortex-M0+ Pend SV Interrupt         */
    NVIC_CORE_IRQ_SYSTICK            = 14u, /**< 15 Cortex-M0+ System Tick Interrupt     */
    NVIC_CORE_IRQ_SIZE                      /**< Count of core Interrupts (15 entries)   */
}   nvic_CoreIrqList_t;


/**
 * \brief Fault status of the core (raw values of SCB fault registers).
 *
 * \note  Cortex-M0+ has no fault status and fault address registers (CFSR,
 *        HFSR, MMFAR, BFAR) - \ref Nvic_Get_FaultStatus returns error on STM32C0.
 *        The type is kept for the common public interface.
 */
typedef struct
{
    uint32_t Cfsr;  /**< Configurable Fault Status Register (MMFSR, BFSR, UFSR) */
    uint32_t Hfsr;  /**< HardFault Status Register                              */
    uint32_t Mmfar; /**< MemManage Fault Address Register                       */
    uint32_t Bfar;  /**< BusFault Address Register                              */
}   nvic_FaultStatus_t;

/* ========================== EXPORTED VARIABLES ============================ */

/* ========================= EXPORTED FUNCTIONS ============================= */


#endif /* NVIC_NVIC_TYPES_H */
