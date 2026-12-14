/**
 * \author Mr.Nobody
 * \file Test_Nvic.c
 * \ingroup Nvic
 * \brief Unit tests of Nested Vector Interrupt Controller (NVIC) module.
 *
 * Nvic.c is compiled unchanged. NVIC and SCB registers are emulated by RegMem,
 * core instructions (DSB, ISB) by CmsisHost, StartUp module is mocked.
 *
 * STM32C0 (Cortex-M0+): 2 priority bits, priority registers NVIC IP and SCB SHP
 * are accessed by words (4 priority fields per register), no priority grouping,
 * no FPU and no fault status registers.
 */

/* ============================= INCLUDES =================================== */
#include "unity.h"                          /* Unity testing framework        */
#include "RegMem.h"                         /* Register memory emulation      */
#include "CmsisHost.h"                      /* Core intrinsics emulation      */
#include "Nvic_Port.h"                      /* Module under test              */
#include "MockStartUp_Port.h"               /* StartUp module mock            */
#include "Stm32.h"                          /* NVIC / SCB registers           */
/* ============================= TYPEDEFS =================================== */

/* ======================= FORWARD DECLARATIONS ============================= */

static void Ut_Nvic_UserHandler     ( void );
static void Ut_Nvic_UserDefaultHandler( void );

/* ========================= SYMBOLIC CONSTANTS ============================= */

/** Shift of priority value in 8-bit priority field (2 implemented bits) */
#define UT_NVIC_PRIO_SHIFT                  ( 6u )

/** Highest valid priority value (2 implemented bits) */
#define UT_NVIC_PRIO_MAX                    ( 3u )

/** Count of IRQs in one 32-bit NVIC register */
#define UT_NVIC_IRQ_PER_REG                 ( 32u )

/** Count of priority fields in one 32-bit priority register */
#define UT_NVIC_PRIO_PER_REG                ( 4u )

/** Width of priority field */
#define UT_NVIC_PRIO_FIELD_BITS             ( 8u )

/** SHP word of SVCall (exception 11: SHPR2 = SHP[0], bits 31:24) */
#define UT_NVIC_SHP_IDX_SVCALL              ( 0u )

/** SHP word of PendSV and SysTick (exceptions 14, 15: SHPR3 = SHP[1]) */
#define UT_NVIC_SHP_IDX_SYSTICK             ( 1u )

/** Position of SVCall priority field in SHP[0] */
#define UT_NVIC_SHP_POS_SVCALL              ( 24u )

/** Position of PendSV priority field in SHP[1] */
#define UT_NVIC_SHP_POS_PENDSV              ( 16u )

/** Position of SysTick priority field in SHP[1] */
#define UT_NVIC_SHP_POS_SYSTICK             ( 24u )

/** Core IRQ index of reserved exception 4 (Cortex-M0+, exception number - 1) */
#define UT_NVIC_CORE_IRQ_RESERVED           ( (nvic_CoreIrqList_t)3u )

/* ============================== MACROS ==================================== */

/** NVIC register index of the IRQ */
#define UT_NVIC_REG_IDX( irq )              ( (uint32_t)( irq ) / UT_NVIC_IRQ_PER_REG )

/** NVIC register bit mask of the IRQ */
#define UT_NVIC_REG_MASK( irq )             ( 1u << ( (uint32_t)( irq ) % UT_NVIC_IRQ_PER_REG ) )

/** NVIC IP register index of the IRQ */
#define UT_NVIC_IP_IDX( irq )               ( (uint32_t)( irq ) / UT_NVIC_PRIO_PER_REG )

/** Position of the priority field of the IRQ in its IP register */
#define UT_NVIC_IP_POS( irq )               ( ( (uint32_t)( irq ) % UT_NVIC_PRIO_PER_REG ) * UT_NVIC_PRIO_FIELD_BITS )

/** Priority field value of the IRQ placed in its IP register */
#define UT_NVIC_IP_VALUE( irq, prio )       ( ( (uint32_t)( prio ) << UT_NVIC_PRIO_SHIFT ) << UT_NVIC_IP_POS( irq ) )

/* ========================= EXPORTED VARIABLES ============================= */

/** Linker script symbols referenced by Nvic.c */
uint32_t        _estack;
const uint32_t  _ram_end;

/* ========================== LOCAL VARIABLES =============================== */

static uint32_t utNvic_UserHandlerCnt;
static uint32_t utNvic_UserDefaultHandlerCnt;

/* ============================ TEST FIXTURE ================================ */

void setUp( void )
{
    TEST_ASSERT_EQUAL( REGMEM_REQUEST_OK, RegMem_Reset() );
    CmsisHost_Reset();

    utNvic_UserHandlerCnt        = 0u;
    utNvic_UserDefaultHandlerCnt = 0u;
}


void tearDown( void )
{
    /* Mocks are verified by generated runner */
}

/* ========================== MODULE VERSION ================================ */

/**
 * \brief   Nvic_Get_ModuleVersion() returns version of the module.
 *
 * \details Reads the module version structure.
 *
 * \par Expected results
 * - Version is 1.0.0 (Major 1, Minor 0, Patch 0).
 */
