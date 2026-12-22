/**
 * @file    upd_fw.c
 * @brief   LidarAGL updater: the firmware file. See upd_fw.h.
 */
#include "upd_fw.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "esp_task_wdt.h"
#include "hal/efuse_hal.h"
#include "upd_usb.h"
#include "upd_logs.h"
#include "upd_handoff.h"

static const char *TAG = "upd";

/*  The .sha256 file holds one line; anything past this is never needed (the
 *  hash is the first word) and is not read.                                  */
#define SHA_FILE_READ_MAX 512u

/* Walk state is large and used by one task at a time: keep it off the stack. */
static upd_image_walk_t s_walk;

/** @brief Reset the task watchdog if asked to. */
static void feed(bool feed_wdt)
{
    if (feed_wdt) {
        (void)esp_task_wdt_reset();
    }
}

/** @brief Note where the write failed (first failure only). */
static void fail(upd_fw_result_t *out, const char *step, esp_err_t err)
{
    if (out->fail_step == NULL) {
        out->fail_step = step;
        out->fail_err  = err;
    }
    ESP_LOGE(TAG, "firmware %s: %s", step, esp_err_to_name(err));
}

/**
 * @brief Read and parse LIDARAGL/LidarAGL.bin.sha256.
 */
static void read_sha_file(const char *path, upd_fw_result_t *out)
{
    struct stat st;
    out->in.sha_present = (stat(path, &st) == 0) && S_ISREG(st.st_mode);
    if (!out->in.sha_present) {
        return;
    }
    uint8_t text[SHA_FILE_READ_MAX];
    size_t  n  = 0;
    FILE   *fp = fopen(path, "rb");
    if (fp != NULL) {
        n = fread(text, 1, sizeof text, fp);
        (void)fclose(fp);
    }
    out->in.sha_parse   = upd_parse_sha256_file(text, n, out->given_sha);
    out->have_given_sha = (out->in.sha_parse == UPD_SHAFILE_OK);
}

/**
 * @brief Pass 1: stream the file through the image walk and hash it.
 * @return true if the whole file was read (the walk then holds the verdict).
 */
static bool pass1_check(const char *path, uint32_t max_len, uint8_t *buf, size_t buf_len,
                        upd_fw_result_t *out, bool feed_wdt)
{
    /* What an image must be on THIS unit. */
    const upd_image_expect_t exp = {
        .chip_id       = UPD_CHIP_ID_ESP32S3,
        .chip_rev_full = (uint16_t)efuse_hal_chip_revision(),
        .project_name  = UPD_FLIGHT_PROJECT_NAME,
        .max_len       = max_len,
    };
    upd_image_walk_init(&s_walk, &exp);

    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        out->in.image = UPD_IMG_TRUNCATED;
        return false;
    }
    (void)setvbuf(fp, NULL, _IONBF, 0);
    uint64_t total = 0;
    for (;;) {
        const size_t n = fread(buf, 1, buf_len, fp);
        if (n > 0u) {
            (void)upd_image_walk_feed(&s_walk, buf, n);
            total += n;
        }
        if (n < buf_len) {
            break;
        }
        feed(feed_wdt);
    }
    const bool read_ok = (ferror(fp) == 0);
    (void)fclose(fp);

    /* Final verdict plus the SHA-256 of every byte read. */
    out->in.image      = upd_image_walk_finish(&s_walk, out->file_sha);
    out->have_file_sha = read_ok;
    out->image_len     = upd_image_walk_length(&s_walk);
    upd_image_walk_version(&s_walk, out->new_version, sizeof out->new_version);
    if (!read_ok) {
        /* A read error cuts the stream short: the image cannot be trusted. */
        out->in.image = UPD_IMG_TRUNCATED;
        return false;
    }
    return total == out->file_len;
}

/**
 * @brief SHA-256 of the first @p len bytes of a partition.
 */
