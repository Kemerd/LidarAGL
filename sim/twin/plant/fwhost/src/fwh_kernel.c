/**
 * @file    fwh_kernel.c
 * @brief   Deterministic lockstep FreeRTOS kernel: tasks as Windows fibres,
 *          queues, semaphores, mutexes, critical sections, the tick, and the
 *          virtual-time event loop (with light-sleep entry).
 *
 * @details Model (README, "Scheduler"):
 *          - The thread's own fibre is the scheduler and the interrupt context.
 *          - A task runs until it blocks; code costs zero virtual time.
 *          - The ready task with the highest priority runs first; equal
 *            priorities run in the order they became ready (FIFO).
 *          - Waking a task of HIGHER priority than the running one preempts the
 *            runner at that point (it resumes first among its priority).
 *            Lower or equal priority wakes run after the runner blocks. The two
 *            cores are affinity labels: their tasks are serialised, never
 *            concurrent (a woken task on the other core with lower priority
 *            runs after the waker blocks, not in parallel; same instant).
 *          - Time advances only when every task is blocked, to the earliest of:
 *            a task timeout (on a tick boundary), a UART wire event, an I2S DMA
 *            buffer boundary, the TWDT deadline, the end of a light sleep, or
 *            the caller's run_until limit.
 *          - Timeouts follow xTaskCheckForTimeOut: a wait of N ticks entered at
 *            tick k ends when the tick count reaches k + N.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fwh_internal.h"
#include "esp_log.h"

/* ==========================================================================
 *  Types
 * ========================================================================== */

/** Task states. A RUNNING task is READY and equal to K.current. */
typedef enum {
    TS_READY   = 1,
    TS_BLOCKED = 2,
    TS_DELETED = 3,
} task_state_t;

/** Task control block. */
struct fwh_task {
    uint32_t        magic;                      /**< FWH_TASK_MAGIC              */
    char            name[configMAX_TASK_NAME_LEN];
    TaskFunction_t  fn;                         /**< task body                   */
    void           *arg;                        /**< its argument                */
    void          (*main_entry)(void);          /**< IDF main_task body, or NULL */
    UBaseType_t     prio;
    BaseType_t      affinity;                   /**< 0, 1 or tskNO_AFFINITY      */
    uint32_t        stack_depth;                /**< recorded, not enforced      */
    void           *fiber;
    task_state_t    state;
    int64_t         ready_seq;                  /**< FIFO order among equals     */
    uint64_t        wake_us;                    /**< timeout deadline or NEVER   */
    fwh_waitlist_t *wl;                         /**< list it is blocked on       */
    fwh_task_t     *wl_next;
    bool            woken;                      /**< last block ended by an event */
    int             crit_nesting;               /**< critical-section depth      */
    bool            yield_pending;              /**< preemption deferred by crit */
    uint64_t        spin_at_us;                 /**< time of the spin count      */
    uint64_t        spin;                       /**< kernel calls at spin_at_us  */
};

/** Queue / semaphore / mutex (queue.c's QueueDefinition). */
struct QueueDefinition {
    uint32_t        magic;                      /**< FWH_QUEUE_MAGIC             */
    uint8_t         type;                       /**< queueQUEUE_TYPE_*           */
    UBaseType_t     length;
    UBaseType_t     item_size;
    UBaseType_t     count;
    UBaseType_t     read_idx;
    uint8_t        *storage;                    /**< length * item_size bytes    */
    fwh_waitlist_t  wait_rx;                    /**< blocked receivers / takers  */
    fwh_waitlist_t  wait_tx;                    /**< blocked senders             */
    fwh_task_t     *holder;                     /**< mutex holder                */
};

/** One per-boot allocation; the list is freed at reset. */
typedef struct arena_block {
    struct arena_block *next;
    /* payload follows, max-aligned */
} arena_block_t;

/** Kernel singleton. */
static struct {
    bool         inited;
    bool         converted;                     /**< we converted the thread     */
    void        *sched_fiber;
    uint64_t     now_us;
    uint64_t     boot_us;
    fwh_task_t  *tasks[FWH_MAX_TASKS];
    int          ntasks;
    fwh_task_t  *current;
    int64_t      seq_back;
    int64_t      seq_front;
    bool         in_isr;
    bool         asleep;
    uint64_t     sleep_start_us;
    uint64_t     sleep_end_us;
    arena_block_t *arena;
} K;

/**
 * Light-sleep veto report (diagnostics, cumulative over the host's life like
 * the counters): idle time during which the chip stayed awake, by reason.
 * A reason is "lock <name>" when a PM lock kept the mode out of LIGHT_SLEEP,
 * "timeout <task>" when the nearest task unblock was under
 * configEXPECTED_IDLE_TIME_BEFORE_SLEEP ticks away, or the PM config itself.
 */
static struct {
    fwhost_sleep_veto_t b[FWHOST_MAX_SLEEP_VETOES];
    size_t              n;
    int                 cur;        /**< bucket charged while idle, or -1 */
} V = { .cur = -1 };

