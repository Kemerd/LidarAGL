/**
 * @file    fwt.h
 * @brief   Test world for the hosted LidarAGL firmware: an SF30/C on UART1, a
 *          flight profile, a bench host on USB, and capture of everything the
 *          firmware emits (console lines, I2S output, resets), plus decoders and
 *          signal measurements used to judge the firmware from its own telemetry.
 *
 * @details The world never invents a reading the scenario does not define:
 *          every SF30 byte is the encoding of range = AGL(profile, t) + mount at
 *          the frame's wire time, at the sensor's configured cadence and baud.
 *          Sources for every sensor number are listed in README.md ("Test world").
 */
#ifndef FWT_H
#define FWT_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "fwhost.h"
#include "flightlog_codec.h"

#ifndef FWT_VARIANT
#error "FWT_VARIANT must name the SLEEP_MODE_ENABLE variant (sleep0 / sleep1)"
#endif

/* ---- Scenario ------------------------------------------------------------ */

/** One knot of a piecewise-linear AGL profile (time since power-on). */
typedef struct {
    double t_s;      /**< absolute virtual time, s */
    double agl_ft;   /**< height of the sensor's ground above ground level, ft */
} fwt_point_t;

#define FWT_MAX_PROFILE  32
#define FWT_MAX_RESETS   64

/** A console line captured from the chip. */
typedef struct {
    uint64_t t_us;   /**< absolute virtual time */
    uint32_t off;    /**< text offset in the pool */
} fwt_line_t;

/** One I2S DMA buffer as it started to play. */
typedef struct {
    uint64_t t_us;   /**< first sample time */
    uint32_t first;  /**< index of its first frame in the frame store */
    uint32_t frames; /**< frames in the buffer */
    uint32_t rate;   /**< sample rate, Hz */
} fwt_abuf_t;

/** A chip reset as the host reported it. */
typedef struct {
    uint64_t            t_us;
    fwhost_reset_kind_t kind;
    int                 reason;   /**< esp_reset_reason() of the boot it starts */
    /** When the flight program of this boot started, its clock's zero: the
     *  reset itself, or on v1.70 the updater's hand-over after it. */
    uint64_t            t_prog_us;
} fwt_reset_t;

/** Readings per second at rate code 8, the code the firmware configures
 *  (sf30c.c: "8 == 78 readings/s"; app_main.c SF30_RATE_CODE_ACTIVE). */
#define FWT_SF30_RATE_HZ      78u

/** Framing-error injections a scenario can place on the SF30 wire. */
#define FWT_MAX_FRAME_ERRS 64u

/** The whole test world: scenario inputs and captured outputs. */
typedef struct {
    /* -- scenario -- */
    bool        sensor_dead;              /**< no SF30 bytes at all              */
    double      mount_ft;                 /**< sensor range on the ground        */
    fwt_point_t prof[FWT_MAX_PROFILE];    /**< AGL profile                       */
    size_t      n_prof;
    bool        usj_host;                 /**< a USB host is attached            */
    bool        echo;                     /**< print console lines to stdout     */
    /** Framing errors on the wire: the first byte (a frame's high byte) of
     *  the SF30 frame starting at or after each time arrives with its stop bit
     *  sampled low (FWHOST_UART_FRAME_ERR). The value is the frame's own byte;
     *  the injection models the receiver's error flag, not a changed reading. */
    double      frame_err_t_s[FWT_MAX_FRAME_ERRS];
    size_t      n_frame_err;
    /** A blind stretch: over [blind_t0_s, blind_t1_s) the sensor sends its
     *  lost-signal value whatever the height (a dark wet surface, a dirty
     *  lens). Both negative (fwt_world_init's default): never blind. */
    double      blind_t0_s;
    double      blind_t1_s;

    /* -- captured console -- */
    fwt_line_t *lines;
    size_t      n_lines, cap_lines;
    char       *pool;
    size_t      pool_len, pool_cap;

    /* -- captured I2S output (interleaved L/R) -- */
    int16_t    *lr;
    size_t      n_frames, cap_frames;
    fwt_abuf_t *bufs;
    size_t      n_bufs, cap_bufs;

    /* -- resets -- */
    fwt_reset_t resets[FWT_MAX_RESETS];
    size_t      n_resets;

    /* -- UART TX bytes the firmware sent to the sensor -- */
    uint64_t    uart_tx_bytes;
    char        uart_tx_text[256];        /**< first bytes, for the report       */
    size_t      uart_tx_text_len;

    /* -- one-shot line watch (set by the test, raised by the log callback) -- */
    const char *watch;
    bool        watch_hit;
    uint64_t    watch_t_us;
} fwt_world_t;

