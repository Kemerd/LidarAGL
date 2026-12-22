/**
 * @file    upd_logic.h
 * @brief   LidarAGL USB-drive updater: the pure logic (no ESP-IDF headers).
 *
 * @details Everything the updater DECIDES lives here, so the host test suite
 *          (firmware/esp32s3_lidaragl/host_tests/test_updater_logic.c) can prove
 *          it on a desktop compiler with no hardware:
 *
 *            - SHA-256 (FIPS 180-4), used for the log copies, the firmware file
 *              and the read-back of what was written to flash;
 *            - parsing the `LidarAGL.bin.sha256` text file the owner puts beside
 *              the firmware;
 *            - a streaming walk of an ESP-IDF application image that checks the
 *              header (magic, chip, chip revision, segment count, appended
 *              digest), that the first segment carries an esp_app_desc_t of
 *              project "LidarAGL", every segment length, the checksum byte and
 *              the appended SHA-256, and that the file ends exactly where the
 *              image does (truncated or padded files are refused);
 *            - the name of the folder the logs are copied into;
 *            - which of its jobs the updater does this boot (look for a drive
 *              and hand over, finish a first install, hand over at once, look
 *              for a while after a crash and hand over, or wait for a drive
 *              because no flight program verifies), and what the hand-over
 *              does (restart, select ota_0 again and restart, or wait);
 *            - the firmware decision after the logs were copied: flash it,
 *              refuse it (and why), or leave it because it is already installed.
 *
 *          The image layout is ESP-IDF 6.0.1's, from
 *          components/bootloader_support/include/esp_app_format.h
 *          (esp_image_header_t, 24 bytes; esp_image_segment_header_t, 8 bytes;
 *          ESP_IMAGE_HEADER_MAGIC 0xE9; ESP_IMAGE_MAX_SEGMENTS 16),
 *          components/esp_app_format/include/esp_app_desc.h (esp_app_desc_t,
 *          ESP_APP_DESC_MAGIC_WORD 0xABCD5432) and
 *          components/bootloader_support/src/esp_image_format.c
 *          (process_checksum: the checksum byte is the XOR of every segment data
 *          byte seeded with ESP_ROM_CHECKSUM_INITIAL 0xEF, stored as the last byte
 *          of the image padded to a 16-byte boundary; with hash_appended == 1 a
 *          32-byte SHA-256 of everything before it follows). The walk is a check
 *          made BEFORE anything is written; esp_ota_end() (esp_image_verify) on the
 *          written partition stays the final word.
 */
#ifndef LIDARAGL_UPD_LOGIC_H
#define LIDARAGL_UPD_LOGIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ===========================================================================
 *  Names on the drive (FAT32, long file names). One place, so the firmware,
 *  the README and the bench checklist cannot drift apart.
 * ===========================================================================*/
#define UPD_DIR_NAME        "LIDARAGL"            /* top folder on the drive      */
#define UPD_LOGS_DIR_NAME   "LOGS"                /* LIDARAGL/LOGS/<session>/     */
#define UPD_FW_FILE_NAME    "LidarAGL.bin"        /* the release file, unrenamed  */
#define UPD_SHA_FILE_NAME   "LidarAGL.bin.sha256" /* its SHA-256, 64 hex digits   */
#define UPD_FLOG_FILE_NAME  "flightlog.bin"       /* raw 'flightlog' partition    */
#define UPD_NVS_FILE_NAME   "nvs.bin"             /* raw 'nvs' partition          */
#define UPD_RESULT_FILE_NAME "result.txt"         /* what happened, in words      */
#define UPD_SUMS_FILE_NAME  "checksums.sha256"    /* `sha256sum -c` format        */

/*  The project name every flight image carries in its esp_app_desc_t (the
 *  `project(LidarAGL)` line of firmware/esp32s3_lidaragl/CMakeLists.txt). An
 *  image without it is not a LidarAGL flight program and is never written.  */
#define UPD_FLIGHT_PROJECT_NAME "LidarAGL"

/* ===========================================================================
 *  SHA-256 (FIPS 180-4)
 * ===========================================================================*/
#define UPD_SHA256_LEN 32u

typedef struct {
    uint32_t h[8];        /* chaining state                                  */
    uint64_t total;       /* bytes hashed so far                             */
    uint8_t  block[64];   /* partial block                                   */
    size_t   fill;        /* bytes in block                                  */
} upd_sha256_t;

void upd_sha256_init(upd_sha256_t *s);
void upd_sha256_update(upd_sha256_t *s, const void *data, size_t n);
/*  Finishes a COPY-SAFE context: the struct may be copied before calling this
 *  to get the digest of a prefix while the original keeps hashing.            */