/** @brief  Bucket index for @p reason (created on first use; -1 when full). */
static int veto_bucket(const char *kind, const char *who)
{
    char r[sizeof V.b[0].reason];
    snprintf(r, sizeof r, "%s %s", kind, who != NULL ? who : "?");
    for (size_t i = 0; i < V.n; ++i) {
        if (strcmp(V.b[i].reason, r) == 0) {
            return (int)i;
        }
    }
    if (V.n >= FWHOST_MAX_SLEEP_VETOES) {
        return -1;
    }
    memcpy(V.b[V.n].reason, r, sizeof r);
    V.b[V.n].idle_us = 0;
    return (int)V.n++;
}

/** @brief  Charge @p dt_us of awake idle time to the current veto reason. */
static void veto_charge(uint64_t dt_us)
{
    if (V.cur >= 0 && dt_us > 0u) {
        V.b[V.cur].idle_us += dt_us;
    }
}

size_t fwh_sleep_vetoes(fwhost_sleep_veto_t *out, size_t cap)
{
    if (out != NULL) {
        size_t n = (V.n < cap) ? V.n : cap;
        memcpy(out, V.b, n * sizeof V.b[0]);
    }
    return V.n;
}

void fwh_sleep_vetoes_clear(void)
{
    memset(&V, 0, sizeof V);
    V.cur = -1;
}

/** Host fibre stack: the firmware's stack depths are recorded, not enforced. */
#define FWH_FIBER_COMMIT   (256u * 1024u)
#define FWH_FIBER_RESERVE  (2u * 1024u * 1024u)
#define FWH_SPIN_LIMIT     20000000ull           /**< calls at one instant        */
#define FWH_MAX_PRIORITIES 25u                   /**< configMAX_PRIORITIES (IDF)  */
#define LIGHT_SLEEP_EARLY_WAKEUP_US 100u         /**< pm_impl.c                   */

/* ==========================================================================
 *  Small helpers
 * ========================================================================== */

/** @brief  Validate a task pointer handed back from anywhere. */
static fwh_task_t *task_check(fwh_task_t *t, const char *where)
{
    if (t == NULL || t->magic != FWH_TASK_MAGIC) {
        fwh_fatal("%s: invalid task pointer %p", where, (void *)t);
    }
    return t;
}

/** @brief  Validate a queue handle; a bad handle is a firmware bug, so panic like configASSERT. */
static struct QueueDefinition *queue_check(QueueHandle_t q, const char *where)
{
    if (q == NULL || q->magic != FWH_QUEUE_MAGIC) {
        /* On the chip configASSERT( pxQueue ) fires; same outcome here. */
        fwh_assert_failed(__FILE__, __LINE__, where, "pxQueue");
    }
    return q;
}

/** @brief  Put @p t at the back (or front) of its priority's ready order. */
static void make_ready(fwh_task_t *t, bool front)
{
    t->state     = TS_READY;
    t->ready_seq = front ? --K.seq_front : ++K.seq_back;
}

/** @brief  Insert @p t into @p wl by priority (highest first, FIFO among equals). */
static void wl_insert(fwh_waitlist_t *wl, fwh_task_t *t)
{
    fwh_task_t **pp = &wl->head;
    while (*pp != NULL && (*pp)->prio >= t->prio) {
        pp = &(*pp)->wl_next;
    }
    t->wl_next = *pp;
    *pp        = t;
    t->wl      = wl;
}

/** @brief  Remove @p t from whatever wait list holds it. */
static void wl_remove(fwh_task_t *t)
{
    if (t->wl == NULL) {
        return;
    }
    fwh_task_t **pp = &t->wl->head;
    while (*pp != NULL && *pp != t) {
        pp = &(*pp)->wl_next;
    }
    if (*pp == t) {
        *pp = t->wl_next;
    }
    t->wl      = NULL;
    t->wl_next = NULL;
}

/** @brief  The highest-priority READY task, FIFO among equals; NULL when none. */
static fwh_task_t *pick_ready(void)
{
    fwh_task_t *best = NULL;
    for (int i = 0; i < K.ntasks; ++i) {
        fwh_task_t *t = K.tasks[i];
        if (t == NULL || t->state != TS_READY) {
            continue;
        }
        if (best == NULL || t->prio > best->prio ||
            (t->prio == best->prio && t->ready_seq < best->ready_seq)) {
            best = t;
        }
    }
    return best;
}

/** @brief  Leave the running task's fibre for the scheduler. */
static void switch_to_scheduler(void)
{
    SwitchToFiber(K.sched_fiber);
}

/** @brief  Preempt the runner in favour of a task that just became ready. */
static void preempt_current(void)
{
    fwh_task_t *cur = K.current;
    make_ready(cur, true);              /* resumes first among its priority */
    switch_to_scheduler();
}

/** @brief  Apply the preemption rule after @p woken became ready. */
static void maybe_preempt(const fwh_task_t *woken)
{
    if (K.in_isr || K.current == NULL || woken->prio <= K.current->prio) {
        return;
    }
    if (K.current->crit_nesting > 0) {
        K.current->yield_pending = true;    /* FreeRTOS yields on critical exit */
        return;
    }
    preempt_current();
}