void Ut_Nvic_Get_ModuleVersion_ReturnsVersion( void )
{
    nvic_ModuleVersion_t version = Nvic_Get_ModuleVersion();

    TEST_ASSERT_EQUAL_UINT8( 1u, version.Major );
    TEST_ASSERT_EQUAL_UINT8( 0u, version.Minor );
    TEST_ASSERT_EQUAL_UINT8( 0u, version.Patch );
}

/* ================================ TASK ==================================== */

/**
 * \brief   Nvic_Task() has no periodic processing.
 *
 * \details NVIC enable / priority registers and SCB VTOR / AIRCR preset, Nvic_Task() called.
 *
 * \par Expected results
 * - Registers not changed.
 */
void Ut_Nvic_Task_NoRegisterAccess( void )
{
    NVIC->ISER[ 0u ] = 0x00000101u;
    NVIC->IP[ 3u ]   = 0x00800040u;
    SCB->VTOR        = 0x20000000u;
    SCB->AIRCR       = 0x00000300u;

    Nvic_Task();

    TEST_ASSERT_EQUAL_HEX32( 0x00000101u, NVIC->ISER[ 0u ] );
    TEST_ASSERT_EQUAL_HEX32( 0x00800040u, NVIC->IP[ 3u ] );
    TEST_ASSERT_EQUAL_HEX32( 0x20000000u, SCB->VTOR );
    TEST_ASSERT_EQUAL_HEX32( 0x00000300u, SCB->AIRCR );
}

/* ============================ INITIALIZATION ============================== */

/**
 * \brief   Nvic_Init() relocates vector table, AIRCR is not written.
 *
 * \details Initializes the module. Cortex-M0+ has no priority grouping (no AIRCR.PRIGROUP).
 *
 * \par Expected results
 * - SCB->VTOR = address of the vector table in RAM (Nvic_Get_StackPointerAddr()).
 * - SCB->AIRCR stays 0.
 * - One DSB instruction executed (VTOR write completed).
 */
void Ut_Nvic_Init_SetsVectorTableWithoutPriorityGrouping( void )
{
    Nvic_Init();

    TEST_ASSERT_EQUAL_HEX32( Nvic_Get_StackPointerAddr(), SCB->VTOR );
    TEST_ASSERT_EQUAL_HEX32( 0u, SCB->AIRCR );
    TEST_ASSERT_EQUAL_UINT32( 1u, CmsisHost_Get_InstrCnt( CMSISHOST_INSTR_DSB ) );  /* VTOR write completed */
}


/**
 * \brief   Nvic_Set_FpuActive() has no effect on Cortex-M0+ (no FPU).
 *
 * \details Calls the function.
 *
 * \par Expected results
 * - SCB VTOR and AIRCR stay 0, no DSB / ISB executed.
 */
void Ut_Nvic_Set_FpuActive_NoEffect( void )
{
    Nvic_Set_FpuActive();

    TEST_ASSERT_EQUAL_HEX32( 0u, SCB->VTOR );
    TEST_ASSERT_EQUAL_HEX32( 0u, SCB->AIRCR );
    TEST_ASSERT_EQUAL_UINT32( 0u, CmsisHost_Get_InstrCnt( CMSISHOST_INSTR_DSB ) );
    TEST_ASSERT_EQUAL_UINT32( 0u, CmsisHost_Get_InstrCnt( CMSISHOST_INSTR_ISB ) );
}


/**
 * \brief   Nvic_Init() fills core vectors with default handlers.
 *
 * \details Initializes the module and reads Reset and SysTick handlers.
 *
 * \par Expected results
 * - Reset handler is StartUp_Handler.
 * - SysTick handler is not NVIC_NULL_PTR.
 */
void Ut_Nvic_Init_CoreVectorsPointToDefaultHandlers( void )
{
    nvic_IsrCallback_t resetHandler = NVIC_NULL_PTR;
    nvic_IsrCallback_t sysTickHandler = NVIC_NULL_PTR;

    Nvic_Init();

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Handler( NVIC_CORE_IRQ_RESET,   &resetHandler   ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Handler( NVIC_CORE_IRQ_SYSTICK, &sysTickHandler ) );

    TEST_ASSERT_EQUAL_PTR( StartUp_Handler, resetHandler );
    TEST_ASSERT_NOT_NULL( sysTickHandler );
}


/**
 * \brief   Nvic_Init() fills all peripheral vectors with the default handler.
 *
 * \details Initializes the module and reads handlers of all peripheral IRQs.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK for every IRQ, all handlers are equal and not NVIC_NULL_PTR.
 */
void Ut_Nvic_Init_AllPeriphVectorsHaveDefaultHandler( void )
{
    nvic_IsrCallback_t firstHandler = NVIC_NULL_PTR;

    Nvic_Init();

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Handler( (nvic_PeriphIrqList_t)0u, &firstHandler ) );
    TEST_ASSERT_NOT_NULL( firstHandler );

    for( uint32_t irqId = 0u; NVIC_PERIPH_IRQ_SIZE > irqId; irqId++ )
    {
        nvic_IsrCallback_t handler = NVIC_NULL_PTR;

        TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Handler( (nvic_PeriphIrqList_t)irqId, &handler ) );
        TEST_ASSERT_EQUAL_PTR( firstHandler, handler );
    }
}


