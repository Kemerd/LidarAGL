/**
 * @file    fwh_uart.c
 * @brief   UART model: the S3 RX FIFO and its interrupts, plus the ESP-IDF 6.0.3
 *          uart.c driver paths the firmware uses (install, param_config,
 *          set_pin, read_bytes, write_bytes, flush_input).
 *
 * @details Wire: the world supplies each RX byte with its start time and baud.
 *          A byte is received at the end of its stop bit (10 bit times, 8N1).
 *          It enters the 128-byte FIFO only if the driver is installed, the RX
 *          pin is routed and the line settings match; otherwise it is counted
 *          as unrouted (a baud mismatch would decode to garbage on the chip;
 *          that decoding is not modelled, README).
 *
 *          Interrupts (uart.c, UART_INTR_CONFIG_FLAG): RXFIFO_FULL at 120 bytes,
 *          RXFIFO_TOUT after 10 idle symbol times with data in the FIFO,
 *          RXFIFO_OVF when a byte arrives at a full FIFO (the ISR resets the
 *          FIFO and posts UART_FIFO_OVF). The frame-error interrupt is NOT in
 *          the driver's mask, so a framing error stores the byte and raises
 *          only its status; the driver posts UART_FRAME_ERR (uart.c 6.0.3 line
 *          1439, 6.0.1 line 1446) only once the firmware has unmasked
 *          UART_INTR_FRAM_ERR with uart_enable_intr_mask(). Its ISR branch
 *          clears the status and posts the event; it never touches the FIFO, so
 *          the bad byte stays there and reaches the ring with the next
 *          FULL/TOUT drain, like any other byte. FULL/TOUT drain the FIFO into a stash and push it into the
 *          byte ring all-or-nothing; on failure the driver sets
 *          rx_buffer_full_flg, masks FULL/TOUT and posts UART_BUFFER_FULL. A
 *          full event queue drops the event silently (ESP_EARLY_LOGV).
 */
#include <string.h>
#include <inttypes.h>

#include "fwh_internal.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "hal/uart_ll.h"

/* ==========================================================================
 *  Model state
 * ========================================================================== */

#define UART_FIFO_LEN             CONFIG_SOC_UART_FIFO_LEN   /* 128 (sdkconfig:414) */
#define UART_FULL_THRESH_DEFAULT  120u                       /* uart.c line 67      */
#define UART_TOUT_THRESH_DEFAULT  10u                        /* uart.c line 69      */
#define UART_BITS_PER_SYMBOL      10u                        /* 8N1: start+8+stop   */

static const char *UART_TAG = "uart";

/** One UART port: wire source, hardware RX, and driver state. */
typedef struct {
    /* -- wire source (persists across chip resets: the sensor is external) -- */
    bool               src_done;        /**< world said the wire stays idle  */
    bool               have_next;       /**< `next` holds the coming byte    */
    fwhost_uart_byte_t next;
    uint64_t           next_end_ns;     /**< end of its stop bit             */
    uint64_t           cursor_ns;       /**< ask the world from here on      */

    /* -- hardware -- */
    int                baud;            /**< line settings after param_config */
    uart_word_length_t data_bits;
    uart_parity_t      parity;
    uart_stop_bits_t   stop_bits;
    int                tx_pin;
    int                rx_pin;
    uint8_t            fifo[UART_FIFO_LEN];
    uint32_t           fifo_len;
    bool               ena_full;        /**< RXFIFO_FULL unmasked            */
    bool               ena_tout;        /**< RXFIFO_TOUT unmasked            */
    bool               ena_ovf;         /**< RXFIFO_OVF unmasked             */
    bool               ena_frm;         /**< FRAM_ERR unmasked (firmware's   */
                                        /**< uart_enable_intr_mask only)     */
    bool               frm_raw;         /**< FRM_ERR status pending          */
    bool               tout_raw;        /**< TOUT status pending             */
    bool               ovf_raw;         /**< OVF status pending              */
    uint64_t           tout_due_us;     /**< when TOUT status will assert    */
    uint64_t           tx_busy_until_ns;/**< TX line busy until              */

    /* -- driver (uart.c p_uart_obj) -- */
    bool               installed;
    uint8_t           *ring;            /**< RINGBUF_TYPE_BYTEBUF storage    */
    uint32_t           ring_size;
    uint32_t           ring_head;
    uint32_t           ring_len;
    uint8_t            stash[UART_FIFO_LEN];
    uint32_t           stash_len;
    bool               full_flg;        /**< rx_buffer_full_flg              */
    QueueHandle_t      evq;
    SemaphoreHandle_t  rx_mux;
    SemaphoreHandle_t  tx_mux;
    uint32_t           tx_buf_size;
    esp_pm_lock_handle_t pm_lock;       /**< "uart_driver", APB_FREQ_MAX     */
    fwh_waitlist_t     ring_waiters;
} uart_model_t;

