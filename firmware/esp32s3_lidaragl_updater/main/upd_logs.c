/**
 * @file    upd_logs.c
 * @brief   LidarAGL updater: the log copy. See upd_logs.h.
 *
 * @details Each partition is read from flash once. The bytes read are hashed
 *          and written to the drive in the same pass; the file is then closed
 *          (fsync first), opened again, read back in full and hashed again. The
 *          copy counts as saved only when every read-back hash equals the hash
 *          of what flash gave, and checksums.sha256 reads back as written.
 */
#include "upd_logs.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_partition.h"
#include "esp_task_wdt.h"
#include "upd_usb.h"
/* The recorder's on-flash format: the one definition, from the flight program. */
#include "../../esp32s3_lidaragl/main/flightlog_codec.h"

static const char *TAG = "upd";

/* The pure logic repeats the recorder magic; it must be the same number. */
_Static_assert(UPD_FLOG_MAGIC == FLOG_MAGIC, "UPD_FLOG_MAGIC differs from flightlog_codec.h");
_Static_assert(sizeof(flog_sector_hdr_t) == 16u, "flightlog sector header size");

/*  Partition labels. 'flightlog' is FLOG_PARTITION_LABEL of the flight
 *  program's config.h; both are the names in partitions.csv.               */
#define FLOG_LABEL "flightlog"
#define NVS_LABEL  "nvs"

uint32_t upd_logs_newest_session(void)
{
    const esp_partition_t *p =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, FLOG_LABEL);
    if (p == NULL) {
        return 0u;
    }
    /* Every 4 KiB sector that holds data starts with a header; the newest
     * boot_id is the session the folder is named after.                      */
    upd_session_scan_t scan;
    upd_session_scan_init(&scan);
    const uint32_t sectors = p->size / FLOG_SECTOR_SIZE;
    for (uint32_t i = 0; i < sectors; ++i) {
        flog_sector_hdr_t h;
        if (esp_partition_read(p, i * FLOG_SECTOR_SIZE, &h, sizeof h) != ESP_OK) {
            continue;
        }
        upd_session_scan_add(&scan, h.magic, h.boot_id);
    }
    return upd_session_scan_result(&scan);
}

/** @brief Record the first failure only, in words. */
static void set_error(upd_logs_result_t *out, const char *what, int code)
{
    if (out->error[0] != '\0') {
        return;
    }
    (void)snprintf(out->error, sizeof out->error, "%s (%d)", what, code);
}

/** @brief Reset the task watchdog if asked to. */
static void feed(bool feed_wdt)
{
    if (feed_wdt) {
        (void)esp_task_wdt_reset();
    }
}

/**
 * @brief mkdir that accepts an existing folder.
 * @return true if @p path is a folder afterwards.
 */
static bool ensure_dir(const char *path)
{
    struct stat st;
    if (stat(path, &st) == 0) {
        return S_ISDIR(st.st_mode);
    }
    return mkdir(path, 0777) == 0 || errno == EEXIST;
}

/**
 * @brief Create the log folder under LIDARAGL/LOGS/, never reusing a name.
 * @return true with out->dir and out->dir_name filled.
 */