/**
 * \brief   Nvic_Deinit() restores default peripheral handlers.
 *
 * \details Initializes the module, sets user handler of USART1, deinitializes the
 *          module and reads the USART1 handler.
 *
 * \par Expected results
 * - USART1 handler is not the user handler any more.
 */
void Ut_Nvic_Deinit_RestoresDefaultHandlers( void )
{
    nvic_IsrCallback_t handler = NVIC_NULL_PTR;

    Nvic_Init();
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( NVIC_PERIPH_IRQ_USART1, Ut_Nvic_UserHandler ) );

    Nvic_Deinit();

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Handler( NVIC_PERIPH_IRQ_USART1, &handler ) );
    TEST_ASSERT_NOT_EQUAL( (uintptr_t)Ut_Nvic_UserHandler, (uintptr_t)handler );
}

/* ========================= PERIPHERAL HANDLERS ============================ */

/**
 * \brief   Nvic_Set_PeriphIrq_Handler() stores the handler in the vector table.
 *
 * \details Sets user handler of TIM3 and reads it back.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, handler reads back the user handler.
 */
void Ut_Nvic_Set_PeriphIrq_Handler_StoresHandler( void )
{
    nvic_IsrCallback_t handler = NVIC_NULL_PTR;

    Nvic_Init();

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( NVIC_PERIPH_IRQ_TIM3, Ut_Nvic_UserHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Handler( NVIC_PERIPH_IRQ_TIM3, &handler ) );

    TEST_ASSERT_EQUAL_PTR( Ut_Nvic_UserHandler, handler );
}


/**
 * \brief   Nvic_Set_PeriphIrq_Handler() rejects invalid arguments.
 *
 * \details Calls the function with IRQ out of range and with NVIC_NULL_PTR handler.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR in both cases.
 */
void Ut_Nvic_Set_PeriphIrq_Handler_InvalidArgs_ReturnsError( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_PeriphIrq_Handler( NVIC_PERIPH_IRQ_SIZE, Ut_Nvic_UserHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_PeriphIrq_Handler( NVIC_PERIPH_IRQ_TIM3, NVIC_NULL_PTR ) );
}


/**
 * \brief   Nvic_Get_PeriphIrq_Handler() rejects invalid arguments.
 *
 * \details Calls the function with IRQ out of range and with NVIC_NULL_PTR output pointer.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR in both cases.
 */
void Ut_Nvic_Get_PeriphIrq_Handler_InvalidArgs_ReturnsError( void )
{
    nvic_IsrCallback_t handler = NVIC_NULL_PTR;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_PeriphIrq_Handler( NVIC_PERIPH_IRQ_SIZE, &handler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_PeriphIrq_Handler( NVIC_PERIPH_IRQ_TIM3, NVIC_NULL_PTR ) );
}


/**
 * \brief   Default peripheral handler calls user default handler.
 *
 * \details Initializes the module, sets user default handler and calls the handler
 *          of unconfigured WWDG interrupt.
 *
 * \par Expected results
 * - User default handler is called once.
 */
void Ut_Nvic_DefaultPeriphHandler_CallsUserDefaultHandler( void )
{
    nvic_IsrCallback_t handler = NVIC_NULL_PTR;

    Nvic_Init();

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_DefaultHandler( Ut_Nvic_UserDefaultHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Handler( NVIC_PERIPH_IRQ_WWDG, &handler ) );

    handler();  /* Unconfigured interrupt */

    TEST_ASSERT_EQUAL_UINT32( 1u, utNvic_UserDefaultHandlerCnt );
}


/**
 * \brief   Nvic_Set_DefaultHandler() rejects NVIC_NULL_PTR handler.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR.
 */
void Ut_Nvic_Set_DefaultHandler_Null_ReturnsError( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_DefaultHandler( NVIC_NULL_PTR ) );
}

/* ========================= PERIPHERAL PRIORITY ============================ */

/**
 * \brief   Nvic_Set_PeriphIrq_Prio() writes priority to the field of the IRQ in the IP word.
 *
 * \details Presets IP word of USART1 (IRQ 27 = IP[6] bits 31:24) with priorities of
 *          the neighbour IRQs 24 - 26 and sets priority 2 of USART1.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, field of USART1 = 2 << 6 (2 implemented bits).
 * - Fields of the neighbour IRQs in the same word are kept, the next IP word stays 0.
 */