static esp_err_t hash_partition(const esp_partition_t *p, uint32_t len, uint8_t *buf,
                                size_t buf_len, uint8_t sha_out[UPD_SHA256_LEN], bool feed_wdt)
{
    if (p == NULL || len > p->size) {
        return ESP_ERR_INVALID_SIZE;
    }
    upd_sha256_t sha;
    upd_sha256_init(&sha);
    for (uint32_t off = 0; off < len; ) {
        size_t n = len - off;
        if (n > buf_len) {
            n = buf_len;
        }
        const esp_err_t err = esp_partition_read(p, off, buf, n);
        if (err != ESP_OK) {
            return err;
        }
        upd_sha256_update(&sha, buf, n);
        off += (uint32_t)n;
        feed(feed_wdt);
    }
    upd_sha256_final(&sha, sha_out);
    return ESP_OK;
}

/**
 * @brief Pass 2: write the file to ota_0, hashing it again, then verify.
 */
static void pass2_write(const char *path, const esp_partition_t *ota0, uint8_t *buf,
                        size_t buf_len, upd_fw_result_t *out, bool feed_wdt)
{
    /* Sequential mode erases each sector just before writing it, so no single
     * call blocks for the whole 1.5 MB erase and the watchdog stays fed.     */
    esp_ota_handle_t h   = 0;
    esp_err_t        err = esp_ota_begin(ota0, OTA_WITH_SEQUENTIAL_WRITES, &h);
    if (err != ESP_OK) {
        fail(out, "begin", err);
        return;
    }
    out->wrote = true;

    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        (void)esp_ota_abort(h);
        fail(out, "reopen file", ESP_ERR_NOT_FOUND);
        return;
    }
    (void)setvbuf(fp, NULL, _IONBF, 0);

    /* Copy and hash, chunk by chunk. */
    upd_sha256_t sha;
    upd_sha256_init(&sha);
    uint64_t total = 0;
    bool     ok    = true;
    for (;;) {
        const size_t n = fread(buf, 1, buf_len, fp);
        if (n > 0u) {
            upd_sha256_update(&sha, buf, n);
            total += n;
            if (total > ota0->size) {
                fail(out, "file grew past the slot", ESP_ERR_INVALID_SIZE);
                ok = false;
                break;
            }
            err = esp_ota_write(h, buf, n);
            if (err != ESP_OK) {
                fail(out, "write", err);
                ok = false;
                break;
            }
        }
        if (n < buf_len) {
            if (ferror(fp) != 0) {
                fail(out, "file read", ESP_FAIL);
                ok = false;
            }
            break;
        }
        feed(feed_wdt);
    }
    (void)fclose(fp);
    if (!ok) {
        (void)esp_ota_abort(h);
        return;
    }

    /* The second pass must have read the very bytes the first pass judged. */
    uint8_t pass2_sha[UPD_SHA256_LEN];
    upd_sha256_final(&sha, pass2_sha);
    if (total != out->file_len || memcmp(pass2_sha, out->file_sha, UPD_SHA256_LEN) != 0) {
        (void)esp_ota_abort(h);
        fail(out, "file changed between the check and the write", ESP_ERR_INVALID_CRC);
        return;
    }

    /* esp_ota_end() runs esp_image_verify() on what is now in flash. */
    err = esp_ota_end(h);
    if (err != ESP_OK) {
        fail(out, "verify in flash", err);
        return;
    }

    /* Read ota_0 back and compare with the file's hash. */
    uint8_t back[UPD_SHA256_LEN];
    err = hash_partition(ota0, out->file_len, buf, buf_len, back, feed_wdt);
    if (err != ESP_OK) {
        fail(out, "read-back", err);
        return;
    }
    if (memcmp(back, out->file_sha, UPD_SHA256_LEN) != 0) {
        fail(out, "read-back differs from the file", ESP_ERR_INVALID_CRC);
        return;
    }

    /* Select it (state NEW: it must confirm itself on its first run). */
    err = esp_ota_set_boot_partition(ota0);
    if (err != ESP_OK) {
        fail(out, "select", err);
        return;
    }
    out->installed = true;

    /* One write per power-up: remembered in RTC memory across crashes. */
    if (!upd_record_flags(BOOT_HANDOFF_F_INSTALLED, 0u)) {
        ESP_LOGW(TAG, "boot record: install flag not stored");
    }
    ESP_LOGI(TAG, "firmware %s written, verified and selected", out->new_version);
}

