/**
 * @file    fwh_i2s.c
 * @brief   I2S standard-mode TX channel model following ESP-IDF 6.0.3
 *          esp_driver_i2s/i2s_common.c and i2s_std.c.
 *
 * @details DMA: dma_desc_num buffers of i2s_get_buf_size() bytes
 *          (frame_num x active slots x data bytes; the S3 has no L1-cache
 *          alignment step), linked in a circle and started at desc[0] by
 *          i2s_channel_enable(). Each buffer plays for frame_num / sample_rate
 *          seconds. At its end the TX EOF callback (i2s_dma_tx_callback):
 *          clears it if auto_clear_before_cb, drops the oldest queue entry if
 *          the message queue is full, clears it if auto_clear_after_cb, then
 *          posts the buffer pointer. The queue length is desc_num - 1.
 *
 *          The world receives each buffer, both channels, 16-bit, at the
 *          instant it starts to play (i2s_out). Data written into a buffer
 *          after its play start is not heard in that pass (README deviation).
 *
 *          Underrun counter: a buffer that has been handed back to the writer
 *          at least once in this enable session and starts playing again
 *          without having been completely rewritten.
 */
#include <string.h>

#include "fwh_internal.h"
#include "esp_log.h"
#include "driver/i2s_std.h"

static const char *TAG = "i2s_common";

#define I2S_DMA_BUFFER_MAX_SIZE 4092u          /* i2s_private.h */
#define I2S_CHAN_MAGIC          0x49325343u    /* 'I2SC'        */

/** Channel states (i2s_private.h order). */
typedef enum {
    I2S_CHAN_STATE_REGISTER,
    I2S_CHAN_STATE_READY,
    I2S_CHAN_STATE_RUNNING,
} i2s_state_t;

/** The channel object (i2s_channel_obj_t, the parts that matter). */
struct i2s_channel_obj_t {
    uint32_t          magic;
    i2s_state_t       state;
    uint32_t          desc_num;
    uint32_t          frame_num;
    bool              auto_clear_after_cb;
    bool              auto_clear_before_cb;
    uint32_t          buf_size;
    uint8_t         **bufs;
    uint32_t         *filled;             /**< bytes written since last release */
    bool             *released;           /**< released once this session       */
    uint8_t          *curr_ptr;           /**< dma.curr_ptr                     */
    uint32_t          rw_pos;             /**< dma.rw_pos                       */
    QueueHandle_t     msg_queue;
    SemaphoreHandle_t mutex;
    QueueHandle_t     binary;
    esp_pm_lock_handle_t pm_lock;
    uint32_t          sample_rate;
    uint32_t          active_slot;
    uint32_t          bytes_per_sample;
    uint64_t          t_enable_us;        /**< DMA start of this session        */
    uint64_t          played;             /**< buffers completed this session   */
    uint32_t          play_idx;           /**< descriptor now playing           */
    int16_t          *out_lr;             /**< world output scratch             */
};

/** The single TX channel the S3 controller model hands out per port. */
static struct {
    struct i2s_channel_obj_t *tx[2];
} I;

/* ==========================================================================
 *  Helpers
 * ========================================================================== */

/** @brief  Validate a channel handle. */
static bool chan_ok(i2s_chan_handle_t h)
{
    return h != NULL && h->magic == I2S_CHAN_MAGIC;
}

/** @brief  Start time of the @p k-th buffer of this session, us. */
static uint64_t buf_start_us(const struct i2s_channel_obj_t *c, uint64_t k)
{
    /* Integer math keeps non-integer buffer periods exact over long runs. */
    return c->t_enable_us + (k * (uint64_t)c->frame_num * 1000000ull) / c->sample_rate;
}

