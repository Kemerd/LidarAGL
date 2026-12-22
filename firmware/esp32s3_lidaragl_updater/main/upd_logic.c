/**
 * @file    upd_logic.c
 * @brief   LidarAGL USB-drive updater: the pure logic. See upd_logic.h.
 *
 * @details No ESP-IDF header is included here: the same file builds into the
 *          updater app and into the host test suite.
 */
#include "upd_logic.h"

#include <stdio.h>
#include <string.h>

/* ===========================================================================
 *  SHA-256, FIPS 180-4 section 6.2. Plain C, byte-order independent (the
 *  message words are assembled big-endian from bytes). Checked against the
 *  FIPS 180-2 Appendix B vectors in the host tests.
 * ===========================================================================*/
static const uint32_t K256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

#define ROR32(x, n) (((x) >> (n)) | ((x) << (32u - (n))))

static void sha256_block(upd_sha256_t *s, const uint8_t *p)
{
    uint32_t w[64];
    for (unsigned i = 0; i < 16; ++i) {
        w[i] = ((uint32_t)p[4 * i] << 24) | ((uint32_t)p[4 * i + 1] << 16) |
               ((uint32_t)p[4 * i + 2] << 8) | (uint32_t)p[4 * i + 3];
    }
    for (unsigned i = 16; i < 64; ++i) {
        uint32_t s0 = ROR32(w[i - 15], 7) ^ ROR32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR32(w[i - 2], 17) ^ ROR32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3];
    uint32_t e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7];
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t S1 = ROR32(e, 6) ^ ROR32(e, 11) ^ ROR32(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = h + S1 + ch + K256[i] + w[i];
        uint32_t S0 = ROR32(a, 2) ^ ROR32(a, 13) ^ ROR32(a, 22);
        uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + mj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d;
    s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}

void upd_sha256_init(upd_sha256_t *s)
{
    /* FIPS 180-4 section 5.3.3: the initial hash value H(0). */
    static const uint32_t H0[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
    };
    if (s == NULL) {
        return;
    }
    memcpy(s->h, H0, sizeof H0);
    s->total = 0;
    s->fill  = 0;
}

void upd_sha256_update(upd_sha256_t *s, const void *data, size_t n)
{
    const uint8_t *p = (const uint8_t *)data;
    /* Nothing to hash, or nowhere to hash it: leave the state as it is. */
    if (s == NULL || p == NULL || n == 0u) {
        return;
    }
    s->total += n;
    if (s->fill > 0) {
        size_t take = 64u - s->fill;
        if (take > n) {
            take = n;
        }
        memcpy(s->block + s->fill, p, take);
        s->fill += take;
        p += take;
        n -= take;
        if (s->fill < 64u) {
            return;
        }
        sha256_block(s, s->block);
        s->fill = 0;
    }
    while (n >= 64u) {
        sha256_block(s, p);
        p += 64;
        n -= 64;
    }
    if (n > 0) {
        memcpy(s->block, p, n);
        s->fill = n;
    }
}

void upd_sha256_final(upd_sha256_t *s, uint8_t out[UPD_SHA256_LEN])
{
    if (s == NULL || out == NULL) {
        return;
    }
    /* FIPS 180-4 section 5.1.1: a 1 bit, zeros, then the bit length (64-bit BE). */
    uint64_t bits = s->total * 8u;
    s->block[s->fill++] = 0x80u;
    if (s->fill > 56u) {
        memset(s->block + s->fill, 0, 64u - s->fill);
        sha256_block(s, s->block);
        s->fill = 0;
    }
    memset(s->block + s->fill, 0, 56u - s->fill);
    for (unsigned i = 0; i < 8; ++i) {
        s->block[56 + i] = (uint8_t)(bits >> (56u - 8u * i));
    }
    sha256_block(s, s->block);
    for (unsigned i = 0; i < 8; ++i) {
        out[4 * i]     = (uint8_t)(s->h[i] >> 24);
        out[4 * i + 1] = (uint8_t)(s->h[i] >> 16);
        out[4 * i + 2] = (uint8_t)(s->h[i] >> 8);
        out[4 * i + 3] = (uint8_t)(s->h[i]);
    }
}