/* ==========================================================================
 *  Public kernel helpers (fwh_internal.h)
 * ========================================================================== */

uint64_t fwh_now_us(void)  { return K.now_us; }
uint64_t fwh_boot_us(void) { return K.boot_us; }

TickType_t fwh_tick(void)
{
    /* The tick interrupt has fired floor(elapsed / 10 ms) times since boot. */
    return (TickType_t)((K.now_us - K.boot_us) / FWH_TICK_US);
}

uint64_t fwh_tick_deadline_us(TickType_t ticks)
{
    if (ticks == portMAX_DELAY) {
        return FWH_NEVER;               /* INCLUDE_vTaskSuspend: wait forever */
    }
    uint64_t target_tick = (uint64_t)fwh_tick() + (uint64_t)ticks;
    return K.boot_us + target_tick * FWH_TICK_US;
}

bool        fwh_in_isr(void)   { return K.in_isr; }
bool        fwh_asleep(void)   { return K.asleep; }
fwh_task_t *fwh_current(void)  { return K.in_isr ? NULL : K.current; }

const char *fwh_task_name(const fwh_task_t *t)
{
    return (t != NULL) ? t->name : "?";
}

BaseType_t fwh_task_affinity(const fwh_task_t *t)
{
    return (t != NULL) ? t->affinity : tskNO_AFFINITY;
}

int fwh_task_core(const fwh_task_t *t)
{
    /* An unpinned task is reported on core 0 (serialised model). */
    if (t == NULL || t->affinity == tskNO_AFFINITY) {
        return 0;
    }
    return (int)t->affinity;
}

void fwh_spin_check(void)
{
    fwh_task_t *t = fwh_current();
    if (t == NULL) {
        return;
    }
    /* Count kernel calls made at one virtual instant; a loop that never lets
     * time pass cannot be represented by a zero-time model, so stop loudly. */
    if (t->spin_at_us != K.now_us) {
        t->spin_at_us = K.now_us;
        t->spin       = 0;
    }
    if (++t->spin > FWH_SPIN_LIMIT) {
        fwh_fatal("task \"%s\" made %llu kernel calls at t=%llu us without blocking "
                  "(zero-time busy loop)", t->name,
                  (unsigned long long)t->spin, (unsigned long long)K.now_us);
    }
}

void *fwh_boot_alloc(size_t n)
{
    /* Header rounded up so the payload keeps max alignment. */
    size_t hdr = (sizeof(arena_block_t) + 15u) & ~(size_t)15u;
    if (n > (SIZE_MAX - hdr)) {
        fwh_fatal("fwh_boot_alloc: size overflow (%zu)", n);
    }
    arena_block_t *b = (arena_block_t *)calloc(1, hdr + n);
    if (b == NULL) {
        fwh_fatal("fwh_boot_alloc: out of host memory (%zu bytes)", n);
    }
    b->next = K.arena;
    K.arena = b;
    return (uint8_t *)b + hdr;
}

bool fwh_block(fwh_waitlist_t *wl, uint64_t wake_us)
{
    fwh_task_t *t = fwh_current();
    if (t == NULL) {
        fwh_fatal("fwh_block called outside task context");
    }
    /* Blocking with interrupts masked is a kernel assertion on the chip. */
    if (t->crit_nesting > 0) {
        fwh_assert_failed(__FILE__, __LINE__, __func__,
                          "blocking call inside a critical section");
    }
    t->spin    = 0;
    t->woken   = false;
    t->wake_us = wake_us;
    t->state   = TS_BLOCKED;
    if (wl != NULL) {
        wl_insert(wl, t);
    }
    switch_to_scheduler();
    /* Resumed by the scheduler: either an event or the timeout. */
    return t->woken;
}

bool fwh_isr_enter(void)
{
    bool prev = K.in_isr;
    K.in_isr  = true;
    return prev;
}

void fwh_isr_exit(bool prev)
{
    K.in_isr = prev;
    if (prev || K.current == NULL) {
        return;
    }
    /* portYIELD_FROM_ISR: switch if the handler readied a higher priority. */
    fwh_task_t *best = pick_ready();
    if (best != NULL && best->prio > K.current->prio) {
        if (K.current->crit_nesting > 0) {
            K.current->yield_pending = true;
        } else {
            preempt_current();
        }
    }
}

fwh_task_t *fwh_wake_one(fwh_waitlist_t *wl)
{
    if (wl == NULL || wl->head == NULL) {
        return NULL;
    }
    fwh_task_t *t = wl->head;
    wl_remove(t);
    t->wake_us = FWH_NEVER;
    t->woken   = true;
    make_ready(t, false);
    maybe_preempt(t);
    return t;
}

/* ==========================================================================
 *  Fibres and task lifetime
 * ========================================================================== */

/** @brief  Delete the running task (vTaskDelete(NULL)); never returns. */
static void task_delete_self(fwh_task_t *t) __attribute__((__noreturn__));
static void task_delete_self(fwh_task_t *t)
{
    wl_remove(t);
    t->state   = TS_DELETED;
    t->wake_us = FWH_NEVER;
    for (;;) {
        switch_to_scheduler();          /* the scheduler reaps the fibre */
    }
}