static uart_model_t U[UART_NUM_MAX];

/* ==========================================================================
 *  Helpers
 * ========================================================================== */

/** @brief  Bit time in ns at @p baud, rounded up. */
static uint64_t bit_ns(uint32_t baud)
{
    return (1000000000ull + (uint64_t)baud - 1u) / (uint64_t)baud;
}

/** @brief  Ceil ns -> us. */
static uint64_t ns_to_us_ceil(uint64_t ns)
{
    return (ns + 999u) / 1000u;
}

/** @brief  Validate a port number from the firmware. */
static bool port_ok(uart_port_t p)
{
    return (int)p >= 0 && (int)p < (int)UART_NUM_MAX;
}

/** @brief  Bytes free in the ring. */
static uint32_t ring_free(const uart_model_t *u)
{
    return u->ring_size - u->ring_len;
}

/** @brief  Append @p n bytes to the ring (caller checked the space). */
static void ring_push(uart_model_t *u, const uint8_t *src, uint32_t n)
{
    for (uint32_t i = 0; i < n; ++i) {
        u->ring[(u->ring_head + u->ring_len) % u->ring_size] = src[i];
        u->ring_len++;
    }
}

/** @brief  Post a driver event; a full queue drops it as the ISR does. */
static void post_event(uart_model_t *u, uart_event_type_t type, size_t size, bool tout)
{
    if (u->evq == NULL) {
        return;
    }
    uart_event_t ev = { .type = type, .size = size, .timeout_flag = tout };
    if (!fwh_queue_send_from_isr(u->evq, &ev)) {
        fwh_counters()->uart_events_dropped++;
    }
}

/** @brief  Fetch the next wire byte from the world, if not already held. */
static void source_fill(int port)
{
    uart_model_t *u = &U[port];
    const fwhost_world_t *w = fwh_world();
    if (u->have_next || u->src_done) {
        return;
    }
    if (w->uart_rx_next == NULL) {
        u->src_done = true;
        return;
    }
    fwhost_uart_byte_t b;
    if (!w->uart_rx_next(w->ctx, port, u->cursor_ns, &b)) {
        u->src_done = true;
        return;
    }
    /* The wire cannot carry two bytes at once or go back in time. */
    if (b.start_ns < u->cursor_ns || b.baud == 0u) {
        fwh_fatal("world UART%d byte at %llu ns (cursor %llu ns, baud %u) is invalid",
                  port, (unsigned long long)b.start_ns, (unsigned long long)u->cursor_ns,
                  (unsigned)b.baud);
    }
    u->next        = b;
    u->next_end_ns = b.start_ns + UART_BITS_PER_SYMBOL * bit_ns(b.baud);
    u->have_next   = true;
}

/* ==========================================================================
 *  Interrupt handlers (uart_rx_intr_handler_default, RX part)
 * ========================================================================== */

