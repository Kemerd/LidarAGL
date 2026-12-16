/**
 * @file    task.h
 * @brief   Host shim of the ESP-IDF 6.0.3 FreeRTOS `task.h` plus the IDF
 *          addition xTaskCreatePinnedToCore (freertos/idf_additions.h).
 */
#ifndef FWHOST_FREERTOS_TASK_H
#define FWHOST_FREERTOS_TASK_H

#include "FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct tskTaskControlBlock * TaskHandle_t;
typedef void (* TaskFunction_t)( void * );

#define tskIDLE_PRIORITY    ( ( UBaseType_t ) 0U )
#define tskNO_AFFINITY      ( ( BaseType_t ) 0x7FFFFFFF )

#define taskENTER_CRITICAL( x )   portENTER_CRITICAL( x )
#define taskEXIT_CRITICAL( x )    portEXIT_CRITICAL( x )

/**
 * @brief  Create a task pinned to @p xCoreID (idf_additions.h signature).
 * @return pdPASS, or errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY on a bad argument.
 */
BaseType_t xTaskCreatePinnedToCore( TaskFunction_t pxTaskCode,
                                    const char * const pcName,
                                    const uint32_t ulStackDepth,
                                    void * const pvParameters,
                                    UBaseType_t uxPriority,
                                    TaskHandle_t * const pxCreatedTask,
                                    const BaseType_t xCoreID );

/** @brief  Block the calling task for @p xTicksToDelay ticks (0 = yield). */
void vTaskDelay( const TickType_t xTicksToDelay );

/** @brief  Ticks since the scheduler started (stepped across light sleep). */
TickType_t xTaskGetTickCount( void );

#define errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY    ( -1 )

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_FREERTOS_TASK_H */
