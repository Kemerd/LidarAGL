/**
 * @file    test_updater_logic.c
 * @brief   Host unit tests for the USB-drive updater's pure logic
 *          (firmware/esp32s3_lidaragl_updater/main/upd_logic.c).
 *
 * @details The updater decides, with no one watching, whether a file found on a
 *          USB drive is written over the flight program. Every decision it makes
 *          lives in upd_logic.c so it can be proved here, on a desktop compiler:
 *
 *            - SHA-256, against the FIPS 180-2 Appendix B vectors and against
 *              Python hashlib digests at every block-boundary length;
 *            - the LidarAGL.bin.sha256 text file, in every shape a Windows or
 *              Linux tool writes one (BOM, UTF-16, CRLF, sha256sum lines) and the
 *              shapes that must be refused (63 or 65 digits, non-hex);
 *            - the image walk, on synthetic images built here byte by byte and on
 *              the REAL released v1.69 LidarAGL.bin, fed whole, a byte at a time
 *              and in odd chunks; every error code; truncation at every byte of a
 *              small image and at every section of the real one; trailing bytes;
 *              flipped-bit copies of the real image;
 *            - the log folder name, and the newest recorder session that goes
 *              into it (upd_session_scan_*, wrap-safe like flightlog.c);
 *            - every row of DESIGN.md's boot-mode rules (upd_boot_mode and
 *              upd_handoff_action), rule 3 for every reset and state, and the
 *              updater's own crash (UPD_RESET_UPDATER_FAULT: no second look);
 *            - every gate of upd_decide_firmware, in order, plus an exhaustive
 *              sweep of its inputs against the rules of DESIGN.md.
 *
 *          The expectations come from the contract (DESIGN.md, the comments of
 *          upd_logic.h, ESP-IDF 6.0.1's esp_app_format.h / esp_image_format.c),
 *          not from reading upd_logic.c: a disagreement is reported as a FAIL.
 *
 *          The real image path is given by the build (LIDARAGL_V169_BIN); the
 *          default is right for the Makefile, which runs from this folder.
 */

#include "test_util.h"
#include "upd_logic.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

TEST_GLOBALS

/* The released v1.69 flight image, in git (docs/data/builds/2026-12-17_v1.69/).
 * CMake passes an absolute path; the Makefile runs from host_tests/.          */
#ifndef LIDARAGL_V169_BIN
#define LIDARAGL_V169_BIN "../../../docs/data/builds/2026-12-17_v1.69/LidarAGL.bin"
#endif

/* Facts about that file, from its evidence page (README.md "Files" table) and
 * from its own header (read with Python's struct module when this was written). */
#define V169_BYTES   1103744u
#define V169_SHA256  "da60535b4ba1d4a6936ddea3474e81c3a3397a0bbb36903fab63fe82d37c726f"
#define V169_APPVER  "90369b3-dirty"   /* esp_app_desc_t.version (git describe) */

/* Partition sizes from firmware/esp32s3_lidaragl/partitions.csv (v1.70).    */
#define SLOT_OTA0     0x180000u        /* ota_0: the flight program             */
#define SLOT_FACTORY  0x90000u         /* factory: the updater                  */

/* A chip revision this unit could be: ESP32-S3 v0.2 (major * 100 + minor).  */
#define UNIT_REV_FULL 2u

/* size_t for printf: MinGW.org's C runtime has no %lu, so print as unsigned long. */
#define ZU(x) ((unsigned long)(x))

/* Scratch for formatted assertion messages. */
static char g_msg[512];

/* ===========================================================================
 *  Small helpers
 * ===========================================================================*/

/**
 * @brief Parse 64 hex digits into 32 bytes (test vectors are written as text).
 * @return true when @p hex held exactly 64 hex digits.
 */
static bool hex32(const char *hex, uint8_t out[32])
{
    if (hex == NULL || strlen(hex) != 64u) {
        return false;
    }
    for (unsigned i = 0; i < 32u; ++i) {
        unsigned v = 0;
        if (sscanf(hex + 2 * i, "%2x", &v) != 1) {
            return false;
        }
        out[i] = (uint8_t)v;
    }
    return true;
}

/** @brief SHA-256 of a buffer in one call, as lower-case hex (65 bytes). */
static void sha_hex(const void *p, size_t n, char out[65])
{
    upd_sha256_t s;
    uint8_t d[32];
    upd_sha256_init(&s);
    upd_sha256_update(&s, p, n);
    upd_sha256_final(&s, d);
    upd_hex(d, 32, out);
}

/** @brief The expectation every flight image on this unit is held to. */
static upd_image_expect_t flight_expect(void)
{
    upd_image_expect_t e;
    e.chip_id       = UPD_CHIP_ID_ESP32S3;
    e.chip_rev_full = UNIT_REV_FULL;
    e.project_name  = UPD_FLIGHT_PROJECT_NAME;
    e.max_len       = SLOT_OTA0;
    return e;
}

/* Deterministic pseudo-random numbers for chunk sizes (LCG, Numerical Recipes). */
static uint32_t g_lcg = 12345u;
static uint32_t lcg(void)
{
    g_lcg = g_lcg * 1664525u + 1013904223u;
    return g_lcg >> 8;
}

/* Chunk modes for walk(): a positive number is a fixed chunk size. */
#define CHUNK_WHOLE   0u
#define CHUNK_RANDOM  ((size_t)-1)

/** Everything one walk reports. */
typedef struct {
    upd_img_result_t feed_last;   /* what the last feed call returned          */
    upd_img_result_t result;      /* upd_image_walk_finish                     */
    uint8_t          file_sha[32];
    uint32_t         length;      /* upd_image_walk_length after finish        */
    char             version[40]; /* upd_image_walk_version                    */
    bool             sticky_ok;   /* every feed after the first error kept it  */
} walk_out_t;

/**
 * @brief Walk @p n bytes of @p buf through a fresh walker, in the given chunking.
 *
 * Also checks the walker's own promise that the first error is sticky: once a
 * feed call reports an error, every later feed call reports the same one.
 */
static walk_out_t walk(const uint8_t *buf, size_t n, size_t chunk, const upd_image_expect_t *e)
{
    walk_out_t o;
    memset(&o, 0, sizeof o);
    o.sticky_ok = true;
    upd_image_walk_t w;
    upd_image_walk_init(&w, e);
    upd_img_result_t first = UPD_IMG_OK;
    size_t at = 0;
    o.feed_last = UPD_IMG_OK;
    /* Feed the buffer in the requested chunk sizes, in order. */
    while (at < n) {
        size_t take;
        if (chunk == CHUNK_WHOLE) {
            take = n;
        } else if (chunk == CHUNK_RANDOM) {
            take = 1u + (lcg() % 977u);
        } else {
            take = chunk;
        }
        if (take > n - at) {
            take = n - at;
        }
        upd_img_result_t r = upd_image_walk_feed(&w, buf + at, take);
        /* Remember the first error; a later call must not change it. */
        if (first == UPD_IMG_OK) {
            first = r;
        } else if (r != first) {
            o.sticky_ok = false;
        }
        o.feed_last = r;
        at += take;
    }
    o.result = upd_image_walk_finish(&w, o.file_sha);
    o.length = upd_image_walk_length(&w);
    upd_image_walk_version(&w, o.version, sizeof o.version);
    /* finish never replaces an error found while feeding. */
    if (first != UPD_IMG_OK && o.result != first) {
        o.sticky_ok = false;
    }
    return o;
}

/** @brief Read a whole file into a malloc'd buffer; NULL when it cannot. */
static uint8_t *read_file(const char *path, size_t *n_out)
{
    *n_out = 0;
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long len = ftell(f);
    if (len <= 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)len);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)len, f);
    fclose(f);
    if (got != (size_t)len) {
        free(buf);
        return NULL;
    }
    *n_out = got;
    return buf;
}

/* ===========================================================================
 *  1. SHA-256
 * ===========================================================================*/

/** One message and its digest. */
typedef struct {
    const char *name;
    const char *msg;      /* NULL: the message is built by the caller          */
    const char *digest;
} sha_vec_t;

