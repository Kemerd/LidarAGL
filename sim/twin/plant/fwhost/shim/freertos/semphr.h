/**
 * @file    semphr.h
 * @brief   Host shim of the ESP-IDF 6.0.3 FreeRTOS `semphr.h`.
 *
 * @details A mutex is a queue of length 1 and item size 0 with an owner, as in
 *          queue.c. CONFIG_FREERTOS_CHECK_MUTEX_GIVEN_BY_OWNER is set in the flown
 *          config (line 2390), so a give by a non-owner is a kernel assertion.
 *          Priority inheritance is not modelled (README, open items).
 */
#ifndef FWHOST_FREERTOS_SEMPHR_H
#define FWHOST_FREERTOS_SEMPHR_H

#include "queue.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef QueueHandle_t SemaphoreHandle_t;

#define semGIVE_BLOCK_TIME                  ( ( TickType_t ) 0U )

QueueHandle_t xQueueCreateMutex( const uint8_t ucQueueType );
BaseType_t xQueueSemaphoreTake( QueueHandle_t xQueue,
                                TickType_t xTicksToWait );

#define xSemaphoreCreateMutex()    xQueueCreateMutex( queueQUEUE_TYPE_MUTEX )
#define xSemaphoreTake( xSemaphore, xBlockTime )    xQueueSemaphoreTake( ( xSemaphore ), ( xBlockTime ) )
#define xSemaphoreGive( xSemaphore )    xQueueGenericSend( ( QueueHandle_t ) ( xSemaphore ), NULL, semGIVE_BLOCK_TIME, queueSEND_TO_BACK )

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_FREERTOS_SEMPHR_H */