void upd_sha256_final(upd_sha256_t *s, uint8_t out[UPD_SHA256_LEN]);

/*  Lower-case hex of @p n bytes into @p out (2n + 1 bytes, NUL-terminated). */
void upd_hex(const uint8_t *in, size_t n, char *out);

/* ===========================================================================
 *  The .sha256 text file
 * ===========================================================================*/
typedef enum {
    UPD_SHAFILE_OK = 0,
    UPD_SHAFILE_EMPTY,      /* nothing but white space                         */
    UPD_SHAFILE_NOT_ASCII,  /* a UTF-16 file (PowerShell's default) or a NUL   */
    UPD_SHAFILE_BAD_HEX,    /* the first word is not exactly 64 hex digits     */
} upd_shafile_t;

/**
 * @brief Read the SHA-256 the owner wrote beside the firmware.
 *
 * Accepted: optional UTF-8 byte-order mark, optional leading white space, then
 * exactly 64 hex digits (either case), then the end of the file or white space
 * (so `sha256sum` output "<hash>  LidarAGL.bin" and a bare hash both work).
 * Anything after the hash is ignored; a wrong hash is caught by the compare.
 */
upd_shafile_t upd_parse_sha256_file(const uint8_t *text, size_t n,
                                    uint8_t out[UPD_SHA256_LEN]);

/* ===========================================================================
 *  ESP application image walk
 * ===========================================================================*/
#define UPD_IMG_HEADER_LEN     24u      /* sizeof(esp_image_header_t)          */
#define UPD_IMG_SEG_HDR_LEN    8u       /* sizeof(esp_image_segment_header_t)  */
#define UPD_IMG_MAGIC          0xE9u    /* ESP_IMAGE_HEADER_MAGIC              */
#define UPD_IMG_MAX_SEGMENTS   16u      /* ESP_IMAGE_MAX_SEGMENTS              */
#define UPD_IMG_CHECKSUM_SEED  0xEFu    /* ESP_ROM_CHECKSUM_INITIAL            */
#define UPD_APP_DESC_MAGIC     0xABCD5432u  /* ESP_APP_DESC_MAGIC_WORD         */
#define UPD_CHIP_ID_ESP32S3    0x0009u  /* ESP_CHIP_ID_ESP32S3                 */
/*  esp_app_desc_t fields the walk reads, as offsets into the first segment:
 *  magic_word 0, secure_version 4, reserv1 8, version 16 (32 bytes),
 *  project_name 48 (32 bytes), time 80 (16), date 96 (16), idf_ver 112 (32). */
#define UPD_APP_DESC_CAPTURE   144u

typedef enum {
    UPD_IMG_OK = 0,
    UPD_IMG_BAD_MAGIC,       /* first byte is not 0xE9: not an ESP image        */
    UPD_IMG_WRONG_CHIP,      /* built for another chip than the ESP32-S3        */
    UPD_IMG_CHIP_REV,        /* built for a chip revision this unit is not      */
    UPD_IMG_BAD_SEGMENTS,    /* segment count 0 or above 16                     */
    UPD_IMG_NO_DIGEST,       /* hash_appended != 1: no SHA-256 to check         */
    UPD_IMG_SEG_UNALIGNED,   /* a segment length is not a multiple of 4         */
    UPD_IMG_NO_APP_DESC,     /* first segment does not start with an app desc   */
    UPD_IMG_WRONG_PROJECT,   /* app desc names another project than LidarAGL    */
    UPD_IMG_TOO_BIG,         /* larger than the flight-program slot             */
    UPD_IMG_BAD_CHECKSUM,    /* checksum byte does not match the segments       */
    UPD_IMG_BAD_DIGEST,      /* appended SHA-256 does not match the image       */
    UPD_IMG_TRUNCATED,       /* file ends before the image does                 */
    UPD_IMG_TRAILING,        /* file goes on after the image ends               */
} upd_img_result_t;

/** What the image must be to be accepted on this unit. */
typedef struct {
    uint16_t    chip_id;        /* UPD_CHIP_ID_ESP32S3                         */
    uint16_t    chip_rev_full;  /* this chip, major * 100 + minor              */
    const char *project_name;   /* UPD_FLIGHT_PROJECT_NAME                     */
    uint32_t    max_len;        /* size of the ota_0 slot                      */
} upd_image_expect_t;