static bool make_log_dir(upd_logs_result_t *out)
{
    char top[UPD_PATH_MAX];
    char logs[UPD_PATH_MAX];
    /* Both names are short constants; a cut name would still be refused
     * here rather than create a folder with the wrong name.                  */
    const int wt = snprintf(top, sizeof top, "%s/%s", UPD_MOUNT_POINT, UPD_DIR_NAME);
    const int wl = snprintf(logs, sizeof logs, "%s/%s/%s", UPD_MOUNT_POINT, UPD_DIR_NAME,
                            UPD_LOGS_DIR_NAME);
    if (wt <= 0 || (size_t)wt >= sizeof top || wl <= 0 || (size_t)wl >= sizeof logs) {
        set_error(out, "log path too long", 0);
        return false;
    }
    if (!ensure_dir(top) || !ensure_dir(logs)) {
        set_error(out, "cannot create " UPD_DIR_NAME "/" UPD_LOGS_DIR_NAME, errno);
        return false;
    }

    /* Which unit: the factory MAC's last three bytes. */
    uint8_t mac[6] = { 0 };
    const esp_err_t merr = esp_efuse_mac_get_default(mac);
    if (merr != ESP_OK) {
        ESP_LOGW(TAG, "factory MAC: %s", esp_err_to_name(merr));
    }

    /* Attempt 1, 2, ... until the name is free: nothing is written over. */
    for (unsigned attempt = 1; attempt <= 9999u; ++attempt) {
        char name[UPD_LOG_DIR_MAX];
        if (!upd_log_folder_name(mac, out->session, attempt, name, sizeof name)) {
            break;
        }
        char path[UPD_PATH_MAX];
        const int w = snprintf(path, sizeof path, "%s/%s", logs, name);
        if (w <= 0 || (size_t)w >= sizeof path) {
            break;
        }
        struct stat st;
        if (stat(path, &st) == 0) {
            continue;
        }
        if (mkdir(path, 0777) == 0) {
            (void)strlcpy(out->dir, path, sizeof out->dir);
            (void)strlcpy(out->dir_name, name, sizeof out->dir_name);
            return true;
        }
        if (errno != EEXIST) {
            set_error(out, "cannot create the log folder", errno);
            return false;
        }
    }
    set_error(out, "no free log folder name", 0);
    return false;
}

/**
 * @brief Copy one partition into @p path, hashing what flash gave.
 * @return true if every byte was written and the file closed cleanly.
 */
static bool copy_partition(const esp_partition_t *p, const char *path, uint8_t *buf,
                           size_t buf_len, upd_log_file_t *f, upd_logs_result_t *out,
                           bool feed_wdt)
{
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        set_error(out, "cannot create a log file", errno);
        return false;
    }
    /* Large writes go straight to FAT; no stdio copy in between. */
    (void)setvbuf(fp, NULL, _IONBF, 0);

    upd_sha256_t sha;
    upd_sha256_init(&sha);
    bool ok = true;
    for (uint32_t off = 0; off < p->size; ) {
        size_t n = p->size - off;
        if (n > buf_len) {
            n = buf_len;
        }
        /* Flash -> hash -> drive, in that order, chunk by chunk. */
        const esp_err_t err = esp_partition_read(p, off, buf, n);
        if (err != ESP_OK) {
            set_error(out, "flash read failed", (int)err);
            ok = false;
            break;
        }
        upd_sha256_update(&sha, buf, n);
        if (fwrite(buf, 1, n, fp) != n) {
            set_error(out, "drive write failed (full?)", errno);
            ok = false;
            break;
        }
        off += (uint32_t)n;
        feed(feed_wdt);
    }
    /* Flush to the medium before closing; both must succeed. */
    if (fflush(fp) != 0 || fsync(fileno(fp)) != 0) {
        if (ok) {
            set_error(out, "drive flush failed", errno);
        }
        ok = false;
    }
    if (fclose(fp) != 0) {
        if (ok) {
            set_error(out, "drive close failed", errno);
        }
        ok = false;
    }
    upd_sha256_final(&sha, f->sha);
    f->len = p->size;
    return ok;
}

/**
 * @brief Read a whole file back and hash it.
 * @return true if it is exactly @p expect_len bytes and the hash was taken.
 */
static bool hash_file(const char *path, uint32_t expect_len, uint8_t *buf, size_t buf_len,
                      uint8_t sha_out[UPD_SHA256_LEN], bool feed_wdt)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return false;
    }
    (void)setvbuf(fp, NULL, _IONBF, 0);
    upd_sha256_t sha;
    upd_sha256_init(&sha);
    uint64_t total = 0;
    for (;;) {
        const size_t n = fread(buf, 1, buf_len, fp);
        if (n > 0u) {
            upd_sha256_update(&sha, buf, n);
            total += n;
        }
        if (n < buf_len) {
            break;
        }
        feed(feed_wdt);
    }
    const bool read_ok = (ferror(fp) == 0);
    (void)fclose(fp);
    upd_sha256_final(&sha, sha_out);
    return read_ok && total == expect_len;
}

/**
 * @brief Copy one partition and verify it.
 */
