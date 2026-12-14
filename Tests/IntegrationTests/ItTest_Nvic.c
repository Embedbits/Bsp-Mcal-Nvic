/**
 * \author Mr.Nobody
 * \file ItTest_Nvic.c
 * \ingroup Nvic
 * \brief Integration tests of Nested vectored interrupt controller (NVIC) module on target.
 *
 * Nvic module runs on the MCU (Cortex-M0+ core). Tests verify behavior which
 * cannot be verified by unit tests (emulated registers): interrupt dispatch
 * through the RAM vector table, enable / pending state, priorities (word
 * access of the priority registers) and preemption of nested interrupts,
 * global interrupt masking, default handler, core exception handler (SysTick),
 * fault status (not available on Cortex-M0+), software floating point and
 * system reset.
 *
 * Interrupts are triggered by software (pending bit) on interrupt lines of
 * peripherals which are not used by the tests (TIM16 / TIM17, present on
 * every STM32C0 MCU), no peripheral and no external wiring is needed.
 */

/* ============================= INCLUDES =================================== */
#include "unity.h"                          /* Unity testing framework        */
#include "IntegrationTesting.h"             /* Integration testing on target  */
#include "Nvic_Port.h"                      /* Module under test              */
#include "Rcc_Port.h"                       /* SysTick, reset source          */
/* ============================= TYPEDEFS =================================== */

/* ======================= FORWARD DECLARATIONS ============================= */

static void ItNvic_Wait            ( void );
static void ItNvic_Log             ( uint32_t event );

static void ItNvic_LowPrioHandler  ( void );
static void ItNvic_HighPrioHandler ( void );
static void ItNvic_CountHandler    ( void );
static void ItNvic_DefaultHandler  ( void );
static void ItNvic_SysTickHandler  ( void );

/* ========================= SYMBOLIC CONSTANTS ============================= */

/** Interrupt line used as low priority interrupt (TIM16 - not used by tests, present on every STM32C0) */
#define IT_NVIC_IRQ_LOW                     ( NVIC_PERIPH_IRQ_TIM16 )

/** Interrupt line used as high priority interrupt (TIM17 - not used by tests, present on every STM32C0) */
#define IT_NVIC_IRQ_HIGH                    ( NVIC_PERIPH_IRQ_TIM17 )

/** Maximal interrupt priority value (lowest urgency, 2 priority bits on STM32C0) */
#define IT_NVIC_PRIO_MAX                    ( ( 1u << __NVIC_PRIO_BITS ) - 1u )

/** Priority of the less urgent interrupt in the preemption tests */
#define IT_NVIC_PRIO_LESS_URGENT            ( 2u )

/** Priority of the more urgent interrupt in the preemption tests */
#define IT_NVIC_PRIO_MORE_URGENT            ( 1u )

/** Count of wait loop iterations (interrupt entry latency, far below) */
#define IT_NVIC_WAIT_LOOPS                  ( 1000u )

/** Size of the event log */
#define IT_NVIC_LOG_SIZE                    ( 8u )

/** Events of the event log */
#define IT_NVIC_EV_LOW_START                ( 1u )      /**< Low priority handler entered  */
#define IT_NVIC_EV_LOW_END                  ( 2u )      /**< Low priority handler finished */
#define IT_NVIC_EV_HIGH                     ( 3u )      /**< High priority handler         */

/** Count of events logged by two nested handlers (low priority start and end, high priority) */
#define IT_NVIC_NESTED_EV_CNT               ( 3u )

/** Positions of the events in the event log */
#define IT_NVIC_LOG_IDX_FIRST               ( 0u )
#define IT_NVIC_LOG_IDX_SECOND              ( 1u )
#define IT_NVIC_LOG_IDX_THIRD               ( 2u )

/** Preset value of a variable which the tested code must not write */
#define IT_NVIC_UNWRITTEN                   ( 0xFFFFFFFFu )