typedef enum {
    UPD_WALK_HEADER = 0, UPD_WALK_SEG_HDR, UPD_WALK_SEG_DATA, UPD_WALK_PAD,
    UPD_WALK_DIGEST, UPD_WALK_DONE,
} upd_walk_state_t;

/** Streaming walk state. Feed the file in order, any chunk size. */
typedef struct {
    upd_image_expect_t exp;
    upd_walk_state_t   state;
    upd_img_result_t   err;        /* first error, sticky                       */
    uint64_t           pos;        /* bytes fed                                 */
    uint8_t            hdr[UPD_IMG_HEADER_LEN];
    uint8_t            seg_hdr[UPD_IMG_SEG_HDR_LEN];
    size_t             fill;       /* bytes collected into hdr / seg_hdr        */
    unsigned           seg_count;  /* from the header                           */
    unsigned           seg_index;  /* segment being read                        */
    uint32_t           seg_left;   /* data bytes left in this segment           */
    uint8_t            checksum;   /* running XOR, seeded 0xEF                  */
    uint64_t           pad_end;    /* offset just past the checksum byte        */
    uint8_t            stored_checksum;
    uint8_t            app_desc[UPD_APP_DESC_CAPTURE];
    size_t             app_desc_fill;
    bool               app_desc_checked; /* project name already judged       */
    uint8_t            digest_stored[UPD_SHA256_LEN];
    size_t             digest_fill;
    uint8_t            digest_calc[UPD_SHA256_LEN]; /* SHA-256 of [0, pad_end) */
    upd_sha256_t       sha;        /* SHA-256 of every byte fed                 */
} upd_image_walk_t;

void upd_image_walk_init(upd_image_walk_t *w, const upd_image_expect_t *exp);
/*  Returns UPD_IMG_OK or the first error found so far (sticky).               */
upd_img_result_t upd_image_walk_feed(upd_image_walk_t *w, const uint8_t *data, size_t n);
/**
 * @brief End of file: the final verdict and the SHA-256 of the whole file.
 * @param file_sha  Out: SHA-256 of every byte fed (compare with the .sha256).
 */
upd_img_result_t upd_image_walk_finish(upd_image_walk_t *w, uint8_t file_sha[UPD_SHA256_LEN]);
/*  The image's length once the walk is DONE (0 before).                       */
uint32_t upd_image_walk_length(const upd_image_walk_t *w);
/*  Copy the app desc 'version' / 'project_name' (NUL-terminated, truncated to
 *  @p n) once the first segment has been read; "" before.                      */
void upd_image_walk_version(const upd_image_walk_t *w, char *out, size_t n);

const char *upd_img_result_text(upd_img_result_t r);

/* ===========================================================================
 *  The log folder on the drive
 * ===========================================================================*/
#define UPD_LOG_DIR_MAX 32u  /* longest name upd_log_folder_name() writes + NUL */

/**
 * @brief Name of the folder this boot's logs go into, under LIDARAGL/LOGS/.
 *
 * "<MAC>_S<session>" for the first try, "<MAC>_S<session>_<attempt>" when that
 * folder already exists on the drive (attempt 2, 3, ...). MAC is the last three
 * bytes of the chip's factory MAC in upper-case hex (which unit), session is the
 * newest flight-recorder session number found in the 'flightlog' partition
 * (flightlog.c counts one per flight-program boot), 5 digits, zero padded.
 * The caller tries attempt 1, 2, ... until the name does not exist, so nothing
 * already on the drive is ever written over.
 *
 * @return false if @p n is too small or @p attempt is 0 or above 9999.
 */
bool upd_log_folder_name(const uint8_t mac[6], uint32_t session, unsigned attempt,
                         char *out, size_t n);

/* ===========================================================================
 *  What the updater does this boot
 * ===========================================================================*/
/** State of the flight-program slot (ota_0) in otadata. */
typedef enum {
    UPD_SLOT_NO_ENTRY = 0,  /* otadata holds no record for ota_0 (cable flash) */
    UPD_SLOT_NEW,           /* written, not yet booted                         */
    UPD_SLOT_PENDING,       /* booted, has not confirmed itself                */
    UPD_SLOT_VALID,         /* confirmed itself after its startup self-check   */
    UPD_SLOT_INVALID,       /* rejected                                        */
    UPD_SLOT_ABORTED,       /* failed to confirm: the bootloader rolled back   */
    UPD_SLOT_UNDEFINED,     /* a record without a rollback state               */
} upd_slot_state_t;

