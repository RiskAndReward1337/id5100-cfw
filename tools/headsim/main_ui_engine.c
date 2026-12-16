/* Host test engine for the MAIN APRS UI (Tier 2 simulated E2E).
 *
 * Includes target/ui/aprs_target.c directly, like target/ui/test_aprs_target.c,
 * and supplies the same host callbacks plus a small exported C ABI that
 * tools/headsim/main_ui.py drives through ctypes.  State lives in the
 * fake 128 KB RAM at aprs_ui_test_ram; no real hardware addresses are
 * touched.  The shared library is built into work/ by the test suite.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "aprs_target.c"

uint8_t aprs_ui_test_ram[0x20000] __attribute__((aligned(4)));

static uint32_t mapped;
static unsigned pushes, pops, push_fails, menu_builds;
static struct aprs_view_input dashboard_in;
static char badge_mark = ' ';
static unsigned tune_calls, hold_feedback;
static int dial_steps[2];
#define A_RX channel_rx(0)
#define A_WORK channel_work(0)

static void w32_ram(unsigned a, uint32_t n)
{
    unsigned i;
    for (i = 0; i < 4; ++i) aprs_ui_test_ram[a + i] = (uint8_t)(n >> (24 - i * 8));
}
static void w16_ram(unsigned a, unsigned n)
{
    aprs_ui_test_ram[a] = (uint8_t)(n >> 8);
    aprs_ui_test_ram[a + 1] = (uint8_t)n;
}
static uint32_t r32_ram(unsigned a)
{
    return (uint32_t)aprs_ui_test_ram[a] << 24 | (uint32_t)aprs_ui_test_ram[a + 1] << 16 |
           (uint32_t)aprs_ui_test_ram[a + 2] << 8 | aprs_ui_test_ram[a + 3];
}

const struct ram_ui_module *aprs_ui_test_module(void)
{
    return 0;
}
uint32_t aprs_ui_test_module_input(uint32_t event, int32_t value)
{
    (void)event;
    (void)value;
    return 0;
}
void aprs_ui_test_module_page(uint8_t *buf, struct overlay *overlay)
{
    (void)buf;
    (void)overlay;
}

/* Stock class-6 MENU builder model: fills the page header and visible cells
 * from the working list in 11068, count/top/per in BF20..BF27. */
uint32_t aprs_ui_test_menu_page(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    unsigned count = rd16(0xbf26u), top = rd16(0xbf20u), per = rd16(0xbf24u);
    unsigned visible = 0, i, j;
    uint8_t *header = aprs_ui_test_ram + 0xd1c;
    uint8_t *cells = aprs_ui_test_ram + 0xd24;
    unsigned pages, page;
    (void)b;
    (void)c;
    (void)d;
    ++menu_builds;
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
        uint8_t type = rd8(0x11068u + 3u * i);
        unsigned id = rd16(0x11068u + 3u * i + 1u);
        if (type == 1u) {
            cells[4 * visible] = 1;
            cells[4 * visible + 1] = (uint8_t)(id - 1u);
        }
    }
    aprs_ui_test_ram[0xda4] = (uint8_t)visible;  /* block + 0x110 */
    aprs_ui_test_ram[0xce9] = 6;                 /* class 6: stock MENU */
    return a + 1u;
}

void aprs_ui_test_pop(void)
{
    ++pops;
    aprs_ui_test_ram[0x13983] = 0;
    aprs_ui_test_ram[0x13984] = 1;
    aprs_ui_test_ram[0xce9] = 6;
    if (aprs_ui_test_ram[0x139d7]) --aprs_ui_test_ram[0x139d7];
}

void aprs_home_badge(char band) { badge_mark = band; }

uint32_t aprs_ui_test_map(uint32_t event)
{
    (void)event;
    return mapped;
}

/* Model the stock page push (FFF5423E(0x56,0)): record the current screen
 * at the new stack entry, advance depth, then become screen 0x56 class 1D. */