/** Count of SysTick interrupts the test waits for */
#define IT_NVIC_SYSTICK_CNT                 ( 10u )

/** Maximal count of wait loop iterations for SysTick interrupts (timeout) */
#define IT_NVIC_SYSTICK_WAIT_LOOPS          ( 2000000u )

/** Factors and exact product of the floating point check */
#define IT_NVIC_FPU_FACTOR_A                ( 1.5f )
#define IT_NVIC_FPU_FACTOR_B                ( 2.5f )
#define IT_NVIC_FPU_PRODUCT                 ( 3.75f )

/* ============================== MACROS ==================================== */

/* ========================== LOCAL VARIABLES =============================== */

/** Count of calls of \ref ItNvic_CountHandler */
static volatile uint32_t    itNvic_CountCnt;

/** Count of calls of \ref ItNvic_DefaultHandler */
static volatile uint32_t    itNvic_DefaultCnt;

/** Count of calls of \ref ItNvic_SysTickHandler */
static volatile uint32_t    itNvic_SysTickCnt;

/** Event log of nested handlers */
static volatile uint32_t    itNvic_EventLog[ IT_NVIC_LOG_SIZE ];

/** Count of logged events */
static volatile uint32_t    itNvic_EventCnt;

/* ============================= TEST SETUP ================================= */

void setUp( void )
{
    itNvic_CountCnt   = 0u;
    itNvic_DefaultCnt = 0u;
    itNvic_SysTickCnt = 0u;
    itNvic_EventCnt   = 0u;

    for( uint32_t logIdx = 0u; IT_NVIC_LOG_SIZE > logIdx; logIdx++ )
    {
        itNvic_EventLog[ logIdx ] = 0u;
    }
}


void tearDown( void )
{
    /* Every test case runs after system reset */
}

/* =============================== TESTS ==================================== */

/*------------------------- Handler and dispatch -----------------------------*/

/**
 * \brief   Peripheral handler on target is stored in the RAM vector table.
 *
 * \details Sets handler of TIM16 interrupt line, reads it back and tries to set NVIC_NULL_PTR
 *          handler.
 *
 * \par Expected results
 * - Handler reads back the set handler.
 * - NVIC_NULL_PTR handler: NVIC_REQUEST_ERROR.
 */
void It_Nvic_Set_PeriphIrq_Handler_ReadBack( void )
{
    nvic_IsrCallback_t handler = NVIC_NULL_PTR;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_LOW, ItNvic_CountHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Handler( IT_NVIC_IRQ_LOW, &handler ) );
    TEST_ASSERT_EQUAL_PTR( ItNvic_CountHandler, handler );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_LOW, NVIC_NULL_PTR ) );
}


/**
 * \brief   Pending enabled interrupt calls its handler.
 *
 * \details Sets handler of TIM16 line, enables the line and sets it pending by software.
 *
 * \par Expected results
 * - Handler is called once.
 * - Pending state is cleared by interrupt entry (NVIC_IRQ_INACTIVE).
 */
void It_Nvic_Set_PeriphIrq_Pending_ActiveIrq_HandlerCalledOnce( void )
{
    nvic_IrqFlag_t pending = NVIC_IRQ_ACTIVE;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_LOW, ItNvic_CountHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( IT_NVIC_IRQ_LOW ) );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, NVIC_IRQ_ACTIVE ) );
    ItNvic_Wait();

    TEST_ASSERT_EQUAL_UINT32( 1u, itNvic_CountCnt );

    /* Pending state is cleared by interrupt entry */
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, &pending ) );
    TEST_ASSERT_EQUAL( NVIC_IRQ_INACTIVE, pending );
}


/**
 * \brief   Pending disabled interrupt is executed after its enabling.
 *
 * \details
 * 1. Sets handler of TIM16 line, disables the line and sets it pending.
 * 2. Enables the line.
 *
 * \par Expected results
 * 1. Handler is not called, line stays pending.
 * 2. Handler is called once, pending state is cleared.
 */
