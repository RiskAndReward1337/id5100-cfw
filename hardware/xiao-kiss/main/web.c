/* Wi-Fi side of ID5100RX: home-LAN station, heard-frame ring, a small web UI
 * and token-gated OTA. The radio link and BLE KISS stay in bridge.c; this file
 * only ever reads frames that bridge.c already CRC-checked.
 *
 * Endpoints (all on port 80):
 *   GET  /             map + heard list (index.html, decodes AX.25 in the browser)
 *   GET  /api/frames   ?since=SEQ -> {"now":ms,"seq":N,"frames":[{"s":seq,"t":ms,"h":"hex"}]}
 *   GET  /api/status   uptime, counters, Wi-Fi, running partition, build
 *   POST /api/ota      raw app .bin, header X-Token: OTA_TOKEN -> reboot into it
 *
 * A freshly OTA'd image boots PENDING_VERIFY and is only marked valid once it
 * has an IP and the HTTP server is up, i.e. once it can be OTA'd again. Any
 * reset before that rolls back to the previous image. */
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "frames.h"
#include "local_config.h"
#include "web.h"

#define RING 128 /* frames kept for the web UI; browsers keep their own history */

struct slot {
    uint32_t seq, at_ms;
    uint16_t len;
    uint8_t ax[MAX_AX];
};
static struct slot ring[RING];
static uint32_t next_seq = 1;
static SemaphoreHandle_t lock;
static atomic_uint frames_total, ota_ok, ota_fail;
static atomic_int connected;
static esp_netif_t *sta;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

void web_frame(const uint8_t *ax, unsigned len) {
    if (!lock || len > MAX_AX)
        return;
    xSemaphoreTake(lock, portMAX_DELAY);
    struct slot *s = &ring[next_seq % RING];
    s->seq = next_seq++;
    s->at_ms = now_ms();
    s->len = len;
    memcpy(s->ax, ax, len);
    xSemaphoreGive(lock);
    atomic_fetch_add(&frames_total, 1);
}

/* ---- HTTP ---- */
extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[] asm("_binary_index_html_end");

static esp_err_t get_index(httpd_req_t *r) {
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_set_hdr(r, "Cache-Control", "no-cache");
    return httpd_resp_send(r, index_html_start, index_html_end - index_html_start);
}

static esp_err_t get_frames(httpd_req_t *r) {
    char q[32], v[12];
    uint32_t since = 0;
    if (httpd_req_get_url_query_str(r, q, sizeof q) == ESP_OK &&
        httpd_query_key_value(q, "since", v, sizeof v) == ESP_OK)
        since = strtoul(v, NULL, 10);
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    static char buf[2 * MAX_AX + 64]; /* httpd runs one request at a time */
    xSemaphoreTake(lock, portMAX_DELAY);
    uint32_t last = next_seq - 1, first = last >= RING ? last - RING + 1 : 1;
    if (since + 1 > first)
        first = since + 1;
    snprintf(buf, sizeof buf, "{\"now\":%lu,\"seq\":%lu,\"frames\":[", (unsigned long)now_ms(),
             (unsigned long)last);
    xSemaphoreGive(lock);
    httpd_resp_send_chunk(r, buf, HTTPD_RESP_USE_STRLEN);
    for (uint32_t seq = first; seq <= last; seq++) {
        xSemaphoreTake(lock, portMAX_DELAY);
        const struct slot *s = &ring[seq % RING];
        int ok = s->seq == seq;
        int n = 0;
        if (ok) {
            n = snprintf(buf, sizeof buf, "%s{\"s\":%lu,\"t\":%lu,\"h\":\"", seq == first ? "" : ",",
                         (unsigned long)s->seq, (unsigned long)s->at_ms);
            for (unsigned i = 0; i < s->len; i++)
                n += snprintf(buf + n, sizeof buf - n, "%02x", s->ax[i]);
            n += snprintf(buf + n, sizeof buf - n, "\"}");
        }
        xSemaphoreGive(lock);
        if (ok)
            httpd_resp_send_chunk(r, buf, n);
    }
    httpd_resp_send_chunk(r, "]}", 2);
    return httpd_resp_send_chunk(r, NULL, 0);
}

static esp_err_t get_status(httpd_req_t *r) {
    const esp_app_desc_t *d = esp_app_get_description();
    const esp_partition_t *run = esp_ota_get_running_partition();
    wifi_ap_record_t ap = {0};
    int rssi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
    esp_ota_img_states_t ost = ESP_OTA_IMG_UNDEFINED;
    esp_ota_get_state_partition(run, &ost);
    const char *os = ost == ESP_OTA_IMG_VALID ? "valid" : ost == ESP_OTA_IMG_PENDING_VERIFY ? "pending"
                   : ost == ESP_OTA_IMG_NEW ? "new" : "undefined";
    char buf[560];
    snprintf(buf, sizeof buf,
             "{\"ota_state\":\"%s\",\"uptime_ms\":%lu,\"frames\":%u,\"ble_subscribed\":%d,\"rssi\":%d,"
             "\"heap\":%lu,\"partition\":\"%s\",\"version\":\"%s\",\"built\":\"%s %s\","
             "\"idf\":\"%s\",\"ota_ok\":%u,\"ota_fail\":%u}",
             os, (unsigned long)now_ms(), atomic_load(&frames_total), bridge_subscribed(), rssi,
             (unsigned long)esp_get_free_heap_size(), run ? run->label : "?", d->version, d->date,
             d->time, d->idf_ver, atomic_load(&ota_ok), atomic_load(&ota_fail));
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, buf);
}