void Ut_Nvic_Set_PeriphIrq_Prio_WritesIpFieldKeepsNeighbours( void )
{
    const uint32_t neighbours = 0x00C08040u;

    NVIC->IP[ UT_NVIC_IP_IDX( NVIC_PERIPH_IRQ_USART1 ) ] = neighbours;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Prio( NVIC_PERIPH_IRQ_USART1, 2u ) );

    TEST_ASSERT_EQUAL_HEX32( neighbours | UT_NVIC_IP_VALUE( NVIC_PERIPH_IRQ_USART1, 2u ),
                             NVIC->IP[ UT_NVIC_IP_IDX( NVIC_PERIPH_IRQ_USART1 ) ] );
    TEST_ASSERT_EQUAL_HEX32( 0u, NVIC->IP[ UT_NVIC_IP_IDX( NVIC_PERIPH_IRQ_USART1 ) + 1u ] );
}


/**
 * \brief   Nvic_Set_PeriphIrq_Prio() replaces the previous priority of the IRQ.
 *
 * \details Presets the field of WWDG (IRQ 0, IP[0] bits 7:0) with priority 3 and sets
 *          priority 1.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, IP[0] = 1 << 6.
 */
void Ut_Nvic_Set_PeriphIrq_Prio_ReplacesPreviousPrio( void )
{
    NVIC->IP[ 0u ] = UT_NVIC_IP_VALUE( NVIC_PERIPH_IRQ_WWDG, UT_NVIC_PRIO_MAX );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Prio( NVIC_PERIPH_IRQ_WWDG, 1u ) );

    TEST_ASSERT_EQUAL_HEX32( UT_NVIC_IP_VALUE( NVIC_PERIPH_IRQ_WWDG, 1u ), NVIC->IP[ 0u ] );
}


/**
 * \brief   Nvic_Set_PeriphIrq_Prio() handles boundary IRQ and priority.
 *
 * \details Sets maximal priority value (3) of the last peripheral IRQ of the device.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, field of the last IRQ = 3 << 6.
 */
void Ut_Nvic_Set_PeriphIrq_Prio_MaxPrio_LastIrq_WritesIp( void )
{
    const nvic_PeriphIrqList_t lastIrq = (nvic_PeriphIrqList_t)( NVIC_PERIPH_IRQ_SIZE - 1u );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Prio( lastIrq, UT_NVIC_PRIO_MAX ) );

    TEST_ASSERT_EQUAL_HEX32( UT_NVIC_IP_VALUE( lastIrq, UT_NVIC_PRIO_MAX ), NVIC->IP[ UT_NVIC_IP_IDX( lastIrq ) ] );
}


/**
 * \brief   Nvic_Set_PeriphIrq_Prio() rejects invalid arguments.
 *
 * \details Calls the function with priority 4 (above maximum) and with IRQ out of
 *          range.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR in both cases, all IP words stay 0.
 */
void Ut_Nvic_Set_PeriphIrq_Prio_InvalidArgs_ReturnsErrorWithoutWrite( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_PeriphIrq_Prio( NVIC_PERIPH_IRQ_USART1, UT_NVIC_PRIO_MAX + 1u ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_PeriphIrq_Prio( NVIC_PERIPH_IRQ_SIZE,   1u ) );

    for( uint32_t ipIdx = 0u; ( sizeof( NVIC->IP ) / sizeof( NVIC->IP[ 0u ] ) ) > ipIdx; ipIdx++ )
    {
        TEST_ASSERT_EQUAL_HEX32( 0u, NVIC->IP[ ipIdx ] );
    }
}


/**
 * \brief   Nvic_Get_PeriphIrq_Prio() reads priority from the field of the IRQ in the IP word.
 *
 * \details Presets the field of TIM3 (IRQ 16 = IP[4] bits 7:0) to 2 << 6 and the other
 *          fields of the word to the maximal priority, reads the priority of TIM3.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, priority 2.
 */
void Ut_Nvic_Get_PeriphIrq_Prio_ReadsIpField( void )
{
    nvic_IrqPrio_t prio = 0u;

    NVIC->IP[ UT_NVIC_IP_IDX( NVIC_PERIPH_IRQ_TIM3 ) ] = 0xC0C0C000u | UT_NVIC_IP_VALUE( NVIC_PERIPH_IRQ_TIM3, 2u );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Prio( NVIC_PERIPH_IRQ_TIM3, &prio ) );
    TEST_ASSERT_EQUAL_UINT32( 2u, prio );
}


/**
 * \brief   Nvic_Get_PeriphIrq_Prio() rejects invalid arguments.
 *
 * \details Calls the function with NVIC_NULL_PTR output pointer and with IRQ out of range.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR in both cases.
 */
void Ut_Nvic_Get_PeriphIrq_Prio_InvalidArgs_ReturnsError( void )
{
    nvic_IrqPrio_t prio = 0u;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_PeriphIrq_Prio( NVIC_PERIPH_IRQ_TIM3, NVIC_NULL_PTR ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_PeriphIrq_Prio( NVIC_PERIPH_IRQ_SIZE, &prio ) );
}

/* ====================== PERIPHERAL ENABLE / PENDING ======================= */

/**
 * \brief   Nvic_Set_PeriphIrq_Active() enables the IRQ in ISER register.
 *
 * \details Enables USART1 IRQ.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, ISER contains only USART1 bit, ICER is not written.
 */
