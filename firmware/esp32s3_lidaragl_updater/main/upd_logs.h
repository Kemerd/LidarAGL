/**
 * @file    upd_logs.h
 * @brief   LidarAGL updater: copy the recorder and the settings to the drive,
 *          then read them back and compare SHA-256 (DESIGN.md rule 1).
 */
#ifndef LIDARAGL_UPD_LOGS_H
#define LIDARAGL_UPD_LOGS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "upd_logic.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Longest path the updater builds on the drive, with the NUL. */
#define UPD_PATH_MAX 128u

/** One copied partition. */
typedef struct {
    const char *file;                 /**< file name in the log folder            */
    bool        found;                /**< the partition exists in the table      */
    bool        copied;               /**< written and closed without error       */
    bool        verified;             /**< read back with an equal SHA-256        */
    uint32_t    len;                  /**< bytes copied (the partition size)      */
    uint8_t     sha[UPD_SHA256_LEN];  /**< SHA-256 of the partition as read       */
} upd_log_file_t;

/** What the log copy did. */
typedef struct {
    uint32_t       session;               /**< newest recorder session (0 = none) */
    char           dir[UPD_PATH_MAX];     /**< the log folder's full path, or ""  */
    char           dir_name[UPD_LOG_DIR_MAX];
    upd_log_file_t flightlog;
    upd_log_file_t nvs;
    bool           sums_written;          /**< checksums.sha256 written, read back */
    bool           saved;                 /**< everything above verified          */
    char           error[96];             /**< first failure, in words, or ""     */
} upd_logs_result_t;

/**
 * @brief The recorder's newest session number, from the 'flightlog' sector
 *        headers (flightlog_codec.h flog_sector_hdr_t). 0 if none.
 */
uint32_t upd_logs_newest_session(void);

/**
 * @brief Create LIDARAGL/LOGS/<unit>_S<session>[_n]/ on the mounted drive,
 *        copy 'flightlog' and 'nvs' into it with checksums.sha256, and read
 *        everything back.
 * @param buf      work buffer.
 * @param buf_len  its size (at least 4096 bytes).
 * @param out      result (always filled).
 * @param feed_wdt reset the calling task's watchdog between chunks.
 */
void upd_logs_copy(uint8_t *buf, size_t buf_len, upd_logs_result_t *out, bool feed_wdt);

#ifdef __cplusplus
}
#endif

#endif /* LIDARAGL_UPD_LOGS_H */