/** @brief  Fibre entry: IDF main_task or vPortTaskWrapper around a task body. */
static void WINAPI fiber_main(void *param)
{
    fwh_task_t *t = task_check((fwh_task_t *)param, "fiber_main");
    if (t->main_entry != NULL) {
        /* components/freertos/app_startup.c main_task(). */
        ESP_LOGI("main_task", "Started on CPU%d", (int)xPortGetCoreID());
        fwh_twdt_main_task_init();
        ESP_LOGI("main_task", "Calling app_main()");
        t->main_entry();
        ESP_LOGI("main_task", "Returned from app_main()");
        task_delete_self(t);
    }
    /* portable/xtensa/port.c vPortTaskWrapper(). */
    t->fn(t->arg);
    ESP_LOGE("FreeRTOS", "FreeRTOS Task \"%s\" should not return, Aborting now!", t->name);
    fwh_abort("task returned");
}

/** @brief  Create a task record and its fibre; READY at the back of its priority. */
static fwh_task_t *task_create(const char *name, TaskFunction_t fn, void *arg,
                               void (*main_entry)(void), UBaseType_t prio,
                               BaseType_t affinity, uint32_t stack_depth)
{
    if (K.ntasks >= FWH_MAX_TASKS) {
        fwh_fatal("more than %d tasks in one boot", FWH_MAX_TASKS);
    }
    fwh_task_t *t = (fwh_task_t *)fwh_boot_alloc(sizeof *t);
    t->magic = FWH_TASK_MAGIC;
    /* FreeRTOS copies at most configMAX_TASK_NAME_LEN - 1 characters. */
    snprintf(t->name, sizeof t->name, "%s", (name != NULL) ? name : "");
    t->fn          = fn;
    t->arg         = arg;
    t->main_entry  = main_entry;
    t->prio        = prio;
    t->affinity    = affinity;
    t->stack_depth = stack_depth;
    t->wake_us     = FWH_NEVER;
    t->fiber = CreateFiberEx(FWH_FIBER_COMMIT, FWH_FIBER_RESERVE, 0, fiber_main, t);
    if (t->fiber == NULL) {
        fwh_fatal("CreateFiberEx failed for task \"%s\" (error %lu)", t->name,
                  (unsigned long)GetLastError());
    }
    K.tasks[K.ntasks++] = t;
    make_ready(t, false);
    return t;
}

/* ==========================================================================
 *  FreeRTOS task API (task.h)
 * ========================================================================== */

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t pxTaskCode, const char * const pcName,
                                   const uint32_t ulStackDepth, void * const pvParameters,
                                   UBaseType_t uxPriority, TaskHandle_t * const pxCreatedTask,
                                   const BaseType_t xCoreID)
{
    /* The kernel asserts these (tasks.c / idf_additions.c). */
    configASSERT(pxTaskCode != NULL);
    configASSERT(xCoreID == tskNO_AFFINITY || (xCoreID >= 0 && xCoreID < configNUMBER_OF_CORES));
    configASSERT(uxPriority < FWH_MAX_PRIORITIES);
    fwh_task_t *t = task_create(pcName, pxTaskCode, pvParameters, NULL,
                                uxPriority, xCoreID, ulStackDepth);
    if (pxCreatedTask != NULL) {
        *pxCreatedTask = (TaskHandle_t)(void *)t;
    }
    /* prvAddNewTaskToReadyList: a higher-priority new task preempts. */
    maybe_preempt(t);
    return pdPASS;
}

void vTaskDelay(const TickType_t xTicksToDelay)
{
    fwh_task_t *t = fwh_current();
    if (t == NULL) {
        fwh_fatal("vTaskDelay called from interrupt context");
    }
    if (xTicksToDelay == 0) {
        /* Zero delay is a yield to equal priority (taskYIELD). */
        fwh_spin_check();
        make_ready(t, false);
        switch_to_scheduler();
        return;
    }
    (void)fwh_block(NULL, fwh_tick_deadline_us(xTicksToDelay));
}

TickType_t xTaskGetTickCount(void)
{
    fwh_spin_check();
    return fwh_tick();
}

/* ==========================================================================
 *  Port layer
 * ========================================================================== */

void vPortEnterCritical(portMUX_TYPE *mux)
{
    if (mux == NULL) {
        fwh_assert_failed(__FILE__, __LINE__, __func__, "mux != NULL");
    }
    BaseType_t core = xPortGetCoreID();
    /* Serialised model: a lock held by the other core cannot exist here. */
    if (mux->owner != SPINLOCK_FREE && mux->owner != (uint32_t)core) {
        fwh_fatal("spinlock %p held by core %u while core %d enters", (void *)mux,
                  (unsigned)mux->owner, (int)core);
    }
    mux->owner = (uint32_t)core;
    mux->count++;
    fwh_task_t *t = fwh_current();
    if (t != NULL) {
        t->crit_nesting++;
    }
}

