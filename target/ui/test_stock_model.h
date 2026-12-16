/* Shared stock-MAIN models for the host UI test harnesses.
 *
 * target/ui/test_aprs_target.c (unit tests) and tools/headsim/main_ui_engine.c
 * (the simulated end-to-end harness) both include this header so page
 * push/pop, the top-MENU page builder, dashboard input and FM tuning feedback
 * stay identical.  Everything operates on the fake 128 KB RAM passed in by
 * the caller; a harness may inject its own dashboard input through the
 * override fields. */
#ifndef ID5100_TEST_STOCK_MODEL_H
#define ID5100_TEST_STOCK_MODEL_H

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "aprs_view.h"
#include "../aprs_channel.h"
#include "../aprs_gps.h"
#include "../beacon_status.h"
#include "../service/runner.h"

struct test_stock_model {
    uint32_t mapped;
    unsigned maps, pushes, pops, push_fails, menu_builds;
    unsigned tune_calls, hold_feedback;
    unsigned dashboard_override;
    struct aprs_view_input dashboard;
};

static inline unsigned test_stock_r16(const uint8_t *ram, uint32_t at)
{
    return (unsigned)ram[at] << 8 | ram[at + 1];
}

static inline uint32_t test_stock_r32(const uint8_t *ram, uint32_t at)
{
    return (uint32_t)ram[at] << 24 | (uint32_t)ram[at + 1] << 16 |
           (uint32_t)ram[at + 2] << 8 | ram[at + 3];
}

static inline void test_stock_w16(uint8_t *ram, uint32_t at, unsigned value)
{
    ram[at] = (uint8_t)(value >> 8);
    ram[at + 1] = (uint8_t)value;
}

static inline void test_stock_w32(uint8_t *ram, uint32_t at, uint32_t value)
{
    ram[at] = (uint8_t)(value >> 24);
    ram[at + 1] = (uint8_t)(value >> 16);
    ram[at + 2] = (uint8_t)(value >> 8);
    ram[at + 3] = (uint8_t)value;
}

static inline uint32_t test_stock_map(struct test_stock_model *m, uint32_t event)
{
    (void)event;
    ++m->maps;
    return m->mapped;
}

/* Screen stack helpers: entries start at 13987, 4 bytes each {screen BE16,
 * state}; depth is 139D7.  The screen below depth d lives at index d-1. */
static inline void test_stock_set_screen_below(uint8_t *ram, unsigned depth, unsigned screen)
{
    if (depth) test_stock_w16(ram, 0x13987u + 4u * (depth - 1u), screen);
}

/* Stock page push (FFF5423E(0x56,0)): record the current screen, publish the
 * new screen and advance the depth. */
static inline void test_stock_push(struct test_stock_model *m, uint8_t *ram,
                                   uint16_t id, uint16_t state)
{
    unsigned old_screen, depth;
    uint32_t at;
    assert(id == 0x56 && !state);
    ++m->pushes;
    if (m->push_fails) return;
    old_screen = test_stock_r16(ram, 0x13983u);
    depth = ram[0x139d7u];
    at = 0x13987u + 4u * depth;
    ram[at] = (uint8_t)(old_screen >> 8);
    ram[at + 1] = (uint8_t)old_screen;
    ram[at + 2] = ram[at + 3] = 0;
    ram[0x13983u] = 0;
    ram[0x13984u] = 0x56;
    ram[0xce9u] = 0x1d;
    ram[0x139d7u] = (uint8_t)(depth + 1u);
}

/* Stock pop (one stack level) used by BACK/MENU on our own screens and by
 * MENU > Modchip leaving to the top MENU. */
static inline void test_stock_pop(struct test_stock_model *m, uint8_t *ram)
{
    unsigned depth = ram[0x139d7u];
    unsigned id = 1;
    ++m->pops;
    if (depth) {
        id = test_stock_r16(ram, 0x13987u + 4u * (depth - 1u));
        ram[0x139d7u] = (uint8_t)(depth - 1u);
    }
    ram[0x13983u] = (uint8_t)(id >> 8);
    ram[0x13984u] = (uint8_t)id;
    ram[0xce9u] = id == 1u ? 6u :
        id == 0u ? (uint8_t)(3u + ((ram[0x1397bu] >> 6) & 1u)) : 0x1du;
}