void Ut_Nvic_Set_PeriphIrq_Active_WritesIserBit( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( NVIC_PERIPH_IRQ_USART1 ) );

    TEST_ASSERT_EQUAL_HEX32( UT_NVIC_REG_MASK( NVIC_PERIPH_IRQ_USART1 ), NVIC->ISER[ UT_NVIC_REG_IDX( NVIC_PERIPH_IRQ_USART1 ) ] );
    TEST_ASSERT_EQUAL_HEX32( 0u, NVIC->ICER[ UT_NVIC_REG_IDX( NVIC_PERIPH_IRQ_USART1 ) ] );
}


/**
 * \brief   Nvic_Set_PeriphIrq_Active() writes the correct ISER bit for every IRQ.
 *
 * \details Enables all peripheral IRQs of the device one by one.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK for every IRQ, only the bit of the IRQ is written to ISER
 *   (write-1-to-set register).
 */
void Ut_Nvic_Set_PeriphIrq_Active_AllIrqs_WritesOwnBit( void )
{
    for( uint32_t irqId = 0u; NVIC_PERIPH_IRQ_SIZE > irqId; irqId++ )
    {
        TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( (nvic_PeriphIrqList_t)irqId ) );

        /* ISER is write-1-to-set: only the IRQ bit is written */
        TEST_ASSERT_EQUAL_HEX32( UT_NVIC_REG_MASK( irqId ), NVIC->ISER[ UT_NVIC_REG_IDX( irqId ) ] );
    }
}


/**
 * \brief   Nvic_Set_PeriphIrq_Inactive() disables the IRQ in ICER register.
 *
 * \details Disables TIM3 IRQ.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, ICER contains only TIM3 bit, ISER is not written.
 * - One DSB and one ISB instruction executed (IRQ disabled before return).
 */
void Ut_Nvic_Set_PeriphIrq_Inactive_WritesIcerBitWithBarriers( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Inactive( NVIC_PERIPH_IRQ_TIM3 ) );

    TEST_ASSERT_EQUAL_HEX32( UT_NVIC_REG_MASK( NVIC_PERIPH_IRQ_TIM3 ), NVIC->ICER[ UT_NVIC_REG_IDX( NVIC_PERIPH_IRQ_TIM3 ) ] );
    TEST_ASSERT_EQUAL_HEX32( 0u, NVIC->ISER[ UT_NVIC_REG_IDX( NVIC_PERIPH_IRQ_TIM3 ) ] );

    /* Interrupt is disabled before return (ARM recommended sequence) */
    TEST_ASSERT_EQUAL_UINT32( 1u, CmsisHost_Get_InstrCnt( CMSISHOST_INSTR_DSB ) );
    TEST_ASSERT_EQUAL_UINT32( 1u, CmsisHost_Get_InstrCnt( CMSISHOST_INSTR_ISB ) );
}


/**
 * \brief   Enable / disable functions reject IRQ out of range.
 *
 * \details Calls Nvic_Set_PeriphIrq_Active() and Nvic_Set_PeriphIrq_Inactive() with
 *          NVIC_PERIPH_IRQ_SIZE.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR in both cases.
 */
void Ut_Nvic_Set_PeriphIrq_ActiveInactive_InvalidIrq_ReturnsError( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_PeriphIrq_Active( NVIC_PERIPH_IRQ_SIZE ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_PeriphIrq_Inactive( NVIC_PERIPH_IRQ_SIZE ) );
}


/**
 * \brief   Nvic_Set_PeriphIrq_Pending() with active flag sets pending bit.
 *
 * \details Sets EXTI0_1 IRQ pending.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, ISPR contains only EXTI0_1 bit, ICPR is not written.
 */
void Ut_Nvic_Set_PeriphIrq_Pending_Active_WritesIspr( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( NVIC_PERIPH_IRQ_EXTI0_1, NVIC_IRQ_ACTIVE ) );

    TEST_ASSERT_EQUAL_HEX32( UT_NVIC_REG_MASK( NVIC_PERIPH_IRQ_EXTI0_1 ), NVIC->ISPR[ UT_NVIC_REG_IDX( NVIC_PERIPH_IRQ_EXTI0_1 ) ] );
    TEST_ASSERT_EQUAL_HEX32( 0u, NVIC->ICPR[ UT_NVIC_REG_IDX( NVIC_PERIPH_IRQ_EXTI0_1 ) ] );
}


/**
 * \brief   Nvic_Set_PeriphIrq_Pending() with inactive flag clears pending bit.
 *
 * \details Clears EXTI0_1 pending IRQ.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, ICPR contains only EXTI0_1 bit, ISPR is not written.
 */
void Ut_Nvic_Set_PeriphIrq_Pending_Inactive_WritesIcpr( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( NVIC_PERIPH_IRQ_EXTI0_1, NVIC_IRQ_INACTIVE ) );

    TEST_ASSERT_EQUAL_HEX32( UT_NVIC_REG_MASK( NVIC_PERIPH_IRQ_EXTI0_1 ), NVIC->ICPR[ UT_NVIC_REG_IDX( NVIC_PERIPH_IRQ_EXTI0_1 ) ] );
    TEST_ASSERT_EQUAL_HEX32( 0u, NVIC->ISPR[ UT_NVIC_REG_IDX( NVIC_PERIPH_IRQ_EXTI0_1 ) ] );
}