void upd_fw_run(bool logs_saved, upd_slot_state_t ota_state, bool tried, uint8_t *buf,
                size_t buf_len, upd_fw_result_t *out, bool feed_wdt)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof *out);
    out->fail_err              = ESP_OK;
    out->in.logs_saved         = logs_saved;
    out->in.ota_state          = ota_state;
    out->in.tried_since_power_on = tried;
    out->in.image              = UPD_IMG_TRUNCATED; /* until pass 1 says otherwise */
    out->in.sha_parse          = UPD_SHAFILE_EMPTY;

    /* What is installed now, for result.txt. */
    const esp_partition_t *ota0 = upd_ota0();
    esp_app_desc_t         desc;
    if (ota0 != NULL && esp_ota_get_partition_description(ota0, &desc) == ESP_OK) {
        memcpy(out->old_version, desc.version, sizeof desc.version);
        out->old_version[sizeof out->old_version - 1u] = '\0';
    }

    char fw_path[UPD_PATH_MAX];
    char sha_path[UPD_PATH_MAX];
    (void)snprintf(fw_path, sizeof fw_path, "%s/%s/%s", UPD_MOUNT_POINT, UPD_DIR_NAME, UPD_FW_FILE_NAME);
    (void)snprintf(sha_path, sizeof sha_path, "%s/%s/%s", UPD_MOUNT_POINT, UPD_DIR_NAME, UPD_SHA_FILE_NAME);

    /* Gate 1: is there a file at all? */
    struct stat st;
    out->in.fw_present = (stat(fw_path, &st) == 0) && S_ISREG(st.st_mode);
    if (out->in.fw_present) {
        out->file_len = (st.st_size > 0 && (uint64_t)st.st_size <= UINT32_MAX) ? (uint32_t)st.st_size : 0u;
    }

    /* Gates 2-6 need their inputs only when the earlier gates passed. */
    if (buf != NULL && buf_len >= 4096u && out->in.fw_present && logs_saved) {
        read_sha_file(sha_path, out);
        if (out->have_given_sha && ota0 != NULL) {
            /* Pass 1: nothing has been erased, nothing will be unless it passes. */
            (void)pass1_check(fw_path, ota0->size, buf, buf_len, out, feed_wdt);
            out->in.hash_match = out->have_file_sha &&
                                 memcmp(out->file_sha, out->given_sha, UPD_SHA256_LEN) == 0;
            /* Same bytes already in ota_0? Only worth reading when it would matter. */
            if (out->in.image == UPD_IMG_OK && out->in.hash_match && out->file_len <= ota0->size) {
                uint8_t installed_sha[UPD_SHA256_LEN];
                if (hash_partition(ota0, out->file_len, buf, buf_len, installed_sha, feed_wdt) == ESP_OK) {
                    out->in.same_as_installed =
                        memcmp(installed_sha, out->file_sha, UPD_SHA256_LEN) == 0;
                }
            }
        }
    }

    /* The gates, in the pure logic's order. */
    out->decision = upd_decide_firmware(&out->in);
    ESP_LOGI(TAG, "firmware: %s (%s)", upd_action_text(out->decision.action),
             upd_why_text(out->decision.why));
    if (out->decision.action == UPD_ACT_FLASH && ota0 != NULL) {
        pass2_write(fw_path, ota0, buf, buf_len, out, feed_wdt);
    }
}