void vPortExitCritical(portMUX_TYPE *mux)
{
    if (mux == NULL || mux->count == 0u) {
        fwh_assert_failed(__FILE__, __LINE__, __func__, "spinlock held on exit");
    }
    if (--mux->count == 0u) {
        mux->owner = SPINLOCK_FREE;
    }
    fwh_task_t *t = fwh_current();
    if (t != NULL && t->crit_nesting > 0) {
        t->crit_nesting--;
        /* A wake that happened inside the section yields now. */
        if (t->crit_nesting == 0 && t->yield_pending) {
            t->yield_pending = false;
            preempt_current();
        }
    }
}

BaseType_t xPortInIsrContext(void)
{
    return K.in_isr ? pdTRUE : pdFALSE;
}

BaseType_t xPortGetCoreID(void)
{
    return (BaseType_t)fwh_task_core(fwh_current());
}

/* ==========================================================================
 *  Queues, semaphores, mutexes (queue.c semantics)
 * ========================================================================== */

/** @brief  Allocate a queue object of any type. */
static struct QueueDefinition *queue_alloc(UBaseType_t len, UBaseType_t item_size, uint8_t type)
{
    struct QueueDefinition *q = (struct QueueDefinition *)fwh_boot_alloc(sizeof *q);
    q->magic     = FWH_QUEUE_MAGIC;
    q->type      = type;
    q->length    = len;
    q->item_size = item_size;
    if (item_size > 0u) {
        q->storage = (uint8_t *)fwh_boot_alloc((size_t)len * (size_t)item_size);
    }
    return q;
}

QueueHandle_t xQueueGenericCreate(const UBaseType_t uxQueueLength,
                                  const UBaseType_t uxItemSize, const uint8_t ucQueueType)
{
    /* queue.c: configASSERT( uxQueueLength > 0 ) and an overflow check. */
    configASSERT(uxQueueLength > 0u);
    if (uxItemSize > 0u && uxQueueLength > (UINT32_MAX / uxItemSize)) {
        return NULL;
    }
    return queue_alloc(uxQueueLength, uxItemSize, ucQueueType);
}

QueueHandle_t xQueueCreateMutex(const uint8_t ucQueueType)
{
    struct QueueDefinition *q = queue_alloc(1u, 0u, ucQueueType);
    q->count = 1u;                      /* a new mutex is available */
    return q;
}

QueueHandle_t fwh_binary_create(void)
{
    /* xSemaphoreCreateBinary(): created empty. */
    return queue_alloc(1u, 0u, queueQUEUE_TYPE_BINARY_SEMAPHORE);
}

/** @brief  Copy an item in at the back (or overwrite the single slot). */
static void queue_copy_in(struct QueueDefinition *q, const void *item, BaseType_t pos)
{
    if (q->item_size == 0u) {
        /* Semaphore / mutex give. */
        if (q->type == queueQUEUE_TYPE_MUTEX) {
            q->holder = NULL;
        }
        if (q->count < q->length) {
            q->count++;
        }
        return;
    }
    if (pos == queueOVERWRITE && q->count == q->length) {
        /* Length-1 queue: replace the item in place. */
        memcpy(q->storage + (size_t)q->read_idx * q->item_size, item, q->item_size);
        return;
    }
    UBaseType_t w = (q->read_idx + q->count) % q->length;
    memcpy(q->storage + (size_t)w * q->item_size, item, q->item_size);
    q->count++;
}

/** @brief  Copy the oldest item out; remove it when @p remove. */
static void queue_copy_out(struct QueueDefinition *q, void *out, bool remove)
{
    if (q->item_size > 0u && out != NULL) {
        memcpy(out, q->storage + (size_t)q->read_idx * q->item_size, q->item_size);
    }
    if (remove) {
        q->read_idx = (q->read_idx + 1u) % q->length;
        q->count--;
    }
}

BaseType_t xQueueGenericSend(QueueHandle_t xQueue, const void * const pvItemToQueue,
                             TickType_t xTicksToWait, const BaseType_t xCopyPosition)
{
    struct QueueDefinition *q = queue_check(xQueue, __func__);
    /* queue.c argument assertions. */
    configASSERT(!((pvItemToQueue == NULL) && (q->item_size != 0u)));
    configASSERT(!((xCopyPosition == queueOVERWRITE) && (q->length != 1u)));
    /* CONFIG_FREERTOS_CHECK_MUTEX_GIVEN_BY_OWNER (sdkconfig:2390). */
    configASSERT(q->type != queueQUEUE_TYPE_MUTEX || q->holder == NULL ||
                 q->holder == fwh_current());
    if (xTicksToWait != 0u && fwh_current() == NULL) {
        fwh_fatal("blocking xQueueGenericSend from interrupt context");
    }

    uint64_t deadline = fwh_tick_deadline_us(xTicksToWait);
    for (;;) {
        if (q->count < q->length || xCopyPosition == queueOVERWRITE) {
            queue_copy_in(q, pvItemToQueue, xCopyPosition);
            fwh_spin_check();
            (void)fwh_wake_one(&q->wait_rx);
            return pdPASS;
        }
        /* Full: fail now, or wait for space until the tick deadline. */
        if (xTicksToWait == 0u || K.now_us >= deadline) {
            fwh_spin_check();
            return errQUEUE_FULL;
        }
        (void)fwh_block(&q->wait_tx, deadline);
    }
}