/**
 * \brief   Nvic_Set_PeriphIrq_Pending() rejects IRQ out of range.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR, ISPR and ICPR are not written.
 */
void Ut_Nvic_Set_PeriphIrq_Pending_InvalidIrq_ReturnsError( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_PeriphIrq_Pending( NVIC_PERIPH_IRQ_SIZE, NVIC_IRQ_ACTIVE ) );

    TEST_ASSERT_EQUAL_HEX32( 0u, NVIC->ISPR[ 0u ] );
    TEST_ASSERT_EQUAL_HEX32( 0u, NVIC->ICPR[ 0u ] );
}


/**
 * \brief   Nvic_Get_PeriphIrq_Pending() reads pending bit of the IRQ.
 *
 * \details Presets ISPR bit of USART1 and reads pending state of USART1 and of the
 *          next IRQ in the same register.
 *
 * \par Expected results
 * - USART1: NVIC_IRQ_ACTIVE.
 * - Next IRQ: NVIC_IRQ_INACTIVE.
 */
void Ut_Nvic_Get_PeriphIrq_Pending_ReadsIsprBit( void )
{
    nvic_IrqFlag_t irqFlag = NVIC_IRQ_INACTIVE;

    NVIC->ISPR[ UT_NVIC_REG_IDX( NVIC_PERIPH_IRQ_USART1 ) ] = UT_NVIC_REG_MASK( NVIC_PERIPH_IRQ_USART1 );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Pending( NVIC_PERIPH_IRQ_USART1, &irqFlag ) );
    TEST_ASSERT_EQUAL( NVIC_IRQ_ACTIVE, irqFlag );

    /* Neighbour IRQ in the same register is not pending */
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Pending( NVIC_PERIPH_IRQ_USART2, &irqFlag ) );
    TEST_ASSERT_EQUAL( NVIC_IRQ_INACTIVE, irqFlag );
}


/**
 * \brief   Nvic_Get_PeriphIrq_Pending() rejects invalid arguments.
 *
 * \details Calls the function with IRQ out of range and with NVIC_NULL_PTR output pointer.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR in both cases.
 */
void Ut_Nvic_Get_PeriphIrq_Pending_InvalidArgs_ReturnsError( void )
{
    nvic_IrqFlag_t irqFlag = NVIC_IRQ_INACTIVE;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_PeriphIrq_Pending( NVIC_PERIPH_IRQ_SIZE,   &irqFlag ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_PeriphIrq_Pending( NVIC_PERIPH_IRQ_USART1, NVIC_NULL_PTR ) );
}

/* ============================ CORE INTERRUPTS ============================= */

/**
 * \brief   Nvic_Set_CoreIrq_Handler() stores the core exception handler.
 *
 * \details Initializes the module, sets user SysTick handler, reads it back and calls
 *          it.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, handler reads back the user handler.
 * - User handler is called once.
 */
void Ut_Nvic_Set_CoreIrq_Handler_StoresHandler( void )
{
    nvic_IsrCallback_t handler = NVIC_NULL_PTR;

    Nvic_Init();

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_CoreIrq_Handler( NVIC_CORE_IRQ_SYSTICK, Ut_Nvic_UserHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Handler( NVIC_CORE_IRQ_SYSTICK, &handler ) );

    TEST_ASSERT_EQUAL_PTR( Ut_Nvic_UserHandler, handler );

    handler();
    TEST_ASSERT_EQUAL_UINT32( 1u, utNvic_UserHandlerCnt );
}


/**
 * \brief   Core handler setter / getter reject invalid arguments.
 *
 * \details Calls Nvic_Set_CoreIrq_Handler() and Nvic_Get_CoreIrq_Handler() with
 *          exception out of range and with NVIC_NULL_PTR handler / output pointer.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR in all cases.
 */
void Ut_Nvic_Set_CoreIrq_Handler_InvalidArgs_ReturnsError( void )
{
    nvic_IsrCallback_t handler = NVIC_NULL_PTR;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_CoreIrq_Handler( NVIC_CORE_IRQ_SIZE,    Ut_Nvic_UserHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_CoreIrq_Handler( NVIC_CORE_IRQ_SYSTICK, NVIC_NULL_PTR ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_CoreIrq_Handler( NVIC_CORE_IRQ_SIZE,    &handler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_CoreIrq_Handler( NVIC_CORE_IRQ_SYSTICK, NVIC_NULL_PTR ) );
}


/**
 * \brief   Nvic_Init() fills dedicated default handlers of all Cortex-M0+ exceptions.
 *
 * \details Initializes the module and reads handlers of NMI, HardFault, SVCall, PendSV,
 *          SysTick and of the reserved exception 4.
 *
 * \par Expected results
 * - All handlers are not NVIC_NULL_PTR, the dedicated handlers differ from the handler of the
 *   reserved exception (common default core handler).
 */
void Ut_Nvic_Init_CoreExceptionsHaveDedicatedHandlers( void )
{
    const nvic_CoreIrqList_t dedicated[] =
    {
        NVIC_CORE_IRQ_NMI,
        NVIC_CORE_IRQ_HARDFAULT,
        NVIC_CORE_IRQ_SVCALL,
        NVIC_CORE_IRQ_PENDSV,
        NVIC_CORE_IRQ_SYSTICK
    };
    nvic_IsrCallback_t reservedHandler = NVIC_NULL_PTR;

    Nvic_Init();

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Handler( UT_NVIC_CORE_IRQ_RESERVED, &reservedHandler ) );
    TEST_ASSERT_NOT_NULL( reservedHandler );

    for( uint32_t idx = 0u; ( sizeof( dedicated ) / sizeof( dedicated[ 0u ] ) ) > idx; idx++ )
    {
        nvic_IsrCallback_t handler = NVIC_NULL_PTR;

        TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Handler( dedicated[ idx ], &handler ) );
        TEST_ASSERT_NOT_NULL( handler );
        TEST_ASSERT_NOT_EQUAL( (uintptr_t)reservedHandler, (uintptr_t)handler );
    }
}


