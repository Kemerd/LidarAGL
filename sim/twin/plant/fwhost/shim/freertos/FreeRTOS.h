/**
 * @file    FreeRTOS.h
 * @brief   Host shim of the ESP-IDF 6.0.3 FreeRTOS kernel headers (IDF dual-core
 *          kernel, CONFIG_FREERTOS_SMP not set, xtensa portmacro.h types).
 *
 * @details Types, tick constants and the port-level primitives the firmware
 *          uses. Everything is executed by the lockstep scheduler in
 *          src/fwh_kernel.c: one fibre per task, virtual time only.
 *
 *          configASSERT() is `assert()` in the IDF port; on the chip a failed
 *          assert prints "assert failed: ..." and aborts, which is a panic and
 *          a reset. The shim routes it to the host's panic path for the same
 *          outcome (ESP_RST_PANIC) instead of killing the host process.
 */
#ifndef FWHOST_FREERTOS_H
#define FWHOST_FREERTOS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Port types (portmacro.h, xtensa) ------------------------------------ */
typedef uint8_t           StackType_t;    /* portSTACK_TYPE */
typedef int               BaseType_t;     /* portBASE_TYPE  */
typedef unsigned          UBaseType_t;
typedef uint32_t          TickType_t;
#define portMAX_DELAY     ( TickType_t ) 0xffffffffUL
#define portTICK_PERIOD_MS              ( ( TickType_t ) 1000 / configTICK_RATE_HZ )

/* ---- Kernel config the firmware can see --------------------------------- */
#define configTICK_RATE_HZ              ( CONFIG_FREERTOS_HZ )
#define configMAX_TASK_NAME_LEN         ( CONFIG_FREERTOS_MAX_TASK_NAME_LEN )
#define configNUMBER_OF_CORES           ( CONFIG_FREERTOS_NUMBER_OF_CORES )
#define configEXPECTED_IDLE_TIME_BEFORE_SLEEP ( CONFIG_FREERTOS_IDLE_TIME_BEFORE_SLEEP )

/* ---- projdefs.h ----------------------------------------------------------- */
#define pdMS_TO_TICKS( xTimeInMs )    ( ( TickType_t ) ( ( ( TickType_t ) ( xTimeInMs ) * ( TickType_t ) configTICK_RATE_HZ ) / ( TickType_t ) 1000U ) )
#define pdFALSE                                  ( ( BaseType_t ) 0 )
#define pdTRUE                                   ( ( BaseType_t ) 1 )
#define pdPASS                                   ( pdTRUE )
#define pdFAIL                                   ( pdFALSE )
#define errQUEUE_EMPTY                           ( ( BaseType_t ) 0 )
#define errQUEUE_FULL                            ( ( BaseType_t ) 0 )

/* ---- Spinlock / critical sections (spinlock.h, portmacro.h) --------------- */
#define SPINLOCK_FREE          0xB33FFFFF
typedef struct {
    uint32_t owner;
    uint32_t count;
} spinlock_t;
typedef spinlock_t portMUX_TYPE;
#define SPINLOCK_INITIALIZER   {.owner = SPINLOCK_FREE, .count = 0}
#define portMUX_INITIALIZER_UNLOCKED  SPINLOCK_INITIALIZER

/**
 * @brief  Enter a critical section on @p mux (vPortEnterCritical). Blocking
 *         inside a critical section is a kernel assertion, as on the chip.
 */
void vPortEnterCritical(portMUX_TYPE *mux);
/** @brief  Leave a critical section on @p mux (vPortExitCritical). */
void vPortExitCritical(portMUX_TYPE *mux);
#define portENTER_CRITICAL(mux)   vPortEnterCritical(mux)
#define portEXIT_CRITICAL(mux)    vPortExitCritical(mux)

/** @brief  True while the scheduler is servicing a peripheral interrupt. */
BaseType_t xPortInIsrContext(void);

/** @brief  Core of the running task (0 when called from interrupt context). */
BaseType_t xPortGetCoreID(void);

/* ---- configASSERT --------------------------------------------------------- */
/**
 * @brief  Failed-assert path: prints newlib's "assert failed:" line and
 *         aborts, i.e. a panic reset.
 */
void fwh_assert_failed(const char *file, int line, const char *func, const char *expr)
    __attribute__((__noreturn__));
#define configASSERT( a ) do {                                              \
        if (!(a)) { fwh_assert_failed(__FILE__, __LINE__, __func__, #a); }  \
    } while (0)

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_FREERTOS_H */
