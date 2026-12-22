/**
 * @file    upd_fw.h
 * @brief   LidarAGL updater: check the firmware file on the drive and, when
 *          every gate passes, write it to ota_0 (DESIGN.md).
 *
 * @details Two passes over the file. Pass 1 streams it through
 *          upd_image_walk (header, app description, segments, checksum,
 *          appended SHA-256, exact end) and hashes it; nothing is erased
 *          before pass 1 and the log copy have passed. Pass 2 erases ota_0
 *          sector by sector as it writes, hashing the bytes again; the write
 *          counts only if that hash equals pass 1's, esp_ota_end() verifies
 *          the image in flash, and a read-back of ota_0 hashes equal too.
 */
#ifndef LIDARAGL_UPD_FW_H
#define LIDARAGL_UPD_FW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "upd_logic.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What the firmware step did. */
typedef struct {
    upd_fw_inputs_t   in;                          /**< the gates' inputs       */
    upd_fw_decision_t decision;                    /**< the gates' verdict      */
    uint32_t          file_len;                    /**< bytes in LidarAGL.bin   */
    uint32_t          image_len;                   /**< image length, from walk */
    bool              have_file_sha;               /**< pass 1 hashed the file  */
    uint8_t           file_sha[UPD_SHA256_LEN];    /**< SHA-256 of the file     */
    bool              have_given_sha;              /**< .sha256 parsed          */
    uint8_t           given_sha[UPD_SHA256_LEN];   /**< the owner's SHA-256     */
    char              new_version[33];             /**< file's app version      */
    char              old_version[33];             /**< ota_0's app version     */
    bool              wrote;                       /**< ota_0 was erased/written */
    bool              installed;                   /**< written, verified, selected */
    const char       *fail_step;                   /**< where a write failed    */
    esp_err_t         fail_err;                    /**< and with what           */
} upd_fw_result_t;

/**
 * @brief Run the firmware gates and, on FLASH, the write.
 * @param logs_saved  the log copy was saved and verified.
 * @param ota_state   otadata state of ota_0 before anything is written.
 * @param tried       an image was already written since power-on.
 * @param buf         work buffer (at least 4096 bytes, a multiple of 16).
 * @param buf_len     its size.
 * @param out         result (always filled).
 * @param feed_wdt    reset the calling task's watchdog between chunks.
 */
void upd_fw_run(bool logs_saved, upd_slot_state_t ota_state, bool tried, uint8_t *buf,
                size_t buf_len, upd_fw_result_t *out, bool feed_wdt);

#ifdef __cplusplus
}
#endif

#endif /* LIDARAGL_UPD_FW_H */