/**
 * \brief   Default core handler calls user default handler.
 *
 * \details Initializes the module, sets user default handler and calls the handler of
 *          reserved core exception 4 (no dedicated default handler).
 *
 * \par Expected results
 * - User default handler is called once.
 */
void Ut_Nvic_DefaultCoreHandler_CallsUserDefaultHandler( void )
{
    nvic_IsrCallback_t handler = NVIC_NULL_PTR;

    Nvic_Init();

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_DefaultHandler( Ut_Nvic_UserDefaultHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Handler( UT_NVIC_CORE_IRQ_RESERVED, &handler ) );

    handler();  /* Core exception without dedicated default handler */

    TEST_ASSERT_EQUAL_UINT32( 1u, utNvic_UserDefaultHandlerCnt );
}


/**
 * \brief   Default SysTick handler returns without calling the user default handler.
 *
 * \details Initializes the module, sets user default handler and calls the default
 *          SysTick handler.
 *
 * \par Expected results
 * - The handler returns, user default handler is not called, no barrier executed
 *   (Cortex-M0+ has no erratum requiring DSB before exception return).
 */
void Ut_Nvic_DefaultSysTickHandler_Returns( void )
{
    nvic_IsrCallback_t sysTickHandler = NVIC_NULL_PTR;

    Nvic_Init();

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_DefaultHandler( Ut_Nvic_UserDefaultHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Handler( NVIC_CORE_IRQ_SYSTICK, &sysTickHandler ) );

    const uint32_t dsbCnt = CmsisHost_Get_InstrCnt( CMSISHOST_INSTR_DSB );

    sysTickHandler();

    TEST_ASSERT_EQUAL_UINT32( 0u,     utNvic_UserDefaultHandlerCnt );
    TEST_ASSERT_EQUAL_UINT32( dsbCnt, CmsisHost_Get_InstrCnt( CMSISHOST_INSTR_DSB ) );
}


/**
 * \brief   Nvic_Set_CoreIrq_Prio() writes priority fields of SVCall, PendSV and SysTick.
 *
 * \details Presets SHP words with other fields set, sets priority 1 of SVCall, 2 of
 *          PendSV and 3 of SysTick.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, SHP[0] bits 31:24 = 1 << 6, SHP[1] bits 23:16 = 2 << 6,
 *   SHP[1] bits 31:24 = 3 << 6; the other bits of the words are kept.
 */
void Ut_Nvic_Set_CoreIrq_Prio_WritesShpFields( void )
{
    SCB->SHP[ UT_NVIC_SHP_IDX_SVCALL  ] = 0x00A5A5A5u;
    SCB->SHP[ UT_NVIC_SHP_IDX_SYSTICK ] = 0x00005A5Au;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_SVCALL,  1u ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_PENDSV,  2u ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_SYSTICK, UT_NVIC_PRIO_MAX ) );

    TEST_ASSERT_EQUAL_HEX32( 0x00A5A5A5u | ( ( 1u << UT_NVIC_PRIO_SHIFT ) << UT_NVIC_SHP_POS_SVCALL ),
                             SCB->SHP[ UT_NVIC_SHP_IDX_SVCALL ] );
    TEST_ASSERT_EQUAL_HEX32( 0x00005A5Au |
                             ( ( 2u               << UT_NVIC_PRIO_SHIFT ) << UT_NVIC_SHP_POS_PENDSV  ) |
                             ( ( UT_NVIC_PRIO_MAX << UT_NVIC_PRIO_SHIFT ) << UT_NVIC_SHP_POS_SYSTICK ),
                             SCB->SHP[ UT_NVIC_SHP_IDX_SYSTICK ] );
}


/**
 * \brief   Nvic_Set_CoreIrq_Prio() replaces the previous priority of the exception.
 *
 * \details Presets SysTick field with priority 3 and sets priority 0.
 *
 * \par Expected results
 * - NVIC_REQUEST_OK, SHP[1] = 0.
 */
