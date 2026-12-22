/**
 * @file    upd_session.c
 * @brief   LidarAGL updater: one drive session. See upd_session.h.
 *
 * @details Order is the contract's: logs first (copied and read back equal),
 *          then the firmware gates, then result.txt. The firmware step is told
 *          whether the logs were saved and refuses to write if they were not.
 */
#include "upd_session.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_err.h"
#include "esp_mac.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "upd_usb.h"
#include "upd_logs.h"
#include "upd_fw.h"
#include "upd_handoff.h"

static const char *TAG = "upd";

/*  Work buffer for every copy and hash: 16 KiB keeps USB full-speed transfers
 *  long without straining the heap. A multiple of 16 for esp_ota_write.      */
#define WORK_BUF_LEN (16u * 1024u)

/** @brief Hex of a SHA-256, or "-" when there is none. */
static void sha_text(bool have, const uint8_t sha[UPD_SHA256_LEN], char out[2u * UPD_SHA256_LEN + 1u])
{
    if (have && sha != NULL) {
        upd_hex(sha, UPD_SHA256_LEN, out);
    } else {
        out[0] = '-';
        out[1] = '\0';
    }
}

/**
 * @brief Write result.txt: what happened, in words, one fact per line.
 * @return true if it was written and flushed.
 */
static bool write_result(const char *path, const upd_session_in_t *in, const upd_logs_result_t *logs,
                         const upd_fw_result_t *fw, upd_slot_state_t state_after,
                         bool image_ok_after, upd_handoff_t next)
{
    FILE *fp = fopen(path, "w");
    if (fp == NULL) {
        ESP_LOGW(TAG, "result.txt: cannot create (%d)", errno);
        return false;
    }
    char hex[2u * UPD_SHA256_LEN + 1u];

    /* Who and when. */
    const esp_app_desc_t *self = esp_app_get_description();
    uint8_t mac[6] = { 0 };
    (void)esp_efuse_mac_get_default(mac);
    fprintf(fp, "LidarAGL USB updater %s\n", (self != NULL) ? self->version : "?");
    fprintf(fp, "unit %02X%02X%02X%02X%02X%02X\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    fprintf(fp, "drive %s\n", upd_usb_drive_text());
    fprintf(fp, "recorder session %lu\n", (unsigned long)logs->session);
    fprintf(fp, "reset %s (ROM 0x%02x, esp_reset_reason %d)\n", upd_reset_kind_text(in->reset),
            (unsigned)esp_rom_get_reset_reason(0), (int)esp_reset_reason());
    fprintf(fp, "job %s\n", upd_mode_text(in->mode));
    fprintf(fp, "flight program before: %s, image %s, version %s\n",
            upd_slot_state_text(in->state_before), in->image_ok_before ? "verifies" : "does NOT verify",
            fw->old_version[0] != '\0' ? fw->old_version : "-");

    /* Logs. */
    if (logs->saved) {
        fprintf(fp, "logs SAVED and read back equal in %s\n", logs->dir_name);
    } else {
        fprintf(fp, "logs NOT SAVED: %s\n", logs->error[0] != '\0' ? logs->error : "unknown");
    }
    sha_text(logs->flightlog.copied, logs->flightlog.sha, hex);
    fprintf(fp, "  %s %lu bytes sha256 %s%s\n", logs->flightlog.file, (unsigned long)logs->flightlog.len,
            hex, logs->flightlog.verified ? "" : " (not verified)");
    sha_text(logs->nvs.copied, logs->nvs.sha, hex);
    fprintf(fp, "  %s %lu bytes sha256 %s%s\n", logs->nvs.file, (unsigned long)logs->nvs.len, hex,
            logs->nvs.verified ? "" : " (not verified)");

    /* Firmware. */
    fprintf(fp, "firmware %s: %s\n", upd_action_text(fw->decision.action), upd_why_text(fw->decision.why));
    if (fw->in.fw_present) {
        sha_text(fw->have_file_sha, fw->file_sha, hex);
        fprintf(fp, "  file %s %lu bytes sha256 %s\n", UPD_FW_FILE_NAME, (unsigned long)fw->file_len, hex);
        sha_text(fw->have_given_sha, fw->given_sha, hex);
        fprintf(fp, "  given sha256 %s\n", hex);
        fprintf(fp, "  image check: %s, version %s\n", upd_img_result_text(fw->in.image),
                fw->new_version[0] != '\0' ? fw->new_version : "-");
    }
    if (fw->wrote) {
        if (fw->installed) {
            fprintf(fp, "  write OK: written, verified in flash, read back equal, selected\n");
        } else {
            fprintf(fp, "  write FAILED at %s: %s\n", fw->fail_step != NULL ? fw->fail_step : "?",
                    esp_err_to_name(fw->fail_err));
        }
    }

    /* What happens next. */
    fprintf(fp, "flight program after: %s, image %s\n", upd_slot_state_text(state_after),
            image_ok_after ? "verifies" : "does NOT verify");
    fprintf(fp, "next %s\n", upd_handoff_text(next));
    fprintf(fp, "uptime %lld ms\n", (long long)(esp_timer_get_time() / 1000));

    /* Flush to the medium. */
    bool ok = (ferror(fp) == 0);
    ok = (fflush(fp) == 0) && ok;
    ok = (fsync(fileno(fp)) == 0) && ok;
    ok = (fclose(fp) == 0) && ok;
    return ok;
}

void upd_session_run(const upd_session_in_t *in, upd_session_out_t *out)
{
    if (in == NULL || out == NULL) {
        return;
    }
    out->installed = false;

    /* Results live on the heap: together they are a few hundred bytes plus
     * the work buffer, more than the main task stack should carry.            */
    uint8_t           *buf  = heap_caps_malloc(WORK_BUF_LEN, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    upd_logs_result_t *logs = calloc(1, sizeof *logs);
    upd_fw_result_t   *fw   = calloc(1, sizeof *fw);
    if (buf == NULL || logs == NULL || fw == NULL) {
        ESP_LOGE(TAG, "session: no memory");
        free(buf);
        free(logs);
        free(fw);
        return;
    }

    /* 1. Logs first, always. */
    upd_logs_copy(buf, WORK_BUF_LEN, logs, in->feed_wdt);

    /* 2. Firmware, told whether the logs are safe. */
    upd_fw_run(logs->saved, in->state_before, upd_record_installed(), buf, WORK_BUF_LEN, fw,
               in->feed_wdt);
    out->installed = fw->installed;

    /* 3. Where things stand now, and what the hand-over will do. */
    uint32_t               len_after      = 0;
    const bool             image_ok_after = upd_slot_verify(&len_after);
    const upd_slot_state_t state_after    = upd_slot_state();
    const upd_handoff_t    next           = upd_handoff_action(state_after, image_ok_after);

    /* 4. result.txt in the log folder, or beside the firmware if no folder. */
    char path[UPD_PATH_MAX];
    int  w = -1;
    if (logs->dir[0] != '\0') {
        w = snprintf(path, sizeof path, "%s/%s", logs->dir, UPD_RESULT_FILE_NAME);
    }
    /* No log folder (or a path that would not fit): beside the firmware. */
    if (w <= 0 || (size_t)w >= sizeof path) {
        w = snprintf(path, sizeof path, "%s/%s/%s", UPD_MOUNT_POINT, UPD_DIR_NAME, UPD_RESULT_FILE_NAME);
    }
    if (w <= 0 || (size_t)w >= sizeof path) {
        ESP_LOGW(TAG, "result.txt: path too long");
    } else if (!write_result(path, in, logs, fw, state_after, image_ok_after, next)) {
        ESP_LOGW(TAG, "result.txt not written");
    }

    free(buf);
    free(logs);
    free(fw);
}