/** @brief  RXFIFO_OVF: reset the FIFO, post UART_FIFO_OVF. */
static void isr_ovf(uart_model_t *u)
{
    fwh_counters()->uart_fifo_overflows++;
    fwh_counters()->uart_bytes_lost += u->fifo_len;
    u->fifo_len    = 0;
    u->ovf_raw     = false;
    u->tout_raw    = false;
    u->tout_due_us = FWH_NEVER;
    post_event(u, UART_FIFO_OVF, 0, false);
}

/** @brief  FRAM_ERR: clear the status, post UART_FRAME_ERR (the FIFO is untouched). */
static void isr_frm(uart_model_t *u)
{
    u->frm_raw = false;
    fwh_counters()->uart_frame_err_events++;
    post_event(u, UART_FRAME_ERR, 0, false);
}

/** @brief  RXFIFO_FULL / RXFIFO_TOUT handler. */
static void isr_rx(uart_model_t *u)
{
    bool tout = u->tout_raw;
    if (!u->full_flg) {
        /* Read the whole FIFO into rx_data_buf (the stash). */
        uint32_t n = u->fifo_len;
        memcpy(u->stash, u->fifo, n);
        u->stash_len = n;
        u->fifo_len  = 0;
        uart_event_type_t type = UART_DATA;
        /* xRingbufferSendFromISR on a byte buffer is all-or-nothing. */
        if (ring_free(u) >= n) {
            ring_push(u, u->stash, n);
            (void)fwh_wake_one(&u->ring_waiters);
        } else {
            u->full_flg = true;
            u->ena_full = false;
            u->ena_tout = false;
            type = UART_BUFFER_FULL;
            fwh_counters()->uart_buffer_full++;
        }
        post_event(u, type, n, tout);
    } else {
        /* Already stashed: just mask FULL/TOUT, no event (type stays MAX). */
        u->ena_full = false;
        u->ena_tout = false;
    }
    u->tout_raw    = false;
    u->tout_due_us = FWH_NEVER;
}

/** @brief  Run whatever RX interrupt is both raised and unmasked. */
static void check_irqs(uart_model_t *u)
{
    if (fwh_asleep()) {
        return;                         /* CPU halted: serviced on wake */
    }
    if (u->ovf_raw && u->ena_ovf) {
        isr_ovf(u);
    }
    bool full = u->ena_full && u->fifo_len >= UART_FULL_THRESH_DEFAULT;
    bool tout = u->ena_tout && u->tout_raw && u->fifo_len > 0u;
    if (full || tout) {
        isr_rx(u);
    }
    /* uart_rx_intr_handler_default tests FULL/TOUT before FRAM_ERR in its
     * if/else chain, one branch per loop pass: when both are pending the drain
     * is pushed first, then the frame-error event follows it.                  */
    if (u->frm_raw && u->ena_frm) {
        isr_frm(u);
    }
}

/** @brief  A byte finished arriving on port @p port at its stop bit. */
static void deliver_byte(int port)
{
    uart_model_t *u = &U[port];
    fwhost_uart_byte_t b = u->next;
    uint64_t end_ns = u->next_end_ns;
    u->have_next = false;
    u->cursor_ns = end_ns;

    /* Routed, configured and at the configured line settings? */
    bool routed = u->installed && u->rx_pin >= 0 && (uint32_t)u->baud == b.baud &&
                  u->data_bits == UART_DATA_8_BITS && u->parity == UART_PARITY_DISABLE &&
                  u->stop_bits == UART_STOP_BITS_1;
    if (!routed) {
        fwh_counters()->uart_rx_bytes_unrouted++;
        return;
    }
    /* Light-sleep hook: the world decides what sleep does to the line. */
    if (fwh_asleep() && fwh_world()->sleep_rx_filter != NULL) {
        if (!fwh_world()->sleep_rx_filter(fwh_world()->ctx, port, &b)) {
            fwh_counters()->uart_bytes_lost++;
            return;
        }
    }
    fwh_counters()->uart_rx_bytes++;
    if ((b.flags & FWHOST_UART_FRAME_ERR) != 0u) {
        /* FRM_ERR raw status. It becomes an event only if unmasked (check_irqs). */
        fwh_counters()->uart_rx_frame_errors++;
        u->frm_raw = true;
    }
    if (u->fifo_len >= UART_FIFO_LEN) {
        fwh_counters()->uart_bytes_lost++;   /* the arriving byte is lost */
        u->ovf_raw = true;
    } else {
        u->fifo[u->fifo_len++] = b.value;
    }
    /* RX timeout re-arms: 10 idle symbol times after this stop bit. */
    u->tout_due_us = ns_to_us_ceil(end_ns + (uint64_t)UART_TOUT_THRESH_DEFAULT *
                                   UART_BITS_PER_SYMBOL * bit_ns((uint32_t)u->baud));
    check_irqs(u);
}