void It_Nvic_Set_PeriphIrq_Active_PendingInactiveIrq_HandlerCalledAfterActivation( void )
{
    nvic_IrqFlag_t pending = NVIC_IRQ_INACTIVE;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_LOW, ItNvic_CountHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Inactive( IT_NVIC_IRQ_LOW ) );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, NVIC_IRQ_ACTIVE ) );
    ItNvic_Wait();

    /* Disabled interrupt stays pending */
    TEST_ASSERT_EQUAL_UINT32( 0u, itNvic_CountCnt );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, &pending ) );
    TEST_ASSERT_EQUAL( NVIC_IRQ_ACTIVE, pending );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( IT_NVIC_IRQ_LOW ) );
    ItNvic_Wait();

    TEST_ASSERT_EQUAL_UINT32( 1u, itNvic_CountCnt );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, &pending ) );
    TEST_ASSERT_EQUAL( NVIC_IRQ_INACTIVE, pending );
}


/**
 * \brief   Pending state cleared before enabling does not call the handler.
 *
 * \details Sets handler of disabled TIM16 line, sets the line pending, clears pending
 *          state and enables the line.
 *
 * \par Expected results
 * - Pending state reads back NVIC_IRQ_INACTIVE after clearing.
 * - Handler is not called.
 */
void It_Nvic_Set_PeriphIrq_Pending_ClearedBeforeActivation_HandlerNotCalled( void )
{
    nvic_IrqFlag_t pending = NVIC_IRQ_ACTIVE;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_LOW, ItNvic_CountHandler ) );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, NVIC_IRQ_ACTIVE   ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, NVIC_IRQ_INACTIVE ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, &pending ) );
    TEST_ASSERT_EQUAL( NVIC_IRQ_INACTIVE, pending );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( IT_NVIC_IRQ_LOW ) );
    ItNvic_Wait();

    TEST_ASSERT_EQUAL_UINT32( 0u, itNvic_CountCnt );
}


/**
 * \brief   Disabled interrupt does not call the handler.
 *
 * \details Sets handler of TIM16 line, enables and disables the line and sets it
 *          pending.
 *
 * \par Expected results
 * - Handler is not called.
 */
void It_Nvic_Set_PeriphIrq_Inactive_ActiveIrq_HandlerNotCalled( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_LOW, ItNvic_CountHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active  ( IT_NVIC_IRQ_LOW ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Inactive( IT_NVIC_IRQ_LOW ) );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, NVIC_IRQ_ACTIVE ) );
    ItNvic_Wait();

    TEST_ASSERT_EQUAL_UINT32( 0u, itNvic_CountCnt );
}


/**
 * \brief   Interrupt without registered handler calls the custom default handler.
 *
 * \details Sets custom default handler (disables TIM16 line when called), enables TIM16
 *          line without registered handler and sets it pending. Then tries to set
 *          NVIC_NULL_PTR default handler.
 *
 * \par Expected results
 * - Custom default handler is called once.
 * - NVIC_NULL_PTR default handler: NVIC_REQUEST_ERROR.
 */
void It_Nvic_Set_DefaultHandler_IrqWithoutHandler_DefaultHandlerCalled( void )
{
    /* Line without registered handler is routed to the default handler */
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_DefaultHandler( ItNvic_DefaultHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( IT_NVIC_IRQ_LOW ) );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, NVIC_IRQ_ACTIVE ) );
    ItNvic_Wait();

    TEST_ASSERT_EQUAL_UINT32( 1u, itNvic_DefaultCnt );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_DefaultHandler( NVIC_NULL_PTR ) );
}


