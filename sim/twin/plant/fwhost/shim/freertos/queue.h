/**
 * @file    queue.h
 * @brief   Host shim of the ESP-IDF 6.0.3 FreeRTOS `queue.h`.
 *
 * @details The macros map onto the generic functions exactly as the kernel
 *          header does (xQueueSend -> xQueueGenericSend(..., queueSEND_TO_BACK),
 *          xQueueOverwrite -> queueOVERWRITE, xQueueCreate -> xQueueGenericCreate).
 *          Blocking, timeouts and wake order follow queue.c: waiters are served
 *          highest priority first, a timeout is judged in whole ticks from the
 *          tick count at entry, and a woken higher-priority task preempts.
 */
#ifndef FWHOST_FREERTOS_QUEUE_H
#define FWHOST_FREERTOS_QUEUE_H

#include "FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct QueueDefinition   * QueueHandle_t;

#define queueSEND_TO_BACK                     ( ( BaseType_t ) 0 )
#define queueSEND_TO_FRONT                    ( ( BaseType_t ) 1 )
#define queueOVERWRITE                        ( ( BaseType_t ) 2 )

#define queueQUEUE_TYPE_BASE                  ( ( uint8_t ) 0U )
#define queueQUEUE_TYPE_MUTEX                 ( ( uint8_t ) 1U )
#define queueQUEUE_TYPE_BINARY_SEMAPHORE      ( ( uint8_t ) 3U )

QueueHandle_t xQueueGenericCreate( const UBaseType_t uxQueueLength,
                                   const UBaseType_t uxItemSize,
                                   const uint8_t ucQueueType );
BaseType_t xQueueGenericSend( QueueHandle_t xQueue,
                              const void * const pvItemToQueue,
                              TickType_t xTicksToWait,
                              const BaseType_t xCopyPosition );
BaseType_t xQueuePeek( QueueHandle_t xQueue,
                       void * const pvBuffer,
                       TickType_t xTicksToWait );
BaseType_t xQueueReceive( QueueHandle_t xQueue,
                          void * const pvBuffer,
                          TickType_t xTicksToWait );
UBaseType_t uxQueueMessagesWaiting( const QueueHandle_t xQueue );

#define xQueueCreate( uxQueueLength, uxItemSize )    xQueueGenericCreate( ( uxQueueLength ), ( uxItemSize ), ( queueQUEUE_TYPE_BASE ) )
#define xQueueSend( xQueue, pvItemToQueue, xTicksToWait ) \
    xQueueGenericSend( ( xQueue ), ( pvItemToQueue ), ( xTicksToWait ), queueSEND_TO_BACK )
#define xQueueOverwrite( xQueue, pvItemToQueue ) \
    xQueueGenericSend( ( xQueue ), ( pvItemToQueue ), 0, queueOVERWRITE )

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_FREERTOS_QUEUE_H */