/*  Waits the contract allows (DESIGN.md, "What the updater does").
 *  A USB device must signal attach within 1 s of VBUS (USB 2.0 7.1.7.3); the
 *  extra 100 ms covers the host stack's own start and the root port's
 *  power-on settle, so the look ends about 1.1 s after reset.                */
#define UPD_ATTACH_WINDOW_MS   1100u
/*  After a panic or a watchdog the updater looks for a drive this long, so the
 *  owner can fetch the logs of a crashing program, then hands over anyway.   */
#define UPD_CRASH_LOOK_MS      10000u

/** What reset started the updater, as its own esp_reset_reason() reports it. */
typedef enum {
    UPD_RESET_POWER_ON = 0, /* ROM 0x01: chip power-on or the EN pin (the same
                               code also covers chip brownout and the super
                               watchdog on the ESP32-S3)                       */
    UPD_RESET_SOFTWARE,     /* esp_restart(): ESP_RST_SW                       */
    UPD_RESET_BROWNOUT,     /* ESP_RST_BROWNOUT                                */
    UPD_RESET_PANIC,        /* ESP_RST_PANIC                                   */
    UPD_RESET_WATCHDOG,     /* ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT  */
    UPD_RESET_OTHER,        /* anything else (USB, deep sleep, glitch, unknown) */
    UPD_RESET_UPDATER_FAULT,/* a panic or a watchdog while the UPDATER itself
                               had the USB host running (boot record flag
                               BOOT_HANDOFF_F_USB_ACTIVE): looking again could
                               crash again, so it hands over at once          */
} upd_reset_kind_t;

typedef enum {
    /*  Power-on: look for a drive for UPD_ATTACH_WINDOW_MS (a drive that
     *  attaches gets its session), then hand over (upd_handoff_action).       */
    UPD_MODE_SESSION_THEN_HANDOFF = 0,
    /*  Not a power-on, otadata holds no entry and ota_0 verifies: the first
     *  boot after a cable flash. Select ota_0 and restart at once.            */
    UPD_MODE_FIRST_INSTALL,
    /*  Not a power-on, ota_0 verifies, otadata has an entry, the reset was not
     *  a flight-program panic or watchdog (software restart, brownout, the
     *  updater's own fault, anything else): hand over at once.               */
    UPD_MODE_HANDOFF_NOW,
    /*  Not a power-on, ota_0 verifies, otadata has an entry, the reset was a
     *  panic or a watchdog: look for a drive for UPD_CRASH_LOOK_MS, then hand
     *  over. Never stays.                                                     */
    UPD_MODE_LOOK_THEN_HANDOFF,
    /*  Not a power-on and ota_0 does not verify: wait for a drive for as long
     *  as it takes (the only case where the updater may stay).               */
    UPD_MODE_NO_FLIGHT_PROGRAM,
} upd_mode_t;

/**
 * @brief Which of its jobs the updater does this boot (DESIGN.md, "Who boots"
 *        and "What the updater does").
 *
 * On a power-on the image check is not needed to choose (the look happens
 * anyway, and the hand-over decides afterwards), so @p ota_image_ok is not
 * consulted for UPD_RESET_POWER_ON.
 *
 * @param reset        the reset that started the updater.
 * @param ota_state    the slot's otadata state.
 * @param ota_image_ok ota_0 holds an image that passes esp_image_verify.
 */
upd_mode_t upd_boot_mode(upd_reset_kind_t reset, upd_slot_state_t ota_state, bool ota_image_ok);

/* ===========================================================================
 *  The recorder's newest session (flightlog sector headers)
 * ===========================================================================*/
/*  FLOG_MAGIC of firmware/esp32s3_lidaragl/main/flightlog_codec.h ("FLG1" as a
 *  little-endian u32), repeated here so this file stays free of the flight
 *  program's headers; the updater checks the two are equal at compile time.  */
#define UPD_FLOG_MAGIC 0x31474C46u

/** Running fold over the sector headers of the 'flightlog' partition. */
typedef struct {
    bool     have;    /* at least one header carried the magic              */
    uint32_t newest;  /* highest boot_id seen (wrap-safe compare)           */
} upd_session_scan_t;

void upd_session_scan_init(upd_session_scan_t *s);
/**
 * @brief Fold one sector header in. Headers without UPD_FLOG_MAGIC (erased or
 *        stale sectors) are ignored; boot_id compares wrap-safe, as flightlog.c
 *        does ((int32_t)(a - b) > 0).
 */
void upd_session_scan_add(upd_session_scan_t *s, uint32_t magic, uint32_t boot_id);
/** @brief The newest session number, or 0 when no sector holds recorder data. */
uint32_t upd_session_scan_result(const upd_session_scan_t *s);