/**
 * \brief   Nvic_Deinit() on target replaces registered handlers by default handler.
 *
 * \details Sets handler of TIM16 line and custom default handler, deinitializes the
 *          module, reads the TIM16 handler, then enables the line and sets it pending.
 *
 * \par Expected results
 * - TIM16 handler is not the registered handler any more.
 * - Pending line calls the custom default handler (vector table in RAM is still used),
 *   registered handler is not called.
 */
void It_Nvic_Deinit_RegisteredHandler_ReplacedByDefaultHandler( void )
{
    nvic_IsrCallback_t handler = NVIC_NULL_PTR;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_LOW, ItNvic_CountHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_DefaultHandler( ItNvic_DefaultHandler ) );

    Nvic_Deinit();

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Handler( IT_NVIC_IRQ_LOW, &handler ) );
    TEST_ASSERT_NOT_EQUAL( ItNvic_CountHandler, handler );

    /* Vector table is still used (VTOR) - pending line calls the default handler */
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( IT_NVIC_IRQ_LOW ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, NVIC_IRQ_ACTIVE ) );
    ItNvic_Wait();

    TEST_ASSERT_EQUAL_UINT32( 0u, itNvic_CountCnt );
    TEST_ASSERT_EQUAL_UINT32( 1u, itNvic_DefaultCnt );
}

/*------------------------- Priority and preemption --------------------------*/

/**
 * \brief   All priority values of peripheral interrupt are read back from hardware.
 *
 * \details Sets priorities 0 - 3 (2 priority bits) of TIM16 line and reads them back while
 *          TIM17 line (next field of the same priority register word) keeps priority 1,
 *          then sets priority 4.
 *
 * \par Expected results
 * - Every priority 0 - 3 reads back, TIM17 priority stays 1 (word access of IP).
 * - Priority 4: NVIC_REQUEST_ERROR, priority 3 is kept.
 */
void It_Nvic_Set_PeriphIrq_Prio_AllValues_ReadBack( void )
{
    nvic_IrqPrio_t irqPrio = 0u;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Prio( IT_NVIC_IRQ_HIGH, IT_NVIC_PRIO_MORE_URGENT ) );

    for( nvic_IrqPrio_t prioIdx = 0u; IT_NVIC_PRIO_MAX >= prioIdx; prioIdx++ )
    {
        TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Prio( IT_NVIC_IRQ_LOW, prioIdx ) );
        TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Prio( IT_NVIC_IRQ_LOW, &irqPrio ) );
        TEST_ASSERT_EQUAL_UINT32( prioIdx, irqPrio );

        TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Prio( IT_NVIC_IRQ_HIGH, &irqPrio ) );
        TEST_ASSERT_EQUAL_UINT32( IT_NVIC_PRIO_MORE_URGENT, irqPrio );
    }

    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_PeriphIrq_Prio( IT_NVIC_IRQ_LOW, IT_NVIC_PRIO_MAX + 1u ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_PeriphIrq_Prio( IT_NVIC_IRQ_LOW, &irqPrio ) );
    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_PRIO_MAX, irqPrio );
}


/**
 * \brief   Interrupt with higher priority preempts running handler.
 *
 * \details TIM16 line (priority 2) handler sets TIM17 line (priority 1) pending during
 *          its execution. Both handlers log their events, TIM16 line is set pending.
 *
 * \par Expected results
 * - 3 events in order: low priority start, high priority, low priority end.
 */
void It_Nvic_Set_PeriphIrq_Prio_HigherPriority_PreemptsRunningHandler( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_LOW,  ItNvic_LowPrioHandler  ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_HIGH, ItNvic_HighPrioHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Prio( IT_NVIC_IRQ_LOW,  IT_NVIC_PRIO_LESS_URGENT ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Prio( IT_NVIC_IRQ_HIGH, IT_NVIC_PRIO_MORE_URGENT ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( IT_NVIC_IRQ_LOW  ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( IT_NVIC_IRQ_HIGH ) );

    /* Low priority handler sets the high priority interrupt pending */
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, NVIC_IRQ_ACTIVE ) );
    ItNvic_Wait();

    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_NESTED_EV_CNT, itNvic_EventCnt );
    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_EV_LOW_START, itNvic_EventLog[ IT_NVIC_LOG_IDX_FIRST  ] );
    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_EV_HIGH,      itNvic_EventLog[ IT_NVIC_LOG_IDX_SECOND ] );
    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_EV_LOW_END,   itNvic_EventLog[ IT_NVIC_LOG_IDX_THIRD  ] );
}