/* ==========================================================================
 *  Scheduler services
 * ========================================================================== */

void fwh_uart_world_reset(void)
{
    /* A new host: no wire history at all. */
    memset(U, 0, sizeof U);
    fwh_uart_boot_reset();
}

void fwh_uart_boot_reset(void)
{
    /* The chip forgets its driver; the wire (and its cursor) carries on. */
    for (int p = 0; p < (int)UART_NUM_MAX; ++p) {
        uart_model_t *u = &U[p];
        bool keep_done = u->src_done, keep_have = u->have_next;
        fwhost_uart_byte_t keep_next = u->next;
        uint64_t keep_end = u->next_end_ns, keep_cur = u->cursor_ns;
        memset(u, 0, sizeof *u);
        u->src_done = keep_done;
        u->have_next = keep_have;
        u->next = keep_next;
        u->next_end_ns = keep_end;
        u->cursor_ns = keep_cur;
        /* Reset values: 115200 8N1, pins not routed through the matrix. */
        u->baud        = 115200;
        u->data_bits   = UART_DATA_8_BITS;
        u->parity      = UART_PARITY_DISABLE;
        u->stop_bits   = UART_STOP_BITS_1;
        u->tx_pin      = -1;
        u->rx_pin      = -1;
        u->tout_due_us = FWH_NEVER;
    }
}

uint64_t fwh_uart_next_event_us(void)
{
    uint64_t m = FWH_NEVER;
    for (int p = 0; p < (int)UART_NUM_MAX; ++p) {
        uart_model_t *u = &U[p];
        source_fill(p);
        if (u->have_next) {
            uint64_t t = ns_to_us_ceil(u->next_end_ns);
            if (t < m) m = t;
        }
        /* TOUT only matters while there is data waiting in the FIFO. */
        if (u->fifo_len > 0u && !u->tout_raw && u->tout_due_us < m) {
            m = u->tout_due_us;
        }
    }
    return m;
}

void fwh_uart_service(uint64_t now_us)
{
    for (int p = 0; p < (int)UART_NUM_MAX; ++p) {
        uart_model_t *u = &U[p];
        for (;;) {
            source_fill(p);
            uint64_t byte_us = u->have_next ? ns_to_us_ceil(u->next_end_ns) : FWH_NEVER;
            uint64_t tout_us = (u->fifo_len > 0u && !u->tout_raw) ? u->tout_due_us : FWH_NEVER;
            /* Take the earlier of the two events that are due. */
            if (tout_us <= now_us && tout_us <= byte_us) {
                u->tout_raw    = true;
                u->tout_due_us = FWH_NEVER;
                check_irqs(u);
                continue;
            }
            if (byte_us <= now_us) {
                deliver_byte(p);
                continue;
            }
            break;
        }
    }
}

void fwh_uart_on_wake(void)
{
    for (int p = 0; p < (int)UART_NUM_MAX; ++p) {
        if (U[p].installed) {
            check_irqs(&U[p]);
        }
    }
}

/* ==========================================================================
 *  Driver API (uart.c)
 * ========================================================================== */