void aprs_ui_test_push(uint16_t id, uint16_t state)
{
    unsigned old_screen = rd16(0x13983u);
    unsigned depth = rd8(0x139d7u);
    unsigned at;
    (void)id;
    (void)state;
    ++pushes;
    if (push_fails) return;
    at = 0x13987u + 4u * depth;
    aprs_ui_test_ram[at] = (uint8_t)(old_screen >> 8);
    aprs_ui_test_ram[at + 1] = (uint8_t)old_screen;
    aprs_ui_test_ram[at + 2] = 0;
    aprs_ui_test_ram[at + 3] = 0;
    aprs_ui_test_ram[0x13983] = 0;
    aprs_ui_test_ram[0x13984] = 0x56;
    aprs_ui_test_ram[0xce9] = 0x1d;
    aprs_ui_test_ram[0x139d7] = (uint8_t)(depth + 1u);
}

int aprs_test_dial_take(unsigned b)
{
    int delta = b < 2 ? dial_steps[b] : 0;
    if (b < 2) dial_steps[b] = 0;
    return delta;
}

static void confirm_band(unsigned b, uint32_t hz)
{
    w32_ram(channel_rx(b), hz);
    w32_ram(0xb20u + 4u * b, hz);
    w32_ram(0xb2cu + 4u * b, hz);
}

void aprs_test_tune_band(unsigned b, uint32_t hz)
{
    ++tune_calls;
    if (!hold_feedback) confirm_band(b, hz);
}

