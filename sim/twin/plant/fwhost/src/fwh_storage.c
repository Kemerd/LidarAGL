/**
 * @file    fwh_storage.c
 * @brief   Non-volatile storage that survives every reset: the NVS key/value
 *          store (nvs.h API semantics) and the `flightlog` flash partition
 *          (NOR semantics).
 *
 * @details NVS (ESP-IDF 6.0.3 nvs_flash): names up to 15 characters; a get
 *          with the wrong type is ESP_ERR_NVS_NOT_FOUND (items are looked up
 *          by key AND type); a set replaces any item with the same key; a blob
 *          get into a short buffer is ESP_ERR_NVS_INVALID_LENGTH and reports the
 *          needed size; nvs_commit is immediate. The page format, wear levelling
 *          and capacity are not modelled (README, open items).
 *
 *          Flash: the partition table is the firmware's own partitions.csv,
 *          turned into fwh_partitions.h at configure time (cmake/partitions.cmake):
 *          v1.70's updater layout in this tree, v1.65's at tag pre-nihil. Every
 *          DATA partition except `nvs` is backed by bytes (`flightlog`, and on
 *          v1.70 `otadata`; `phy_init` too, which nothing touches). They start
 *          erased (0xFF, a factory-fresh or erase-flash'd chip); otadata is then
 *          given its field state by src/fwh_ota.c. Program can only clear bits
 *          (new = old AND data); erase sets 4 KiB sectors to 0xFF. Operations
 *          take zero virtual time (README, open items).
 *
 *          Fault: fwh_flash_fail() makes the next N program/erase calls on one
 *          partition return ESP_ERR_FLASH_OP_FAIL (spi_flash_mmap.h, the code
 *          esp_flash returns for a failed chip operation) without changing a
 *          byte, so a test can reach the firmware's write-failure paths.
 */
#include <stdlib.h>
#include <string.h>

#include "fwh_internal.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "nvs.h"
#include "nvs_flash.h"

/* ==========================================================================
 *  Partition table (the firmware's partitions.csv, generated at configure)
 * ========================================================================== */

#include "fwh_partitions.h"   /* s_parts[], FWH_PARTITION_COUNT, FWH_PARTITIONS_CSV */

/** Bytes of each backed partition (heap, survive resets, freed at destroy);
 *  NULL for app partitions and `nvs`, which have no raw access here.        */
static uint8_t *s_back[FWH_PARTITION_COUNT];
/** Program/erase calls still to fail on each partition (fwh_flash_fail).   */
static uint32_t s_fail_ops[FWH_PARTITION_COUNT];
/** Index of `flightlog` in s_parts (the recorder's FLOG_PARTITION_LABEL).  */
static int      s_flog_index = -1;

/** @brief  Index of @p p in the table, or -1 for a pointer that is not ours. */
static int part_index(const esp_partition_t *p)
{
    for (int i = 0; i < FWH_PARTITION_COUNT; ++i) {
        if (p == &s_parts[i]) {
            return i;
        }
    }
    return -1;
}

/** @brief  Is this partition backed by bytes? (DATA and not nvs) */
static bool part_backed(int i)
{
    return s_parts[i].type == ESP_PARTITION_TYPE_DATA &&
           s_parts[i].subtype != ESP_PARTITION_SUBTYPE_DATA_NVS;
}

/* ==========================================================================
 *  NVS model
 * ========================================================================== */

/** Item types (nvs.h nvs_type_t values). */
typedef enum {
    NVS_TYPE_U8   = 0x01,
    NVS_TYPE_I8   = 0x11,
    NVS_TYPE_U16  = 0x02,
    NVS_TYPE_BLOB = 0x42,
} nvs_item_type_t;

#define NVS_MAX_ITEMS     128
#define NVS_MAX_BLOB      4000u       /* single-page blob bound, conservative */
#define NVS_MAX_HANDLES   32