void Ut_Nvic_Set_CoreIrq_Prio_ReplacesPreviousPrio( void )
{
    SCB->SHP[ UT_NVIC_SHP_IDX_SYSTICK ] = ( UT_NVIC_PRIO_MAX << UT_NVIC_PRIO_SHIFT ) << UT_NVIC_SHP_POS_SYSTICK;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_SYSTICK, 0u ) );

    TEST_ASSERT_EQUAL_HEX32( 0u, SCB->SHP[ UT_NVIC_SHP_IDX_SYSTICK ] );
}


/**
 * \brief   Nvic_Set_CoreIrq_Prio() rejects exceptions with fixed priority, reserved
 *          exceptions and invalid arguments.
 *
 * \details Calls the function for Reset, NMI, HardFault, the reserved exception 4, for
 *          SysTick with priority 4 and for exception out of range.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR in all cases, no SHP word is written.
 */
void Ut_Nvic_Set_CoreIrq_Prio_FixedPrioException_ReturnsError( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_RESET,       1u ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_NMI,         1u ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_HARDFAULT,   1u ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_CoreIrq_Prio( UT_NVIC_CORE_IRQ_RESERVED, 1u ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_SYSTICK,     UT_NVIC_PRIO_MAX + 1u ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_SIZE,        1u ) );

    TEST_ASSERT_EQUAL_HEX32( 0u, SCB->SHP[ UT_NVIC_SHP_IDX_SVCALL  ] );
    TEST_ASSERT_EQUAL_HEX32( 0u, SCB->SHP[ UT_NVIC_SHP_IDX_SYSTICK ] );
}


/**
 * \brief   Nvic_Get_CoreIrq_Prio() reads priority fields from SHP registers.
 *
 * \details Presets the fields of SVCall (1), PendSV (2) and SysTick (3) and reads the
 *          priorities, then calls the function for NMI (fixed priority), the reserved
 *          exception 4 and with NVIC_NULL_PTR output pointer.
 *
 * \par Expected results
 * - SVCall 1, PendSV 2, SysTick 3: NVIC_REQUEST_OK.
 * - NMI, reserved exception, NVIC_NULL_PTR pointer: NVIC_REQUEST_ERROR.
 */
void Ut_Nvic_Get_CoreIrq_Prio_ReadsShpFields( void )
{
    nvic_IrqPrio_t prio = 0u;

    SCB->SHP[ UT_NVIC_SHP_IDX_SVCALL  ] = ( 1u << UT_NVIC_PRIO_SHIFT ) << UT_NVIC_SHP_POS_SVCALL;
    SCB->SHP[ UT_NVIC_SHP_IDX_SYSTICK ] = ( ( 2u               << UT_NVIC_PRIO_SHIFT ) << UT_NVIC_SHP_POS_PENDSV  ) |
                                          ( ( UT_NVIC_PRIO_MAX << UT_NVIC_PRIO_SHIFT ) << UT_NVIC_SHP_POS_SYSTICK );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Prio( NVIC_CORE_IRQ_SVCALL, &prio ) );
    TEST_ASSERT_EQUAL_UINT32( 1u, prio );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Prio( NVIC_CORE_IRQ_PENDSV, &prio ) );
    TEST_ASSERT_EQUAL_UINT32( 2u, prio );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Prio( NVIC_CORE_IRQ_SYSTICK, &prio ) );
    TEST_ASSERT_EQUAL_UINT32( UT_NVIC_PRIO_MAX, prio );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_CoreIrq_Prio( NVIC_CORE_IRQ_NMI,         &prio         ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_CoreIrq_Prio( UT_NVIC_CORE_IRQ_RESERVED, &prio         ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_CoreIrq_Prio( NVIC_CORE_IRQ_SYSTICK,     NVIC_NULL_PTR ) );
}


/**
 * \brief   Nvic_Get_FaultStatus() returns error - Cortex-M0+ has no fault status registers.
 *
 * \details Calls the function with a preset output structure and with NVIC_NULL_PTR pointer.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR in both cases, the output structure is not written.
 */
void Ut_Nvic_Get_FaultStatus_NotSupported_ReturnsError( void )
{
    nvic_FaultStatus_t faultStatus = { 0x11u, 0x22u, 0x33u, 0x44u };

    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_FaultStatus( &faultStatus ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_FaultStatus( NVIC_NULL_PTR ) );

    TEST_ASSERT_EQUAL_HEX32( 0x11u, faultStatus.Cfsr  );
    TEST_ASSERT_EQUAL_HEX32( 0x22u, faultStatus.Hfsr  );
    TEST_ASSERT_EQUAL_HEX32( 0x33u, faultStatus.Mmfar );
    TEST_ASSERT_EQUAL_HEX32( 0x44u, faultStatus.Bfar  );
}

/* =========================== LOCAL FUNCTIONS ============================== */

/** User interrupt handler - counts calls */
static void Ut_Nvic_UserHandler( void )
{
    utNvic_UserHandlerCnt++;
}


/** User default handler - counts calls */
static void Ut_Nvic_UserDefaultHandler( void )
{
    utNvic_UserDefaultHandlerCnt++;
}