/**
 * \brief   Interrupt with lower priority waits for the running handler.
 *
 * \details TIM16 line (priority 1) handler sets TIM17 line (priority 2) pending during
 *          its execution. Both handlers log their events, TIM16 line is set pending.
 *
 * \par Expected results
 * - 3 events in order: low priority start, low priority end, high priority (tail
 *   chained).
 */
void It_Nvic_Set_PeriphIrq_Prio_LowerPriority_ExecutedAfterRunningHandler( void )
{
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_LOW,  ItNvic_LowPrioHandler  ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_HIGH, ItNvic_HighPrioHandler ) );

    /* "High" interrupt has lower urgency than the running "low" handler */
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Prio( IT_NVIC_IRQ_LOW,  IT_NVIC_PRIO_MORE_URGENT ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Prio( IT_NVIC_IRQ_HIGH, IT_NVIC_PRIO_LESS_URGENT ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( IT_NVIC_IRQ_LOW  ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( IT_NVIC_IRQ_HIGH ) );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, NVIC_IRQ_ACTIVE ) );
    ItNvic_Wait();

    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_NESTED_EV_CNT, itNvic_EventCnt );
    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_EV_LOW_START, itNvic_EventLog[ IT_NVIC_LOG_IDX_FIRST  ] );
    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_EV_LOW_END,   itNvic_EventLog[ IT_NVIC_LOG_IDX_SECOND ] );
    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_EV_HIGH,      itNvic_EventLog[ IT_NVIC_LOG_IDX_THIRD  ] );
}


/**
 * \brief   Globally masked interrupt is executed after unmasking.
 *
 * \details
 * 1. Sets handler of TIM16 line, enables the line, masks interrupts globally
 *    (Nvic_Set_InterruptsInactive) and sets the line pending.
 * 2. Unmasks interrupts globally (Nvic_Set_InterruptsActive).
 *
 * \par Expected results
 * 1. Handler is not called.
 * 2. Handler is called once.
 */
void It_Nvic_Set_InterruptsInactive_PendingIrq_ExecutedAfterActivation( void )
{
    uint32_t countMasked = IT_NVIC_UNWRITTEN;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Handler( IT_NVIC_IRQ_LOW, ItNvic_CountHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Active( IT_NVIC_IRQ_LOW ) );

    Nvic_Set_InterruptsInactive();

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_PeriphIrq_Pending( IT_NVIC_IRQ_LOW, NVIC_IRQ_ACTIVE ) );
    ItNvic_Wait();
    countMasked = itNvic_CountCnt;

    Nvic_Set_InterruptsActive();
    ItNvic_Wait();

    TEST_ASSERT_EQUAL_UINT32( 0u, countMasked );
    TEST_ASSERT_EQUAL_UINT32( 1u, itNvic_CountCnt );
}

/*------------------------------ Core exceptions -----------------------------*/

/**
 * \brief   SysTick core exception calls the registered handler periodically.
 *
 * \details Sets SysTick handler, reads it back, starts SysTick with 1 ms interval
 *          (RCC module) and waits for 10 interrupts (loop timeout).
 *
 * \par Expected results
 * - Handler reads back the set handler.
 * - Handler is called at least 10x before timeout.
 */