typedef struct {
    bool     used;
    char     ns[NVS_NS_NAME_MAX_SIZE];
    char     key[NVS_KEY_NAME_MAX_SIZE];
    uint8_t  type;
    uint32_t len;
    uint8_t  data[NVS_MAX_BLOB];
} nvs_item_t;

typedef struct {
    bool            used;
    char            ns[NVS_NS_NAME_MAX_SIZE];
    nvs_open_mode_t mode;
} nvs_handle_rec_t;

/** Persistent items + the per-boot driver state. */
static struct {
    nvs_item_t      *items;           /**< NVS_MAX_ITEMS, heap                */
    char             namespaces[32][NVS_NS_NAME_MAX_SIZE];
    int              n_ns;
    bool             initialized;     /**< nvs_flash_init() this boot          */
    nvs_handle_rec_t handles[NVS_MAX_HANDLES];
} N;

/** @brief  Valid NVS name: non-NULL, non-empty, at most 15 characters. */
static esp_err_t name_check(const char *name, bool is_key)
{
    if (name == NULL || name[0] == '\0') {
        return ESP_ERR_NVS_INVALID_NAME;
    }
    if (strlen(name) > NVS_KEY_NAME_MAX_SIZE - 1u) {
        return is_key ? ESP_ERR_NVS_KEY_TOO_LONG : ESP_ERR_NVS_INVALID_NAME;
    }
    return ESP_OK;
}

/** @brief  Resolve a handle; NULL when invalid. */
static nvs_handle_rec_t *handle_get(nvs_handle_t h)
{
    if (h == 0u || h > NVS_MAX_HANDLES || !N.handles[h - 1u].used) {
        return NULL;
    }
    return &N.handles[h - 1u];
}

/** @brief  Find an item by namespace + key (+ type when @p type != 0). */
static nvs_item_t *item_find(const char *ns, const char *key, uint8_t type)
{
    for (int i = 0; i < NVS_MAX_ITEMS; ++i) {
        nvs_item_t *it = &N.items[i];
        if (it->used && strcmp(it->ns, ns) == 0 && strcmp(it->key, key) == 0 &&
            (type == 0u || it->type == type)) {
            return it;
        }
    }
    return NULL;
}

/** @brief  Store a value, replacing any item with the same key. */
static esp_err_t item_set(nvs_handle_t h, const char *key, uint8_t type,
                          const void *data, size_t len)
{
    nvs_handle_rec_t *hr = handle_get(h);
    if (hr == NULL) {
        return ESP_ERR_NVS_INVALID_HANDLE;
    }
    if (hr->mode == NVS_READONLY) {
        return ESP_ERR_NVS_READ_ONLY;
    }
    esp_err_t e = name_check(key, true);
    if (e != ESP_OK) {
        return e;
    }
    if (len > NVS_MAX_BLOB) {
        return ESP_ERR_NVS_VALUE_TOO_LONG;
    }
    if (data == NULL && len > 0u) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_item_t *it = item_find(hr->ns, key, 0u);
    if (it == NULL) {
        for (int i = 0; i < NVS_MAX_ITEMS && it == NULL; ++i) {
            if (!N.items[i].used) it = &N.items[i];
        }
        if (it == NULL) {
            return ESP_ERR_NVS_NOT_ENOUGH_SPACE;
        }
    }
    memset(it, 0, sizeof *it);
    it->used = true;
    strncpy(it->ns, hr->ns, sizeof it->ns - 1u);
    strncpy(it->key, key, sizeof it->key - 1u);
    it->type = type;
    it->len  = (uint32_t)len;
    if (len > 0u) {
        memcpy(it->data, data, len);
    }
    return ESP_OK;
}