/* ---- Decoded flight recorder --------------------------------------------- */

typedef struct {
    uint32_t boot_id;
    uint32_t t_ms;
    uint8_t  code;
    int32_t  a, b;
} fwt_ev_t;

typedef struct {
    uint32_t        boot_id;
    uint32_t        t_ms;
    flog_decision_t d;
} fwt_dec_t;

typedef struct {
    fwt_ev_t  *ev;
    size_t     n_ev;
    fwt_dec_t *dec;
    size_t     n_dec;
    size_t     n_text;
    size_t     n_raw;
    size_t     n_audio;
    size_t     n_sectors;
    size_t     n_bad;        /**< records that failed CRC / framing */
    uint32_t   boot_sectors[FWT_MAX_RESETS + 1];  /**< sectors per boot_id    */
    uint32_t   boot_first_ms[FWT_MAX_RESETS + 1]; /**< earliest sector header t_ms (UINT32_MAX: none) */
} fwt_flog_t;

/* ---- World lifetime -------------------------------------------------------- */

/** @brief  Initialise @p w for a run of at most @p max_s virtual seconds. */
void fwt_world_init(fwt_world_t *w, double max_s);

/** @brief  Free captures; @p w can then be initialised again. */
void fwt_world_free(fwt_world_t *w);

/** @brief  Append a knot to the AGL profile. */
void fwt_profile_add(fwt_world_t *w, double t_s, double agl_ft);

/** @brief  AGL at absolute time @p t_s from the profile. */
double fwt_agl_at(const fwt_world_t *w, double t_s);

/** @brief  The fwhost_world_t that routes every callback into @p w. */
fwhost_world_t fwt_world_bind(fwt_world_t *w);

/* ---- Console helpers ------------------------------------------------------- */

const char *fwt_line_text(const fwt_world_t *w, size_t i);

/** @brief  First line at or after @p from_us containing @p needle; -1 if none. */
long fwt_find_line(const fwt_world_t *w, const char *needle, uint64_t from_us);

/** @brief  Number of lines in [t0_us, t1_us) containing @p needle. */
size_t fwt_count_lines(const fwt_world_t *w, const char *needle, uint64_t t0_us, uint64_t t1_us);

/* ---- Flight recorder ------------------------------------------------------- */

/** @brief  Export the flightlog partition and decode it with the firmware's codec. */
int  fwt_flog_decode(fwhost_t *h, fwt_flog_t *out);
void fwt_flog_free(fwt_flog_t *f);

/** @brief  Absolute virtual time boot @p boot_id's program started (1-based,
 *          one per reset): the reset, or on v1.70 the updater's hand-over. */
uint64_t fwt_boot_start_us(const fwt_world_t *w, uint32_t boot_id);

/* ---- Signal measurements ---------------------------------------------------- */

/** @brief  RMS in dBFS of channel @p ch (0 L, 1 R) over [t0, t1); -inf if empty. */
double fwt_rms_dbfs(const fwt_world_t *w, uint64_t t0_us, uint64_t t1_us, int ch, size_t *n_out);

/** @brief  Largest |sample| on either channel over [t0, t1). */
int fwt_peak_abs(const fwt_world_t *w, uint64_t t0_us, uint64_t t1_us);

/** @brief  Frequency (Hz) of the strongest Goertzel bin in [fmin, fmax]. */
double fwt_peak_hz(const fwt_world_t *w, uint64_t t0_us, uint64_t t1_us, int ch,
                   double fmin, double fmax, double step);

/* ---- Results ----------------------------------------------------------------- */

/** @brief  Record one check; prints PASS/FAIL with the formatted detail. */
void fwt_check(bool ok, const char *what, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

/** @brief  Failures so far. */
int fwt_failures(void);

/** @brief  Wall-clock seconds since an arbitrary epoch. */
double fwt_wall_s(void);

/** @brief  Print a counters block. */
void fwt_print_counters(const fwhost_counters_t *c);

/** @brief  Print the host's light-sleep veto report. */
void fwt_print_sleep(const fwhost_t *h);

/** @brief  Awake idle time (us) charged to veto reasons containing @p needle. */
uint64_t fwt_sleep_veto_us(const fwhost_t *h, const char *needle);

#endif /* FWT_H */