void It_Nvic_Set_CoreIrq_Handler_SysTick_HandlerCalledPeriodically( void )
{
    nvic_IsrCallback_t handler = NVIC_NULL_PTR;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_CoreIrq_Handler( NVIC_CORE_IRQ_SYSTICK, ItNvic_SysTickHandler ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Handler( NVIC_CORE_IRQ_SYSTICK, &handler ) );
    TEST_ASSERT_EQUAL_PTR( ItNvic_SysTickHandler, handler );

    TEST_ASSERT_EQUAL( RCC_REQUEST_OK, Rcc_Set_SysTickInterval( 1u ) );

    for( volatile uint32_t loopIdx = 0u;
         ( IT_NVIC_SYSTICK_WAIT_LOOPS > loopIdx          ) &&
         ( IT_NVIC_SYSTICK_CNT        > itNvic_SysTickCnt );
         loopIdx++ )
    {
        /* Wait for SysTick interrupts */
    }

    TEST_ASSERT_GREATER_OR_EQUAL_UINT32( IT_NVIC_SYSTICK_CNT, itNvic_SysTickCnt );
}


/**
 * \brief   Priorities of configurable core exceptions are read back from hardware.
 *
 * \details Sets priority 2 of SysTick, 3 of PendSV (both in SHPR3) and 1 of SVCall
 *          (SHPR2) and reads them back, then sets priority of NMI and HardFault.
 *
 * \par Expected results
 * - SysTick 2, PendSV 3, SVCall 1 read back (fields of one word do not overwrite each other).
 * - NMI, HardFault (fixed priority): NVIC_REQUEST_ERROR.
 */
void It_Nvic_Set_CoreIrq_Prio_ConfigurableExceptions_ReadBack( void )
{
    nvic_IrqPrio_t irqPrio = 0u;

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_SYSTICK, IT_NVIC_PRIO_LESS_URGENT ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_PENDSV,  IT_NVIC_PRIO_MAX         ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_SVCALL,  IT_NVIC_PRIO_MORE_URGENT ) );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Prio( NVIC_CORE_IRQ_SYSTICK, &irqPrio ) );
    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_PRIO_LESS_URGENT, irqPrio );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Prio( NVIC_CORE_IRQ_PENDSV, &irqPrio ) );
    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_PRIO_MAX, irqPrio );

    TEST_ASSERT_EQUAL( NVIC_REQUEST_OK, Nvic_Get_CoreIrq_Prio( NVIC_CORE_IRQ_SVCALL, &irqPrio ) );
    TEST_ASSERT_EQUAL_UINT32( IT_NVIC_PRIO_MORE_URGENT, irqPrio );

    /* Fixed priority exceptions */
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_NMI,       1u ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Set_CoreIrq_Prio( NVIC_CORE_IRQ_HARDFAULT, 1u ) );
}

/*----------------------------- Fault status / reset -------------------------*/

/**
 * \brief   Fault status is not available on Cortex-M0+.
 *
 * \details Calls the function with a preset structure and with NVIC_NULL_PTR pointer.
 *
 * \par Expected results
 * - NVIC_REQUEST_ERROR in both cases, the structure is not written.
 */
void It_Nvic_Get_FaultStatus_NotSupported_ReturnsError( void )
{
    nvic_FaultStatus_t faultStatus = { IT_NVIC_UNWRITTEN, IT_NVIC_UNWRITTEN, 0u, 0u };

    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_FaultStatus( &faultStatus ) );
    TEST_ASSERT_EQUAL( NVIC_REQUEST_ERROR, Nvic_Get_FaultStatus( NVIC_NULL_PTR ) );

    TEST_ASSERT_EQUAL_HEX32( IT_NVIC_UNWRITTEN, faultStatus.Cfsr );
    TEST_ASSERT_EQUAL_HEX32( IT_NVIC_UNWRITTEN, faultStatus.Hfsr );
}


/**
 * \brief   Floating point works on Cortex-M0+ without FPU (software library).
 *
 * \details Calls Nvic_Set_FpuActive() (no effect without FPU) and multiplies two
 *          volatile floats.
 *
 * \par Expected results
 * - The call returns, 1.5 x 2.5 = 3.75 (exact in single precision).
 */