static void reboot_task(void *arg) {
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
}

static esp_err_t ota_reject(httpd_req_t *r, const char *status, const char *why) {
    atomic_fetch_add(&ota_fail, 1);
    printf("OTA rejected: %s\n", why);
    httpd_resp_set_status(r, status);
    return httpd_resp_sendstr(r, why);
}

static esp_err_t post_ota(httpd_req_t *r) {
    char tok[64];
    if (httpd_req_get_hdr_value_str(r, "X-Token", tok, sizeof tok) != ESP_OK ||
        strcmp(tok, OTA_TOKEN))
        return ota_reject(r, "403 Forbidden", "bad token\n");
    const esp_partition_t *to = esp_ota_get_next_update_partition(NULL);
    if (!to || r->content_len < 1024 || r->content_len > to->size)
        return ota_reject(r, "400 Bad Request", "bad length\n");
    static char buf[4096];
    esp_ota_handle_t h = 0;
    size_t got = 0;
    int checked = 0;
    while (got < r->content_len) {
        int n = httpd_req_recv(r, buf, sizeof buf);
        if (n == HTTPD_SOCK_ERR_TIMEOUT)
            continue;
        if (n <= 0) {
            if (h)
                esp_ota_abort(h);
            return ota_reject(r, "400 Bad Request", "receive failed\n");
        }
        if (!checked) {
            /* Refuse anything that is not this project before touching flash. */
            const size_t at = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t);
            if (n < (int)(at + sizeof(esp_app_desc_t)))
                return ota_reject(r, "400 Bad Request", "short first chunk\n");
            const esp_app_desc_t *nd = (const esp_app_desc_t *)(buf + at);
            if (nd->magic_word != ESP_APP_DESC_MAGIC_WORD ||
                strcmp(nd->project_name, esp_app_get_description()->project_name))
                return ota_reject(r, "400 Bad Request", "not a xiao_kiss image\n");
            if (esp_ota_begin(to, OTA_WITH_SEQUENTIAL_WRITES, &h) != ESP_OK)
                return ota_reject(r, "500 Internal Server Error", "ota begin failed\n");
            printf("OTA -> %s, %u bytes, version %s\n", to->label, (unsigned)r->content_len,
                   nd->version);
            checked = 1;
        }
        if (esp_ota_write(h, buf, n) != ESP_OK) {
            esp_ota_abort(h);
            return ota_reject(r, "500 Internal Server Error", "flash write failed\n");
        }
        got += n;
    }
    if (esp_ota_end(h) != ESP_OK) /* validates the image (and its SHA-256) */
        return ota_reject(r, "400 Bad Request", "image did not validate\n");
    if (esp_ota_set_boot_partition(to) != ESP_OK)
        return ota_reject(r, "500 Internal Server Error", "set boot failed\n");
    atomic_fetch_add(&ota_ok, 1);
    httpd_resp_sendstr(r, "ok, rebooting into new image\n");
    xTaskCreate(reboot_task, "reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static void start_http(void) {
    static httpd_handle_t srv;
    if (srv)
        return;
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.stack_size = 8192;
    c.recv_wait_timeout = 10;
    if (httpd_start(&srv, &c) != ESP_OK) {
        printf("httpd start failed\n");
        return;
    }
    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = get_index},
        {.uri = "/api/frames", .method = HTTP_GET, .handler = get_frames},
        {.uri = "/api/status", .method = HTTP_GET, .handler = get_status},
        {.uri = "/api/ota", .method = HTTP_POST, .handler = post_ota},
    };
    for (unsigned i = 0; i < sizeof uris / sizeof *uris; i++)
        httpd_register_uri_handler(srv, &uris[i]);
    /* We can be reached and re-flashed: this image is good enough to keep. */
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
        st == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
        printf("OTA image marked valid\n");
    }
}

/* ---- Wi-Fi ---- */
static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        atomic_store(&connected, 0);
        vTaskDelay(pdMS_TO_TICKS(2000)); /* event task; a short back-off is fine */
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        printf("Wi-Fi up: http://" IPSTR "/\n", IP2STR(&e->ip_info.ip));
        atomic_store(&connected, 1);
        start_http();
    }
}

void web_start(void) {
    lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    sta = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(sta, "id5100");
    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&ic));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
    wifi_config_t wc = {.sta = {.ssid = WIFI_SSID,
                                .password = WIFI_PSK,
                                .threshold.authmode = WIFI_AUTH_WPA2_PSK,
                                .scan_method = WIFI_ALL_CHANNEL_SCAN,
                                .sort_method = WIFI_CONNECT_AP_BY_SIGNAL}};
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());
}