/** @brief  Hand the buffer that starts playing now to the world. */
static void emit_buffer(struct i2s_channel_obj_t *c, uint32_t idx, uint64_t t_us)
{
    fwhost_counters_t *cnt = fwh_counters();
    cnt->i2s_buffers++;
    /* Underrun: released before, not fully rewritten since. */
    if (c->released[idx] && c->filled[idx] < c->buf_size) {
        cnt->i2s_underruns++;
    }
    /* Interleave L/R int16 for the world (mono duplicates to both slots). */
    const uint8_t *b = c->bufs[idx];
    size_t frames = c->frame_num;
    for (size_t f = 0; f < frames; ++f) {
        int16_t l, r;
        if (c->active_slot == 2u) {
            memcpy(&l, b + f * 4u, 2);
            memcpy(&r, b + f * 4u + 2u, 2);
        } else {
            memcpy(&l, b + f * 2u, 2);
            r = l;
        }
        c->out_lr[2u * f]      = l;
        c->out_lr[2u * f + 1u] = r;
    }
    uint8_t hdr[12];
    memcpy(hdr, &t_us, 8);
    memcpy(hdr + 8, &c->sample_rate, 4);
    fwh_trace('A', hdr, sizeof hdr);
    fwh_trace('a', c->out_lr, frames * 2u * sizeof(int16_t));
    const fwhost_world_t *w = fwh_world();
    if (w->i2s_out != NULL) {
        w->i2s_out(w->ctx, t_us, c->out_lr, frames, c->sample_rate);
    }
}

/** @brief  i2s_dma_tx_callback() for the buffer that just finished. */
static void tx_eof(struct i2s_channel_obj_t *c, uint32_t idx)
{
    uint8_t *buf = c->bufs[idx];
    if (c->auto_clear_before_cb) {
        memset(buf, 0, c->buf_size);
    }
    if (fwh_queue_is_full(c->msg_queue)) {
        uint8_t *dummy = NULL;
        (void)fwh_queue_receive_from_isr(c->msg_queue, &dummy);
        fwh_counters()->i2s_queue_overflows++;
    }
    if (c->auto_clear_after_cb) {
        memset(buf, 0, c->buf_size);
    }
    /* Handed back to the writer: it must be rewritten before it plays again. */
    c->released[idx] = true;
    c->filled[idx]   = 0;
    (void)fwh_queue_send_from_isr(c->msg_queue, &buf);
}

/* ==========================================================================
 *  Scheduler services
 * ========================================================================== */

void fwh_i2s_boot_reset(void)
{
    /* Channel objects live in the per-boot arena and vanish with it. */
    memset(&I, 0, sizeof I);
}

uint64_t fwh_i2s_next_event_us(void)
{
    uint64_t m = FWH_NEVER;
    for (int p = 0; p < 2; ++p) {
        struct i2s_channel_obj_t *c = I.tx[p];
        if (c != NULL && c->state == I2S_CHAN_STATE_RUNNING) {
            uint64_t t = buf_start_us(c, c->played + 1u);
            if (t < m) m = t;
        }
    }
    return m;
}

void fwh_i2s_service(uint64_t now_us)
{
    for (int p = 0; p < 2; ++p) {
        struct i2s_channel_obj_t *c = I.tx[p];
        while (c != NULL && c->state == I2S_CHAN_STATE_RUNNING &&
               buf_start_us(c, c->played + 1u) <= now_us) {
            /* EOF of the playing buffer, then the next one starts. */
            uint64_t t_next = buf_start_us(c, c->played + 1u);
            tx_eof(c, c->play_idx);
            c->played++;
            c->play_idx = (c->play_idx + 1u) % c->desc_num;
            emit_buffer(c, c->play_idx, t_next);
        }
    }
}

/* ==========================================================================
 *  Driver API
 * ========================================================================== */