BaseType_t xQueueReceive(QueueHandle_t xQueue, void * const pvBuffer, TickType_t xTicksToWait)
{
    struct QueueDefinition *q = queue_check(xQueue, __func__);
    configASSERT(!((pvBuffer == NULL) && (q->item_size != 0u)));
    if (xTicksToWait != 0u && fwh_current() == NULL) {
        fwh_fatal("blocking xQueueReceive from interrupt context");
    }
    uint64_t deadline = fwh_tick_deadline_us(xTicksToWait);
    for (;;) {
        if (q->count > 0u) {
            queue_copy_out(q, pvBuffer, true);
            fwh_spin_check();
            (void)fwh_wake_one(&q->wait_tx);
            return pdPASS;
        }
        if (xTicksToWait == 0u || K.now_us >= deadline) {
            fwh_spin_check();
            return errQUEUE_EMPTY;
        }
        (void)fwh_block(&q->wait_rx, deadline);
    }
}

BaseType_t xQueuePeek(QueueHandle_t xQueue, void * const pvBuffer, TickType_t xTicksToWait)
{
    struct QueueDefinition *q = queue_check(xQueue, __func__);
    configASSERT(!((pvBuffer == NULL) && (q->item_size != 0u)));
    if (xTicksToWait != 0u && fwh_current() == NULL) {
        fwh_fatal("blocking xQueuePeek from interrupt context");
    }
    uint64_t deadline = fwh_tick_deadline_us(xTicksToWait);
    for (;;) {
        if (q->count > 0u) {
            queue_copy_out(q, pvBuffer, false);
            fwh_spin_check();
            /* The item stays: another waiting receiver may now take it. */
            (void)fwh_wake_one(&q->wait_rx);
            return pdPASS;
        }
        if (xTicksToWait == 0u || K.now_us >= deadline) {
            fwh_spin_check();
            return errQUEUE_EMPTY;
        }
        (void)fwh_block(&q->wait_rx, deadline);
    }
}

BaseType_t xQueueSemaphoreTake(QueueHandle_t xQueue, TickType_t xTicksToWait)
{
    struct QueueDefinition *q = queue_check(xQueue, __func__);
    configASSERT(q->item_size == 0u);
    if (xTicksToWait != 0u && fwh_current() == NULL) {
        fwh_fatal("blocking xSemaphoreTake from interrupt context");
    }
    uint64_t deadline = fwh_tick_deadline_us(xTicksToWait);
    for (;;) {
        if (q->count > 0u) {
            q->count--;
            if (q->type == queueQUEUE_TYPE_MUTEX) {
                q->holder = fwh_current();
            }
            fwh_spin_check();
            (void)fwh_wake_one(&q->wait_tx);
            return pdPASS;
        }
        if (xTicksToWait == 0u || K.now_us >= deadline) {
            fwh_spin_check();
            return errQUEUE_EMPTY;
        }
        (void)fwh_block(&q->wait_rx, deadline);
    }
}

UBaseType_t uxQueueMessagesWaiting(const QueueHandle_t xQueue)
{
    struct QueueDefinition *q = queue_check(xQueue, __func__);
    return q->count;
}

bool fwh_queue_send_from_isr(QueueHandle_t xQueue, const void *item)
{
    struct QueueDefinition *q = queue_check(xQueue, __func__);
    if (q->count >= q->length) {
        return false;                   /* xQueueSendFromISR: errQUEUE_FULL */
    }
    queue_copy_in(q, item, queueSEND_TO_BACK);
    (void)fwh_wake_one(&q->wait_rx);
    return true;
}

bool fwh_queue_receive_from_isr(QueueHandle_t xQueue, void *out)
{
    struct QueueDefinition *q = queue_check(xQueue, __func__);
    if (q->count == 0u) {
        return false;
    }
    queue_copy_out(q, out, true);
    (void)fwh_wake_one(&q->wait_tx);
    return true;
}

bool fwh_queue_is_full(QueueHandle_t xQueue)
{
    struct QueueDefinition *q = queue_check(xQueue, __func__);
    return q->count >= q->length;
}

UBaseType_t fwh_queue_spaces(QueueHandle_t xQueue)
{
    struct QueueDefinition *q = queue_check(xQueue, __func__);
    return q->length - q->count;
}

void fwh_queue_reset(QueueHandle_t xQueue)
{
    /* xQueueReset(): empty it; blocked senders may now proceed. */
    struct QueueDefinition *q = queue_check(xQueue, __func__);
    q->count    = 0u;
    q->read_idx = 0u;
    (void)fwh_wake_one(&q->wait_tx);
}

/* ==========================================================================
 *  Boot, teardown and the event loop
 * ========================================================================== */

