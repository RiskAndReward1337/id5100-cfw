#include <stdatomic.h>
#include <stdio.h>
#include "driver/gpio.h"
#include "driver/uart.h"
#include "nvs_flash.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "host/util/util.h"
void ble_store_config_init(void); /* NimBLE store/config, declared as in IDF bleprph */
#include "frames.h"
#include "link_rx.h"
#include "web.h"

#define UUID(n)                                                                                    \
    BLE_UUID128_INIT(0xbb, 0x68, 0x1f, 0x96, 0xb0, 0x01, 0x49, 0xae, 0xc9, 0x46, 0x2a, 0xba, n, 0, \
                     0, 0)
static const ble_uuid128_t service = UUID(1), sink = UUID(2), source = UUID(3);
static uint16_t notify_handle;
static uint8_t own;
static atomic_uint session, ignored;
static unsigned epoch;
static void subscribe(uint16_t h) { atomic_store(&session, (++epoch << 16) | h); }
int bridge_subscribed(void) { return (uint16_t)atomic_load(&session) != BLE_HS_CONN_HANDLE_NONE; }
static int access_cb(uint16_t c, uint16_t a, struct ble_gatt_access_ctxt *ctx, void *arg) {
    if (ctx->op != BLE_GATT_ACCESS_OP_WRITE_CHR)
        return BLE_ATT_ERR_READ_NOT_PERMITTED;
    atomic_fetch_add(&ignored, OS_MBUF_PKTLEN(ctx->om));
    return 0;
}
static const struct ble_gatt_svc_def services[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &service.u,
     .characteristics =
         (struct ble_gatt_chr_def[]){{.uuid = &sink.u,
                                      .access_cb = access_cb,
                                      .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP},
                                     {.uuid = &source.u,
                                      .access_cb = access_cb,
                                      .flags = BLE_GATT_CHR_F_NOTIFY,
                                      .val_handle = &notify_handle},
                                     {0}}},
    {0}};
static void advertise(void);
static int gap(struct ble_gap_event *e, void *arg) {
    switch (e->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (e->connect.status)
            advertise();
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        subscribe(BLE_HS_CONN_HANDLE_NONE);
        advertise();
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        /* The phone still holds an old key for us (e.g. our store was wiped):
         * forget our side and let it pair afresh instead of failing forever. */
        struct ble_gap_conn_desc d;
        if (!ble_gap_conn_find(e->repeat_pairing.conn_handle, &d))
            ble_store_util_delete_peer(&d.peer_id_addr);
        printf("repeat pairing: old bond dropped\n");
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    case BLE_GAP_EVENT_ENC_CHANGE:
        printf("encryption %s\n", e->enc_change.status ? "failed" : "on");
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (e->subscribe.attr_handle == notify_handle) {
            subscribe(e->subscribe.cur_notify ? e->subscribe.conn_handle : BLE_HS_CONN_HANDLE_NONE);
            printf("KISS notifications %u\n", e->subscribe.cur_notify);
        }
        break;
    }
    return 0;
}
static void advertise(void) {
    struct ble_hs_adv_fields f = {.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
                                  .uuids128 = &service,
                                  .num_uuids128 = 1,
                                  .uuids128_is_complete = 1,
                                  .name = (const uint8_t *)"ID5100RX",
                                  .name_len = 8,
                                  .name_is_complete = 1};
    struct ble_gap_adv_params p = {.conn_mode = BLE_GAP_CONN_MODE_UND,
                                   .disc_mode = BLE_GAP_DISC_MODE_GEN};
    ESP_ERROR_CHECK(ble_gap_adv_set_fields(&f));
    ESP_ERROR_CHECK(ble_gap_adv_start(own, NULL, BLE_HS_FOREVER, &p, gap, NULL));
}
static void sync_host(void) {
    ESP_ERROR_CHECK(ble_hs_id_infer_auto(0, &own));
    advertise();
}
static void reset_host(int reason) { subscribe(BLE_HS_CONN_HANDLE_NONE); }
static void host(void *arg) {
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static int deliver(unsigned id, uint8_t *buf, unsigned n) {
    uint16_t conn = id;
    for (unsigned retries = 0; n;) {
        if (atomic_load(&session) != id)
            return 0;
        unsigned mtu = ble_att_mtu(conn);
        if (mtu < 23)
            return 0;
        unsigned chunk = n < mtu - 3 ? n : mtu - 3;
        struct os_mbuf *om = ble_hs_mbuf_from_flat(buf, chunk);
        /* NimBLE consumes om even on failure. */
        int rc = om ? ble_gatts_notify_custom(conn, notify_handle, om) : BLE_HS_ENOMEM;
        if (rc) {
            if ((rc != BLE_HS_ENOMEM && rc != BLE_HS_EBUSY) || ++retries > 10)
                return 0;
            vTaskDelay(1);
        } else {
            buf += chunk;
            n -= chunk;
            retries = 0;
        }
    }
    return 1;
}
void app_main(void) {
    ESP_ERROR_CHECK(gpio_set_direction(11, GPIO_MODE_DISABLE));
    ESP_ERROR_CHECK(gpio_set_pull_mode(11, GPIO_FLOATING));
    uart_config_t cfg = {.baud_rate = 9600,
                         .data_bits = UART_DATA_8_BITS,
                         .parity = UART_PARITY_DISABLE,
                         .stop_bits = UART_STOP_BITS_1,
                         .source_clk = UART_SCLK_DEFAULT};
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 4096, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, -1, 12, -1, -1));
    ESP_ERROR_CHECK(gpio_set_pull_mode(12, GPIO_FLOATING));
    subscribe(BLE_HS_CONN_HANDLE_NONE);
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sync_cb = sync_host;
    ble_hs_cfg.reset_cb = reset_host;
    /* Just Works bonding, keys persisted in NVS (CONFIG_BT_NIMBLE_NVS_PERSIST) so a
     * reboot or OTA doesn't strand the phone's bond and spam "tap to pair". */
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_store_config_init();
    ble_svc_gap_init();
    ble_svc_gatt_init();
    ESP_ERROR_CHECK(ble_svc_gap_device_name_set("ID5100RX"));
    ESP_ERROR_CHECK(ble_gatts_count_cfg(services));
    ESP_ERROR_CHECK(ble_gatts_add_svcs(services));
    nimble_port_freertos_init(host);
    web_start();
    static struct parser p;
    static struct link_rx link;
    static uint8_t kiss[MAX_WIRE];
    unsigned prev = atomic_load(&session);
    for (;;) {
        uint8_t bytes[64];
        int n = uart_read_bytes(UART_NUM_1, bytes, sizeof bytes, pdMS_TO_TICKS(30));
        unsigned id = atomic_load(&session);
        if (prev != id) {
            p.active = 0;
            prev = id;
            uart_flush_input(UART_NUM_1);
            continue;
        }
        for (int i = 0; i < n; i++) {
            unsigned len = feed(&p, bytes[i]);
            if (!len)
                continue;
            const uint8_t *ax;
            unsigned ax_len;
            switch (link_rx_body(&link, p.data, len, &ax, &ax_len)) {
            case LINK_EV_AX25: {
                web_frame(ax, ax_len);
                int sent = (uint16_t)id != BLE_HS_CONN_HANDLE_NONE &&
                           deliver(id, kiss, encode(kiss, ax, ax_len, 1));
                printf("AX25=%u queued=%d ignored=%u\n", ax_len, sent, atomic_load(&ignored));
                break;
            }
            case LINK_EV_COMMIT:
                web_head(&link);
                break;
            case LINK_EV_STATS:
                web_link_stats(&link);
                break;
            }
        }
    }
}