/** @brief  Fetch a fixed-size value of exactly @p type. */
static esp_err_t item_get(nvs_handle_t h, const char *key, uint8_t type, void *out, size_t len)
{
    nvs_handle_rec_t *hr = handle_get(h);
    if (hr == NULL) {
        return ESP_ERR_NVS_INVALID_HANDLE;
    }
    esp_err_t e = name_check(key, true);
    if (e != ESP_OK) {
        return e;
    }
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_item_t *it = item_find(hr->ns, key, type);
    if (it == NULL) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    memcpy(out, it->data, len);
    return ESP_OK;
}

esp_err_t nvs_flash_init(void)
{
    /* The model has no pages to scan, so init always finds a valid store. */
    N.initialized = true;
    return ESP_OK;
}

esp_err_t nvs_flash_erase(void)
{
    /* nvs_flash_erase() de-initialises, then erases the partition. */
    memset(N.items, 0, NVS_MAX_ITEMS * sizeof(nvs_item_t));
    memset(N.namespaces, 0, sizeof N.namespaces);
    N.n_ns        = 0;
    N.initialized = false;
    memset(N.handles, 0, sizeof N.handles);
    return ESP_OK;
}

esp_err_t nvs_open(const char *namespace_name, nvs_open_mode_t open_mode, nvs_handle_t *out_handle)
{
    if (!N.initialized) {
        return ESP_ERR_NVS_NOT_INITIALIZED;
    }
    if (out_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t e = name_check(namespace_name, false);
    if (e != ESP_OK) {
        return e;
    }
    /* READONLY on a namespace that was never written: NOT_FOUND. */
    bool exists = false;
    for (int i = 0; i < N.n_ns; ++i) {
        if (strcmp(N.namespaces[i], namespace_name) == 0) exists = true;
    }
    if (!exists) {
        if (open_mode == NVS_READONLY) {
            return ESP_ERR_NVS_NOT_FOUND;
        }
        if (N.n_ns >= (int)(sizeof N.namespaces / sizeof N.namespaces[0])) {
            return ESP_ERR_NVS_NOT_ENOUGH_SPACE;
        }
        strncpy(N.namespaces[N.n_ns++], namespace_name, NVS_NS_NAME_MAX_SIZE - 1u);
    }
    for (int i = 0; i < NVS_MAX_HANDLES; ++i) {
        if (!N.handles[i].used) {
            N.handles[i].used = true;
            N.handles[i].mode = open_mode;
            memset(N.handles[i].ns, 0, sizeof N.handles[i].ns);
            strncpy(N.handles[i].ns, namespace_name, sizeof N.handles[i].ns - 1u);
            *out_handle = (nvs_handle_t)(i + 1);
            return ESP_OK;
        }
    }
    fwh_fatal("nvs_open: more than %d open handles (handle leak in the firmware?)", NVS_MAX_HANDLES);
}

void nvs_close(nvs_handle_t handle)
{
    nvs_handle_rec_t *hr = handle_get(handle);
    if (hr != NULL) {
        hr->used = false;
    }
}

esp_err_t nvs_commit(nvs_handle_t handle)
{
    return (handle_get(handle) != NULL) ? ESP_OK : ESP_ERR_NVS_INVALID_HANDLE;
}

esp_err_t nvs_erase_key(nvs_handle_t handle, const char *key)
{
    nvs_handle_rec_t *hr = handle_get(handle);
    if (hr == NULL) {
        return ESP_ERR_NVS_INVALID_HANDLE;
    }
    if (hr->mode == NVS_READONLY) {
        return ESP_ERR_NVS_READ_ONLY;
    }
    esp_err_t e = name_check(key, true);
    if (e != ESP_OK) {
        return e;
    }
    nvs_item_t *it = item_find(hr->ns, key, 0u);
    if (it == NULL) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    it->used = false;
    return ESP_OK;
}

esp_err_t nvs_set_i8(nvs_handle_t h, const char *key, int8_t v)    { return item_set(h, key, NVS_TYPE_I8, &v, sizeof v); }
esp_err_t nvs_set_u8(nvs_handle_t h, const char *key, uint8_t v)   { return item_set(h, key, NVS_TYPE_U8, &v, sizeof v); }
esp_err_t nvs_set_u16(nvs_handle_t h, const char *key, uint16_t v) { return item_set(h, key, NVS_TYPE_U16, &v, sizeof v); }
esp_err_t nvs_get_i8(nvs_handle_t h, const char *key, int8_t *o)   { return item_get(h, key, NVS_TYPE_I8, o, sizeof *o); }
esp_err_t nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *o)  { return item_get(h, key, NVS_TYPE_U8, o, sizeof *o); }
esp_err_t nvs_get_u16(nvs_handle_t h, const char *key, uint16_t *o){ return item_get(h, key, NVS_TYPE_U16, o, sizeof *o); }

esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *value, size_t length)
{
    return item_set(h, key, NVS_TYPE_BLOB, value, length);
}

esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *out_value, size_t *length)
{
    nvs_handle_rec_t *hr = handle_get(h);
    if (hr == NULL) {
        return ESP_ERR_NVS_INVALID_HANDLE;
    }
    esp_err_t e = name_check(key, true);
    if (e != ESP_OK) {
        return e;
    }
    if (length == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_item_t *it = item_find(hr->ns, key, NVS_TYPE_BLOB);
    if (it == NULL) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    /* Size query, or too small a buffer (reports the needed size). */
    if (out_value == NULL) {
        *length = it->len;
        return ESP_OK;
    }
    if (*length < it->len) {
        *length = it->len;
        return ESP_ERR_NVS_INVALID_LENGTH;
    }
    memcpy(out_value, it->data, it->len);
    *length = it->len;
    return ESP_OK;
}

/* ==========================================================================
 *  Partitions
 * ========================================================================== */

const esp_partition_t *esp_partition_find_first(esp_partition_type_t type,
                                                esp_partition_subtype_t subtype,
                                                const char *label)
{
    /* Same matching as esp_partition_find(): ANY matches all; NULL label too. */
    for (size_t i = 0; i < sizeof s_parts / sizeof s_parts[0]; ++i) {
        const esp_partition_t *p = &s_parts[i];
        if (type != ESP_PARTITION_TYPE_ANY && p->type != type) continue;
        if (subtype != ESP_PARTITION_SUBTYPE_ANY && p->subtype != subtype) continue;
        if (label != NULL && strncmp(p->label, label, sizeof p->label) != 0) continue;
        return p;
    }
    return NULL;
}

/** @brief  The backing bytes of @p p; fatal for a partition without them. */
static uint8_t *require_backed(const esp_partition_t *p, const char *fn)
{
    int i = part_index(p);
    if (i < 0 || s_back[i] == NULL) {
        fwh_fatal("%s on partition \"%s\": only DATA partitions other than nvs are backed by bytes in "
                  "this model", fn, (p != NULL) ? p->label : "(null)");
    }
    return s_back[i];
}

/** @brief  Consume one injected failure of @p p's program/erase, if any. */
static bool take_fault(const esp_partition_t *p)
{
    int i = part_index(p);
    if (i >= 0 && s_fail_ops[i] > 0u) {
        s_fail_ops[i]--;
        return true;
    }
    return false;
}

esp_err_t esp_partition_read(const esp_partition_t *partition, size_t src_offset,
                             void *dst, size_t size)
{
    if (partition == NULL || dst == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t *bytes = require_backed(partition, __func__);
    if (src_offset > partition->size) {
        return ESP_ERR_INVALID_ARG;
    }
    if (size > partition->size - src_offset) {
        return ESP_ERR_INVALID_SIZE;
    }
    memcpy(dst, bytes + src_offset, size);
    return ESP_OK;
}

esp_err_t esp_partition_write(const esp_partition_t *partition, size_t dst_offset,
                              const void *src, size_t size)
{
    if (partition == NULL || src == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t *bytes = require_backed(partition, __func__);
    if (partition->readonly) {
        return ESP_ERR_NOT_ALLOWED;
    }
    if (dst_offset > partition->size) {
        return ESP_ERR_INVALID_ARG;
    }
    if (size > partition->size - dst_offset) {
        return ESP_ERR_INVALID_SIZE;
    }
    /* An injected chip failure: nothing is programmed. */
    if (take_fault(partition)) {
        return FWH_ERR_FLASH_OP_FAIL;
    }
    /* NOR program: bits can only go from 1 to 0. */
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < size; ++i) {
        bytes[dst_offset + i] &= s[i];
    }
    return ESP_OK;
}

esp_err_t esp_partition_erase_range(const esp_partition_t *partition, size_t offset, size_t size)
{
    if (partition == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t *bytes = require_backed(partition, __func__);
    if (partition->readonly) {
        return ESP_ERR_NOT_ALLOWED;
    }
    if (offset > partition->size) {
        return ESP_ERR_INVALID_ARG;
    }
    if (size > partition->size - offset) {
        return ESP_ERR_INVALID_SIZE;
    }
    if (size % partition->erase_size != 0u) {
        return ESP_ERR_INVALID_SIZE;
    }
    if (offset % partition->erase_size != 0u) {
        return ESP_ERR_INVALID_ARG;
    }
    /* An injected chip failure: nothing is erased. */
    if (take_fault(partition)) {
        return FWH_ERR_FLASH_OP_FAIL;
    }
    memset(bytes + offset, 0xFF, size);
    return ESP_OK;
}

/* ==========================================================================
 *  Host-side access for the OTA and boot-chain models (src/fwh_ota.c)
 * ========================================================================== */

const esp_partition_t *fwh_part_by_label(const char *label)
{
    if (label == NULL) {
        return NULL;
    }
    for (int i = 0; i < FWH_PARTITION_COUNT; ++i) {
        if (strncmp(s_parts[i].label, label, sizeof s_parts[i].label) == 0) {
            return &s_parts[i];
        }
    }
    return NULL;
}

uint8_t *fwh_part_bytes(const esp_partition_t *p)
{
    int i = part_index(p);
    return (i >= 0) ? s_back[i] : NULL;
}

int fwh_part_count(void)
{
    return FWH_PARTITION_COUNT;
}

const esp_partition_t *fwh_part_at(int i)
{
    return (i >= 0 && i < FWH_PARTITION_COUNT) ? &s_parts[i] : NULL;
}

int fwh_flash_fail(const char *label, uint32_t n_ops)
{
    int i = part_index(fwh_part_by_label(label));
    if (i < 0 || s_back[i] == NULL) {
        return -1;                        /* no such backed partition */
    }
    s_fail_ops[i] = n_ops;
    return 0;
}

/* ==========================================================================
 *  Lifetime, export, import
 * ========================================================================== */

void fwh_storage_init(void)
{
    /* Every backed partition starts erased, like a chip after erase-flash. */
    for (int i = 0; i < FWH_PARTITION_COUNT; ++i) {
        s_fail_ops[i] = 0u;
        s_back[i]     = NULL;
        if (part_backed(i)) {
            s_back[i] = (uint8_t *)malloc(s_parts[i].size);
            if (s_back[i] == NULL) {
                fwh_fatal("storage: out of host memory for partition \"%s\"", s_parts[i].label);
            }
            memset(s_back[i], 0xFF, s_parts[i].size);
        }
    }
    /* The recorder's partition is found by label, as flightlog.c finds it. */
    s_flog_index = part_index(fwh_part_by_label("flightlog"));
    if (s_flog_index < 0 || s_back[s_flog_index] == NULL) {
        fwh_fatal("storage: %s has no data partition labelled \"flightlog\"", FWH_PARTITIONS_CSV);
    }
    N.items = (nvs_item_t *)calloc(NVS_MAX_ITEMS, sizeof(nvs_item_t));
    if (N.items == NULL) {
        fwh_fatal("storage: out of host memory");
    }
    N.n_ns        = 0;
    N.initialized = false;
}

void fwh_storage_fini(void)
{
    for (int i = 0; i < FWH_PARTITION_COUNT; ++i) {
        free(s_back[i]);
        s_back[i] = NULL;
    }
    free(N.items);
    N.items      = NULL;
    s_flog_index = -1;
}

void fwh_storage_boot_reset(void)
{
    /* Flash content stays; the NVS driver state (init, handles) is RAM. */
    N.initialized = false;
    memset(N.handles, 0, sizeof N.handles);
}

size_t   fwh_flash_flightlog_size(void)  { return (s_flog_index >= 0) ? s_parts[s_flog_index].size : 0u; }
uint8_t *fwh_flash_flightlog_bytes(void) { return (s_flog_index >= 0) ? s_back[s_flog_index] : NULL; }

/** Export layout: magic[8], u32 count, then per item ns[16] key[16] type u32len data. */
static const uint8_t NVS_MAGIC[8] = { 'F', 'W', 'N', 'V', 'S', '1', 0, 0 };

size_t fwh_nvs_export(uint8_t *out, size_t cap)
{
    size_t need = 12u;
    uint32_t count = 0;
    for (int i = 0; i < NVS_MAX_ITEMS; ++i) {
        if (N.items[i].used) {
            need += 16u + 16u + 1u + 4u + N.items[i].len;
            count++;
        }
    }
    if (out == NULL || cap < need) {
        return need;
    }
    size_t p = 0;
    memcpy(out + p, NVS_MAGIC, 8); p += 8;
    memcpy(out + p, &count, 4);    p += 4;
    for (int i = 0; i < NVS_MAX_ITEMS; ++i) {
        const nvs_item_t *it = &N.items[i];
        if (!it->used) continue;
        memcpy(out + p, it->ns, 16);   p += 16;
        memcpy(out + p, it->key, 16);  p += 16;
        out[p++] = it->type;
        memcpy(out + p, &it->len, 4);  p += 4;
        memcpy(out + p, it->data, it->len); p += it->len;
    }
    return need;
}

int fwh_nvs_import(const uint8_t *in, size_t len)
{
    if (in == NULL || len < 12u || memcmp(in, NVS_MAGIC, 8) != 0) {
        return -1;
    }
    uint32_t count;
    memcpy(&count, in + 8, 4);
    if (count > NVS_MAX_ITEMS) {
        return -2;
    }
    /* Validate the whole image before touching the store. */
    size_t p = 12u;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t l;
        if (len - p < 37u) return -3;
        memcpy(&l, in + p + 33, 4);
        if (l > NVS_MAX_BLOB || len - p - 37u < l) return -4;
        p += 37u + l;
    }
    memset(N.items, 0, NVS_MAX_ITEMS * sizeof(nvs_item_t));
    memset(N.namespaces, 0, sizeof N.namespaces);
    N.n_ns = 0;
    p = 12u;
    for (uint32_t i = 0; i < count; ++i) {
        nvs_item_t *it = &N.items[i];
        it->used = true;
        memcpy(it->ns, in + p, 15);       p += 16;
        memcpy(it->key, in + p, 15);      p += 16;
        it->type = in[p++];
        memcpy(&it->len, in + p, 4);      p += 4;
        memcpy(it->data, in + p, it->len); p += it->len;
        /* Rebuild the namespace list. */
        bool seen = false;
        for (int k = 0; k < N.n_ns; ++k) {
            if (strcmp(N.namespaces[k], it->ns) == 0) seen = true;
        }
        if (!seen && N.n_ns < (int)(sizeof N.namespaces / sizeof N.namespaces[0])) {
            strncpy(N.namespaces[N.n_ns++], it->ns, NVS_NS_NAME_MAX_SIZE - 1u);
        }
    }
    return 0;
}
