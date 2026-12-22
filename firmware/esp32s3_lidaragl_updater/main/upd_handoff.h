/**
 * @file    upd_handoff.h
 * @brief   LidarAGL updater: the flight-program slot, the boot record and the
 *          hand-over restart.
 */
#ifndef LIDARAGL_UPD_HANDOFF_H
#define LIDARAGL_UPD_HANDOFF_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_partition.h"
#include "upd_logic.h"
#include "boot_handoff.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief The ota_0 partition (NULL if the table has none). */
const esp_partition_t *upd_ota0(void);

/**
 * @brief State of ota_0 in otadata, read the way the bootloader reads it: the
 *        CRC-valid entry with the highest sequence number, whatever its state.
 */
upd_slot_state_t upd_slot_state(void);

/**
 * @brief Does ota_0 hold an image that passes esp_image_verify()?
 * @param image_len  Out (may be NULL): the image length when it verifies, else 0.
 */
bool upd_slot_verify(uint32_t *image_len);

/**
 * @brief Classify the reset that started the updater (esp_reset_reason(),
 *        which also reads the previous program's panic and watchdog hints),
 *        using the boot record to tell the updater's own crashes apart.
 * @param rec  boot record of this boot (may be invalid or NULL).
 */
upd_reset_kind_t upd_reset_kind(const boot_handoff_t *rec);

/**
 * @brief Change the updater's flags in the boot record (RTC memory).
 * @param set    BOOT_HANDOFF_F_* bits to set.
 * @param clear  BOOT_HANDOFF_F_* bits to clear.
 * @return true if the record was written and reads back.
 */
bool upd_record_flags(uint8_t set, uint8_t clear);

/** @brief True if the boot record says an image was written since power-on. */
bool upd_record_installed(void);

/**
 * @brief Hand over to the flight program: select ota_0 again if @p action
 *        says so, stop USB and give the PHY back, mark the boot record, and
 *        restart. Returns only if it could not (WAIT, or selection failed).
 * @param action     from upd_handoff_action().
 * @param installed  this run wrote an image.
 * @return false (it returns only on failure or WAIT).
 */
bool upd_handover(upd_handoff_t action, bool installed);

#ifdef __cplusplus
}
#endif

#endif /* LIDARAGL_UPD_HANDOFF_H */