esp_err_t uart_driver_install(uart_port_t uart_num, int rx_buffer_size, int tx_buffer_size,
                              int queue_size, QueueHandle_t *uart_queue, int intr_alloc_flags)
{
    (void)intr_alloc_flags;
    if (!port_ok(uart_num)) {
        ESP_LOGE(UART_TAG, "%s(%d): uart_num error", __func__, __LINE__);
        return ESP_FAIL;
    }
    if (rx_buffer_size <= UART_FIFO_LEN) {
        ESP_LOGE(UART_TAG, "%s(%d): uart rx buffer length error", __func__, __LINE__);
        return ESP_FAIL;
    }
    if (!(tx_buffer_size > UART_FIFO_LEN || tx_buffer_size == 0)) {
        ESP_LOGE(UART_TAG, "%s(%d): uart tx buffer length error", __func__, __LINE__);
        return ESP_FAIL;
    }
    uart_model_t *u = &U[uart_num];
    if (u->installed) {
        ESP_LOGE(UART_TAG, "UART driver already installed");
        return ESP_FAIL;
    }
    /* Driver objects (heap on the chip, per-boot here). */
    u->ring_size   = (uint32_t)rx_buffer_size;
    u->ring        = (uint8_t *)fwh_boot_alloc((size_t)rx_buffer_size);
    u->ring_head   = 0;
    u->ring_len    = 0;
    u->evq         = (queue_size > 0) ? xQueueGenericCreate((UBaseType_t)queue_size,
                                                            sizeof(uart_event_t),
                                                            queueQUEUE_TYPE_BASE) : NULL;
    u->rx_mux      = xSemaphoreCreateMutex();
    u->tx_mux      = xSemaphoreCreateMutex();
    u->tx_buf_size = (uint32_t)tx_buffer_size;
    u->full_flg    = false;
    u->stash_len   = 0;
    /* PROTECT_APB (CONFIG_PM_ENABLE): the "uart_driver" APB_FREQ_MAX lock. */
    if (esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "uart_driver", &u->pm_lock) != ESP_OK) {
        fwh_fatal("uart_driver_install: PM lock creation failed");
    }
    u->installed = true;
    if (uart_queue != NULL) {
        *uart_queue = u->evq;
        ESP_LOGI(UART_TAG, "queue free spaces: %" PRIu32,
                 (uint32_t)((u->evq != NULL) ? fwh_queue_spaces(u->evq) : 0u));
    }
    /* uart_intr_config(): thresholds and UART_INTR_CONFIG_FLAG. */
    u->ena_full    = true;
    u->ena_tout    = true;
    u->ena_ovf     = true;
    u->ena_frm     = false;             /* not in UART_INTR_CONFIG_FLAG      */
    u->fifo_len    = 0;
    u->tout_raw    = false;
    u->ovf_raw     = false;
    u->frm_raw     = false;
    u->tout_due_us = FWH_NEVER;
    return ESP_OK;
}

esp_err_t uart_param_config(uart_port_t uart_num, const uart_config_t *uart_config)
{
    /* uart.c lines 1056-1060: the same checks, the same messages. */
    if (!port_ok(uart_num)) {
        ESP_LOGE(UART_TAG, "%s(%d): uart_num error", __func__, __LINE__);
        return ESP_FAIL;
    }
    if (uart_config == NULL) {
        ESP_LOGE(UART_TAG, "%s(%d): param null", __func__, __LINE__);
        return ESP_FAIL;
    }
    if (uart_config->rx_flow_ctrl_thresh >= UART_FIFO_LEN) {
        ESP_LOGE(UART_TAG, "%s(%d): rx flow thresh error", __func__, __LINE__);
        return ESP_FAIL;
    }
    if (uart_config->flow_ctrl >= UART_HW_FLOWCTRL_MAX) {
        ESP_LOGE(UART_TAG, "%s(%d): hw_flowctrl mode error", __func__, __LINE__);
        return ESP_FAIL;
    }
    if (uart_config->data_bits >= UART_DATA_BITS_MAX) {
        ESP_LOGE(UART_TAG, "%s(%d): data bit error", __func__, __LINE__);
        return ESP_FAIL;
    }
    if (uart_config->source_clk != UART_SCLK_APB && uart_config->source_clk != UART_SCLK_RTC &&
        uart_config->source_clk != UART_SCLK_XTAL) {
        ESP_LOGE(UART_TAG, "%s(%d): Invalid clock source", __func__, __LINE__);
        return ESP_FAIL;
    }
    if (uart_config->baud_rate <= 0) {
        ESP_LOGE(UART_TAG, "%s(%d): baud rate error", __func__, __LINE__);
        return ESP_FAIL;
    }
    uart_model_t *u = &U[uart_num];
    u->baud      = uart_config->baud_rate;
    u->data_bits = uart_config->data_bits;
    u->parity    = uart_config->parity;
    u->stop_bits = uart_config->stop_bits;
    /* uart.c line 1107: uart_hal_rxfifo_rst(). */
    u->fifo_len    = 0;
    u->tout_raw    = false;
    u->tout_due_us = FWH_NEVER;
    return ESP_OK;
}