/* Dashboard input is read from the fake RAM like target/modules/dashboard. */
static void locator(char out[APRS_VIEW_GRID], const struct aprs_input *fix)
{
    const uint32_t deg = 60000u;
    int32_t lat = (int32_t)fix->record[0] * (int32_t)deg + (((unsigned)fix->record[1] << 8) | fix->record[2]);
    int32_t lon = (int32_t)fix->record[4] * (int32_t)deg + (((unsigned)fix->record[5] << 8) | fix->record[6]);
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

void aprs_dashboard_input(struct aprs_view_input *out)
{
    struct aprs_view_input in = {0};
    struct aprs_input gps;
    in.runner_valid = rd32(BEACON_STATUS_ADDR) == BEACON_STATUS_MAGIC &&
                      rd16(BEACON_STATUS_ADDR + offsetof(struct beacon_status, rev)) == BEACON_STATUS_TIMED_REV &&
                      rd32(0x1c3f0u) == 0x53564331u;
    in.armed = rd32(BEACON_STATUS_ADDR + offsetof(struct beacon_status, armed)) != 0;
    in.phase = rd8(BEACON_STATUS_ADDR + offsetof(struct beacon_status, phase));
    in.fault = rd8(BEACON_STATUS_ADDR + offsetof(struct beacon_status, fault));
    in.now_ms = rd32(BEACON_STATUS_ADDR + offsetof(struct beacon_status_timed, now_ms));
    in.manual_pending = !!(rd16(BEACON_STATUS_ADDR + offsetof(struct beacon_status, flags)) & BEACON_MANUAL);
    in.pending = !!(rd16(BEACON_STATUS_ADDR + offsetof(struct beacon_status, flags)) & BEACON_PENDING);
    in.wait_reason = (uint8_t)rd16(BEACON_STATUS_ADDR + offsetof(struct beacon_status, reserved));
    in.pending_since_ms = rd32(BEACON_STATUS_ADDR + offsetof(struct beacon_status_timed, pending_since_ms));
    in.last_tx_ms = rd32(BEACON_STATUS_ADDR + offsetof(struct beacon_status_timed, last_tx_ms));
    in.next_ms = rd32(BEACON_STATUS_ADDR + offsetof(struct beacon_status, next_slot));
    in.tx_frames = rd16(BEACON_STATUS_ADDR + offsetof(struct beacon_status, frames));
    in.skipped = rd16(BEACON_STATUS_ADDR + offsetof(struct beacon_status, skipped));
    in.gps_valid = (uint8_t)aprs_gps_snapshot(&gps, rd8);
    if (in.gps_valid) locator(in.grid, &gps);
    in.rx_valid = rd32(0x1b700u) == 0x41525831u;
    if (in.rx_valid) {
        in.rx_state = rd8(0x1b705u);
        in.rx_fault = rd8(0x1b707u);
        in.rx_frames = rd32(0x1b72cu);
        in.rx_overruns = rd32(0x1b710u);
    }
    *out = in;
}

static void reset_menu_fixture(void)
{
    static const unsigned rows[5] = {150, 145, 45, 48, 49};
    unsigned i;
    for (i = 0; i < 21; ++i) {
        unsigned id = (i < 16) ? (unsigned)((i % 10) + 2) : rows[i - 16] + 1u;
        aprs_ui_test_ram[0x11068u + 3u * i] = 1;
        aprs_ui_test_ram[0x11068u + 3u * i + 1] = (uint8_t)(id >> 8);
        aprs_ui_test_ram[0x11068u + 3u * i + 2] = (uint8_t)id;
    }
    aprs_ui_test_ram[0x11068u + 3u * 21] = 1;
    aprs_ui_test_ram[0x11068u + 3u * 21 + 1] = 0;
    aprs_ui_test_ram[0x11068u + 3u * 21 + 2] = 0x56;
    aprs_ui_test_ram[0x11068u + 3u * 22] = 1;
    aprs_ui_test_ram[0x11068u + 3u * 22 + 1] = 0;
    aprs_ui_test_ram[0x11068u + 3u * 22 + 2] = MODCHIP_SCREEN;
    w16_ram(0xbf26u, 23);
    w16_ram(0xbf22u, 22);
    w16_ram(0xbf20u, 16);
    w16_ram(0xbf24u, 8);
    w16_ram(0xbf1eu, 22);
}

/* ---- exported ABI ------------------------------------------------------ */

void eui_reset(void)
{
    memset(aprs_ui_test_ram, 0, 0x20000);
    mapped = 0;
    pushes = pops = push_fails = menu_builds = 0;
    tune_calls = hold_feedback = 0;
    dial_steps[0] = dial_steps[1] = 0;
    memset(&dashboard_in, 0, sizeof dashboard_in);
    memset(&side_state, 0, sizeof side_state);
    memset(&buttons, 0, sizeof buttons);
    memset(&modchip, 0, sizeof modchip);
    memset(&mc, 0, sizeof mc);
    memset(&traffic, 0, sizeof traffic);
    test_rssi[0] = test_rssi[1] = 0;
    badge_mark = ' ';
    w32_ram(0x1c3f0u, 0x53564331u);
    w32_ram(BEACON_STATUS_ADDR, BEACON_STATUS_MAGIC);
    aprs_ui_test_ram[BEACON_STATUS_ADDR + offsetof(struct beacon_status, rev) + 1] = BEACON_STATUS_TIMED_REV;
    aprs_ui_test_ram[0xce9] = 3;
    memcpy(aprs_ui_test_ram + 0xe28, "F-3  ", 5);
    aprs_ui_test_ram[0x1397b] = 0x80;
    aprs_channel = 0;
    w32_ram(A_WORK, 144390000u);
    confirm_band(0, 144390000u);
    aprs_settings_init();
    aprs_ui_tick();
    reset_menu_fixture();
    aprs_ui_test_ram[0xc94 + 5] = 2;
    aprs_ui_test_ram[0xc94 + 0x440] = 1;
}

uint8_t *eui_ram(void) { return aprs_ui_test_ram; }

void eui_set_head(const char *identity)
{
    memcpy(aprs_ui_test_ram + 0x12038u, identity, 6);
}

void eui_screen(unsigned id, unsigned depth, unsigned cls)
{
    aprs_ui_test_ram[0x13983] = (uint8_t)(id >> 8);
    aprs_ui_test_ram[0x13984] = (uint8_t)id;
    aprs_ui_test_ram[0x139d7] = (uint8_t)depth;
    aprs_ui_test_ram[0xce9] = (uint8_t)cls;
}

void eui_set_focus(unsigned band)
{
    aprs_ui_test_ram[0x1397b] = (uint8_t)(0x8b | ((band & 1u) << 6));
    aprs_ui_test_ram[0xce9] = (uint8_t)(3u + (band & 1u));
}

void eui_set_dualwatch(int on)
{
    if (on) aprs_ui_test_ram[0xc94 + 0x68] |= 0x40;
    else aprs_ui_test_ram[0xc94 + 0x68] &= (uint8_t)~0x40;
}

void eui_set_key(uint32_t value) { mapped = value; }
unsigned eui_pushes(void) { return pushes; }
unsigned eui_pops(void) { return pops; }
unsigned eui_menu_builds(void) { return menu_builds; }
char eui_badge(void) { return badge_mark; }
unsigned eui_tune_calls(void) { return tune_calls; }
void eui_set_hold_feedback(unsigned on) { hold_feedback = on; }

static void key_event(unsigned cls, unsigned code)
{
    aprs_ui_test_ram[0x12046] = aprs_ui_test_ram[0x12002] = (uint8_t)cls;
    aprs_ui_test_ram[0x12047] = aprs_ui_test_ram[0x12003] = (uint8_t)code;
}
void eui_key(unsigned cls, unsigned code) { key_event(cls, code); }
void eui_tick(void) { aprs_ui_tick(); }
uint32_t eui_action(uint32_t event) { return aprs_ui_action(event); }
void eui_release(void)
{
    key_event(0, 0);
    aprs_ui_tick();
}

void eui_set_status(unsigned armed, unsigned phase, unsigned fault, unsigned flags,
                    unsigned wait_reason, unsigned frames, unsigned skipped)
{
    w32_ram(BEACON_STATUS_ADDR + offsetof(struct beacon_status, armed), armed);
    aprs_ui_test_ram[BEACON_STATUS_ADDR + offsetof(struct beacon_status, phase)] = (uint8_t)phase;
    aprs_ui_test_ram[BEACON_STATUS_ADDR + offsetof(struct beacon_status, fault)] = (uint8_t)fault;
    w16_ram(BEACON_STATUS_ADDR + offsetof(struct beacon_status, flags), flags);
    w16_ram(BEACON_STATUS_ADDR + offsetof(struct beacon_status, reserved), wait_reason);
    if (frames != 0xffffu) w16_ram(BEACON_STATUS_ADDR + offsetof(struct beacon_status, frames), frames);
    if (skipped != 0xffffu) w16_ram(BEACON_STATUS_ADDR + offsetof(struct beacon_status, skipped), skipped);
}
void eui_set_clock(uint32_t now_ms, uint32_t next_ms, uint32_t pending_since_ms, uint32_t last_tx_ms)
{
    w32_ram(BEACON_STATUS_ADDR + offsetof(struct beacon_status_timed, now_ms), now_ms);
    w32_ram(BEACON_STATUS_ADDR + offsetof(struct beacon_status, next_slot), next_ms);
    w32_ram(BEACON_STATUS_ADDR + offsetof(struct beacon_status_timed, pending_since_ms), pending_since_ms);
    w32_ram(BEACON_STATUS_ADDR + offsetof(struct beacon_status_timed, last_tx_ms), last_tx_ms);
}
void eui_set_gps(unsigned valid, const char *position19)
{
    if (valid) {
        aprs_ui_test_ram[0x13909] = 1;
        aprs_ui_test_ram[0x14d00] = 0x20;
        memcpy(aprs_ui_test_ram + 0x14d0f, position19, 19);
    } else {
        aprs_ui_test_ram[0x13909] = 0;
        aprs_ui_test_ram[0x14d00] = 0;
        memset(aprs_ui_test_ram + 0x14d0f, 0, 19);
    }
}
void eui_set_stock_units(unsigned miles)
{
    aprs_ui_test_ram[0x138fb] = miles ? 1 : 0;
}
void eui_set_channel(unsigned band, uint32_t hz)
{
    w32_ram(channel_work(band), hz);
    w32_ram(channel_work(band) + 4, 0);
    confirm_band(band, hz);
}
void eui_set_stock_setting(unsigned address, unsigned value)
{
    if (address < 0x20000u) aprs_ui_test_ram[address] = (uint8_t)value;
}
void eui_set_settings_interval(unsigned seconds)
{
    aprs_settings_state()->active.interval_s = (uint16_t)seconds;
    aprs_settings_state()->draft.interval_s = (uint16_t)seconds;
}
unsigned eui_settings_interval(unsigned draft)
{
    return draft ? aprs_settings_state()->draft.interval_s : aprs_settings_state()->active.interval_s;
}

void eui_heard_clear(void)
{
    HEARD->count = 0;
    HEARD->read_index = 0;
    memset(&HEARD->detail, 0, sizeof HEARD->detail);
    memset(HEARD->entries, 0, sizeof HEARD->entries);
}
void eui_heard_set(unsigned index, const char *call, uint32_t time_ms, int has_position,
                   int32_t latitude, int32_t longitude, unsigned packets, unsigned motion,
                   int repeated, const char *packet)
{
    struct aprs_heard_entry *e;
    if (index >= APRS_HEARD_CAPACITY) return;
    e = &HEARD->entries[index];
    memset(e, 0, sizeof *e);
    e->time_ms = time_ms;
    strncpy(e->call, call, sizeof e->call - 1);
    if (packet) strncpy(e->packet, packet, sizeof e->packet - 1);
    e->packets = (uint16_t)packets;
    e->motion = (uint8_t)motion;
    e->repeated = (uint8_t)repeated;
    e->has_position = (uint8_t)(has_position != 0);
    e->position.latitude = latitude;
    e->position.longitude = longitude;
    e->length = packets ? 60 : 0;
    if (index + 1 > HEARD->count) HEARD->count = index + 1;
    EDITOR->heard_count = (uint8_t)HEARD->count;
}
void eui_heard_detail(unsigned index)
{
    if (index < HEARD->count) HEARD->detail = HEARD->entries[index];
}

void eui_modchip_clear(void)
{
    memset(aprs_ui_test_ram + LINK_COMP_ADDR, 0, sizeof(struct link_companion));
    memset(aprs_ui_test_ram + LINK_MSG_STATE_ADDR, 0, sizeof(struct link_msg_state));
    aprs_ui_test_ram[0x1c00cu] = 0;
    aprs_ui_test_ram[0x1c00d] = 0;
    aprs_ui_test_ram[0x1c00e] = 0;
    aprs_ui_test_ram[0x1c00f] = 0;
}
void eui_modchip_peer(unsigned link, unsigned heard, unsigned info, unsigned ip0, unsigned ip1,
                      unsigned ip2, unsigned ip3, const char *build, unsigned heard_s,
                      unsigned grant_s, unsigned msg_s, unsigned now_ms)
{
    /* 0x1c00c is the platform module pointer (big-endian u32). */
    aprs_ui_test_ram[0x1c00c] = 0;
    aprs_ui_test_ram[0x1c00d] = 0;
    aprs_ui_test_ram[0x1c00e] = 0;
    aprs_ui_test_ram[0x1c00f] = 1;
    w32_ram(LINK_COMP_ADDR, LINK_COMP_MAGIC);
    w32_ram(LINK_COMP_ADDR + offsetof(struct link_companion, passes), 1234u);
    aprs_ui_test_ram[LINK_COMP_ADDR + offsetof(struct link_companion, link)] = (uint8_t)link;
    w32_ram(LINK_COMP_ADDR + offsetof(struct link_companion, peer_age),
            heard ? heard_s * LINK_COMP_PASSES_PER_S : LINK_COMP_NEVER);
    aprs_ui_test_ram[LINK_COMP_ADDR + offsetof(struct link_companion, info)] = (uint8_t)(info ? 1 : 0);
    aprs_ui_test_ram[LINK_COMP_ADDR + offsetof(struct link_companion, ip)] = (uint8_t)ip0;
    aprs_ui_test_ram[LINK_COMP_ADDR + offsetof(struct link_companion, ip) + 1] = (uint8_t)ip1;
    aprs_ui_test_ram[LINK_COMP_ADDR + offsetof(struct link_companion, ip) + 2] = (uint8_t)ip2;
    aprs_ui_test_ram[LINK_COMP_ADDR + offsetof(struct link_companion, ip) + 3] = (uint8_t)ip3;
    memset(aprs_ui_test_ram + LINK_COMP_ADDR + offsetof(struct link_companion, xver), 0, 8);
    if (build) memcpy(aprs_ui_test_ram + LINK_COMP_ADDR + offsetof(struct link_companion, xver), build,
                      strlen(build) > 8 ? 8 : strlen(build));
    w32_ram(LINK_COMP_ADDR + offsetof(struct link_companion, grant_left),
            grant_s * LINK_COMP_PASSES_PER_S);
    w32_ram(LINK_MSG_STATE_ADDR, LINK_MSG_STATE_MAGIC);
    if (msg_s) {
        aprs_ui_test_ram[LINK_MSG_STATE_ADDR + offsetof(struct link_msg_state, authorized)] = 1;
        w32_ram(LINK_MSG_STATE_ADDR + offsetof(struct link_msg_state, auth_until_ms),
                now_ms + msg_s * 1000u);
    }
}
void eui_modchip_pass(unsigned passes)
{
    w32_ram(LINK_COMP_ADDR + offsetof(struct link_companion, passes), passes);
}
void eui_modchip_request(void)
{
    /* Expose the resident request/watch word for assertions. */
    aprs_ui_test_ram[0x1c00c] = aprs_ui_test_ram[0x1c00c];
}

uint32_t eui_modchip_request_value(void)
{
    return r32_ram(LINK_COMP_ADDR + offsetof(struct link_companion, request));
}
unsigned eui_modchip_watch(void)
{
    return aprs_ui_test_ram[LINK_COMP_ADDR + offsetof(struct link_companion, watch)];
}

void eui_native_press(unsigned band)
{
    aprs_ui_test_ram[0x1397b] = (uint8_t)(0x8b | ((band & 1u) << 6));
    aprs_ui_test_ram[0xce9] = (uint8_t)(3u + (band & 1u));
    mapped = 0;
    key_event(3u + (band & 1u), 0x17);
    (void)aprs_ui_action(0x21);
    aprs_ui_tick();
    (void)aprs_ui_action(0x22);
    eui_release();
}

void eui_dial_native(unsigned band, int delta)
{
    if (band < 2) dial_steps[band] += delta;
}
void eui_dial_editor(unsigned band, int delta)
{
    unsigned address = 0x12049u + (band ? 1u : 0u);
    aprs_ui_test_ram[address] = (uint8_t)(aprs_ui_test_ram[address] + delta);
}

void eui_page(void)
{
    uint8_t *page = aprs_ui_test_ram + 0xd1c;
    unsigned screen = rd16(0x13983u);
    unsigned i;
    page[0] = 9;
    page[1] = screen == MODCHIP_SCREEN ? (uint8_t)(MODCHIP_SCREEN - 1u) : 85u;
    page[2] = 0;
    page[3] = 1;
    page[4] = 1;
    page[5] = 0;
    page[6] = 0;
    page[7] = 0;
    page[8] = 0;
    for (i = 9; i < 191; ++i) page[i] = ' ';
    aprs_ui_page(page);
}

void eui_menu_page(void)
{
    (void)aprs_menu_page(1, 0, 0, 0);
    aprs_ui_test_ram[0xc94 + 5] = 2;
    aprs_ui_test_ram[0xc94 + 0x440] = 1;
}

void eui_block(uint8_t *out)
{
    memcpy(out, aprs_ui_test_ram + 0xc94, 0x444);
    out[5] = 2;
    out[0x440] = 1;
}

/* Stock pop model for setting screens opened from MENU: the stock key
 * handler moves the screen stack on an unconsumed BACK/MENU action. */
void eui_stock_pop(void)
{
    unsigned depth = aprs_ui_test_ram[0x139d7u];
    if (depth) {
        unsigned at = 0x13987u + 4u * (depth - 1u);
        unsigned id = (unsigned)aprs_ui_test_ram[at] << 8 | aprs_ui_test_ram[at + 1];
        aprs_ui_test_ram[0x13983] = (uint8_t)(id >> 8);
        aprs_ui_test_ram[0x13984] = (uint8_t)id;
        aprs_ui_test_ram[0x139d7] = (uint8_t)(depth - 1u);
        aprs_ui_test_ram[0xce9] = id == 1 ? 6u : id == 0 ? (uint8_t)(3u + ((aprs_ui_test_ram[0x1397b] >> 6) & 1u)) : 0x1du;
    }
}

/* Small accessors for assertions that are not pixels (state checks paired
 * with the rendered screen assertions in the Python suite). */
unsigned eui_state_owned(void) { return STATE->owned; }
unsigned eui_state_pending_open(void) { return STATE->pending_open; }
unsigned eui_editor_page(void) { return EDITOR->page; }
unsigned eui_editor_selected(void) { return EDITOR->selected; }
unsigned eui_owner(void) { return aprs_owner; }
unsigned eui_channel(void) { return aprs_channel; }
unsigned eui_dial_owner(void) { return aprs_dial_owner; }
void eui_set_draft_interval(unsigned seconds)
{
    aprs_settings_state()->draft.interval_s = (uint16_t)seconds;
}
void eui_set_active_interval(unsigned seconds)
{
    aprs_settings_state()->active.interval_s = (uint16_t)seconds;
}