void It_Nvic_Set_FpuActive_NoFpu_SoftwareFloatResult( void )
{
    volatile float factorA = IT_NVIC_FPU_FACTOR_A;
    volatile float factorB = IT_NVIC_FPU_FACTOR_B;
    float          product = 0.0f;

    Nvic_Set_FpuActive();

    product = factorA * factorB;
    TEST_ASSERT_TRUE( IT_NVIC_FPU_PRODUCT == product );
}


/**
 * \brief   Nvic_Set_SystemReset() resets the MCU.
 *
 * \details
 * 1. Stage 0: clears reset source flags, expects reset and requests system reset.
 * 2. Stage 1 (after reset): checks the reset source.
 *
 * \par Expected results
 * 1. MCU is reset, code after the request is not executed.
 * 2. Software reset flag is set.
 */
void It_Nvic_Set_SystemReset_ResetsMcu( void )
{
    const integrationTesting_Stage_t stage = IntegrationTesting_Get_Stage();

    if( 0u == stage )
    {
        TEST_ASSERT_EQUAL( RCC_REQUEST_OK, Rcc_Set_ResetSourceClear() );

        IntegrationTesting_Set_ResetExpected();

        Nvic_Set_SystemReset();

        TEST_FAIL_MESSAGE( "System reset did not occur" );
    }
    else
    {
        rcc_FlagState_t swReset = RCC_FLAG_INACTIVE;

        TEST_ASSERT_EQUAL( RCC_REQUEST_OK, Rcc_Get_ResetSource( RCC_RESET_SRC_SW, &swReset ) );
        TEST_ASSERT_EQUAL( RCC_FLAG_ACTIVE, swReset );
    }
}

/* ========================== LOCAL FUNCTIONS =============================== */

/**
 * \brief Short wait - interrupt entry and handler execution.
 */
static void ItNvic_Wait( void )
{
    for( volatile uint32_t loopIdx = 0u; IT_NVIC_WAIT_LOOPS > loopIdx; loopIdx++ )
    {
        /* Busy wait */
    }
}


/**
 * \brief Stores event into the event log.
 *
 * \param event [in]: Event identification
 */
static void ItNvic_Log( uint32_t event )
{
    if( IT_NVIC_LOG_SIZE > itNvic_EventCnt )
    {
        itNvic_EventLog[ itNvic_EventCnt ] = event;
    }
    else
    {
        /* Log is full */
    }

    itNvic_EventCnt++;
}


/**
 * \brief Low priority handler - sets high priority interrupt pending during its execution.
 */
static void ItNvic_LowPrioHandler( void )
{
    ItNvic_Log( IT_NVIC_EV_LOW_START );

    (void)Nvic_Set_PeriphIrq_Pending( IT_NVIC_IRQ_HIGH, NVIC_IRQ_ACTIVE );
    ItNvic_Wait();

    ItNvic_Log( IT_NVIC_EV_LOW_END );
}


/**
 * \brief High priority handler - logs its execution.
 */
static void ItNvic_HighPrioHandler( void )
{
    ItNvic_Log( IT_NVIC_EV_HIGH );
}


/**
 * \brief Handler counting its calls.
 */
static void ItNvic_CountHandler( void )
{
    itNvic_CountCnt++;
}


/**
 * \brief Custom default handler counting its calls.
 */
static void ItNvic_DefaultHandler( void )
{
    itNvic_DefaultCnt++;

    /* Pending line without handler would be entered again - disable it */
    (void)Nvic_Set_PeriphIrq_Inactive( IT_NVIC_IRQ_LOW );
}


/**
 * \brief SysTick handler counting its calls.
 */
static void ItNvic_SysTickHandler( void )
{
    itNvic_SysTickCnt++;
}