esp_err_t uart_enable_intr_mask(uart_port_t uart_num, uint32_t enable_mask)
{
    /* uart.c 6.0.3 lines 472-485: the port check, then p_uart_obj[uart_num]->
     * rx_int_usr_mask |= mask with NO driver check, so a call before
     * uart_driver_install dereferences NULL on the chip.                      */
    if (!port_ok(uart_num)) {
        ESP_LOGE(UART_TAG, "%s(%d): uart_num error", __func__, __LINE__);
        return ESP_FAIL;
    }
    uart_model_t *u = &U[uart_num];
    if (!u->installed) {
        fwh_fatal("uart_enable_intr_mask(UART%d) before uart_driver_install: "
                  "uart.c dereferences a NULL p_uart_obj", (int)uart_num);
    }
    /* Only the interrupts the model raises (or that the driver already has on
     * and the wire never produces) may be enabled; anything else would be an
     * interrupt the host cannot honour.                                       */
    const uint32_t modelled = (uint32_t)UART_INTR_RXFIFO_FULL | (uint32_t)UART_INTR_RXFIFO_TOUT |
                              (uint32_t)UART_INTR_RXFIFO_OVF | (uint32_t)UART_INTR_FRAM_ERR |
                              (uint32_t)UART_INTR_PARITY_ERR | (uint32_t)UART_INTR_BRK_DET;
    if ((enable_mask & ~modelled) != 0u) {
        fwh_fatal("uart_enable_intr_mask(UART%d, 0x%05x): bits 0x%05x are not modelled",
                  (int)uart_num, (unsigned)enable_mask, (unsigned)(enable_mask & ~modelled));
    }
    /* uart_hal_clr_intsts_mask(enable_mask): stale status is cleared first. */
    if ((enable_mask & (uint32_t)UART_INTR_RXFIFO_TOUT) != 0u) u->tout_raw = false;
    if ((enable_mask & (uint32_t)UART_INTR_RXFIFO_OVF) != 0u)  u->ovf_raw  = false;
    if ((enable_mask & (uint32_t)UART_INTR_FRAM_ERR) != 0u)    u->frm_raw  = false;
    /* uart_hal_ena_intr_mask(enable_mask). */
    if ((enable_mask & (uint32_t)UART_INTR_RXFIFO_FULL) != 0u) u->ena_full = true;
    if ((enable_mask & (uint32_t)UART_INTR_RXFIFO_TOUT) != 0u) u->ena_tout = true;
    if ((enable_mask & (uint32_t)UART_INTR_RXFIFO_OVF) != 0u)  u->ena_ovf  = true;
    if ((enable_mask & (uint32_t)UART_INTR_FRAM_ERR) != 0u)    u->ena_frm  = true;
    /* FULL may already be met by the FIFO level: run what is now raised. */
    bool prev = fwh_isr_enter();
    check_irqs(u);
    fwh_isr_exit(prev);
    return ESP_OK;
}