/** What the hand-over does, once any look for a drive has ended. */
typedef enum {
    UPD_HANDOFF_RESTART = 0,         /* ota_0 VALID and verifies: just restart */
    UPD_HANDOFF_SELECT_AND_RESTART,  /* verifies, any other state (NEW,
                                        PENDING, ABORTED, INVALID, UNDEFINED or
                                        no entry): esp_ota_set_boot_partition,
                                        then restart                          */
    UPD_HANDOFF_WAIT_FOR_DRIVE,      /* ota_0 does not verify: stay and wait   */
} upd_handoff_t;

/**
 * @brief The hand-over decision. PENDING on a power-on (power cut before the
 *        flight program confirmed itself) selects it again: it never strands.
 * @param ota_state    the slot's otadata state, read after any install.
 * @param ota_image_ok ota_0 passes esp_image_verify, checked after any install.
 */
upd_handoff_t upd_handoff_action(upd_slot_state_t ota_state, bool ota_image_ok);

/* ===========================================================================
 *  The firmware decision, made only after the log copy
 * ===========================================================================*/
typedef enum {
    UPD_ACT_NOTHING = 0,         /* no firmware file on the drive              */
    UPD_ACT_FLASH,               /* every check passed: write it               */
    UPD_ACT_ALREADY_INSTALLED,   /* ota_0 holds exactly this confirmed image   */
    UPD_ACT_REFUSE,              /* never written; see the reason              */
} upd_action_t;

typedef enum {
    UPD_WHY_NONE = 0,
    UPD_WHY_NO_FIRMWARE_FILE,    /* LIDARAGL/LidarAGL.bin is not on the drive  */
    UPD_WHY_LOGS_NOT_SAVED,      /* the log copy failed or did not verify      */
    UPD_WHY_NO_SHA_FILE,         /* LidarAGL.bin.sha256 is missing             */
    UPD_WHY_SHA_FILE_BAD,        /* it does not hold a SHA-256                 */
    UPD_WHY_IMAGE_BAD,           /* the image walk failed (see image result)   */
    UPD_WHY_HASH_MISMATCH,       /* the file's SHA-256 is not the one given    */
    UPD_WHY_SAME_IMAGE,          /* already installed and confirmed            */
    UPD_WHY_ALREADY_TRIED,       /* this image was written once since power-on */
} upd_why_t;

typedef struct {
    bool             logs_saved;       /* copied AND read back with equal SHA-256 */
    bool             fw_present;       /* LIDARAGL/LidarAGL.bin exists            */
    bool             sha_present;      /* LIDARAGL/LidarAGL.bin.sha256 exists     */
    upd_shafile_t    sha_parse;        /* parse result of that file               */
    upd_img_result_t image;            /* image walk verdict                      */
    bool             hash_match;       /* file SHA-256 == the .sha256 value       */
    bool             same_as_installed;/* ota_0 holds these exact bytes           */
    upd_slot_state_t ota_state;        /* otadata state of ota_0                  */
    bool             tried_since_power_on; /* written once already, this power-up */
} upd_fw_inputs_t;

typedef struct {
    upd_action_t action;
    upd_why_t    why;
} upd_fw_decision_t;

/**
 * @brief Decide what happens to the firmware file. The gates run in order and a
 *        later field is never consulted once an earlier gate has decided, so the
 *        caller may leave the fields of steps it did not reach unset (zero).
 *
 *   1. no firmware file                       -> NOTHING
 *   2. logs not saved and verified            -> REFUSE (logs first, always)
 *   3. no .sha256 / unreadable .sha256        -> REFUSE
 *   4. image walk failed                      -> REFUSE
 *   5. file SHA-256 differs from the .sha256  -> REFUSE
 *   6. same bytes already in ota_0, VALID     -> ALREADY_INSTALLED
 *   7. written once already since power-on    -> REFUSE (no write loop; a
 *                                                 power cycle allows one retry)
 *   8. otherwise                              -> FLASH
 */
upd_fw_decision_t upd_decide_firmware(const upd_fw_inputs_t *in);

const char *upd_why_text(upd_why_t why);
const char *upd_action_text(upd_action_t a);
const char *upd_slot_state_text(upd_slot_state_t s);
const char *upd_mode_text(upd_mode_t m);
const char *upd_reset_kind_text(upd_reset_kind_t r);
const char *upd_handoff_text(upd_handoff_t h);

#ifdef __cplusplus
}
#endif

#endif /* LIDARAGL_UPD_LOGIC_H */