void upd_hex(const uint8_t *in, size_t n, char *out)
{
    static const char digits[] = "0123456789abcdef";
    if (out == NULL) {
        return;
    }
    if (in == NULL) {
        n = 0;
    }
    for (size_t i = 0; i < n; ++i) {
        out[2 * i]     = digits[in[i] >> 4];
        out[2 * i + 1] = digits[in[i] & 0x0Fu];
    }
    out[2 * n] = '\0';
}

/* ===========================================================================
 *  The .sha256 file
 * ===========================================================================*/
static int hex_value(uint8_t c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool is_space(uint8_t c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

upd_shafile_t upd_parse_sha256_file(const uint8_t *text, size_t n, uint8_t out[UPD_SHA256_LEN])
{
    size_t i = 0;
    if (out == NULL) {
        return UPD_SHAFILE_BAD_HEX;
    }
    if (text == NULL || n == 0u) {
        return UPD_SHAFILE_EMPTY;
    }
    /* A UTF-16 file (PowerShell 5's Out-File default writes FF FE) or any NUL
     * is not the ASCII the README asks for: say so instead of "bad hex".      */
    if (n >= 2 && ((text[0] == 0xFFu && text[1] == 0xFEu) || (text[0] == 0xFEu && text[1] == 0xFFu))) {
        return UPD_SHAFILE_NOT_ASCII;
    }
    for (size_t k = 0; k < n; ++k) {
        if (text[k] == 0u) {
            return UPD_SHAFILE_NOT_ASCII;
        }
    }
    /* UTF-8 byte-order mark (Notepad's "UTF-8 with BOM"). */
    if (n >= 3 && text[0] == 0xEFu && text[1] == 0xBBu && text[2] == 0xBFu) {
        i = 3;
    }
    while (i < n && is_space(text[i])) {
        ++i;
    }
    if (i == n) {
        return UPD_SHAFILE_EMPTY;
    }
    if (n - i < 2u * UPD_SHA256_LEN) {
        return UPD_SHAFILE_BAD_HEX;
    }
    for (size_t b = 0; b < UPD_SHA256_LEN; ++b) {
        int hi = hex_value(text[i + 2 * b]);
        int lo = hex_value(text[i + 2 * b + 1]);
        if (hi < 0 || lo < 0) {
            return UPD_SHAFILE_BAD_HEX;
        }
        out[b] = (uint8_t)((hi << 4) | lo);
    }
    i += 2u * UPD_SHA256_LEN;
    /* The hash must end there: a 65th hex digit means it was not a SHA-256. */
    if (i < n && !is_space(text[i])) {
        return UPD_SHAFILE_BAD_HEX;
    }
    return UPD_SHAFILE_OK;
}

/* ===========================================================================
 *  ESP application image walk
 * ===========================================================================*/
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/*  esp_image_header_t byte offsets (esp_app_format.h): magic 0, segment_count 1,
 *  spi_mode 2, spi_speed/size 3, entry_addr 4, wp_pin 8, spi_pin_drv 9..11,
 *  chip_id 12 (u16), min_chip_rev 14, min_chip_rev_full 15 (u16),
 *  max_chip_rev_full 17 (u16), reserved 19..22, hash_appended 23.            */
#define HDR_OFF_SEGCOUNT  1u
#define HDR_OFF_CHIP_ID   12u
#define HDR_OFF_MIN_REV   15u
#define HDR_OFF_MAX_REV   17u
#define HDR_OFF_HASH_APP  23u
/*  A revision field that is 0 or 0xFFFF sets no bound (as IS_FIELD_SET in
 *  bootloader_support treats an unset field).                                */
#define REV_FIELD_SET(v)  ((v) != 0u && (v) != 0xFFFFu)

void upd_image_walk_init(upd_image_walk_t *w, const upd_image_expect_t *exp)
{
    if (w == NULL) {
        return;
    }
    memset(w, 0, sizeof *w);
    /* Without an expectation (or a project name) nothing can be accepted:
     * max_len 0 makes the walk refuse the image as too big.                 */
    if (exp != NULL) {
        w->exp = *exp;
    }
    if (w->exp.project_name == NULL) {
        w->exp.project_name = UPD_FLIGHT_PROJECT_NAME;
        w->exp.max_len      = 0u;
    }
    w->state    = UPD_WALK_HEADER;
    w->err      = UPD_IMG_OK;
    w->checksum = UPD_IMG_CHECKSUM_SEED;
    upd_sha256_init(&w->sha);
}

static upd_img_result_t check_header(upd_image_walk_t *w)
{
    const uint8_t *h = w->hdr;
    if (h[0] != UPD_IMG_MAGIC) {
        return UPD_IMG_BAD_MAGIC;
    }
    if (rd16(h + HDR_OFF_CHIP_ID) != w->exp.chip_id) {
        return UPD_IMG_WRONG_CHIP;
    }
    uint16_t min_rev = rd16(h + HDR_OFF_MIN_REV);
    uint16_t max_rev = rd16(h + HDR_OFF_MAX_REV);
    if ((REV_FIELD_SET(min_rev) && w->exp.chip_rev_full < min_rev) ||
        (REV_FIELD_SET(max_rev) && w->exp.chip_rev_full > max_rev)) {
        return UPD_IMG_CHIP_REV;
    }
    unsigned nseg = h[HDR_OFF_SEGCOUNT];
    if (nseg == 0u || nseg > UPD_IMG_MAX_SEGMENTS) {
        return UPD_IMG_BAD_SEGMENTS;
    }
    if (h[HDR_OFF_HASH_APP] != 1u) {
        return UPD_IMG_NO_DIGEST;
    }
    w->seg_count = nseg;
    return UPD_IMG_OK;
}

static upd_img_result_t check_app_desc(const upd_image_walk_t *w)
{
    if (w->app_desc_fill < 80u || rd32(w->app_desc) != UPD_APP_DESC_MAGIC) {
        return UPD_IMG_NO_APP_DESC;
    }
    char name[33];
    memcpy(name, w->app_desc + 48, 32);
    name[32] = '\0';
    if (strcmp(name, w->exp.project_name) != 0) {
        return UPD_IMG_WRONG_PROJECT;
    }
    return UPD_IMG_OK;
}

/*  Called when every segment has been read: the image continues with zero
 *  padding up to a 16-byte boundary whose last byte is the checksum.         */
static void enter_pad(upd_image_walk_t *w)
{
    w->pad_end = (w->pos + 1u + 15u) & ~(uint64_t)15u;
    w->state   = UPD_WALK_PAD;
    if (w->pad_end + UPD_SHA256_LEN > w->exp.max_len) {
        w->err = UPD_IMG_TOO_BIG;
    }
}

/*  Consume @p take bytes of the current chunk into the running file hash. Every
 *  state hashes exactly the bytes it consumed, so the hash always stands at
 *  w->pos and a copy taken at pad_end is the digest of [0, pad_end).          */
static void consume(upd_image_walk_t *w, const uint8_t *p, size_t take)
{
    upd_sha256_update(&w->sha, p, take);
    w->pos += take;
}

upd_img_result_t upd_image_walk_feed(upd_image_walk_t *w, const uint8_t *data, size_t n)
{
    size_t i = 0;
    if (w == NULL) {
        return UPD_IMG_TRUNCATED;
    }
    if (data == NULL || n == 0u) {
        return w->err;
    }
    while (i < n && w->err == UPD_IMG_OK) {
        switch (w->state) {
        case UPD_WALK_HEADER: {
            size_t take = UPD_IMG_HEADER_LEN - w->fill;
            if (take > n - i) {
                take = n - i;
            }
            memcpy(w->hdr + w->fill, data + i, take);
            consume(w, data + i, take);
            w->fill += take;
            i += take;
            if (w->fill == UPD_IMG_HEADER_LEN) {
                w->fill  = 0;
                w->err   = check_header(w);
                w->state = UPD_WALK_SEG_HDR;
            }
            break;
        }
        case UPD_WALK_SEG_HDR: {
            size_t take = UPD_IMG_SEG_HDR_LEN - w->fill;
            if (take > n - i) {
                take = n - i;
            }
            memcpy(w->seg_hdr + w->fill, data + i, take);
            consume(w, data + i, take);
            w->fill += take;
            i += take;
            if (w->fill < UPD_IMG_SEG_HDR_LEN) {
                break;
            }
            w->fill = 0;
            uint32_t len = rd32(w->seg_hdr + 4);   /* data_len; load_addr is not judged */
            if ((len % 4u) != 0u) {
                /* esp_image_format.c process_segment: "unaligned segment length". */
                w->err = UPD_IMG_SEG_UNALIGNED;
            } else if (w->pos + (uint64_t)len > w->exp.max_len) {
                w->err = UPD_IMG_TOO_BIG;
            } else if (len == 0u && w->seg_index == 0u) {
                w->err = UPD_IMG_NO_APP_DESC;      /* no room for esp_app_desc_t */
            } else if (len == 0u) {
                if (++w->seg_index == w->seg_count) {
                    enter_pad(w);
                }
            } else {
                w->seg_left = len;
                w->state    = UPD_WALK_SEG_DATA;
            }
            break;
        }
        case UPD_WALK_SEG_DATA: {
            size_t take = n - i;
            if (take > w->seg_left) {
                take = w->seg_left;
            }
            /* The first segment starts with esp_app_desc_t: keep its head, and
             * judge the project name as soon as it is in, not a megabyte later. */
            if (w->seg_index == 0u && !w->app_desc_checked) {
                size_t cap = UPD_APP_DESC_CAPTURE - w->app_desc_fill;
                if (cap > take) {
                    cap = take;
                }
                memcpy(w->app_desc + w->app_desc_fill, data + i, cap);
                w->app_desc_fill += cap;
                if (w->app_desc_fill == UPD_APP_DESC_CAPTURE || cap == w->seg_left) {
                    w->app_desc_checked = true;
                    w->err = check_app_desc(w);
                }
            }
            for (size_t k = 0; k < take; ++k) {
                w->checksum ^= data[i + k];
            }
            consume(w, data + i, take);
            i += take;
            w->seg_left -= (uint32_t)take;
            if (w->err == UPD_IMG_OK && w->seg_left == 0u) {
                if (++w->seg_index == w->seg_count) {
                    enter_pad(w);
                } else {
                    w->state = UPD_WALK_SEG_HDR;
                }
            }
            break;
        }
        case UPD_WALK_PAD: {
            size_t take = n - i;
            if ((uint64_t)take > w->pad_end - w->pos) {
                take = (size_t)(w->pad_end - w->pos);
            }
            consume(w, data + i, take);
            i += take;
            if (w->pos == w->pad_end) {
                w->stored_checksum = data[i - 1];
                if (w->stored_checksum != w->checksum) {
                    w->err = UPD_IMG_BAD_CHECKSUM;
                    break;
                }
                /* The hash stands exactly at pad_end: finish a copy of it. */
                upd_sha256_t prefix = w->sha;
                upd_sha256_final(&prefix, w->digest_calc);
                w->digest_fill = 0;
                w->state = UPD_WALK_DIGEST;
            }
            break;
        }
        case UPD_WALK_DIGEST: {
            size_t take = UPD_SHA256_LEN - w->digest_fill;
            if (take > n - i) {
                take = n - i;
            }
            memcpy(w->digest_stored + w->digest_fill, data + i, take);
            consume(w, data + i, take);
            w->digest_fill += take;
            i += take;
            if (w->digest_fill == UPD_SHA256_LEN) {
                w->state = UPD_WALK_DONE;
                if (memcmp(w->digest_stored, w->digest_calc, UPD_SHA256_LEN) != 0) {
                    w->err = UPD_IMG_BAD_DIGEST;
                }
            }
            break;
        }
        case UPD_WALK_DONE:
        default:
            /* esptool writes the image and nothing after it; bytes past the
             * digest mean this is not the file that was built.               */
            w->err = UPD_IMG_TRAILING;
            break;
        }
    }
    /* After an error the rest is still hashed, so the file SHA-256 reported in
     * result.txt is the SHA-256 of the whole file whatever was wrong with it. */
    if (i < n) {
        consume(w, data + i, n - i);
    }
    return w->err;
}

upd_img_result_t upd_image_walk_finish(upd_image_walk_t *w, uint8_t file_sha[UPD_SHA256_LEN])
{
    if (w == NULL) {
        return UPD_IMG_TRUNCATED;
    }
    upd_sha256_t copy = w->sha;
    if (file_sha != NULL) {
        upd_sha256_final(&copy, file_sha);
    }
    if (w->err == UPD_IMG_OK && w->state != UPD_WALK_DONE) {
        w->err = UPD_IMG_TRUNCATED;
    }
    return w->err;
}

uint32_t upd_image_walk_length(const upd_image_walk_t *w)
{
    if (w == NULL) {
        return 0u;
    }
    return (w->state == UPD_WALK_DONE) ? (uint32_t)(w->pad_end + UPD_SHA256_LEN) : 0u;
}

void upd_image_walk_version(const upd_image_walk_t *w, char *out, size_t n)
{
    if (out == NULL || n == 0) {
        return;
    }
    out[0] = '\0';
    if (w == NULL) {
        return;
    }
    if (w->app_desc_fill < 48u || rd32(w->app_desc) != UPD_APP_DESC_MAGIC) {
        return;
    }
    size_t len = 0;
    while (len < 32u && len + 1u < n && w->app_desc[16 + len] != 0u) {
        uint8_t c = w->app_desc[16 + len];
        out[len++] = (c >= 0x20u && c < 0x7Fu) ? (char)c : '?';
    }
    out[len] = '\0';
}

const char *upd_img_result_text(upd_img_result_t r)
{
    switch (r) {
    case UPD_IMG_OK:            return "image OK";
    case UPD_IMG_BAD_MAGIC:     return "not an ESP32 program image (first byte is not 0xE9)";
    case UPD_IMG_WRONG_CHIP:    return "built for another chip than the ESP32-S3";
    case UPD_IMG_CHIP_REV:      return "built for a chip revision this unit is not";
    case UPD_IMG_BAD_SEGMENTS:  return "segment count is 0 or above 16";
    case UPD_IMG_NO_DIGEST:     return "image carries no SHA-256 digest";
    case UPD_IMG_SEG_UNALIGNED: return "a segment length is not a multiple of 4";
    case UPD_IMG_NO_APP_DESC:   return "no application description in the first segment";
    case UPD_IMG_WRONG_PROJECT: return "not the LidarAGL flight program (project name differs)";
    case UPD_IMG_TOO_BIG:       return "larger than the flight-program slot";
    case UPD_IMG_BAD_CHECKSUM:  return "checksum byte does not match the image";
    case UPD_IMG_BAD_DIGEST:    return "appended SHA-256 does not match the image";
    case UPD_IMG_TRUNCATED:     return "file ends before the image does (truncated)";
    case UPD_IMG_TRAILING:      return "file goes on after the image ends";
    }
    return "unknown image result";
}

/* ===========================================================================
 *  The log folder name
 * ===========================================================================*/
bool upd_log_folder_name(const uint8_t mac[6], uint32_t session, unsigned attempt,
                         char *out, size_t n)
{
    if (attempt == 0u || attempt > 9999u || out == NULL || mac == NULL || n == 0u) {
        return false;
    }
    /* Sessions above 99999 keep all their digits (%05 is a minimum width). */
    int w;
    if (attempt == 1u) {
        w = snprintf(out, n, "%02X%02X%02X_S%05lu", mac[3], mac[4], mac[5],
                     (unsigned long)session);
    } else {
        w = snprintf(out, n, "%02X%02X%02X_S%05lu_%u", mac[3], mac[4], mac[5],
                     (unsigned long)session, attempt);
    }
    return w > 0 && (size_t)w < n;
}

/* ===========================================================================
 *  The boot mode
 * ===========================================================================*/
upd_mode_t upd_boot_mode(upd_reset_kind_t reset, upd_slot_state_t ota_state, bool ota_image_ok)
{
    /*  Power-on: the bootloader started this updater without reading otadata.
     *  Look for a drive, then let the hand-over decide (it checks the image).  */
    if (reset == UPD_RESET_POWER_ON) {
        return UPD_MODE_SESSION_THEN_HANDOFF;
    }
    /*  Not a power-on: the bootloader's normal choice (otadata with rollback)
     *  landed here. Without a flight program that verifies there is nothing to
     *  hand over to, so this is the one case where the updater stays.         */
    if (!ota_image_ok) {
        return UPD_MODE_NO_FLIGHT_PROGRAM;
    }
    /*  Blank otadata and a good ota_0: the first boot after a cable flash.    */
    if (ota_state == UPD_SLOT_NO_ENTRY) {
        return UPD_MODE_FIRST_INSTALL;
    }
    /*  Any entry (ABORTED/INVALID/PENDING after a restart before confirmation,
     *  or a state the bootloader should have booted): never stay. A panic or a
     *  watchdog gets a short look so a crashing program's logs can be fetched;
     *  a software restart, a brownout or anything else hands over at once.    */
    if (reset == UPD_RESET_PANIC || reset == UPD_RESET_WATCHDOG) {
        return UPD_MODE_LOOK_THEN_HANDOFF;
    }
    /*  UPD_RESET_UPDATER_FAULT lands here too: the crash was the updater's own
     *  while it had a drive, so it does not look again before a power cycle.  */
    return UPD_MODE_HANDOFF_NOW;
}

/* ===========================================================================
 *  The recorder's newest session
 * ===========================================================================*/
void upd_session_scan_init(upd_session_scan_t *s)
{
    if (s == NULL) {
        return;
    }
    s->have   = false;
    s->newest = 0u;
}

void upd_session_scan_add(upd_session_scan_t *s, uint32_t magic, uint32_t boot_id)
{
    /* Unused, erased (0xFFFFFFFF) or foreign sectors carry no session. */
    if (s == NULL || magic != UPD_FLOG_MAGIC) {
        return;
    }
    /* Same comparison as flightlog.c's resume scan, so the two agree. */
    if (!s->have || (int32_t)(boot_id - s->newest) > 0) {
        s->newest = boot_id;
    }
    s->have = true;
}

uint32_t upd_session_scan_result(const upd_session_scan_t *s)
{
    if (s == NULL || !s->have) {
        return 0u;
    }
    return s->newest;
}

upd_handoff_t upd_handoff_action(upd_slot_state_t ota_state, bool ota_image_ok)
{
    /*  Nothing that verifies: restarting would only land here again.          */
    if (!ota_image_ok) {
        return UPD_HANDOFF_WAIT_FOR_DRIVE;
    }
    /*  Confirmed: the bootloader picks it on its own; write nothing.          */
    if (ota_state == UPD_SLOT_VALID) {
        return UPD_HANDOFF_RESTART;
    }
    /*  NEW, PENDING, ABORTED, INVALID, UNDEFINED or no entry: select it again
     *  (a fresh NEW entry), so the bootloader boots it and rollback stays on. */
    return UPD_HANDOFF_SELECT_AND_RESTART;
}

/* ===========================================================================
 *  The firmware decision
 * ===========================================================================*/
upd_fw_decision_t upd_decide_firmware(const upd_fw_inputs_t *in)
{
    upd_fw_decision_t d = { UPD_ACT_REFUSE, UPD_WHY_NONE };
    /* No inputs at all: nothing is known, so nothing is written. */
    if (in == NULL) {
        d.action = UPD_ACT_NOTHING;
        d.why    = UPD_WHY_NO_FIRMWARE_FILE;
        return d;
    }
    if (!in->fw_present) {
        d.action = UPD_ACT_NOTHING;
        d.why    = UPD_WHY_NO_FIRMWARE_FILE;
    } else if (!in->logs_saved) {
        d.why = UPD_WHY_LOGS_NOT_SAVED;
    } else if (!in->sha_present) {
        d.why = UPD_WHY_NO_SHA_FILE;
    } else if (in->sha_parse != UPD_SHAFILE_OK) {
        d.why = UPD_WHY_SHA_FILE_BAD;
    } else if (in->image != UPD_IMG_OK) {
        d.why = UPD_WHY_IMAGE_BAD;
    } else if (!in->hash_match) {
        d.why = UPD_WHY_HASH_MISMATCH;
    } else if (in->same_as_installed && in->ota_state == UPD_SLOT_VALID) {
        d.action = UPD_ACT_ALREADY_INSTALLED;
        d.why    = UPD_WHY_SAME_IMAGE;
    } else if (in->tried_since_power_on) {
        d.why = UPD_WHY_ALREADY_TRIED;
    } else {
        d.action = UPD_ACT_FLASH;
    }
    return d;
}

const char *upd_why_text(upd_why_t why)
{
    switch (why) {
    case UPD_WHY_NONE:             return "-";
    case UPD_WHY_NO_FIRMWARE_FILE: return "no " UPD_DIR_NAME "/" UPD_FW_FILE_NAME " on the drive";
    case UPD_WHY_LOGS_NOT_SAVED:   return "the logs were not saved and verified, so nothing is flashed";
    case UPD_WHY_NO_SHA_FILE:      return "no " UPD_DIR_NAME "/" UPD_SHA_FILE_NAME " beside the firmware";
    case UPD_WHY_SHA_FILE_BAD:     return UPD_SHA_FILE_NAME " does not start with a 64-digit SHA-256";
    case UPD_WHY_IMAGE_BAD:        return "the firmware file is not a good LidarAGL image";
    case UPD_WHY_HASH_MISMATCH:    return "the firmware's SHA-256 differs from " UPD_SHA_FILE_NAME;
    case UPD_WHY_SAME_IMAGE:       return "this exact image is already installed and confirmed";
    case UPD_WHY_ALREADY_TRIED:    return "this image was already written once since power-on; power-cycle to retry";
    }
    return "unknown reason";
}

const char *upd_action_text(upd_action_t a)
{
    switch (a) {
    case UPD_ACT_NOTHING:           return "NOTHING";
    case UPD_ACT_FLASH:             return "FLASH";
    case UPD_ACT_ALREADY_INSTALLED: return "ALREADY INSTALLED";
    case UPD_ACT_REFUSE:            return "REFUSED";
    }
    return "?";
}

const char *upd_slot_state_text(upd_slot_state_t s)
{
    switch (s) {
    case UPD_SLOT_NO_ENTRY:  return "no otadata entry";
    case UPD_SLOT_NEW:       return "new (not yet booted)";
    case UPD_SLOT_PENDING:   return "pending verify (booted, not confirmed)";
    case UPD_SLOT_VALID:     return "valid (confirmed)";
    case UPD_SLOT_INVALID:   return "invalid";
    case UPD_SLOT_ABORTED:   return "aborted (rolled back)";
    case UPD_SLOT_UNDEFINED: return "undefined";
    }
    return "?";
}

const char *upd_mode_text(upd_mode_t m)
{
    switch (m) {
    case UPD_MODE_SESSION_THEN_HANDOFF: return "power-on: look for a drive, then start the flight program";
    case UPD_MODE_FIRST_INSTALL:        return "first boot after a cable flash: select the flight program";
    case UPD_MODE_HANDOFF_NOW:          return "restart before confirmation: start the flight program again now";
    case UPD_MODE_LOOK_THEN_HANDOFF:    return "crash before confirmation: look for a drive for 10 s, then start the flight program";
    case UPD_MODE_NO_FLIGHT_PROGRAM:    return "no flight program that verifies: waiting for a drive";
    }
    return "?";
}

const char *upd_reset_kind_text(upd_reset_kind_t r)
{
    switch (r) {
    case UPD_RESET_POWER_ON: return "power-on";
    case UPD_RESET_SOFTWARE: return "software restart";
    case UPD_RESET_BROWNOUT: return "brownout";
    case UPD_RESET_PANIC:    return "panic";
    case UPD_RESET_WATCHDOG: return "watchdog";
    case UPD_RESET_OTHER:    return "other reset";
    case UPD_RESET_UPDATER_FAULT: return "the updater's own panic or watchdog while using USB";
    }
    return "?";
}

const char *upd_handoff_text(upd_handoff_t h)
{
    switch (h) {
    case UPD_HANDOFF_RESTART:            return "restart into the confirmed flight program";
    case UPD_HANDOFF_SELECT_AND_RESTART: return "select the flight program again, then restart";
    case UPD_HANDOFF_WAIT_FOR_DRIVE:     return "the flight program does not verify: wait for a drive";
    }
    return "?";
}