esp_err_t _uart_set_pin6(uart_port_t uart_num, int tx_io_num, int rx_io_num, int rts_io_num,
                         int cts_io_num, int dtr_io_num, int dsr_io_num)
{
    (void)rts_io_num;
    (void)cts_io_num;
    (void)dtr_io_num;
    (void)dsr_io_num;
    if (!port_ok(uart_num)) {
        ESP_LOGE(UART_TAG, "%s(%d): uart_num error", __func__, __LINE__);
        return ESP_FAIL;
    }
    if ((tx_io_num != UART_PIN_NO_CHANGE && (tx_io_num < 0 || tx_io_num >= 49)) ||
        (rx_io_num != UART_PIN_NO_CHANGE && (rx_io_num < 0 || rx_io_num >= 49))) {
        ESP_LOGE(UART_TAG, "%s(%d): io_num error", __func__, __LINE__);
        return ESP_FAIL;
    }
    uart_model_t *u = &U[uart_num];
    if (tx_io_num != UART_PIN_NO_CHANGE) u->tx_pin = tx_io_num;
    if (rx_io_num != UART_PIN_NO_CHANGE) u->rx_pin = rx_io_num;
    return ESP_OK;
}

/** @brief  xRingbufferReceiveUpTo on a byte buffer, with its tick timeout. */
static uint32_t ring_receive_up_to(uart_model_t *u, uint8_t *dst, uint32_t len,
                                   uint32_t ticks)
{
    uint64_t deadline = fwh_tick_deadline_us((TickType_t)ticks);
    for (;;) {
        if (u->ring_len > 0u) {
            /* Contiguous run from the read position, up to the wrap point. */
            uint32_t contig = u->ring_size - u->ring_head;
            uint32_t n = u->ring_len < contig ? u->ring_len : contig;
            if (n > len) n = len;
            memcpy(dst, u->ring + u->ring_head, n);
            u->ring_head = (u->ring_head + n) % u->ring_size;
            u->ring_len -= n;
            return n;
        }
        if (ticks == 0u || fwh_now_us() >= deadline) {
            return 0;
        }
        (void)fwh_block(&u->ring_waiters, deadline);
    }
}

/** @brief  Re-enable FULL/TOUT and run an interrupt that is already raised. */
static void reenable_rx_intr(uart_model_t *u)
{
    u->ena_full = true;
    u->ena_tout = true;
    bool prev = fwh_isr_enter();
    check_irqs(u);
    fwh_isr_exit(prev);
}

/** @brief  uart_check_buf_full(): push the stash once the ring has room. */
static bool check_buf_full(uart_model_t *u)
{
    if (!u->full_flg) {
        return false;
    }
    if (ring_free(u) >= u->stash_len) {
        ring_push(u, u->stash, u->stash_len);
        u->full_flg = false;
        reenable_rx_intr(u);
        return true;
    }
    /* xRingbufferSend(..., 1): wait up to one tick for space nobody frees. */
    (void)fwh_block(NULL, fwh_tick_deadline_us(1));
    return false;
}

int uart_read_bytes(uart_port_t uart_num, void *buf, uint32_t length, uint32_t ticks_to_wait)
{
    if (!port_ok(uart_num)) {
        ESP_LOGE(UART_TAG, "%s(%d): uart_num error", __func__, __LINE__);
        return -1;
    }
    uart_model_t *u = &U[uart_num];
    if (buf == NULL) {
        ESP_LOGE(UART_TAG, "%s(%d): uart data null", __func__, __LINE__);
        return -1;
    }
    if (!u->installed) {
        ESP_LOGE(UART_TAG, "%s(%d): uart driver error", __func__, __LINE__);
        return -1;
    }
    if (fwh_current() == NULL) {
        fwh_fatal("uart_read_bytes from interrupt context");
    }
    if (xSemaphoreTake(u->rx_mux, (TickType_t)ticks_to_wait) != pdTRUE) {
        return -1;
    }
    uint8_t *dst = (uint8_t *)buf;
    uint32_t copied = 0;
    while (length > 0u) {
        uint32_t n = ring_receive_up_to(u, dst + copied, length, ticks_to_wait);
        if (n == 0u) {
            /* Ring empty: a stash may still be waiting (uart.c comment). */
            if (check_buf_full(u)) {
                continue;
            }
            break;
        }
        copied += n;
        length -= n;
        (void)check_buf_full(u);
    }
    xSemaphoreGive(u->rx_mux);
    return (int)copied;
}