static void test_sha256_fips(void)
{
    printf("\n-- SHA-256: FIPS 180-2 Appendix B vectors --\n");
    /* FIPS 180-2 Appendix B.1 and B.2, plus the empty message (NIST CAVS
     * SHA256ShortMsg Len = 0) and the two-block 896-bit message of FIPS 180-4's
     * example set.                                                            */
    static const sha_vec_t vec[] = {
        { "empty message", "",
          "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" },
        { "B.1 'abc'", "abc",
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" },
        { "B.2 448-bit message", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" },
        { "896-bit message",
          "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmno"
          "ijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu",
          "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1" },
    };
    char got[65];
    for (size_t i = 0; i < sizeof vec / sizeof vec[0]; ++i) {
        sha_hex(vec[i].msg, strlen(vec[i].msg), got);
        snprintf(g_msg, sizeof g_msg, "SHA-256 %s", vec[i].name);
        ASSERT_TRUE(strcmp(got, vec[i].digest) == 0, g_msg);
    }

    /* B.3: one million 'a', fed in 1000-byte pieces (also proves the running
     * byte count across many updates).                                        */
    {
        char a[1000];
        memset(a, 'a', sizeof a);
        upd_sha256_t s;
        uint8_t d[32];
        upd_sha256_init(&s);
        for (int k = 0; k < 1000; ++k) {
            upd_sha256_update(&s, a, sizeof a);
        }
        upd_sha256_final(&s, d);
        upd_hex(d, 32, got);
        ASSERT_TRUE(strcmp(got, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0,
                    "SHA-256 B.3 one million 'a'");
    }
}

static void test_sha256_boundaries(void)
{
    printf("\n-- SHA-256: block-boundary lengths and streaming --\n");
    /* Message byte k = (7k + 3) mod 256. Digests from Python 3 hashlib.sha256.
     * 55/56/57 straddle the length field, 63/64/65 a block, 111..129 the
     * second block.                                                           */
    static const struct { size_t len; const char *digest; } v[] = {
        { 55,   "e7313d333c272e639f790978283f9eb392e843d0f29b7016828bb1daa4aac70b" },
        { 56,   "4324d65f3c103567f5589c710bc08f8523f929a9272e3af36fc968e52abc6c27" },
        { 57,   "35df609437dcfea3279283ab79fd554e2bf78f8f7ae2de532d8ee300b09e8f73" },
        { 63,   "81c80242132f230c3bd41b3e63bbcff16107339549214a99614ff26664625055" },
        { 64,   "39e3d7b6b5d075d37d053ad89b24b41bef4f3c29760c84447cab3f3be1882241" },
        { 65,   "aacca6ff74fdbb296d165a45cecfa04e5127bc008770fbbdd48006f2d2fae95e" },
        { 111,  "67d9492e628fd376e0b2efec8ca2b99b123e202cf620deb270728df979b2f73e" },
        { 112,  "96b928cff8528dbb99602c709a65b846cb6467acb8b722f0d758e4dc27bfc508" },
        { 119,  "9ce7368e4daf32341631b492e80359dc9f594b48453cd0dd5bf0b19279cc177e" },
        { 120,  "7836b787757e95e58b3ca5aec90b1b004e8deba1e50e9675af9cabf1a13a04b5" },
        { 127,  "a8d23e75d936f303d248888d9b165ee543f4cbafcad3c9dd2a79bd84faa11d07" },
        { 128,  "d2742f1f4ac6bb7ca2b239ee18402ba8b3f9f8e652d2a72973c2b9ba11c08cf6" },
        { 129,  "307f8fc2c1622b92762e818d39a185d4d667ad49a4b07ceae1f4afa008a93ec4" },
        { 1000, "1e9bc38cbf860b9ec31918b065f9b52476c549a782e0e7990bed8ce3868d2371" },
    };
    uint8_t msg[1000];
    for (size_t k = 0; k < sizeof msg; ++k) {
        msg[k] = (uint8_t)(7u * k + 3u);
    }
    char got[65];
    for (size_t i = 0; i < sizeof v / sizeof v[0]; ++i) {
        /* Whole. */
        sha_hex(msg, v[i].len, got);
        bool whole = strcmp(got, v[i].digest) == 0;
        /* A byte at a time. */
        upd_sha256_t s;
        uint8_t d[32];
        upd_sha256_init(&s);
        for (size_t k = 0; k < v[i].len; ++k) {
            upd_sha256_update(&s, msg + k, 1);
        }
        upd_sha256_final(&s, d);
        upd_hex(d, 32, got);
        bool bytewise = strcmp(got, v[i].digest) == 0;
        /* Odd chunks of 13 with a zero-length update thrown in. */
        upd_sha256_init(&s);
        for (size_t k = 0; k < v[i].len; k += 13) {
            size_t t = (v[i].len - k < 13) ? v[i].len - k : 13;
            upd_sha256_update(&s, msg + k, t);
            upd_sha256_update(&s, msg, 0);
        }
        upd_sha256_final(&s, d);
        upd_hex(d, 32, got);
        bool chunked = strcmp(got, v[i].digest) == 0;
        snprintf(g_msg, sizeof g_msg, "SHA-256 of %lu bytes: whole, byte by byte and in 13s", ZU(v[i].len));
        ASSERT_TRUE(whole && bytewise && chunked, g_msg);
    }

    /* The header promises final() works on a copy: hash a prefix from a copy
     * while the original goes on to the full message.                         */
    {
        upd_sha256_t s, copy;
        uint8_t d_prefix[32], d_full[32];
        upd_sha256_init(&s);
        upd_sha256_update(&s, msg, 64);
        copy = s;
        upd_sha256_final(&copy, d_prefix);
        upd_sha256_update(&s, msg + 64, 1000 - 64);
        upd_sha256_final(&s, d_full);
        upd_hex(d_prefix, 32, got);
        ASSERT_TRUE(strcmp(got, v[4].digest) == 0, "final() on a copy gives the prefix digest");
        upd_hex(d_full, 32, got);
        ASSERT_TRUE(strcmp(got, v[13].digest) == 0, "the original keeps hashing to the full digest");
    }

    /* upd_hex: lower case, NUL-terminated, exact length. */
    {
        const uint8_t b[3] = { 0x00, 0xAB, 0xF9 };
        char h[7];
        memset(h, 'x', sizeof h);
        upd_hex(b, 3, h);
        ASSERT_TRUE(strcmp(h, "00abf9") == 0, "upd_hex writes lower-case hex and a NUL");
    }
}

/* ===========================================================================
 *  2. The LidarAGL.bin.sha256 file
 * ===========================================================================*/
#define HASH_LO "da60535b4ba1d4a6936ddea3474e81c3a3397a0bbb36903fab63fe82d37c726f"
#define HASH_UP "DA60535B4BA1D4A6936DDEA3474E81C3A3397A0BBB36903FAB63FE82D37C726F"

/** @brief Parse @p n bytes of @p text; check the result and, on OK, the bytes. */
static void sha_case(const char *name, const uint8_t *text, size_t n, upd_shafile_t want)
{
    uint8_t out[32], ref[32];
    memset(out, 0, sizeof out);
    upd_shafile_t r = upd_parse_sha256_file(text, n, out);
    bool ok = (r == want);
    /* An accepted file must have yielded exactly the release hash. */
    if (ok && want == UPD_SHAFILE_OK) {
        ok = hex32(HASH_LO, ref) && memcmp(out, ref, 32) == 0;
    }
    snprintf(g_msg, sizeof g_msg, ".sha256 %s -> %d (want %d)", name, (int)r, (int)want);
    ASSERT_TRUE(ok, g_msg);
}

/** @brief sha_case for a C string. */
static void sha_case_s(const char *name, const char *text, upd_shafile_t want)
{
    sha_case(name, (const uint8_t *)text, strlen(text), want);
}

static void test_sha_file(void)
{
    printf("\n-- LidarAGL.bin.sha256 parsing --\n");
    /* Accepted shapes: what tools actually write. */
    sha_case_s("bare hash, no newline", HASH_LO, UPD_SHAFILE_OK);
    sha_case_s("bare hash, upper case", HASH_UP, UPD_SHAFILE_OK);
    sha_case_s("hash + LF", HASH_LO "\n", UPD_SHAFILE_OK);
    sha_case_s("hash + CRLF", HASH_LO "\r\n", UPD_SHAFILE_OK);
    sha_case_s("sha256sum text line", HASH_LO "  LidarAGL.bin\n", UPD_SHAFILE_OK);
    sha_case_s("sha256sum binary-mode line", HASH_LO " *LidarAGL.bin\n", UPD_SHAFILE_OK);
    sha_case_s("sha256sum line, CRLF", HASH_LO "  LidarAGL.bin\r\n", UPD_SHAFILE_OK);
    sha_case_s("hash + tab + name", HASH_LO "\tLidarAGL.bin", UPD_SHAFILE_OK);
    sha_case_s("leading blank lines and spaces", "\r\n\r\n   " HASH_LO "\r\n", UPD_SHAFILE_OK);
    sha_case_s("UTF-8 BOM + hash (Notepad 'UTF-8 with BOM')", "\xEF\xBB\xBF" HASH_LO, UPD_SHAFILE_OK);
    sha_case_s("UTF-8 BOM + hash + CRLF", "\xEF\xBB\xBF" HASH_UP "\r\n", UPD_SHAFILE_OK);

    /* Empty shapes. */
    sha_case("zero bytes", (const uint8_t *)"", 0, UPD_SHAFILE_EMPTY);
    sha_case_s("white space only", " \r\n\t \n", UPD_SHAFILE_EMPTY);
    sha_case_s("BOM only", "\xEF\xBB\xBF", UPD_SHAFILE_EMPTY);
    sha_case_s("BOM + CRLF only", "\xEF\xBB\xBF\r\n", UPD_SHAFILE_EMPTY);

    /* UTF-16 (PowerShell 5 'Out-File' / '>' default) is named as such. */
    {
        uint8_t u16[2 + 2 * 66];
        size_t n = 0;
        u16[n++] = 0xFF;
        u16[n++] = 0xFE;
        for (const char *p = HASH_LO "\r\n"; *p; ++p) {
            u16[n++] = (uint8_t)*p;
            u16[n++] = 0x00;
        }
        sha_case("UTF-16 LE with BOM", u16, n, UPD_SHAFILE_NOT_ASCII);
        /* Same text big-endian. */
        n = 0;
        u16[n++] = 0xFE;
        u16[n++] = 0xFF;
        for (const char *p = HASH_LO "\r\n"; *p; ++p) {
            u16[n++] = 0x00;
            u16[n++] = (uint8_t)*p;
        }
        sha_case("UTF-16 BE with BOM", u16, n, UPD_SHAFILE_NOT_ASCII);
        /* UTF-16 LE without a BOM: the NULs give it away. */
        n = 0;
        for (const char *p = HASH_LO; *p; ++p) {
            u16[n++] = (uint8_t)*p;
            u16[n++] = 0x00;
        }
        sha_case("UTF-16 LE without BOM", u16, n, UPD_SHAFILE_NOT_ASCII);
    }
    {
        /* A NUL after a good hash is still not the ASCII file asked for. */
        uint8_t t[66];
        memcpy(t, HASH_LO, 64);
        t[64] = '\n';
        t[65] = 0x00;
        sha_case("hash + LF + NUL", t, sizeof t, UPD_SHAFILE_NOT_ASCII);
    }

    /* Refused shapes: not exactly 64 hex digits first. */
    {
        char s63[64], s65[66];
        memcpy(s63, HASH_LO, 63);
        s63[63] = '\0';
        sha_case_s("63 digits", s63, UPD_SHAFILE_BAD_HEX);
        snprintf(g_msg, sizeof g_msg, "%s\n", s63);
        sha_case_s("63 digits + LF", g_msg, UPD_SHAFILE_BAD_HEX);
        snprintf(s65, sizeof s65, "%s0", HASH_LO);
        sha_case_s("65 digits", s65, UPD_SHAFILE_BAD_HEX);
        snprintf(g_msg, sizeof g_msg, "%s\r\n", s65);
        sha_case_s("65 digits + CRLF", g_msg, UPD_SHAFILE_BAD_HEX);
    }
    sha_case_s("short: 32 digits (an MD5)", "0123456789abcdef0123456789abcdef\n", UPD_SHAFILE_BAD_HEX);
    sha_case_s("one non-hex digit", "da60535b4ba1d4a6936ddea3474e81c3a3397a0bbb36903fab63fe82d37c726g",
               UPD_SHAFILE_BAD_HEX);
    sha_case_s("'SHA256:' prefix", "SHA256:" HASH_LO "\n", UPD_SHAFILE_BAD_HEX);
    sha_case_s("certutil -hashfile output",
               "SHA256 hash of LidarAGL.bin:\r\n" HASH_LO "\r\nCertUtil: -hashfile command completed successfully.\r\n",
               UPD_SHAFILE_BAD_HEX);
    sha_case_s("hash split by spaces",
               "da 60 53 5b 4b a1 d4 a6 93 6d de a3 47 4e 81 c3 a3 39 7a 0b bb 36 90 3f ab 63 fe 82 d3 7c 72 6f",
               UPD_SHAFILE_BAD_HEX);
    sha_case_s("0x prefix", "0x" HASH_LO, UPD_SHAFILE_BAD_HEX);
}

/* ===========================================================================
 *  3. The image walk on synthetic images
 * ===========================================================================*/

/** What a synthetic image is built from. */
typedef struct {
    int      seg_count_field;   /* header byte 1; -1 = the real segment count   */
    uint8_t  magic;             /* header byte 0                                */
    uint16_t chip_id;
    uint16_t min_rev_full;
    uint16_t max_rev_full;
    uint8_t  hash_appended;
    unsigned nseg;
    uint32_t seg_len[UPD_IMG_MAX_SEGMENTS + 2];
    uint32_t desc_magic;        /* esp_app_desc_t.magic_word                    */
    char     project[33];       /* project_name; exactly 32 = no NUL in image   */
    size_t   project_len;       /* bytes of project[] copied (<= 32)            */
    char     version[33];
} img_spec_t;

/** @brief A spec that builds a good three-segment image. */
static img_spec_t good_spec(void)
{
    img_spec_t s;
    memset(&s, 0, sizeof s);
    s.seg_count_field = -1;
    s.magic          = UPD_IMG_MAGIC;
    s.chip_id        = UPD_CHIP_ID_ESP32S3;
    s.min_rev_full   = 0;         /* unset, as the v1.69 image has it          */
    s.max_rev_full   = 99;        /* v0.99, as the v1.69 image has it          */
    s.hash_appended  = 1;
    s.nseg           = 3;
    s.seg_len[0]     = 288;       /* app desc (256) and some more              */
    s.seg_len[1]     = 52;
    s.seg_len[2]     = 20;
    s.desc_magic     = UPD_APP_DESC_MAGIC;
    strcpy(s.project, "LidarAGL");
    s.project_len    = strlen(s.project);
    strcpy(s.version, "v1.70-test");
    return s;
}

static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/** Where things landed in a built image, for truncation and flip tests. */
typedef struct {
    size_t seg_hdr_at[UPD_IMG_MAX_SEGMENTS + 2];
    size_t segs_end;     /* just past the last segment's data                   */
    size_t checksum_at;  /* the checksum byte                                   */
    size_t digest_at;    /* first byte of the appended SHA-256                  */
    size_t total;
} img_map_t;

/**
 * @brief Build an ESP-IDF application image from @p sp into @p out.
 *
 * Layout per esp_app_format.h and esptool's image writer: a 24-byte
 * esp_image_header_t, then per segment an 8-byte (load_addr, data_len) header
 * and its data; zero padding so the checksum byte is the last byte of a 16-byte
 * block; the checksum is 0xEF XOR every segment data byte; then, when
 * hash_appended == 1, SHA-256 of everything before it.
 *
 * @return image length, or 0 when @p cap is too small.
 */
static size_t build_image(const img_spec_t *sp, uint8_t *out, size_t cap, img_map_t *map)
{
    img_map_t m;
    memset(&m, 0, sizeof m);
    if (cap < UPD_IMG_HEADER_LEN) {
        return 0;
    }
    memset(out, 0, cap);
    /* esp_image_header_t: magic, segment_count, spi_mode (DIO = 2), speed/size
     * (80 MHz, 4 MB = 0x2F), entry, wp_pin 0xEE, drive, chip id, revisions.   */
    out[0] = sp->magic;
    out[1] = (uint8_t)(sp->seg_count_field < 0 ? (int)sp->nseg : sp->seg_count_field);
    out[2] = 0x02;
    out[3] = 0x2F;
    wr32(out + 4, 0x40375C6Cu);
    out[8] = 0xEE;
    wr16(out + 12, sp->chip_id);
    out[14] = 0;
    wr16(out + 15, sp->min_rev_full);
    wr16(out + 17, sp->max_rev_full);
    out[23] = sp->hash_appended;
    size_t pos = UPD_IMG_HEADER_LEN;

    /* The app description the first segment starts with (256 bytes). */
    uint8_t desc[256];
    memset(desc, 0, sizeof desc);
    wr32(desc, sp->desc_magic);
    memcpy(desc + 16, sp->version, strlen(sp->version));
    memcpy(desc + 48, sp->project, sp->project_len);
    memcpy(desc + 80, "12:00:00", 8);
    memcpy(desc + 96, "Dec 22 2026", 11);
    memcpy(desc + 112, "v6.0.1", 6);

    uint8_t checksum = UPD_IMG_CHECKSUM_SEED;
    for (unsigned i = 0; i < sp->nseg; ++i) {
        uint32_t len = sp->seg_len[i];
        if (pos + 8u + len > cap) {
            return 0;
        }
        m.seg_hdr_at[i] = pos;
        wr32(out + pos, 0x3C000020u + 0x10000u * i);
        wr32(out + pos + 4, len);
        pos += 8;
        /* Segment data: the app desc first in segment 0, a pattern elsewhere. */
        for (uint32_t k = 0; k < len; ++k) {
            uint8_t b = (uint8_t)(31u * i + 7u * k + 1u);
            if (i == 0 && k < sizeof desc) {
                b = desc[k];
            }
            out[pos + k] = b;
            checksum ^= b;
        }
        pos += len;
    }
    m.segs_end = pos;
    /* Zero padding, checksum as the last byte of the 16-byte block. */
    size_t ck = pos + (15u - (pos % 16u));
    if (ck + 1u + UPD_SHA256_LEN > cap) {
        return 0;
    }
    out[ck] = checksum;
    pos = ck + 1u;
    m.checksum_at = ck;
    m.digest_at = pos;
    /* The appended SHA-256 of everything before it. */
    if (sp->hash_appended == 1) {
        upd_sha256_t s;
        upd_sha256_init(&s);
        upd_sha256_update(&s, out, pos);
        upd_sha256_final(&s, out + pos);
        pos += UPD_SHA256_LEN;
    }
    m.total = pos;
    if (map != NULL) {
        *map = m;
    }
    return pos;
}

/** @brief Re-seal an image after an edit: new checksum byte and SHA-256. */
static void reseal(uint8_t *img, const img_map_t *m)
{
    uint8_t checksum = UPD_IMG_CHECKSUM_SEED;
    size_t pos = UPD_IMG_HEADER_LEN;
    unsigned nseg = img[1];
    for (unsigned i = 0; i < nseg && pos + 8u <= m->segs_end; ++i) {
        uint32_t len = (uint32_t)img[pos + 4] | ((uint32_t)img[pos + 5] << 8) |
                       ((uint32_t)img[pos + 6] << 16) | ((uint32_t)img[pos + 7] << 24);
        pos += 8;
        for (uint32_t k = 0; k < len && pos + k < m->segs_end; ++k) {
            checksum ^= img[pos + k];
        }
        pos += len;
    }
    img[m->checksum_at] = checksum;
    upd_sha256_t s;
    upd_sha256_init(&s);
    upd_sha256_update(&s, img, m->digest_at);
    upd_sha256_final(&s, img + m->digest_at);
}

#define IMG_CAP 8192u
static uint8_t g_img[IMG_CAP];
static uint8_t g_img2[IMG_CAP + 64];

/** Chunk sizes every synthetic case is walked with. */
static const size_t k_chunks[] = { CHUNK_WHOLE, 1, 2, 3, 7, 13, 61, 4097, CHUNK_RANDOM };
#define N_CHUNKS (sizeof k_chunks / sizeof k_chunks[0])

/**
 * @brief Walk @p img in every chunking; all must agree on @p want, keep the
 *        error sticky and report the SHA-256 of the whole file.
 */
static void expect_walk(const char *name, const uint8_t *img, size_t n,
                        const upd_image_expect_t *e, upd_img_result_t want)
{
    char ref[65], got[65];
    sha_hex(img, n, ref);
    bool all = true;
    upd_img_result_t seen = want;
    for (size_t c = 0; c < N_CHUNKS; ++c) {
        walk_out_t o = walk(img, n, k_chunks[c], e);
        upd_hex(o.file_sha, 32, got);
        /* Verdict, stickiness, whole-file hash, and the image length when OK
         * (upd_image_walk_length is only promised for a walk that is DONE).  */
        if (o.result != want || !o.sticky_ok || strcmp(got, ref) != 0 ||
            (want == UPD_IMG_OK && o.length != n)) {
            all = false;
            seen = o.result;
        }
    }
    snprintf(g_msg, sizeof g_msg, "walk %s -> %s (got %s)", name, upd_img_result_text(want),
             upd_img_result_text(seen));
    ASSERT_TRUE(all, g_msg);
}

static void test_walk_good(void)
{
    printf("\n-- image walk: good synthetic images --\n");
    upd_image_expect_t e = flight_expect();
    img_spec_t s = good_spec();
    img_map_t m;
    size_t n = build_image(&s, g_img, IMG_CAP, &m);
    ASSERT_TRUE(n > 0, "synthetic image builds");
    expect_walk("good 3-segment image", g_img, n, &e, UPD_IMG_OK);

    /* Version and length come out of a good walk. */
    walk_out_t o = walk(g_img, n, 5, &e);
    ASSERT_TRUE(strcmp(o.version, "v1.70-test") == 0, "upd_image_walk_version reads the app desc version");
    ASSERT_TRUE(o.length == n, "upd_image_walk_length is the image length");
    {
        /* A tiny output buffer truncates the version and keeps the NUL. */
        upd_image_walk_t w;
        char v4[4] = { 'x', 'x', 'x', 'x' };
        upd_image_walk_init(&w, &e);
        upd_image_walk_feed(&w, g_img, n);
        upd_image_walk_version(&w, v4, sizeof v4);
        ASSERT_TRUE(strcmp(v4, "v1.") == 0, "version truncated to the buffer, NUL-terminated");
        upd_image_walk_version(&w, v4, 0);   /* n == 0 writes nothing, no crash */
        ASSERT_TRUE(v4[0] == 'v', "version with n == 0 writes nothing");
    }
    {
        /* Before the first segment is read: "" and length 0. */
        upd_image_walk_t w;
        char v[8] = "zzz";
        upd_image_walk_init(&w, &e);
        upd_image_walk_feed(&w, g_img, 30);
        upd_image_walk_version(&w, v, sizeof v);
        ASSERT_TRUE(v[0] == '\0' && upd_image_walk_length(&w) == 0u,
                    "before the app desc: empty version, length 0");
    }

    /* Every segment-data length modulo 16, so the padding takes every size. */
    bool pads = true;
    for (uint32_t extra = 0; extra < 16u; extra += 4u) {
        img_spec_t t = good_spec();
        t.seg_len[2] = 20u + extra;
        for (uint32_t hdr_pad = 0; hdr_pad < 4u; ++hdr_pad) {
            t.seg_len[1] = 52u + 4u * hdr_pad;
            size_t tn = build_image(&t, g_img, IMG_CAP, NULL);
            if (walk(g_img, tn, CHUNK_WHOLE, &e).result != UPD_IMG_OK ||
                walk(g_img, tn, 1, &e).result != UPD_IMG_OK) {
                pads = false;
            }
        }
    }
    ASSERT_TRUE(pads, "every padding length 0..15 before the checksum is accepted");

    /* One segment only, and the full sixteen. */
    s = good_spec();
    s.nseg = 1;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("single-segment image", g_img, n, &e, UPD_IMG_OK);
    s = good_spec();
    s.nseg = UPD_IMG_MAX_SEGMENTS;
    for (unsigned i = 1; i < s.nseg; ++i) {
        s.seg_len[i] = 4u * i;
    }
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("sixteen segments", g_img, n, &e, UPD_IMG_OK);

    /* A zero-length segment after the first, and as the last one. */
    s = good_spec();
    s.seg_len[1] = 0;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("empty middle segment", g_img, n, &e, UPD_IMG_OK);
    s = good_spec();
    s.seg_len[2] = 0;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("empty last segment", g_img, n, &e, UPD_IMG_OK);

    /* Revision bounds this unit sits inside. */
    s = good_spec();
    s.min_rev_full = UNIT_REV_FULL;
    s.max_rev_full = UNIT_REV_FULL;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("min = max = this chip's revision", g_img, n, &e, UPD_IMG_OK);
    s = good_spec();
    s.max_rev_full = 0xFFFF;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("max revision 0xFFFF = no bound", g_img, n, &e, UPD_IMG_OK);
    s = good_spec();
    s.max_rev_full = 0;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("max revision 0 = no bound", g_img, n, &e, UPD_IMG_OK);

    /* An image exactly the size of the slot fits. */
    s = good_spec();
    n = build_image(&s, g_img, IMG_CAP, NULL);
    upd_image_expect_t tight = e;
    tight.max_len = (uint32_t)n;
    expect_walk("image exactly the slot size", g_img, n, &tight, UPD_IMG_OK);
}

static void test_walk_errors(void)
{
    printf("\n-- image walk: every error code --\n");
    upd_image_expect_t e = flight_expect();
    img_spec_t s;
    img_map_t m;
    size_t n;

    /* BAD_MAGIC: another first byte, and a text file. */
    s = good_spec();
    s.magic = 0xEA;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("magic 0xEA", g_img, n, &e, UPD_IMG_BAD_MAGIC);
    {
        const char *txt = "This is not firmware, it is a shopping list: eggs, milk, avgas.\r\n";
        expect_walk("a text file", (const uint8_t *)txt, strlen(txt), &e, UPD_IMG_BAD_MAGIC);
    }

    /* WRONG_CHIP: ESP32 (0) and ESP32-C3 (5). */
    s = good_spec();
    s.chip_id = 0x0000;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("chip id ESP32", g_img, n, &e, UPD_IMG_WRONG_CHIP);
    s.chip_id = 0x0005;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("chip id ESP32-C3", g_img, n, &e, UPD_IMG_WRONG_CHIP);

    /* CHIP_REV: minimum above this chip, maximum below it. */
    s = good_spec();
    s.min_rev_full = UNIT_REV_FULL + 1u;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("min revision above this chip", g_img, n, &e, UPD_IMG_CHIP_REV);
    s = good_spec();
    s.max_rev_full = UNIT_REV_FULL - 1u;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("max revision below this chip", g_img, n, &e, UPD_IMG_CHIP_REV);

    /* BAD_SEGMENTS: 0 and 17. */
    s = good_spec();
    s.seg_count_field = 0;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("segment count 0", g_img, n, &e, UPD_IMG_BAD_SEGMENTS);
    s.seg_count_field = UPD_IMG_MAX_SEGMENTS + 1;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("segment count 17", g_img, n, &e, UPD_IMG_BAD_SEGMENTS);

    /* NO_DIGEST: hash_appended 0 and 2. */
    s = good_spec();
    s.hash_appended = 0;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("hash_appended 0", g_img, n, &e, UPD_IMG_NO_DIGEST);
    s.hash_appended = 2;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("hash_appended 2", g_img, n, &e, UPD_IMG_NO_DIGEST);

    /* SEG_UNALIGNED: a length that is not a multiple of 4 (esp_image_format.c
     * process_segment refuses it).                                            */
    s = good_spec();
    s.seg_len[1] = 50;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("segment length 50", g_img, n, &e, UPD_IMG_SEG_UNALIGNED);
    s = good_spec();
    s.seg_len[0] = 289;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("first segment length 289", g_img, n, &e, UPD_IMG_SEG_UNALIGNED);

    /* NO_APP_DESC: wrong magic word, an empty first segment, a first segment
     * too short to hold the project name.                                     */
    s = good_spec();
    s.desc_magic = 0xABCD5433u;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("app desc magic wrong", g_img, n, &e, UPD_IMG_NO_APP_DESC);
    s = good_spec();
    s.seg_len[0] = 0;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("first segment empty", g_img, n, &e, UPD_IMG_NO_APP_DESC);
    s = good_spec();
    s.seg_len[0] = 40;
    n = build_image(&s, g_img, IMG_CAP, NULL);
    expect_walk("first segment 40 bytes", g_img, n, &e, UPD_IMG_NO_APP_DESC);

    /* WRONG_PROJECT: the updater's own image, a case change, a prefix, a
     * longer name, and a 32-character name with no NUL.                       */
    {
        static const char *names[] = { "LidarAGL_updater", "lidaragl", "LidarAG", "LidarAGL2",
                                       "LidarAGLLidarAGLLidarAGLLidarAGL" };
        for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
            s = good_spec();
            strcpy(s.project, names[i]);
            s.project_len = strlen(names[i]);
            n = build_image(&s, g_img, IMG_CAP, NULL);
            char label[64];
            snprintf(label, sizeof label, "project '%s'", names[i]);
            expect_walk(label, g_img, n, &e, UPD_IMG_WRONG_PROJECT);
        }
    }

    /* TOO_BIG: one byte less room than the image, and a segment length that
     * claims more than the slot holds (refused at its header, not after
     * reading a megabyte).                                                    */
    s = good_spec();
    n = build_image(&s, g_img, IMG_CAP, NULL);
    {
        upd_image_expect_t tight = e;
        tight.max_len = (uint32_t)n - 1u;
        expect_walk("slot one byte smaller than the image", g_img, n, &tight, UPD_IMG_TOO_BIG);
    }
    s = good_spec();
    n = build_image(&s, g_img, IMG_CAP, &m);
    wr32(g_img + m.seg_hdr_at[1] + 4, 0x00200000u);   /* 2 MB segment claimed */
    {
        walk_out_t o = walk(g_img, m.seg_hdr_at[1] + 8u + 100u, 1, &e);
        ASSERT_TRUE(o.feed_last == UPD_IMG_TOO_BIG && o.result == UPD_IMG_TOO_BIG,
                    "walk: a 2 MB segment header is TOO_BIG at once, not TRUNCATED");
    }

    /* BAD_CHECKSUM: the checksum byte changed, or a data byte changed (the
     * checksum is judged before the digest).                                  */
    s = good_spec();
    n = build_image(&s, g_img, IMG_CAP, &m);
    g_img[m.checksum_at] ^= 0x01;
    expect_walk("checksum byte flipped", g_img, n, &e, UPD_IMG_BAD_CHECKSUM);
    n = build_image(&s, g_img, IMG_CAP, &m);
    g_img[m.seg_hdr_at[2] + 8u + 3u] ^= 0x80;
    expect_walk("segment data byte flipped", g_img, n, &e, UPD_IMG_BAD_CHECKSUM);

    /* BAD_DIGEST: what the checksum cannot see. */
    n = build_image(&s, g_img, IMG_CAP, &m);
    g_img[m.digest_at + 31u] ^= 0x01;
    expect_walk("digest byte flipped", g_img, n, &e, UPD_IMG_BAD_DIGEST);
    n = build_image(&s, g_img, IMG_CAP, &m);
    g_img[2] ^= 0x01;   /* spi_mode: not judged, but hashed */
    expect_walk("header spi_mode flipped", g_img, n, &e, UPD_IMG_BAD_DIGEST);
    n = build_image(&s, g_img, IMG_CAP, &m);
    g_img[m.seg_hdr_at[1]] ^= 0x10;   /* load address */
    expect_walk("segment load address flipped", g_img, n, &e, UPD_IMG_BAD_DIGEST);
    n = build_image(&s, g_img, IMG_CAP, &m);
    if (m.checksum_at > m.segs_end) {
        g_img[m.segs_end] ^= 0x01;    /* a padding byte */
        expect_walk("padding byte flipped", g_img, n, &e, UPD_IMG_BAD_DIGEST);
    }
    n = build_image(&s, g_img, IMG_CAP, &m);
    g_img[m.seg_hdr_at[2] + 8u] ^= 0x04;        /* two flips of one bit cancel */
    g_img[m.seg_hdr_at[2] + 8u + 1u] ^= 0x04;   /* in the XOR checksum          */
    expect_walk("two data flips the checksum cannot see", g_img, n, &e, UPD_IMG_BAD_DIGEST);

    /* An edit re-sealed with a new checksum and digest is a good image again:
     * the walk judges the file, it does not remember the original.            */
    n = build_image(&s, g_img, IMG_CAP, &m);
    g_img[m.seg_hdr_at[2] + 8u + 5u] ^= 0x55;
    reseal(g_img, &m);
    expect_walk("edited and re-sealed image", g_img, n, &e, UPD_IMG_OK);

    /* TRUNCATED and TRAILING. */
    n = build_image(&s, g_img, IMG_CAP, &m);
    expect_walk("one byte short", g_img, n - 1u, &e, UPD_IMG_TRUNCATED);
    expect_walk("empty file", g_img, 0, &e, UPD_IMG_TRUNCATED);
    memcpy(g_img2, g_img, n);
    g_img2[n] = 0x00;
    expect_walk("one zero byte after the image", g_img2, n + 1u, &e, UPD_IMG_TRAILING);
    memset(g_img2 + n, 0xFF, 64);
    expect_walk("64 bytes of 0xFF after the image (flash padding)", g_img2, n + 64u, &e,
                UPD_IMG_TRAILING);
}

static void test_walk_truncation_every_byte(void)
{
    printf("\n-- image walk: truncation at every byte of a synthetic image --\n");
    upd_image_expect_t e = flight_expect();
    img_spec_t s = good_spec();
    img_map_t m;
    size_t n = build_image(&s, g_img, IMG_CAP, &m);
    size_t bad_whole = 0, bad_bytes = 0, first_bad = (size_t)-1;
    /* Every prefix shorter than the image is TRUNCATED, whole and bytewise. */
    for (size_t len = 0; len < n; ++len) {
        if (walk(g_img, len, CHUNK_WHOLE, &e).result != UPD_IMG_TRUNCATED) {
            ++bad_whole;
            if (first_bad == (size_t)-1) first_bad = len;
        }
        if (walk(g_img, len, 1, &e).result != UPD_IMG_TRUNCATED) {
            ++bad_bytes;
            if (first_bad == (size_t)-1) first_bad = len;
        }
    }
    snprintf(g_msg, sizeof g_msg, "all %lu prefixes are TRUNCATED (whole: %lu wrong, bytewise: %lu wrong%s)",
             ZU(n), ZU(bad_whole), ZU(bad_bytes), first_bad == (size_t)-1 ? "" : ", see first_bad");
    ASSERT_TRUE(bad_whole == 0 && bad_bytes == 0, g_msg);
    if (first_bad != (size_t)-1) {
        printf("        first wrong prefix length: %lu\n", ZU(first_bad));
    }
    /* The section boundaries named explicitly, so a failure points at one. */
    const struct { const char *name; size_t len; } cut[] = {
        { "inside the header", 10 },
        { "header only", UPD_IMG_HEADER_LEN },
        { "inside segment 0's header", UPD_IMG_HEADER_LEN + 4u },
        { "inside the app desc", UPD_IMG_HEADER_LEN + 8u + 60u },
        { "segment 0 complete", m.seg_hdr_at[1] },
        { "inside segment 2's data", m.seg_hdr_at[2] + 8u + 9u },
        { "segments complete, no padding", m.segs_end },
        { "before the checksum byte", m.checksum_at },
        { "checksum, no digest", m.digest_at },
        { "half the digest", m.digest_at + 16u },
    };
    for (size_t i = 0; i < sizeof cut / sizeof cut[0]; ++i) {
        char label[96];
        snprintf(label, sizeof label, "cut %s (%lu bytes)", cut[i].name, ZU(cut[i].len));
        expect_walk(label, g_img, cut[i].len, &e, UPD_IMG_TRUNCATED);
    }
}

static void test_walk_after_error(void)
{
    printf("\n-- image walk: after an error --\n");
    upd_image_expect_t e = flight_expect();
    img_spec_t s = good_spec();
    s.chip_id = 0x0005;
    size_t n = build_image(&s, g_img, IMG_CAP, NULL);
    upd_image_walk_t w;
    upd_image_walk_init(&w, &e);
    upd_img_result_t r1 = upd_image_walk_feed(&w, g_img, 30);
    upd_img_result_t r2 = upd_image_walk_feed(&w, g_img + 30, n - 30);
    upd_img_result_t r3 = upd_image_walk_feed(&w, g_img, 0);
    uint8_t sha[32];
    char got[65], ref[65];
    upd_img_result_t r4 = upd_image_walk_finish(&w, sha);
    upd_hex(sha, 32, got);
    sha_hex(g_img, n, ref);
    ASSERT_TRUE(r1 == UPD_IMG_WRONG_CHIP && r2 == r1 && r3 == r1 && r4 == r1,
                "the first error stays through more feeds and finish");
    ASSERT_TRUE(strcmp(got, ref) == 0, "the file SHA-256 still covers every byte after an error");
    ASSERT_TRUE(upd_image_walk_length(&w) == 0u, "length stays 0 after an error");
}

/* ===========================================================================
 *  4. The REAL v1.69 release image
 * ===========================================================================*/
static uint32_t rd32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void test_real_image(void)
{
    printf("\n-- image walk: the real docs/data/builds/2026-12-17_v1.69/LidarAGL.bin --\n");
    size_t n = 0;
    uint8_t *img = read_file(LIDARAGL_V169_BIN, &n);
    snprintf(g_msg, sizeof g_msg, "read %s (%lu bytes)", LIDARAGL_V169_BIN, ZU(n));
    ASSERT_TRUE(img != NULL && n == V169_BYTES, g_msg);
    if (img == NULL || n != V169_BYTES) {
        free(img);
        return;
    }
    upd_image_expect_t e = flight_expect();
    char got[65];

    /* Accepted whole, a byte at a time and in odd chunks, with the evidence
     * page's SHA-256, its own length and its app desc version.               */
    const size_t chunks[] = { CHUNK_WHOLE, 1, 511, 4096, 4097, CHUNK_RANDOM };
    for (size_t c = 0; c < sizeof chunks / sizeof chunks[0]; ++c) {
        walk_out_t o = walk(img, n, chunks[c], &e);
        upd_hex(o.file_sha, 32, got);
        char how[24];
        if (chunks[c] == CHUNK_WHOLE) {
            snprintf(how, sizeof how, "whole");
        } else if (chunks[c] == CHUNK_RANDOM) {
            snprintf(how, sizeof how, "random 1..977");
        } else {
            snprintf(how, sizeof how, "%lu", ZU(chunks[c]));
        }
        snprintf(g_msg, sizeof g_msg, "v1.69 accepted, chunks of %s: %s, SHA-256 %.16s..., length %u, version '%s'",
                 how, upd_img_result_text(o.result), got, (unsigned)o.length, o.version);
        ASSERT_TRUE(o.result == UPD_IMG_OK && strcmp(got, V169_SHA256) == 0 &&
                    o.length == V169_BYTES && strcmp(o.version, V169_APPVER) == 0, g_msg);
    }

    /* The same file judged against other expectations. */
    {
        upd_image_expect_t x = e;
        x.max_len = SLOT_FACTORY;
        ASSERT_TRUE(walk(img, n, 4096, &x).result == UPD_IMG_TOO_BIG,
                    "v1.69 does not fit the updater's factory slot: TOO_BIG");
        x = e;
        x.max_len = V169_BYTES;
        ASSERT_TRUE(walk(img, n, 4096, &x).result == UPD_IMG_OK, "v1.69 fits a slot of exactly its size");
        x.max_len = V169_BYTES - 1u;
        ASSERT_TRUE(walk(img, n, 4096, &x).result == UPD_IMG_TOO_BIG, "v1.69 in a slot one byte short: TOO_BIG");
        x = e;
        x.project_name = "LidarAGL_updater";
        ASSERT_TRUE(walk(img, n, 4096, &x).result == UPD_IMG_WRONG_PROJECT,
                    "v1.69 judged as an updater image: WRONG_PROJECT");
        x = e;
        x.chip_rev_full = 100;   /* v1.0: above the image's max of v0.99 */
        ASSERT_TRUE(walk(img, n, 4096, &x).result == UPD_IMG_CHIP_REV, "v1.69 on a v1.0 chip: CHIP_REV");
        x = e;
        x.chip_id = 0x0005;
        ASSERT_TRUE(walk(img, n, 4096, &x).result == UPD_IMG_WRONG_CHIP, "v1.69 on an ESP32-C3: WRONG_CHIP");
    }

    /* Truncation at every section: walk the real segment table here (not with
     * the code under test) and cut at each boundary and in the middle.       */
    {
        size_t cuts[80];
        size_t nc = 0;
        cuts[nc++] = 0;
        cuts[nc++] = 1;
        cuts[nc++] = UPD_IMG_HEADER_LEN - 1u;
        cuts[nc++] = UPD_IMG_HEADER_LEN;
        size_t pos = UPD_IMG_HEADER_LEN;
        unsigned nseg = img[1];
        for (unsigned i = 0; i < nseg && nc + 6u < sizeof cuts / sizeof cuts[0]; ++i) {
            uint32_t len = rd32le(img + pos + 4);
            cuts[nc++] = pos + 3u;            /* inside the segment header    */
            cuts[nc++] = pos + 8u;            /* header only                  */
            if (len > 2u) {
                cuts[nc++] = pos + 8u + 1u;   /* first data byte              */
                cuts[nc++] = pos + 8u + len / 2u;
                cuts[nc++] = pos + 8u + len - 1u;
            }
            pos += 8u + len;
        }
        size_t pad_end = (pos + 16u) & ~(size_t)15u;
        cuts[nc++] = pos;                     /* segments done, no padding    */
        cuts[nc++] = pad_end - 1u;            /* no checksum byte             */
        cuts[nc++] = pad_end;                 /* no digest                    */
        cuts[nc++] = pad_end + 16u;           /* half the digest              */
        cuts[nc++] = n - 1u;                  /* one byte short               */
        ASSERT_TRUE(pad_end + 32u == n, "the independent segment walk ends where the file does");
        size_t wrong = 0;
        for (size_t i = 0; i < nc; ++i) {
            upd_img_result_t r = walk(img, cuts[i], 65536, &e).result;
            if (r != UPD_IMG_TRUNCATED) {
                ++wrong;
                printf("        cut at %lu -> %s\n", ZU(cuts[i]), upd_img_result_text(r));
            }
        }
        snprintf(g_msg, sizeof g_msg, "v1.69 cut at %lu section points: every one TRUNCATED", ZU(nc));
        ASSERT_TRUE(wrong == 0, g_msg);
    }

    /* Trailing bytes after the real image. */
    {
        uint8_t *big = (uint8_t *)malloc(n + 4096u);
        ASSERT_TRUE(big != NULL, "allocate a padded copy");
        if (big != NULL) {
            memcpy(big, img, n);
            big[n] = 0x00;
            ASSERT_TRUE(walk(big, n + 1u, 4096, &e).result == UPD_IMG_TRAILING, "v1.69 + one byte: TRAILING");
            /* Padded to the next 4 KiB with 0xFF, as a flash read-back would be. */
            memset(big + n, 0xFF, 4096u);
            size_t padded = (n + 4095u) & ~(size_t)4095u;
            ASSERT_TRUE(walk(big, padded, 4096, &e).result == UPD_IMG_TRAILING,
                        "v1.69 padded with 0xFF to 4 KiB: TRAILING");
            free(big);
        }
    }

    /* Flipped-bit copies: every one refused. A stride across the whole file
     * plus the places that matter most.                                       */
    {
        size_t targets[400];
        size_t nt = 0;
        const size_t named[] = { 0, 1, 2, 3, 12, 15, 17, 23,      /* header fields  */
                                 24, 28,                         /* seg 0 header   */
                                 32, 32 + 16, 32 + 48, 32 + 55,  /* app desc       */
                                 n - 33u, n - 32u, n - 1u };     /* checksum, digest */
        for (size_t i = 0; i < sizeof named / sizeof named[0]; ++i) {
            targets[nt++] = named[i];
        }
        for (size_t off = 101; off < n && nt < sizeof targets / sizeof targets[0]; off += 3001u) {
            targets[nt++] = off;
        }
        size_t accepted = 0;
        for (size_t i = 0; i < nt; ++i) {
            uint8_t bit = (uint8_t)(1u << (i % 8u));
            img[targets[i]] ^= bit;
            upd_img_result_t r = walk(img, n, 65536, &e).result;
            img[targets[i]] ^= bit;               /* restore */
            if (r == UPD_IMG_OK) {
                ++accepted;
                printf("        flip at %lu accepted\n", ZU(targets[i]));
            }
        }
        snprintf(g_msg, sizeof g_msg, "%lu flipped-bit copies of v1.69: none accepted", ZU(nt));
        ASSERT_TRUE(accepted == 0, g_msg);
        /* The restored buffer is the release again. */
        sha_hex(img, n, got);
        ASSERT_TRUE(strcmp(got, V169_SHA256) == 0, "every flip restored: the buffer is v1.69 again");
    }
    free(img);
}

/* ===========================================================================
 *  5. The log folder name
 * ===========================================================================*/
static void test_folder_names(void)
{
    printf("\n-- log folder names --\n");
    const uint8_t mac[6] = { 0x24, 0x58, 0x7C, 0xAB, 0x0D, 0xEF };
    char out[UPD_LOG_DIR_MAX];
    bool ok;

    ok = upd_log_folder_name(mac, 42, 1, out, sizeof out);
    ASSERT_TRUE(ok && strcmp(out, "AB0DEF_S00042") == 0, "first try: <last 3 MAC bytes>_S<5-digit session>");
    ok = upd_log_folder_name(mac, 42, 2, out, sizeof out);
    ASSERT_TRUE(ok && strcmp(out, "AB0DEF_S00042_2") == 0, "second try gets _2");
    ok = upd_log_folder_name(mac, 0, 1, out, sizeof out);
    ASSERT_TRUE(ok && strcmp(out, "AB0DEF_S00000") == 0, "session 0 is five zeros");
    ok = upd_log_folder_name(mac, 123456, 1, out, sizeof out);
    ASSERT_TRUE(ok && strcmp(out, "AB0DEF_S123456") == 0, "a six-digit session keeps every digit");
    ok = upd_log_folder_name(mac, 0xFFFFFFFFu, 9999, out, sizeof out);
    ASSERT_TRUE(ok && strcmp(out, "AB0DEF_S4294967295_9999") == 0,
                "the longest name fits UPD_LOG_DIR_MAX");
    ASSERT_TRUE(!upd_log_folder_name(mac, 42, 0, out, sizeof out), "attempt 0 is refused");
    ASSERT_TRUE(!upd_log_folder_name(mac, 42, 10000, out, sizeof out), "attempt 10000 is refused");
    ASSERT_TRUE(upd_log_folder_name(mac, 42, 9999, out, sizeof out), "attempt 9999 is allowed");
    /* Buffer exactly long enough, and one byte short. */
    ASSERT_TRUE(upd_log_folder_name(mac, 42, 1, out, 14), "a 14-byte buffer holds 'AB0DEF_S00042'");
    ASSERT_TRUE(!upd_log_folder_name(mac, 42, 1, out, 13), "a 13-byte buffer is refused");
    ASSERT_TRUE(!upd_log_folder_name(mac, 42, 1, NULL, 32), "a NULL buffer is refused");
    /* Only FAT-safe characters: upper-case hex, digits, '_' and 'S'. */
    {
        const uint8_t mac2[6] = { 0, 0, 0, 0xFF, 0xA0, 0x0B };
        ok = upd_log_folder_name(mac2, 7, 3, out, sizeof out);
        bool safe = ok;
        for (const char *p = out; ok && *p; ++p) {
            if (!((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'F') || *p == '_' || *p == 'S')) {
                safe = false;
            }
        }
        ASSERT_TRUE(safe && strcmp(out, "FFA00B_S00007_3") == 0, "upper-case hex and FAT-safe characters only");
    }
}

/* ===========================================================================
 *  6a. The boot mode and the hand-over (DESIGN.md "What the updater does")
 * ===========================================================================*/
/* Every reset kind upd_logic.h defines, UPD_RESET_POWER_ON .. UPD_RESET_UPDATER_FAULT
 * (the last one: a panic or watchdog of the updater itself while its USB host ran). */
#define N_RESETS ((int)UPD_RESET_UPDATER_FAULT + 1)
#define N_STATES 7   /* UPD_SLOT_NO_ENTRY .. UPD_SLOT_UNDEFINED */

static void test_boot_mode_rows(void)
{
    printf("\n-- boot mode: every row of DESIGN.md --\n");
    bool ok;

    /* Row "Power-on: look for a drive ... Then hand over": whatever otadata
     * says and whether or not ota_0 verifies.                                 */
    ok = true;
    for (int st = 0; st < N_STATES; ++st) {
        for (int img = 0; img < 2; ++img) {
            ok = ok && upd_boot_mode(UPD_RESET_POWER_ON, (upd_slot_state_t)st, img) ==
                       UPD_MODE_SESSION_THEN_HANDOFF;
        }
    }
    ASSERT_TRUE(ok, "power-on: look for a drive, then hand over (every state, image good or not)");

    /* Row "no otadata entry and ota_0 verifies: first install, select it and
     * restart at once" (not a power-on, any other reset).                     */
    ok = true;
    for (int r = UPD_RESET_SOFTWARE; r < N_RESETS; ++r) {
        ok = ok && upd_boot_mode((upd_reset_kind_t)r, UPD_SLOT_NO_ENTRY, true) == UPD_MODE_FIRST_INSTALL;
    }
    ASSERT_TRUE(ok, "not a power-on, no otadata entry, ota_0 verifies: FIRST_INSTALL");
    ASSERT_TRUE(upd_handoff_action(UPD_SLOT_NO_ENTRY, true) == UPD_HANDOFF_SELECT_AND_RESTART,
                "first install hands over by selecting ota_0 and restarting");

    /* Row "state ABORTED/INVALID/PENDING and ota_0 verifies": brownout or
     * software restart -> select it again at once; panic or watchdog -> look
     * for a drive for 10 s, then select it again. Never stay.                 */
    {
        const upd_slot_state_t rolled[] = { UPD_SLOT_ABORTED, UPD_SLOT_INVALID, UPD_SLOT_PENDING };
        bool now = true, look = true;
        for (size_t i = 0; i < 3; ++i) {
            now  = now  && upd_boot_mode(UPD_RESET_SOFTWARE, rolled[i], true) == UPD_MODE_HANDOFF_NOW;
            now  = now  && upd_boot_mode(UPD_RESET_BROWNOUT, rolled[i], true) == UPD_MODE_HANDOFF_NOW;
            look = look && upd_boot_mode(UPD_RESET_PANIC, rolled[i], true) == UPD_MODE_LOOK_THEN_HANDOFF;
            look = look && upd_boot_mode(UPD_RESET_WATCHDOG, rolled[i], true) == UPD_MODE_LOOK_THEN_HANDOFF;
            now  = now  && upd_handoff_action(rolled[i], true) == UPD_HANDOFF_SELECT_AND_RESTART;
        }
        ASSERT_TRUE(now, "ABORTED/INVALID/PENDING + verifies, software or brownout: hand over at once, re-selected");
        ASSERT_TRUE(look, "ABORTED/INVALID/PENDING + verifies, panic or watchdog: look, then hand over");
    }
    ASSERT_TRUE(UPD_CRASH_LOOK_MS == 10000u, "the look after a crash is 10 s");
    ASSERT_TRUE(UPD_ATTACH_WINDOW_MS >= 1000u && UPD_ATTACH_WINDOW_MS <= 1200u,
                "the power-on look ends about 1.1 s after reset (USB 2.0 7.1.7.3 allows 1 s to attach)");

    /* Row "ota_0 does not verify: wait for a drive for as long as it takes". */
    ok = true;
    for (int r = UPD_RESET_SOFTWARE; r < N_RESETS; ++r) {
        for (int st = 0; st < N_STATES; ++st) {
            ok = ok && upd_boot_mode((upd_reset_kind_t)r, (upd_slot_state_t)st, false) == UPD_MODE_NO_FLIGHT_PROGRAM;
        }
    }
    ASSERT_TRUE(ok, "not a power-on and ota_0 does not verify: wait for a drive (every reset, every state)");

    /* Row "Hand over": verifies and not VALID (NEW, PENDING, ABORTED, INVALID,
     * UNDEFINED or no entry) -> select again, restart. VALID -> restart.
     * PENDING on a power-on must never strand the box.                        */
    {
        const upd_slot_state_t reselect[] = { UPD_SLOT_NEW, UPD_SLOT_PENDING, UPD_SLOT_ABORTED,
                                              UPD_SLOT_INVALID, UPD_SLOT_UNDEFINED, UPD_SLOT_NO_ENTRY };
        ok = true;
        for (size_t i = 0; i < 6; ++i) {
            ok = ok && upd_handoff_action(reselect[i], true) == UPD_HANDOFF_SELECT_AND_RESTART;
        }
        ASSERT_TRUE(ok, "hand-over: verifies and not VALID -> select ota_0 again, restart");
    }
    ASSERT_TRUE(upd_handoff_action(UPD_SLOT_VALID, true) == UPD_HANDOFF_RESTART,
                "hand-over: VALID and verifies -> restart, nothing written");
    ASSERT_TRUE(upd_handoff_action(UPD_SLOT_PENDING, true) == UPD_HANDOFF_SELECT_AND_RESTART,
                "power cut before confirming (PENDING at power-on) -> selected again, never stranded");
    ok = true;
    for (int st = 0; st < N_STATES; ++st) {
        ok = ok && upd_handoff_action((upd_slot_state_t)st, false) == UPD_HANDOFF_WAIT_FOR_DRIVE;
    }
    ASSERT_TRUE(ok, "hand-over: ota_0 does not verify -> wait for a drive (every state)");
}

static void test_boot_mode_rule3(void)
{
    printf("\n-- boot mode: rule 3, a verifying flight program always ends up running --\n");
    /* For every reset and every otadata state with ota_0 verifying, the mode
     * must not be the endless wait, and the hand-over after it must restart
     * into ota_0. This covers the states and resets DESIGN.md does not list
     * row by row (NEW, VALID, UNDEFINED off a power-on; UPD_RESET_OTHER).    */
    unsigned stays = 0, handoff_waits = 0;
    for (int r = 0; r < N_RESETS; ++r) {
        for (int st = 0; st < N_STATES; ++st) {
            upd_mode_t m = upd_boot_mode((upd_reset_kind_t)r, (upd_slot_state_t)st, true);
            if (m == UPD_MODE_NO_FLIGHT_PROGRAM) {
                ++stays;
                printf("        stays: reset %s, state %s\n", upd_reset_kind_text((upd_reset_kind_t)r),
                       upd_slot_state_text((upd_slot_state_t)st));
            }
            if (upd_handoff_action((upd_slot_state_t)st, true) == UPD_HANDOFF_WAIT_FOR_DRIVE) {
                ++handoff_waits;
            }
        }
    }
    ASSERT_TRUE(stays == 0, "no reset and no otadata state strands a verifying ota_0 in the updater");
    ASSERT_TRUE(handoff_waits == 0, "the hand-over never waits when ota_0 verifies");

    /* Rule 5: no drive must cost as little as possible. Only a panic or a
     * watchdog may add the 10 s look; a software restart or a brownout must
     * not (the box may be restarting in flight).                              */
    unsigned slow = 0;
    for (int st = 0; st < N_STATES; ++st) {
        const upd_reset_kind_t quick[] = { UPD_RESET_SOFTWARE, UPD_RESET_BROWNOUT };
        for (size_t i = 0; i < 2; ++i) {
            if (upd_boot_mode(quick[i], (upd_slot_state_t)st, true) == UPD_MODE_LOOK_THEN_HANDOFF) {
                ++slow;
            }
        }
    }
    ASSERT_TRUE(slow == 0, "a software restart or a brownout never adds the 10 s look");

    /* Every mode, reset kind and hand-over has words for the console. */
    bool ok = true;
    for (int m = UPD_MODE_SESSION_THEN_HANDOFF; m <= UPD_MODE_NO_FLIGHT_PROGRAM; ++m) {
        const char *t = upd_mode_text((upd_mode_t)m);
        ok = ok && t != NULL && strcmp(t, "?") != 0;
    }
    for (int r = 0; r < N_RESETS; ++r) {
        const char *t = upd_reset_kind_text((upd_reset_kind_t)r);
        ok = ok && t != NULL && strcmp(t, "?") != 0;
    }
    for (int h = UPD_HANDOFF_RESTART; h <= UPD_HANDOFF_WAIT_FOR_DRIVE; ++h) {
        const char *t = upd_handoff_text((upd_handoff_t)h);
        ok = ok && t != NULL && strcmp(t, "?") != 0;
    }
    ASSERT_TRUE(ok, "every boot mode, reset kind and hand-over has its own text");
}

/**
 * @brief The updater's own crash (UPD_RESET_UPDATER_FAULT).
 *
 * DESIGN.md does not name this reset; upd_logic.h does: a panic or watchdog
 * while the updater itself had the USB host running (boot record flag
 * BOOT_HANDOFF_F_USB_ACTIVE). Looking for the drive again could crash again,
 * so it must hand over at once. Rule 3 still decides everything else: a
 * verifying ota_0 is never left, and only a missing flight program waits.
 */
static void test_boot_mode_updater_fault(void)
{
    printf("\n-- boot mode: the updater's own panic or watchdog --\n");
    bool now = true;
    /* Every state that has an otadata entry: hand over at once, never the
     * 10 s look a flight-program crash gets (that look is what crashed).     */
    for (int st = UPD_SLOT_NEW; st <= UPD_SLOT_UNDEFINED; ++st) {
        if (upd_boot_mode(UPD_RESET_UPDATER_FAULT, (upd_slot_state_t)st, true) != UPD_MODE_HANDOFF_NOW) {
            now = false;
            printf("        state %s -> %s\n", upd_slot_state_text((upd_slot_state_t)st),
                   upd_mode_text(upd_boot_mode(UPD_RESET_UPDATER_FAULT, (upd_slot_state_t)st, true)));
        }
    }
    ASSERT_TRUE(now, "updater fault, otadata entry, ota_0 verifies: hand over at once (no second look)");
    /* No entry yet: the first-install row still applies (select, restart). */
    ASSERT_TRUE(upd_boot_mode(UPD_RESET_UPDATER_FAULT, UPD_SLOT_NO_ENTRY, true) == UPD_MODE_FIRST_INSTALL,
                "updater fault, no otadata entry, ota_0 verifies: FIRST_INSTALL");
    /* Nothing to hand over to: the one case that may stay. */
    bool waits = true;
    for (int st = 0; st < N_STATES; ++st) {
        waits = waits && upd_boot_mode(UPD_RESET_UPDATER_FAULT, (upd_slot_state_t)st, false) ==
                         UPD_MODE_NO_FLIGHT_PROGRAM;
    }
    ASSERT_TRUE(waits, "updater fault and ota_0 does not verify: wait for a drive (every state)");
    /* Its words for the console are its own, not the "?" of an unknown value. */
    const char *t = upd_reset_kind_text(UPD_RESET_UPDATER_FAULT);
    ASSERT_TRUE(t != NULL && strcmp(t, "?") != 0 && strcmp(t, upd_reset_kind_text(UPD_RESET_PANIC)) != 0,
                "the updater's own fault has its own text, distinct from a flight-program panic");
}

/* ===========================================================================
 *  6b. The recorder's newest session (the number in the log folder's name)
 * ===========================================================================*/

/* The flight recorder's sector magic, from the flight program's own codec. The
 * updater repeats it as UPD_FLOG_MAGIC so it needs none of the flight headers;
 * the two must be one number, or the folder name says session 0 for ever.   */
#include "flightlog_codec.h"
_Static_assert(UPD_FLOG_MAGIC == FLOG_MAGIC, "UPD_FLOG_MAGIC must equal flightlog_codec.h FLOG_MAGIC");

static void test_session_scan(void)
{
    printf("\n-- newest recorder session (upd_session_scan_*) --\n");
    upd_session_scan_t s;

    /* Nothing folded in: no recorder data, session 0. */
    upd_session_scan_init(&s);
    ASSERT_TRUE(upd_session_scan_result(&s) == 0u, "no header: session 0");

    /* Erased sectors (0xFFFFFFFF) and foreign magics carry no session. */
    upd_session_scan_add(&s, 0xFFFFFFFFu, 77u);
    upd_session_scan_add(&s, 0x31474C47u, 88u);       /* "GLG1": one bit off   */
    upd_session_scan_add(&s, 0u, 99u);
    ASSERT_TRUE(upd_session_scan_result(&s) == 0u, "erased, zero and foreign magics are ignored");

    /* Real headers: the highest boot id, whatever order the ring holds them in. */
    {
        const uint32_t ids[] = { 41u, 42u, 40u, 42u, 39u };
        upd_session_scan_init(&s);
        for (size_t i = 0; i < sizeof ids / sizeof ids[0]; ++i) {
            upd_session_scan_add(&s, FLOG_MAGIC, ids[i]);
        }
        ASSERT_TRUE(upd_session_scan_result(&s) == 42u, "the newest of 41, 42, 40, 42, 39 is 42");
    }

    /* Wrap-safe, as flightlog.c compares ((int32_t)(a - b) > 0): 3 is newer
     * than 0xFFFFFFFE after the counter wrapped, in either feeding order.     */
    upd_session_scan_init(&s);
    upd_session_scan_add(&s, FLOG_MAGIC, 0xFFFFFFFEu);
    upd_session_scan_add(&s, FLOG_MAGIC, 3u);
    bool fwd = upd_session_scan_result(&s) == 3u;
    upd_session_scan_init(&s);
    upd_session_scan_add(&s, FLOG_MAGIC, 3u);
    upd_session_scan_add(&s, FLOG_MAGIC, 0xFFFFFFFEu);
    bool rev = upd_session_scan_result(&s) == 3u;
    ASSERT_TRUE(fwd && rev, "after the 32-bit wrap, session 3 is newer than 0xFFFFFFFE");

    /* A first header is taken whatever its value, even one "older" than 0. */
    upd_session_scan_init(&s);
    upd_session_scan_add(&s, FLOG_MAGIC, 0x80000001u);
    ASSERT_TRUE(upd_session_scan_result(&s) == 0x80000001u, "the first real header is taken as it is");

    /* Foreign headers between real ones change nothing. */
    upd_session_scan_init(&s);
    upd_session_scan_add(&s, FLOG_MAGIC, 7u);
    upd_session_scan_add(&s, 0xFFFFFFFFu, 1000u);
    ASSERT_TRUE(upd_session_scan_result(&s) == 7u, "an erased sector after a real one changes nothing");

    /* NULL never crashes and reads as "no data". */
    upd_session_scan_init(NULL);
    upd_session_scan_add(NULL, FLOG_MAGIC, 5u);
    ASSERT_TRUE(upd_session_scan_result(NULL) == 0u, "NULL scan state: session 0, no crash");

    /* The number lands in the folder name exactly. */
    {
        const uint8_t mac[6] = { 0, 0, 0, 0x12, 0x34, 0x56 };
        char name[UPD_LOG_DIR_MAX];
        upd_session_scan_init(&s);
        upd_session_scan_add(&s, FLOG_MAGIC, 1234u);
        bool ok = upd_log_folder_name(mac, upd_session_scan_result(&s), 1, name, sizeof name);
        ASSERT_TRUE(ok && strcmp(name, "123456_S01234") == 0, "session 1234 names folder 123456_S01234");
    }
}

/* ===========================================================================
 *  6. The firmware decision
 * ===========================================================================*/

/** @brief All inputs good: the decision must be FLASH. */
static upd_fw_inputs_t good_inputs(void)
{
    upd_fw_inputs_t in;
    memset(&in, 0, sizeof in);
    in.logs_saved          = true;
    in.fw_present          = true;
    in.sha_present         = true;
    in.sha_parse           = UPD_SHAFILE_OK;
    in.image               = UPD_IMG_OK;
    in.hash_match          = true;
    in.same_as_installed   = false;
    in.ota_state           = UPD_SLOT_VALID;
    in.tried_since_power_on = false;
    return in;
}

/**
 * @brief The decision the contract asks for, written from upd_logic.h's gate
 *        list and DESIGN.md rule 1 (logs first), independent of the code.
 */
static upd_fw_decision_t contract_decision(const upd_fw_inputs_t *in)
{
    upd_fw_decision_t d;
    if (!in->fw_present)                 { d.action = UPD_ACT_NOTHING; d.why = UPD_WHY_NO_FIRMWARE_FILE; return d; }
    d.action = UPD_ACT_REFUSE;
    if (!in->logs_saved)                 { d.why = UPD_WHY_LOGS_NOT_SAVED; return d; }
    if (!in->sha_present)                { d.why = UPD_WHY_NO_SHA_FILE;    return d; }
    if (in->sha_parse != UPD_SHAFILE_OK) { d.why = UPD_WHY_SHA_FILE_BAD;   return d; }
    if (in->image != UPD_IMG_OK)         { d.why = UPD_WHY_IMAGE_BAD;      return d; }
    if (!in->hash_match)                 { d.why = UPD_WHY_HASH_MISMATCH;  return d; }
    if (in->same_as_installed && in->ota_state == UPD_SLOT_VALID) {
        d.action = UPD_ACT_ALREADY_INSTALLED; d.why = UPD_WHY_SAME_IMAGE; return d;
    }
    if (in->tried_since_power_on)        { d.why = UPD_WHY_ALREADY_TRIED;  return d; }
    d.action = UPD_ACT_FLASH;
    d.why    = UPD_WHY_NONE;
    return d;
}

/** @brief Make every input from gate @p g onwards as bad as it can be. */
static void spoil_from(upd_fw_inputs_t *in, int g)
{
    if (g <= 2) in->logs_saved = false;
    if (g <= 3) { in->sha_present = false; in->sha_parse = UPD_SHAFILE_BAD_HEX; }
    if (g <= 4) in->image = UPD_IMG_BAD_DIGEST;
    if (g <= 5) in->hash_match = false;
    if (g <= 6) { in->same_as_installed = true; in->ota_state = UPD_SLOT_VALID; }
    if (g <= 7) in->tried_since_power_on = true;
}

static void test_decide_gates(void)
{
    printf("\n-- upd_decide_firmware: each gate, in order --\n");
    upd_fw_inputs_t in;
    upd_fw_decision_t d;

    in = good_inputs();
    d = upd_decide_firmware(&in);
    ASSERT_TRUE(d.action == UPD_ACT_FLASH, "every check passed -> FLASH");

    /* Gate 1: no firmware file -> NOTHING, whatever else is set. */
    in = good_inputs();
    in.fw_present = false;
    spoil_from(&in, 2);
    d = upd_decide_firmware(&in);
    ASSERT_TRUE(d.action == UPD_ACT_NOTHING && d.why == UPD_WHY_NO_FIRMWARE_FILE,
                "gate 1: no firmware file -> NOTHING (later inputs not consulted)");
    in = good_inputs();
    in.fw_present = false;
    d = upd_decide_firmware(&in);
    ASSERT_TRUE(d.action == UPD_ACT_NOTHING, "gate 1: no firmware file with everything else good -> NOTHING");

    /* Gate 2: logs not saved -> REFUSE, even with a perfect image. */
    in = good_inputs();
    in.logs_saved = false;
    d = upd_decide_firmware(&in);
    ASSERT_TRUE(d.action == UPD_ACT_REFUSE && d.why == UPD_WHY_LOGS_NOT_SAVED,
                "gate 2: logs not saved, perfect image -> REFUSE (logs first)");
    in = good_inputs();
    spoil_from(&in, 2);
    d = upd_decide_firmware(&in);
    ASSERT_TRUE(d.why == UPD_WHY_LOGS_NOT_SAVED, "gate 2 decides before gates 3-7");

    /* Gate 3: no .sha256, or an unreadable one. */
    in = good_inputs();
    in.sha_present = false;
    d = upd_decide_firmware(&in);
    ASSERT_TRUE(d.action == UPD_ACT_REFUSE && d.why == UPD_WHY_NO_SHA_FILE, "gate 3: no .sha256 -> REFUSE");
    in = good_inputs();
    in.sha_present = false;
    in.sha_parse = UPD_SHAFILE_OK;   /* a stale parse result is not consulted */
    spoil_from(&in, 4);
    d = upd_decide_firmware(&in);
    ASSERT_TRUE(d.why == UPD_WHY_NO_SHA_FILE, "gate 3 (missing) decides before gates 4-7");
    {
        const upd_shafile_t bad[] = { UPD_SHAFILE_EMPTY, UPD_SHAFILE_NOT_ASCII, UPD_SHAFILE_BAD_HEX };
        bool all = true;
        for (size_t i = 0; i < 3; ++i) {
            in = good_inputs();
            in.sha_parse = bad[i];
            spoil_from(&in, 4);
            d = upd_decide_firmware(&in);
            all = all && d.action == UPD_ACT_REFUSE && d.why == UPD_WHY_SHA_FILE_BAD;
        }
        ASSERT_TRUE(all, "gate 3: empty, UTF-16 or bad-hex .sha256 -> REFUSE, before gates 4-7");
    }

    /* Gate 4: every image error refuses. */
    {
        bool all = true;
        for (int r = UPD_IMG_BAD_MAGIC; r <= UPD_IMG_TRAILING; ++r) {
            in = good_inputs();
            in.image = (upd_img_result_t)r;
            spoil_from(&in, 5);
            d = upd_decide_firmware(&in);
            if (d.action != UPD_ACT_REFUSE || d.why != UPD_WHY_IMAGE_BAD) {
                all = false;
                printf("        image result %d -> %s / %s\n", r, upd_action_text(d.action), upd_why_text(d.why));
            }
        }
        ASSERT_TRUE(all, "gate 4: each of the 13 image errors -> REFUSE, before gates 5-7");
    }

    /* Gate 5: SHA-256 mismatch. */
    in = good_inputs();
    in.hash_match = false;
    spoil_from(&in, 6);
    d = upd_decide_firmware(&in);
    ASSERT_TRUE(d.action == UPD_ACT_REFUSE && d.why == UPD_WHY_HASH_MISMATCH,
                "gate 5: hash mismatch -> REFUSE, before gates 6-7");

    /* Gate 6: the same bytes already confirmed in ota_0. */
    in = good_inputs();
    in.same_as_installed = true;
    in.ota_state = UPD_SLOT_VALID;
    in.tried_since_power_on = true;
    d = upd_decide_firmware(&in);
    ASSERT_TRUE(d.action == UPD_ACT_ALREADY_INSTALLED && d.why == UPD_WHY_SAME_IMAGE,
                "gate 6: same image, VALID -> ALREADY_INSTALLED, before gate 7");
    {
        /* Same bytes but not confirmed: writing again is allowed (gate 6 needs
         * VALID), so it falls through to gate 7 / FLASH.                      */
        bool all = true;
        for (int st = UPD_SLOT_NO_ENTRY; st <= UPD_SLOT_UNDEFINED; ++st) {
            if (st == UPD_SLOT_VALID) continue;
            in = good_inputs();
            in.same_as_installed = true;
            in.ota_state = (upd_slot_state_t)st;
            d = upd_decide_firmware(&in);
            all = all && d.action == UPD_ACT_FLASH;
        }
        ASSERT_TRUE(all, "gate 6: same image but not VALID -> FLASH");
    }

    /* Gate 7: written once already since power-on. */
    in = good_inputs();
    in.tried_since_power_on = true;
    d = upd_decide_firmware(&in);
    ASSERT_TRUE(d.action == UPD_ACT_REFUSE && d.why == UPD_WHY_ALREADY_TRIED,
                "gate 7: already tried since power-on -> REFUSE");
}

static void test_decide_sweep(void)
{
    printf("\n-- upd_decide_firmware: every input combination against the contract --\n");
    const upd_shafile_t parses[] = { UPD_SHAFILE_OK, UPD_SHAFILE_EMPTY, UPD_SHAFILE_NOT_ASCII, UPD_SHAFILE_BAD_HEX };
    unsigned long combos = 0, mismatches = 0, unsafe = 0;
    upd_fw_inputs_t in;
    /* 2 x 2 x 2 x 4 x 14 x 2 x 2 x 7 x 2 = 25,088 combinations. */
    for (int fw = 0; fw < 2; ++fw)
    for (int logs = 0; logs < 2; ++logs)
    for (int shp = 0; shp < 2; ++shp)
    for (size_t pi = 0; pi < 4; ++pi)
    for (int img = UPD_IMG_OK; img <= UPD_IMG_TRAILING; ++img)
    for (int hm = 0; hm < 2; ++hm)
    for (int same = 0; same < 2; ++same)
    for (int st = UPD_SLOT_NO_ENTRY; st <= UPD_SLOT_UNDEFINED; ++st)
    for (int tried = 0; tried < 2; ++tried) {
        memset(&in, 0, sizeof in);
        in.fw_present = fw; in.logs_saved = logs; in.sha_present = shp; in.sha_parse = parses[pi];
        in.image = (upd_img_result_t)img; in.hash_match = hm; in.same_as_installed = same;
        in.ota_state = (upd_slot_state_t)st; in.tried_since_power_on = tried;
        upd_fw_decision_t d = upd_decide_firmware(&in);
        upd_fw_decision_t c = contract_decision(&in);
        ++combos;
        if (d.action != c.action || d.why != c.why) {
            ++mismatches;
        }
        /* DESIGN.md rule 1 and the checks: FLASH only when everything holds. */
        if (d.action == UPD_ACT_FLASH &&
            !(fw && logs && shp && parses[pi] == UPD_SHAFILE_OK && img == UPD_IMG_OK && hm && !tried)) {
            ++unsafe;
        }
    }
    snprintf(g_msg, sizeof g_msg, "%lu combinations: %lu differ from the gate list", combos, mismatches);
    ASSERT_TRUE(mismatches == 0, g_msg);
    snprintf(g_msg, sizeof g_msg, "no combination flashes without saved logs and every check passed (%lu do)", unsafe);
    ASSERT_TRUE(unsafe == 0, g_msg);
}

/* ===========================================================================
 *  7. Texts: every value has words (they go into result.txt and the console)
 * ===========================================================================*/
static void test_texts(void)
{
    printf("\n-- texts for result.txt --\n");
    bool ok = true;
    for (int r = UPD_IMG_OK; r <= UPD_IMG_TRAILING; ++r) {
        const char *t = upd_img_result_text((upd_img_result_t)r);
        ok = ok && t != NULL && t[0] != '\0' && strcmp(t, "unknown image result") != 0;
    }
    ASSERT_TRUE(ok, "every image result has its own text");
    ok = true;
    for (int w = UPD_WHY_NONE; w <= UPD_WHY_ALREADY_TRIED; ++w) {
        const char *t = upd_why_text((upd_why_t)w);
        ok = ok && t != NULL && t[0] != '\0' && strcmp(t, "unknown reason") != 0;
    }
    ASSERT_TRUE(ok, "every refusal reason has its own text");
    ok = true;
    for (int a = UPD_ACT_NOTHING; a <= UPD_ACT_REFUSE; ++a) {
        const char *t = upd_action_text((upd_action_t)a);
        ok = ok && t != NULL && strcmp(t, "?") != 0;
    }
    for (int s = UPD_SLOT_NO_ENTRY; s <= UPD_SLOT_UNDEFINED; ++s) {
        const char *t = upd_slot_state_text((upd_slot_state_t)s);
        ok = ok && t != NULL && strcmp(t, "?") != 0;
    }
    ASSERT_TRUE(ok, "every action and slot state has its own text");
    /* Out-of-range values still return a string, never NULL. */
    ASSERT_TRUE(upd_img_result_text((upd_img_result_t)99) != NULL &&
                upd_why_text((upd_why_t)99) != NULL &&
                upd_action_text((upd_action_t)99) != NULL &&
                upd_slot_state_text((upd_slot_state_t)99) != NULL,
                "out-of-range values give a string, not NULL");
    /* The file names on the drive are the ones the README and checklist use. */
    ASSERT_TRUE(strcmp(UPD_DIR_NAME, "LIDARAGL") == 0 && strcmp(UPD_FW_FILE_NAME, "LidarAGL.bin") == 0 &&
                strcmp(UPD_SHA_FILE_NAME, "LidarAGL.bin.sha256") == 0 &&
                strcmp(UPD_LOGS_DIR_NAME, "LOGS") == 0 && strcmp(UPD_FLOG_FILE_NAME, "flightlog.bin") == 0 &&
                strcmp(UPD_NVS_FILE_NAME, "nvs.bin") == 0 && strcmp(UPD_SUMS_FILE_NAME, "checksums.sha256") == 0 &&
                strcmp(UPD_RESULT_FILE_NAME, "result.txt") == 0,
                "drive names match DESIGN.md 'On the drive'");
}

/* ===========================================================================
 *  8. Garbage in: NULLs and out-of-range values never crash or unlock a write
 * ===========================================================================*/
static void test_garbage_inputs(void)
{
    printf("\n-- garbage inputs --\n");
    uint8_t out[32];
    ASSERT_TRUE(upd_parse_sha256_file(NULL, 0, out) == UPD_SHAFILE_EMPTY, ".sha256 parse of NULL text: EMPTY");
    ASSERT_TRUE(upd_parse_sha256_file((const uint8_t *)HASH_LO, 64, NULL) != UPD_SHAFILE_OK,
                ".sha256 parse with no output buffer is never OK");

    /* A walker with no expectation has no room: nothing can pass. */
    {
        img_spec_t s = good_spec();
        size_t n = build_image(&s, g_img, IMG_CAP, NULL);
        upd_image_walk_t w;
        uint8_t sha[32];
        upd_image_walk_init(&w, NULL);
        upd_image_walk_feed(&w, g_img, n);
        ASSERT_TRUE(upd_image_walk_finish(&w, sha) != UPD_IMG_OK, "a walk with no expectation accepts nothing");
        ASSERT_TRUE(upd_image_walk_feed(NULL, g_img, n) != UPD_IMG_OK &&
                    upd_image_walk_finish(NULL, sha) != UPD_IMG_OK && upd_image_walk_length(NULL) == 0u,
                    "walk calls on a NULL walker report an error, not OK");
        /* A NULL file-hash buffer is allowed: the verdict still comes back. */
        upd_image_expect_t e = flight_expect();
        upd_image_walk_init(&w, &e);
        upd_image_walk_feed(&w, g_img, n);
        ASSERT_TRUE(upd_image_walk_finish(&w, NULL) == UPD_IMG_OK, "finish with no hash buffer still judges");
    }

    {
        char name[UPD_LOG_DIR_MAX];
        ASSERT_TRUE(!upd_log_folder_name(NULL, 1, 1, name, sizeof name), "folder name with no MAC is refused");
    }

    {
        upd_fw_decision_t d = upd_decide_firmware(NULL);
        ASSERT_TRUE(d.action != UPD_ACT_FLASH, "a NULL decision input never flashes");
    }

    /* Out-of-range reset kinds and states: rule 3 still holds, and a bad
     * image still waits rather than restarting into nothing.                  */
    {
        bool ok = true;
        const int resets[] = { -1, N_RESETS, 99 };
        const int states[] = { -1, N_STATES, 99 };
        for (size_t i = 0; i < 3; ++i) {
            for (int st = 0; st < N_STATES; ++st) {
                ok = ok && upd_boot_mode((upd_reset_kind_t)resets[i], (upd_slot_state_t)st, true) !=
                           UPD_MODE_NO_FLIGHT_PROGRAM;
            }
            ok = ok && upd_boot_mode(UPD_RESET_SOFTWARE, (upd_slot_state_t)states[i], true) !=
                       UPD_MODE_NO_FLIGHT_PROGRAM;
            ok = ok && upd_handoff_action((upd_slot_state_t)states[i], true) != UPD_HANDOFF_WAIT_FOR_DRIVE;
            ok = ok && upd_handoff_action((upd_slot_state_t)states[i], false) == UPD_HANDOFF_WAIT_FOR_DRIVE;
        }
        ASSERT_TRUE(ok, "out-of-range reset kinds and slot states keep rule 3");
        ASSERT_TRUE(upd_mode_text((upd_mode_t)99) != NULL && upd_reset_kind_text((upd_reset_kind_t)99) != NULL &&
                    upd_handoff_text((upd_handoff_t)99) != NULL, "out-of-range texts are strings, not NULL");
    }
}

/* ===========================================================================
 *  main
 * ===========================================================================*/
int main(void)
{
    printf("== USB-drive updater logic (upd_logic.c) ==\n");
    test_sha256_fips();
    test_sha256_boundaries();
    test_sha_file();
    test_walk_good();
    test_walk_errors();
    test_walk_truncation_every_byte();
    test_walk_after_error();
    test_real_image();
    test_folder_names();
    test_boot_mode_rows();
    test_boot_mode_rule3();
    test_boot_mode_updater_fault();
    test_session_scan();
    test_decide_gates();
    test_decide_sweep();
    test_texts();
    test_garbage_inputs();
    TEST_SUMMARY();
    return TEST_EXIT_CODE();
}