esp_err_t i2s_new_channel(const i2s_chan_config_t *chan_cfg, i2s_chan_handle_t *tx_handle,
                          i2s_chan_handle_t *rx_handle)
{
    /* i2s_common.c parameter checks. */
    if (chan_cfg == NULL || (tx_handle == NULL && rx_handle == NULL)) {
        ESP_LOGE(TAG, "%s(%d): invalid argument: null pointer", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    if (!((chan_cfg->id >= 0 && chan_cfg->id < 2) || chan_cfg->id == I2S_NUM_AUTO)) {
        ESP_LOGE(TAG, "%s(%d): invalid I2S port id", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    if (chan_cfg->dma_desc_num < 2u) {
        ESP_LOGE(TAG, "%s(%d): there should be at least 2 DMA buffers", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    if (chan_cfg->intr_priority < 0 || chan_cfg->intr_priority > 7) {
        ESP_LOGE(TAG, "%s(%d): intr_priority should be within 0~7", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    if (chan_cfg->allow_pd) {
        ESP_LOGE(TAG, "%s(%d): register back up is not supported", __func__, __LINE__);
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (rx_handle != NULL) {
        fwh_fatal("i2s_new_channel: RX channels are not modelled");
    }
    /* I2S_NUM_AUTO takes the first port whose TX slot is free. */
    int port = -1;
    if (chan_cfg->id == I2S_NUM_AUTO) {
        for (int p = 0; p < 2 && port < 0; ++p) {
            if (I.tx[p] == NULL) port = p;
        }
    } else if (I.tx[chan_cfg->id] == NULL) {
        port = chan_cfg->id;
    }
    if (port < 0) {
        ESP_LOGE(TAG, "%s(%d): no available channel found", __func__, __LINE__);
        return ESP_ERR_NOT_FOUND;
    }
    /* i2s_register_channel(): queue of desc_num - 1, mutex, binary (empty). */
    struct i2s_channel_obj_t *c = (struct i2s_channel_obj_t *)fwh_boot_alloc(sizeof *c);
    c->magic                = I2S_CHAN_MAGIC;
    c->state                = I2S_CHAN_STATE_REGISTER;
    c->desc_num             = chan_cfg->dma_desc_num;
    c->frame_num            = chan_cfg->dma_frame_num;
    c->auto_clear_after_cb  = chan_cfg->auto_clear_after_cb;
    c->auto_clear_before_cb = chan_cfg->auto_clear_before_cb;
    c->msg_queue            = xQueueGenericCreate(c->desc_num - 1u, sizeof(uint8_t *),
                                                  queueQUEUE_TYPE_BASE);
    c->mutex                = xSemaphoreCreateMutex();
    c->binary               = fwh_binary_create();
    I.tx[port]              = c;
    *tx_handle              = c;
    return ESP_OK;
}

esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t handle, const i2s_std_config_t *std_cfg)
{
    if (!chan_ok(handle) || std_cfg == NULL) {
        ESP_LOGE(TAG, "%s(%d): invalid argument: null pointer", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(handle->mutex, portMAX_DELAY);
    if (handle->state != I2S_CHAN_STATE_REGISTER) {
        xSemaphoreGive(handle->mutex);
        ESP_LOGE(TAG, "%s(%d): the channel has initialized already", __func__, __LINE__);
        return ESP_ERR_INVALID_STATE;
    }
    const i2s_std_slot_config_t *s = &std_cfg->slot_cfg;
    /* i2s_std_set_slot(): the slot must hold the data. */
    if (!(s->slot_bit_width == I2S_SLOT_BIT_WIDTH_AUTO ||
          (int)s->slot_bit_width >= (int)s->data_bit_width) ||
        (s->slot_mode != I2S_SLOT_MODE_MONO && s->slot_mode != I2S_SLOT_MODE_STEREO) ||
        (s->data_bit_width != I2S_DATA_BIT_WIDTH_8BIT && s->data_bit_width != I2S_DATA_BIT_WIDTH_16BIT &&
         s->data_bit_width != I2S_DATA_BIT_WIDTH_24BIT && s->data_bit_width != I2S_DATA_BIT_WIDTH_32BIT)) {
        xSemaphoreGive(handle->mutex);
        ESP_LOGE(TAG, "%s(%d): invalid slot configuration", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    if (std_cfg->clk_cfg.sample_rate_hz == 0u) {
        xSemaphoreGive(handle->mutex);
        ESP_LOGE(TAG, "%s(%d): invalid sample rate", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    if (s->data_bit_width != I2S_DATA_BIT_WIDTH_16BIT) {
        fwh_fatal("i2s model: only 16-bit data is modelled (got %d)", (int)s->data_bit_width);
    }
    handle->active_slot      = (s->slot_mode == I2S_SLOT_MODE_MONO) ? 1u : 2u;
    handle->bytes_per_sample = ((uint32_t)s->data_bit_width + 7u) / 8u;
    handle->sample_rate      = std_cfg->clk_cfg.sample_rate_hz;
    /* i2s_get_buf_size() with the DMA limit. */
    uint32_t bytes_per_frame = handle->bytes_per_sample * handle->active_slot;
    uint32_t bufsize = handle->frame_num * bytes_per_frame;
    if (bufsize > I2S_DMA_BUFFER_MAX_SIZE) {
        uint32_t frame_num = I2S_DMA_BUFFER_MAX_SIZE / bytes_per_frame;
        bufsize = frame_num * bytes_per_frame;
        handle->frame_num = frame_num;
        ESP_LOGW(TAG, "dma frame num is out of dma buffer size, limited to %u", (unsigned)frame_num);
    }
    handle->buf_size = bufsize;
    /* i2s_alloc_dma_desc(): zeroed buffers in a circle. */
    handle->bufs     = (uint8_t **)fwh_boot_alloc(handle->desc_num * sizeof(uint8_t *));
    handle->filled   = (uint32_t *)fwh_boot_alloc(handle->desc_num * sizeof(uint32_t));
    handle->released = (bool *)fwh_boot_alloc(handle->desc_num * sizeof(bool));
    for (uint32_t i = 0; i < handle->desc_num; ++i) {
        handle->bufs[i] = (uint8_t *)fwh_boot_alloc(bufsize);
    }
    handle->out_lr = (int16_t *)fwh_boot_alloc((size_t)handle->frame_num * 2u * sizeof(int16_t));
    /* Non-APLL clock source: the "i2s_driver" APB_FREQ_MAX lock (i2s_std.c:361). */
    if (esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "i2s_driver", &handle->pm_lock) != ESP_OK) {
        fwh_fatal("i2s model: PM lock creation failed");
    }
    handle->state = I2S_CHAN_STATE_READY;
    xSemaphoreGive(handle->mutex);
    return ESP_OK;
}

esp_err_t i2s_channel_enable(i2s_chan_handle_t handle)
{
    if (!chan_ok(handle)) {
        ESP_LOGE(TAG, "%s(%d): invalid argument: null pointer", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(handle->mutex, portMAX_DELAY);
    if (handle->state != I2S_CHAN_STATE_READY) {
        xSemaphoreGive(handle->mutex);
        ESP_LOGE(TAG, "%s(%d): the channel has already enabled or not initialized", __func__, __LINE__);
        return ESP_ERR_INVALID_STATE;
    }
    esp_pm_lock_acquire(handle->pm_lock);
    /* i2s_tx_channel_start(): DMA restarts at desc[0]; contents are kept. */
    handle->t_enable_us = fwh_now_us();
    handle->played      = 0;
    handle->play_idx    = 0;
    for (uint32_t i = 0; i < handle->desc_num; ++i) {
        handle->released[i] = false;
        handle->filled[i]   = 0;
    }
    handle->state = I2S_CHAN_STATE_RUNNING;
    xSemaphoreGive(handle->mutex);
    xSemaphoreGive(handle->binary);
    /* desc[0] starts playing now. */
    emit_buffer(handle, 0u, handle->t_enable_us);
    return ESP_OK;
}

esp_err_t i2s_channel_disable(i2s_chan_handle_t handle)
{
    if (!chan_ok(handle)) {
        ESP_LOGE(TAG, "%s(%d): invalid argument: null pointer", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(handle->mutex, portMAX_DELAY);
    if (handle->state <= I2S_CHAN_STATE_READY) {
        xSemaphoreGive(handle->mutex);
        ESP_LOGE(TAG, "%s(%d): the channel has not been enabled yet", __func__, __LINE__);
        return ESP_ERR_INVALID_STATE;
    }
    handle->state = I2S_CHAN_STATE_READY;
    /* Wait for an in-progress write to quit, then reset the pointers. */
    xSemaphoreTake(handle->binary, portMAX_DELAY);
    handle->curr_ptr = NULL;
    handle->rw_pos   = 0;
    /* stop(): the DMA halts mid-buffer; the TX queue is reset. */
    fwh_queue_reset(handle->msg_queue);
    esp_pm_lock_release(handle->pm_lock);
    xSemaphoreGive(handle->mutex);
    return ESP_OK;
}

/**
 * @brief  i2s_channel_preload_data(), as ESP-IDF 6.0 i2s_common.c: only in the
 *         READY state; the first call after a disable (curr_ptr NULL) resets the
 *         message queue and starts at desc[0]; it loads buffer after buffer and
 *         stops at the end of the last one, so @p bytes_loaded falls short of
 *         @p size once the whole ring is loaded. The write path then takes a
 *         fresh buffer (rw_pos == buf_size), as on the chip.
 */
esp_err_t i2s_channel_preload_data(i2s_chan_handle_t tx_handle, const void *src, size_t size,
                                   size_t *bytes_loaded)
{
    if (!chan_ok(tx_handle) || bytes_loaded == NULL || (src == NULL && size > 0u)) {
        ESP_LOGE(TAG, "%s(%d): invalid argument: null pointer", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    *bytes_loaded = 0;
    if (tx_handle->state != I2S_CHAN_STATE_READY) {
        ESP_LOGE(TAG, "%s(%d): data can only be preloaded when the channel is READY", __func__, __LINE__);
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(tx_handle->mutex, portMAX_DELAY);
    /* The preload starts from the first descriptor. */
    if (tx_handle->curr_ptr == NULL) {
        fwh_queue_reset(tx_handle->msg_queue);
        tx_handle->curr_ptr = tx_handle->bufs[0];
        tx_handle->rw_pos   = 0;
    }
    /* Which descriptor curr_ptr is (the ring is small; a scan is exact). */
    uint32_t idx = 0;
    while (idx < tx_handle->desc_num && tx_handle->bufs[idx] != tx_handle->curr_ptr) {
        idx++;
    }
    const uint8_t *data   = (const uint8_t *)src;
    size_t         remain = size;
    while (remain > 0u && idx < tx_handle->desc_num) {
        size_t can = tx_handle->buf_size - tx_handle->rw_pos;
        if (can > remain) {
            can = remain;
        }
        /* Every descriptor already loaded: nothing more fits. */
        if (can == 0u) {
            break;
        }
        memcpy(tx_handle->curr_ptr + tx_handle->rw_pos, data, can);
        data              += can;
        remain            -= can;
        *bytes_loaded     += can;
        tx_handle->rw_pos += (uint32_t)can;
        /* At the end of a buffer: on to the next, unless it is desc[0] again. */
        if (tx_handle->rw_pos == tx_handle->buf_size) {
            if (idx + 1u < tx_handle->desc_num) {
                idx++;
                tx_handle->curr_ptr = tx_handle->bufs[idx];
                tx_handle->rw_pos   = 0;
            } else {
                break;
            }
        }
    }
    xSemaphoreGive(tx_handle->mutex);
    return ESP_OK;
}

esp_err_t i2s_channel_write(i2s_chan_handle_t handle, const void *src, size_t size,
                            size_t *bytes_written, uint32_t timeout_ms)
{
    if (!chan_ok(handle)) {
        ESP_LOGE(TAG, "%s(%d): invalid argument: null pointer", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    if (src == NULL && size > 0u) {
        fwh_fatal("i2s_channel_write: NULL source with size %zu", size);
    }
    esp_err_t ret = ESP_OK;
    if (bytes_written != NULL) {
        *bytes_written = 0;
    }
    /* Only an enabled channel gives the binary semaphore. */
    if (xSemaphoreTake(handle->binary, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        ESP_LOGE(TAG, "%s(%d): The channel is not enabled", __func__, __LINE__);
        return ESP_ERR_INVALID_STATE;
    }
    const uint8_t *src_byte = (const uint8_t *)src;
    while (size > 0u && handle->state == I2S_CHAN_STATE_RUNNING) {
        /* New buffer when full, unset, or the queue is almost full. */
        if (handle->rw_pos == handle->buf_size || handle->curr_ptr == NULL ||
            fwh_queue_spaces(handle->msg_queue) <= 1u) {
            if (xQueueReceive(handle->msg_queue, &handle->curr_ptr,
                              pdMS_TO_TICKS(timeout_ms)) == pdFALSE) {
                ret = ESP_ERR_TIMEOUT;
                break;
            }
            handle->rw_pos = 0;
        }
        uint32_t can = handle->buf_size - handle->rw_pos;
        if (can > size) {
            can = (uint32_t)size;
        }
        memcpy(handle->curr_ptr + handle->rw_pos, src_byte, can);
        size           -= can;
        src_byte       += can;
        handle->rw_pos += can;
        /* Track how much of this buffer has been rewritten. */
        for (uint32_t i = 0; i < handle->desc_num; ++i) {
            if (handle->bufs[i] == handle->curr_ptr) {
                if (handle->rw_pos > handle->filled[i]) handle->filled[i] = handle->rw_pos;
                break;
            }
        }
        if (bytes_written != NULL) {
            *bytes_written += can;
        }
    }
    xSemaphoreGive(handle->binary);
    return ret;
}