void fwh_kernel_init(void)
{
    if (K.inited) {
        return;
    }
    memset(&K, 0, sizeof K);
    /* The scheduler runs on the caller's thread, which must become a fibre. */
    if (IsThreadAFiber()) {
        K.sched_fiber = GetCurrentFiber();
        K.converted   = false;
    } else {
        K.sched_fiber = ConvertThreadToFiber(NULL);
        K.converted   = true;
    }
    if (K.sched_fiber == NULL) {
        fwh_fatal("ConvertThreadToFiber failed (error %lu)", (unsigned long)GetLastError());
    }
    K.inited = true;
}

void fwh_kernel_teardown(void)
{
    /* Every task fibre is abandoned: nothing it was doing survives a reset. */
    for (int i = 0; i < K.ntasks; ++i) {
        fwh_task_t *t = K.tasks[i];
        if (t != NULL && t->fiber != NULL) {
            DeleteFiber(t->fiber);
            t->fiber = NULL;
        }
        K.tasks[i] = NULL;
    }
    K.ntasks  = 0;
    K.current = NULL;
    K.asleep  = false;
    /* Free every kernel object of the old boot. */
    while (K.arena != NULL) {
        arena_block_t *n = K.arena->next;
        free(K.arena);
        K.arena = n;
    }
}

void fwh_kernel_fini(void)
{
    fwh_kernel_teardown();
    if (K.converted) {
        ConvertFiberToThread();
    }
    K.inited = false;
}

void fwh_kernel_boot(void (*entry)(void))
{
    if (entry == NULL) {
        fwh_fatal("fwh_kernel_boot: no entry point");
    }
    /* The systimer and the tick restart from zero at every chip reset. */
    K.boot_us   = K.now_us;
    K.seq_back  = 0;
    K.seq_front = 0;
    /* esp_startup_start_app(): "main", ESP_TASK_MAIN_PRIO (1), core 0,
     * CONFIG_ESP_MAIN_TASK_STACK_SIZE (sdkconfig:1977).                   */
    (void)task_create("main", NULL, NULL, entry, 1u,
                      (BaseType_t)CONFIG_ESP_MAIN_TASK_AFFINITY,
                      CONFIG_ESP_MAIN_TASK_STACK_SIZE);
}

bool fwh_kernel_task_was_running(void)
{
    return !K.in_isr && K.current != NULL;
}

void fwh_kernel_leave_task(void)
{
    /* Called after a reset was requested from task context: never resume. */
    fwh_task_t *t = K.current;
    if (t == NULL) {
        fwh_fatal("fwh_kernel_leave_task outside a task");
    }
    t->state = TS_DELETED;
    for (;;) {
        switch_to_scheduler();
    }
}

const char *fwh_kernel_running_name(int core)
{
    /* The event loop only fires timers when every task is blocked, so each
     * core is in its idle task (configIDLE_TASK_NAME + core digit).      */
    return (core == 0) ? "IDLE0" : "IDLE1";
}

/** @brief  Run every ready task until all are blocked or a reset is pending. */
static void run_ready(void)
{
    for (;;) {
        if (fwh_reset_pending()) {
            return;
        }
        fwh_task_t *t = pick_ready();
        if (t == NULL) {
            return;
        }
        K.current = t;
        SwitchToFiber(t->fiber);
        K.current = NULL;
        /* Reap a task that deleted itself (its fibre is not running now). */
        if (t->state == TS_DELETED && t->fiber != NULL) {
            DeleteFiber(t->fiber);
            t->fiber = NULL;
        }
    }
}

/** @brief  Earliest task timeout, or FWH_NEVER. */
static uint64_t next_task_wake(void)
{
    uint64_t m = FWH_NEVER;
    for (int i = 0; i < K.ntasks; ++i) {
        fwh_task_t *t = K.tasks[i];
        if (t != NULL && t->state == TS_BLOCKED && t->wake_us < m) {
            m = t->wake_us;
        }
    }
    return m;
}

/** @brief  Move every task whose timeout has passed to READY. */
static void expire_timeouts(void)
{
    for (int i = 0; i < K.ntasks; ++i) {
        fwh_task_t *t = K.tasks[i];
        if (t != NULL && t->state == TS_BLOCKED && t->wake_us <= K.now_us) {
            wl_remove(t);
            t->wake_us = FWH_NEVER;
            t->woken   = false;
            make_ready(t, false);
        }
    }
}

/**
 * @brief  vApplicationSleep (pm_impl.c): enter light sleep when the PM mode is
 *         LIGHT_SLEEP and the expected idle time is long enough.
 */