int uart_write_bytes(uart_port_t uart_num, const void *src, size_t size)
{
    if (!port_ok(uart_num)) {
        ESP_LOGE(UART_TAG, "%s(%d): uart_num error", __func__, __LINE__);
        return -1;
    }
    uart_model_t *u = &U[uart_num];
    if (!u->installed) {
        ESP_LOGE(UART_TAG, "%s(%d): uart driver error", __func__, __LINE__);
        return -1;
    }
    if (src == NULL) {
        ESP_LOGE(UART_TAG, "%s(%d): buffer null", __func__, __LINE__);
        return -1;
    }
    if (size == 0u) {
        return 0;
    }
    /* uart_tx_all(): tx_mux, then the PM lock around queueing into the ring. */
    xSemaphoreTake(u->tx_mux, portMAX_DELAY);
    esp_pm_lock_acquire(u->pm_lock);
    const uint8_t *p = (const uint8_t *)src;
    uint64_t sym_ns   = UART_BITS_PER_SYMBOL * bit_ns((uint32_t)u->baud);
    uint64_t capacity = (uint64_t)u->tx_buf_size + UART_FIFO_LEN;
    size_t i = 0;
    while (i < size) {
        uint64_t now_ns = fwh_now_us() * 1000u;
        uint64_t start  = (u->tx_busy_until_ns > now_ns) ? u->tx_busy_until_ns : now_ns;
        /* Bytes still queued ahead of this one (TX ring + FIFO). */
        uint64_t queued = (start - now_ns) / sym_ns;
        if (queued >= capacity) {
            /* Full: block until the line has drained enough for one more. */
            uint64_t free_at_ns = start - capacity * sym_ns + sym_ns;
            (void)fwh_block(NULL, ns_to_us_ceil(free_at_ns));
            continue;
        }
        u->tx_busy_until_ns = start + sym_ns;
        fwh_counters()->uart_tx_bytes++;
        /* Trace record: port, wire start time, byte. */
        uint8_t rec[10];
        rec[0] = (uint8_t)uart_num;
        memcpy(&rec[1], &start, sizeof start);
        rec[9] = p[i];
        fwh_trace('U', rec, sizeof rec);
        if (fwh_world()->uart_tx != NULL) {
            fwh_world()->uart_tx(fwh_world()->ctx, (int)uart_num, start, p[i]);
        }
        ++i;
    }
    esp_pm_lock_release(u->pm_lock);
    xSemaphoreGive(u->tx_mux);
    return (int)size;
}

esp_err_t uart_flush_input(uart_port_t uart_num)
{
    if (!port_ok(uart_num)) {
        ESP_LOGE(UART_TAG, "%s(%d): uart_num error", __func__, __LINE__);
        return ESP_FAIL;
    }
    uart_model_t *u = &U[uart_num];
    if (!u->installed) {
        ESP_LOGE(UART_TAG, "%s(%d): uart driver error", __func__, __LINE__);
        return ESP_FAIL;
    }
    xSemaphoreTake(u->rx_mux, portMAX_DELAY);
    /* Mask FULL/TOUT, drain the ring, drop the stash, reset the FIFO. */
    u->ena_full    = false;
    u->ena_tout    = false;
    u->ring_head   = 0;
    u->ring_len    = 0;
    u->full_flg    = false;
    u->stash_len   = 0;
    u->fifo_len    = 0;
    u->tout_raw    = false;
    u->tout_due_us = FWH_NEVER;
    reenable_rx_intr(u);
    xSemaphoreGive(u->rx_mux);
    return ESP_OK;
}