/* Stock class-6 MENU builder model: fills the 8-byte page header and visible
 * 4-byte item cells from the working list at 11068 (count/top/per at
 * BF20..BF27).  The cell label row is item screen id - 1. */
static inline uint32_t test_stock_menu_page(struct test_stock_model *m, uint8_t *ram,
                                            uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    unsigned count = test_stock_r16(ram, 0xbf26u);
    unsigned top = test_stock_r16(ram, 0xbf20u);
    unsigned per = test_stock_r16(ram, 0xbf24u);
    unsigned visible = 0, pages, page, i, j;
    uint8_t *header = ram + 0xd1c;
    uint8_t *cells = ram + 0xd24;
    (void)b;
    (void)c;
    (void)d;
    ++m->menu_builds;
    if (!per) per = 8;
    pages = count ? (count + per - 1u) / per : 1u;
    page = top / per + 1u;
    if (page > pages) page = pages;
    for (i = 0; i < 8; ++i) header[i] = 0;
    header[2] = 1;                         /* pager present */
    header[3] = (uint8_t)page;
    header[5] = (uint8_t)pages;
    header[7] = 1;                         /* two-column menu layout */
    for (i = 0; i < 8; ++i)
        for (j = 0; j < 4; ++j) cells[4 * i + j] = 0;
    for (i = top; i < count && visible < per && visible < 8; ++i, ++visible) {
        uint8_t type = ram[0x11068u + 3u * i];
        unsigned id = test_stock_r16(ram, 0x11068u + 3u * i + 1u);
        if (type == 1u) {
            cells[4 * visible] = 1;
            cells[4 * visible + 1] = (uint8_t)(id - 1u);
        }
    }
    ram[0xda4u] = (uint8_t)visible;         /* block + 0x110 */
    ram[0xce9u] = 6;                        /* class 6: stock MENU */
    return a + 1u;
}

static inline void test_stock_confirm_band(uint8_t *ram, unsigned band, uint32_t hz)
{
    test_stock_w32(ram, 0x670u + 0x20u * band, hz);
    test_stock_w32(ram, 0xb20u + 4u * band, hz);
    test_stock_w32(ram, 0xb2cu + 4u * band, hz);
}

/* Stock FM tune request feedback: the stock tuner reads channel_work[band]
 * (already the requested frequency) and writes back the receiver/confirmation
 * words when the harness is not holding feedback. */
static inline void test_stock_tune_band(struct test_stock_model *m, uint8_t *ram,
                                        unsigned band, uint32_t hz)
{
    ++m->tune_calls;
    assert(test_stock_r32(ram, 0x122a1u + 0x39u * band) == hz);
    assert(aprs_owner == APRS_NONE);
    if (!m->hold_feedback) test_stock_confirm_band(ram, band, hz);
}

static inline void test_stock_locator(char out[APRS_VIEW_GRID], const struct aprs_input *fix)
{
    const uint32_t deg = 60000u;
    int32_t lat = (int32_t)fix->record[0] * (int32_t)deg +
                  (((unsigned)fix->record[1] << 8) | fix->record[2]);
    int32_t lon = (int32_t)fix->record[4] * (int32_t)deg +
                  (((unsigned)fix->record[5] << 8) | fix->record[6]);
    uint32_t x, y;
    if (fix->record[3] == 'S') lat = -lat;
    if (fix->record[7] == 'W') lon = -lon;
    x = (uint32_t)(lon + 180 * (int32_t)deg);
    y = (uint32_t)(lat + 90 * (int32_t)deg);
    out[0] = (char)('A' + x / (20 * deg));
    out[1] = (char)('A' + y / (10 * deg));
    out[2] = (char)('0' + (x % (20 * deg)) / (2 * deg));
    out[3] = (char)('0' + (y % (10 * deg)) / deg);
    out[4] = (char)('a' + (x % (2 * deg)) / (5 * 1000u));
    out[5] = (char)('a' + (y % deg) / (25 * 100u));
    out[6] = 0;
}