static void maybe_enter_light_sleep(void)
{
    V.cur = -1;                         /* report: nothing charged yet */
    if (K.asleep) {
        return;
    }
    /* A chip without power cannot sleep: the time is charged to the power loss. */
    if (fwh_powered_off()) {
        V.cur = veto_bucket("power:", "off, no program");
        return;
    }
    /* v1.70: the updater runs (src/fwh_ota.c); the flight program and its PM
     * configuration do not exist yet, so the time is charged to the updater. */
    if (fwh_boot_in_updater()) {
        V.cur = veto_bucket("updater:", "running, no flight program yet");
        return;
    }
    if (!fwh_pm_light_sleep_mode()) {
        const char *why = fwh_pm_sleep_veto();
        V.cur = (why != NULL) ? veto_bucket("pm:", why) : -1;
        return;
    }
    /* xExpectedIdleTime = xNextTaskUnblockTime - xTickCount (tickless idle). */
    uint64_t wake = next_task_wake();
    uint64_t cur_tick = (uint64_t)fwh_tick();
    uint64_t sleep_us;
    if (wake == FWH_NEVER) {
        sleep_us = FWH_NEVER;
    } else {
        uint64_t unblock_tick = (wake - K.boot_us) / FWH_TICK_US;
        uint64_t expected = (unblock_tick > cur_tick) ? unblock_tick - cur_tick : 0u;
        /* portSUPPRESS_TICKS_AND_SLEEP only when expected >= the threshold. */
        if (expected < (uint64_t)configEXPECTED_IDLE_TIME_BEFORE_SLEEP) {
            /* Report the task whose timeout is nearest. */
            const char *who = NULL;
            for (int i = 0; i < K.ntasks && who == NULL; ++i) {
                fwh_task_t *t = K.tasks[i];
                if (t != NULL && t->state == TS_BLOCKED && t->wake_us == wake) {
                    who = t->name;
                }
            }
            V.cur = veto_bucket("short idle: next unblock is task", who);
            return;
        }
        sleep_us = expected * FWH_TICK_US;
    }
    /* No esp_timer alarm is armed by the firmware, so the tick bound rules. */
    if (sleep_us < (uint64_t)configEXPECTED_IDLE_TIME_BEFORE_SLEEP * FWH_TICK_US) {
        return;
    }
    K.asleep         = true;
    K.sleep_start_us = K.now_us;
    K.sleep_end_us   = (sleep_us == FWH_NEVER) ? FWH_NEVER
                       : K.now_us + sleep_us - LIGHT_SLEEP_EARLY_WAKEUP_US;
    fwh_counters()->light_sleeps++;
}

/** @brief  Leave light sleep at the current time and account for it. */
static void wake_from_light_sleep(void)
{
    uint64_t slept = K.now_us - K.sleep_start_us;
    K.asleep = false;
    fwh_counters()->time_asleep_us += slept;
    /* The TWDT counter does not run while the chip sleeps (README). */
    fwh_twdt_pause(slept);
    /* Interrupts that were pending while the CPU was halted run now. */
    K.in_isr = true;
    fwh_uart_on_wake();
    K.in_isr = false;
}

/** @brief  Advance time to @p t, accounting light sleep on the way. */
static void advance_to(uint64_t t)
{
    if (t < K.now_us) {
        fwh_fatal("time would run backwards (%llu -> %llu)",
                  (unsigned long long)K.now_us, (unsigned long long)t);
    }
    K.now_us = t;
    if (K.asleep && K.sleep_end_us != FWH_NEVER && K.now_us >= K.sleep_end_us) {
        wake_from_light_sleep();
    }
}

void fwh_kernel_run_until(uint64_t t_end)
{
    if (t_end < K.now_us) {
        fwh_fatal("run_until(%llu) is before now (%llu)",
                  (unsigned long long)t_end, (unsigned long long)K.now_us);
    }
    for (;;) {
        run_ready();
        if (fwh_reset_pending()) {
            fwh_perform_reset();
            continue;
        }
        /* Every task is blocked: both idle tasks run and feed the TWDT. */
        fwh_twdt_idle_feed();
        maybe_enter_light_sleep();

        /* Earliest event. While asleep, task timeouts wait for the wake-up. */
        uint64_t next = FWH_NEVER;
        uint64_t tw   = K.asleep ? K.sleep_end_us : next_task_wake();
        uint64_t ue   = fwh_uart_next_event_us();
        uint64_t ie   = fwh_i2s_next_event_us();
        uint64_t we   = fwh_twdt_next_event_us();
        uint64_t be   = fwh_boot_next_event_us();   /* v1.70: updater handover */
        if (tw < next) next = tw;
        if (ue < next) next = ue;
        if (ie < next) next = ie;
        if (we < next) next = we;
        if (be < next) next = be;

        if (next > t_end) {
            /* Nothing more before the limit: let the time pass and stop. */
            if (K.asleep) {
                fwh_counters()->time_asleep_us += t_end - K.sleep_start_us;
                fwh_twdt_pause(t_end - K.sleep_start_us);
                K.sleep_start_us = t_end;
            }
            veto_charge(t_end - K.now_us);
            K.now_us = t_end;
            return;
        }
        veto_charge(next - K.now_us);   /* awake idle until the next event */
        advance_to(next);

        /* Service the instant in a fixed order: UART, I2S, TWDT, timeouts. */
        K.in_isr = true;
        fwh_uart_service(K.now_us);
        if (!fwh_reset_pending()) {
            fwh_i2s_service(K.now_us);
        }
        if (!fwh_reset_pending()) {
            fwh_twdt_service(K.now_us);
        }
        K.in_isr = false;
        if (!K.asleep) {
            expire_timeouts();
        }
        /* The updater's handover, in task-free context (no task exists then). */
        fwh_system_service(K.now_us);
    }
}