static void do_one(const char *label, esp_partition_subtype_t subtype, upd_log_file_t *f,
                   uint8_t *buf, size_t buf_len, upd_logs_result_t *out, bool feed_wdt)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, subtype, label);
    if (p == NULL) {
        set_error(out, "partition missing from the table", 0);
        return;
    }
    f->found = true;

    char path[UPD_PATH_MAX];
    const int w = snprintf(path, sizeof path, "%s/%s", out->dir, f->file);
    if (w <= 0 || (size_t)w >= sizeof path) {
        set_error(out, "log path too long", w);
        return;
    }

    /* Write, then read back from the drive and compare. */
    f->copied = copy_partition(p, path, buf, buf_len, f, out, feed_wdt);
    if (!f->copied) {
        return;
    }
    uint8_t back[UPD_SHA256_LEN];
    if (!hash_file(path, f->len, buf, buf_len, back, feed_wdt)) {
        set_error(out, "log file read-back failed", errno);
        return;
    }
    f->verified = (memcmp(back, f->sha, UPD_SHA256_LEN) == 0);
    if (!f->verified) {
        set_error(out, "log file read back different", 0);
    }
}

/**
 * @brief Write checksums.sha256 (`sha256sum -c` format) and read it back.
 */
static bool write_sums(upd_logs_result_t *out)
{
    char flog_hex[2u * UPD_SHA256_LEN + 1u];
    char nvs_hex[2u * UPD_SHA256_LEN + 1u];
    upd_hex(out->flightlog.sha, UPD_SHA256_LEN, flog_hex);
    upd_hex(out->nvs.sha, UPD_SHA256_LEN, nvs_hex);

    /* Two lines, two spaces between hash and name, as sha256sum writes. */
    char text[2u * (2u * UPD_SHA256_LEN + 2u + 24u)];
    const int len = snprintf(text, sizeof text, "%s  %s\n%s  %s\n", flog_hex, out->flightlog.file,
                             nvs_hex, out->nvs.file);
    if (len <= 0 || (size_t)len >= sizeof text) {
        return false;
    }
    char path[UPD_PATH_MAX];
    const int w = snprintf(path, sizeof path, "%s/%s", out->dir, UPD_SUMS_FILE_NAME);
    if (w <= 0 || (size_t)w >= sizeof path) {
        return false;
    }

    /* Write and flush. */
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        return false;
    }
    bool ok = fwrite(text, 1, (size_t)len, fp) == (size_t)len;
    ok = (fflush(fp) == 0) && ok;
    ok = (fsync(fileno(fp)) == 0) && ok;
    ok = (fclose(fp) == 0) && ok;
    if (!ok) {
        return false;
    }

    /* Read back byte for byte. */
    char back[sizeof text];
    fp = fopen(path, "rb");
    if (fp == NULL) {
        return false;
    }
    const size_t n = fread(back, 1, sizeof back, fp);
    (void)fclose(fp);
    return n == (size_t)len && memcmp(back, text, (size_t)len) == 0;
}

void upd_logs_copy(uint8_t *buf, size_t buf_len, upd_logs_result_t *out, bool feed_wdt)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof *out);
    out->flightlog.file = UPD_FLOG_FILE_NAME;
    out->nvs.file       = UPD_NVS_FILE_NAME;
    if (buf == NULL || buf_len < 4096u) {
        set_error(out, "no work buffer", 0);
        return;
    }

    /* Session first: it names the folder. */
    out->session = upd_logs_newest_session();
    if (!make_log_dir(out)) {
        return;
    }
    ESP_LOGI(TAG, "logs -> %s", out->dir);

    /* The recorder, then the settings (learned ground reference included). */
    do_one(FLOG_LABEL, ESP_PARTITION_SUBTYPE_ANY, &out->flightlog, buf, buf_len, out, feed_wdt);
    do_one(NVS_LABEL, ESP_PARTITION_SUBTYPE_DATA_NVS, &out->nvs, buf, buf_len, out, feed_wdt);

    /* The checksums file only describes verified copies. */
    if (out->flightlog.verified && out->nvs.verified) {
        out->sums_written = write_sums(out);
        if (!out->sums_written) {
            set_error(out, UPD_SUMS_FILE_NAME " write or read-back failed", errno);
        }
    }
    out->saved = out->flightlog.verified && out->nvs.verified && out->sums_written;
    ESP_LOGI(TAG, "logs %s", out->saved ? "saved and verified" : "NOT saved");
}