static inline int test_stock_gps_snapshot(const uint8_t *ram, struct aprs_input *out)
{
    uint8_t position[19], source = ram[0x13909u], flags = ram[0x14d00u];
    unsigned i;
    for (i = 0; i < 19; ++i) position[i] = ram[0x14d0fu + i];
    for (i = 0; i < 19; ++i)
        if (position[i] != ram[0x14d0fu + i]) return 0;
    if (source != ram[0x13909u] || flags != ram[0x14d00u]) return 0;
    return aprs_gps_decode(source, flags, position, out);
}

/* Stock dashboard input from fake RAM (same fields as
 * target/modules/dashboard/dashboard.c).  With dashboard_override the harness
 * supplies the struct directly instead (unit tests of the view model). */
static inline void test_stock_dashboard_input(const struct test_stock_model *m,
                                              const uint8_t *ram,
                                              struct aprs_view_input *out)
{
    struct aprs_view_input in = {0};
    struct aprs_input gps;
    if (m->dashboard_override) {
        *out = m->dashboard;
        return;
    }
    in.runner_valid = test_stock_r32(ram, BEACON_STATUS_ADDR) == BEACON_STATUS_MAGIC &&
                      test_stock_r16(ram, BEACON_STATUS_ADDR + offsetof(struct beacon_status, rev)) ==
                          BEACON_STATUS_TIMED_REV &&
                      test_stock_r32(ram, 0x1c3f0u) == 0x53564331u;
    in.armed = test_stock_r32(ram, BEACON_STATUS_ADDR + offsetof(struct beacon_status, armed)) != 0;
    in.phase = ram[BEACON_STATUS_ADDR + offsetof(struct beacon_status, phase)];
    in.fault = ram[BEACON_STATUS_ADDR + offsetof(struct beacon_status, fault)];
    in.now_ms = test_stock_r32(ram, BEACON_STATUS_ADDR + offsetof(struct beacon_status_timed, now_ms));
    in.manual_pending = !!(test_stock_r16(ram, BEACON_STATUS_ADDR +
                                          offsetof(struct beacon_status, flags)) & BEACON_MANUAL);
    in.pending = !!(test_stock_r16(ram, BEACON_STATUS_ADDR +
                                   offsetof(struct beacon_status, flags)) & BEACON_PENDING);
    in.wait_reason = (uint8_t)test_stock_r16(ram, BEACON_STATUS_ADDR +
                                             offsetof(struct beacon_status, reserved));
    in.pending_since_ms = test_stock_r32(ram, BEACON_STATUS_ADDR +
                                         offsetof(struct beacon_status_timed, pending_since_ms));
    in.last_tx_ms = test_stock_r32(ram, BEACON_STATUS_ADDR +
                                   offsetof(struct beacon_status_timed, last_tx_ms));
    in.next_ms = test_stock_r32(ram, BEACON_STATUS_ADDR + offsetof(struct beacon_status, next_slot));
    in.tx_frames = (uint16_t)test_stock_r16(ram, BEACON_STATUS_ADDR +
                                            offsetof(struct beacon_status, frames));
    in.skipped = (uint16_t)test_stock_r16(ram, BEACON_STATUS_ADDR +
                                          offsetof(struct beacon_status, skipped));
    in.gps_valid = (uint8_t)test_stock_gps_snapshot(ram, &gps);
    if (in.gps_valid) test_stock_locator(in.grid, &gps);
    in.rx_valid = test_stock_r32(ram, 0x1b700u) == 0x41525831u;
    if (in.rx_valid) {
        in.rx_state = ram[0x1b705u];
        in.rx_fault = ram[0x1b707u];
        in.rx_frames = test_stock_r32(ram, 0x1b72cu);
        in.rx_overruns = test_stock_r32(ram, 0x1b710u);
    }
    *out = in;
}

#endif
