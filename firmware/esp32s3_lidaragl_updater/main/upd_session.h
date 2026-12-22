/**
 * @file    upd_session.h
 * @brief   LidarAGL updater: one drive session (logs, firmware, result.txt).
 */
#ifndef LIDARAGL_UPD_SESSION_H
#define LIDARAGL_UPD_SESSION_H

#include <stdbool.h>
#include "upd_logic.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What the session knows going in, for its decisions and for result.txt. */
typedef struct {
    upd_reset_kind_t reset;        /**< why the updater started                 */
    upd_mode_t       mode;         /**< this boot's job                         */
    upd_slot_state_t state_before; /**< ota_0's otadata state before the session */
    bool             image_ok_before; /**< ota_0 verified before the session    */
    bool             feed_wdt;     /**< the calling task is watched             */
} upd_session_in_t;

/** What the session leaves behind for the hand-over. */
typedef struct {
    bool installed;                /**< an image was written, verified, selected */
} upd_session_out_t;

/**
 * @brief Run one session on the drive mounted at UPD_MOUNT_POINT: copy and
 *        verify the logs, decide and maybe write the firmware, write
 *        result.txt. Leaves the drive mounted; the caller unmounts.
 */
void upd_session_run(const upd_session_in_t *in, upd_session_out_t *out);

#ifdef __cplusplus
}
#endif

#endif /* LIDARAGL_UPD_SESSION_H */
