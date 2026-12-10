#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"

#include "sk9822.h"

#include "esp_system.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_http_server.h"
#include "mqtt_client.h"

#include "tcpip_adapter.h"
#include "lwip/err.h"
#include "lwip/sys.h"

#define BTN_COLOR_GPIO        GPIO_NUM_12
#define BTN_BRIGHT_UP_GPIO    GPIO_NUM_13
#define BTN_BRIGHT_DOWN_GPIO  GPIO_NUM_14

static const uint8_t colors[][3] = {
    {255, 0, 0},
    {0, 255, 0},
    {0, 0, 255},
    {255, 255, 255},
    {255, 255, 0},
    {0, 255, 255},
    {255, 0, 255}
};

static const int color_count = sizeof(colors) / sizeof(colors[0]);

static const char *color_names[] = {"red", "green", "blue", "white", "yellow", "cyan", "magenta"};

static int color_index = 0;
static int power_on = 1;
static int g_setup_enabled = 0;
static uint8_t brightness = 16;
static uint8_t custom_r = 0;
static uint8_t custom_g = 0;
static uint8_t custom_b = 0;
static int custom_color = 0;
static volatile int g_ap_clients = 0;
static volatile TickType_t g_setup_activity = 0;

#define SETUP_HOLD_MS          5000
/* Setup mode ends after this long with no AP client connected and no web request. */
#define SETUP_IDLE_TIMEOUT_MS  (5 * 60 * 1000)
#define SETUP_AP_SSID          "NightLight-Setup"

static const char *TAG = "nightlight";

typedef struct {
    char ssid[33];
    char pass[65];
    char mqtt_uri[128];
    char mqtt_user[64];
    char mqtt_pass[64];
} app_config_t;

static app_config_t g_cfg;

static httpd_handle_t g_server = NULL;
static esp_mqtt_client_handle_t g_mqtt = NULL;
static volatile int g_mqtt_connected = 0;
static volatile int g_sta_has_ip = 0;
static volatile int g_scan_busy = 0;  /* pauses STA reconnects while a scan runs */
static TaskHandle_t s_mqtt_task = NULL;
static char g_device_id[13] = {0};
static char g_lwt_topic[96] = {0};

static void init_device_id(void);
static void publish_state(esp_mqtt_client_handle_t client);
static void publish_info(esp_mqtt_client_handle_t client);

static int setup_mode_active(void) {
    return g_setup_enabled;
}

static void setup_touch(void) {
    g_setup_activity = xTaskGetTickCount();
}

static void update_leds(void) {
    if (setup_mode_active()) return;
    if (!power_on) {
        sk9822_set_color(0, 0, 0, 0);
        return;
    }
    if (custom_color) {
        sk9822_set_color(custom_r, custom_g, custom_b, brightness);
    } else {
        sk9822_set_color(colors[color_index][0], colors[color_index][1],
                         colors[color_index][2], brightness);
    }
}

static void nvs_init_safe(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

#define NVS_NS "nightlight"

static void load_config(void) {
    memset(&g_cfg, 0, sizeof(g_cfg));
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    size_t len;
    len = sizeof(g_cfg.ssid); nvs_get_str(h, "wifi_ssid", g_cfg.ssid, &len);
    len = sizeof(g_cfg.pass); nvs_get_str(h, "wifi_pass", g_cfg.pass, &len);
    len = sizeof(g_cfg.mqtt_uri); nvs_get_str(h, "mqtt_uri", g_cfg.mqtt_uri, &len);
    len = sizeof(g_cfg.mqtt_user); nvs_get_str(h, "mqtt_user", g_cfg.mqtt_user, &len);
    len = sizeof(g_cfg.mqtt_pass); nvs_get_str(h, "mqtt_pass", g_cfg.mqtt_pass, &len);
    uint8_t en = 0;
    nvs_get_u8(h, "setup_enabled", &en);
    g_setup_enabled = en ? 1 : 0;
    nvs_close(h);
    if (strlen(g_cfg.mqtt_uri) == 0) {
        strncpy(g_cfg.mqtt_uri, "mqtt://localhost:1883", sizeof(g_cfg.mqtt_uri) - 1);
    }
}

static void save_config(const app_config_t *cfg) {
    nvs_handle_t h;
    ESP_ERROR_CHECK(nvs_open(NVS_NS, NVS_READWRITE, &h));
    nvs_set_str(h, "wifi_ssid", cfg->ssid);
    nvs_set_str(h, "wifi_pass", cfg->pass);
    nvs_set_str(h, "mqtt_uri", cfg->mqtt_uri);
    nvs_set_str(h, "mqtt_user", cfg->mqtt_user);
    nvs_set_str(h, "mqtt_pass", cfg->mqtt_pass);
    nvs_set_u8(h, "setup_enabled", 0);
    nvs_commit(h);
    nvs_close(h);
    g_cfg = *cfg;
    g_setup_enabled = 0;
}

static void url_decode(char *dst, const char *src, size_t dst_size) {
    size_t di = 0;
    for (size_t i = 0; src[i] && di < dst_size - 1; i++) {
        if (src[i] == '+') {
            dst[di++] = ' ';
        } else if (src[i] == '%' && src[i+1] && src[i+2]) {
            char hex[3] = { src[i+1], src[i+2], 0 };
            dst[di++] = (char)strtol(hex, NULL, 16);
            i += 2;
        } else {
            dst[di++] = src[i];
        }
    }
    dst[di] = '\0';
}

static int get_field(const char *body, const char *key, char *out, size_t out_size) {
    char search[32];
    snprintf(search, sizeof(search), "%s=", key);
    const char *p = strstr(body, search);
    if (!p) return -1;
    p += strlen(search);
    const char *end = strchr(p, '&');
    size_t vlen = end ? (size_t)(end - p) : strlen(p);
    char tmp[256];
    if (vlen >= sizeof(tmp)) vlen = sizeof(tmp) - 1;
    memcpy(tmp, p, vlen);
    tmp[vlen] = '\0';
    url_decode(out, tmp, out_size);
    return 0;
}

static void restart_task(void *pv) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_restart();
}

static int color_index_from_name(const char *name) {
    if (!name) return -1;
    if (strcmp(name, "red") == 0) return 0;
    if (strcmp(name, "green") == 0) return 1;
    if (strcmp(name, "blue") == 0) return 2;
    if (strcmp(name, "white") == 0) return 3;
    if (strcmp(name, "yellow") == 0) return 4;
    if (strcmp(name, "cyan") == 0) return 5;
    if (strcmp(name, "magenta") == 0) return 6;
    return -1;
}

static int parse_rgb(const char *input, uint8_t *r, uint8_t *g, uint8_t *b) {
    if (!input || !r || !g || !b) return -1;
    char buf[64];
    strncpy(buf, input, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    char *p = buf;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '#') p++;

    size_t len = strlen(p);
    while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t' ||
           p[len - 1] == '\r' || p[len - 1] == '\n')) {
        p[--len] = '\0';
    }

    int ri, gi, bi;
    if (sscanf(p, "%d , %d , %d", &ri, &gi, &bi) == 3 ||
        sscanf(p, "%d %d %d", &ri, &gi, &bi) == 3) {
        if (ri < 0 || ri > 255 || gi < 0 || gi > 255 || bi < 0 || bi > 255) return -1;
        *r = (uint8_t)ri; *g = (uint8_t)gi; *b = (uint8_t)bi;
        return 0;
    }

    len = strlen(p);
    if (len == 6 || len == 3) {
        for (size_t i = 0; i < len; i++) {
            if (!isxdigit((unsigned char)p[i])) return -1;
        }
        unsigned int rv, gv, bv;
        if (len == 6) {
            if (sscanf(p, "%02x%02x%02x", &rv, &gv, &bv) != 3) return -1;
        } else {
            if (sscanf(p, "%1x%1x%1x", &rv, &gv, &bv) != 3) return -1;
            rv *= 17; gv *= 17; bv *= 17;
        }
        *r = (uint8_t)rv; *g = (uint8_t)gv; *b = (uint8_t)bv;
        return 0;
    }
    return -1;
}

static void set_rgb_color(uint8_t r, uint8_t g, uint8_t b) {
    custom_r = r;
    custom_g = g;
    custom_b = b;
    custom_color = 1;
    update_leds();
}

static void init_device_id(void) {
    if (g_device_id[0]) return;
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(g_device_id, sizeof(g_device_id), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data) {
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;
    switch (event->event_id) {
        case MQTT_EVENT_CONNECTED: {
            ESP_LOGI(TAG, "MQTT connected");
            g_mqtt_connected = 1;
            init_device_id();
            char topic[96];
            snprintf(topic, sizeof(topic), "nightlight/%s/color/command", g_device_id);
            esp_mqtt_client_subscribe(event->client, topic, 0);
            snprintf(topic, sizeof(topic), "nightlight/%s/brightness/command", g_device_id);
            esp_mqtt_client_subscribe(event->client, topic, 0);
            snprintf(topic, sizeof(topic), "nightlight/%s/power/command", g_device_id);
            esp_mqtt_client_subscribe(event->client, topic, 0);

            snprintf(topic, sizeof(topic), "nightlight/%s/availability", g_device_id);
            esp_mqtt_client_publish(event->client, topic, "online", 0, 0, 1);
            publish_state(event->client);
            publish_info(event->client);
            break;
        }
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "MQTT disconnected");
            g_mqtt_connected = 0;
            break;
        case MQTT_EVENT_DATA: {
            char topic[64];
            char data[128];
            int tlen = event->topic_len < (int)sizeof(topic) - 1 ? event->topic_len : (int)sizeof(topic) - 1;
            int dlen = event->data_len < (int)sizeof(data) - 1 ? event->data_len : (int)sizeof(data) - 1;
            memcpy(topic, event->topic, tlen); topic[tlen] = '\0';
            memcpy(data, event->data, dlen); data[dlen] = '\0';

            init_device_id();
            char base[64];
            snprintf(base, sizeof(base), "nightlight/%s", g_device_id);
            size_t base_len = strlen(base);
            int handled = 0;
            if (strncmp(topic, base, base_len) == 0) {
                const char *suffix = topic + base_len;
                if (strcmp(suffix, "/color/command") == 0) {
                    handled = 1;
                    uint8_t r, g, b;
                    if (parse_rgb(data, &r, &g, &b) == 0) {
                        set_rgb_color(r, g, b);
                    } else {
                        int idx = color_index_from_name(data);
                        if (idx < 0) idx = atoi(data);
                        if (idx >= 0 && idx < color_count) {
                            color_index = idx;
                            custom_color = 0;
                            update_leds();
                        }
                    }
                    publish_state(event->client);
                } else if (strcmp(suffix, "/brightness/command") == 0) {
                    handled = 1;
                    int b = atoi(data);
                    if (b < 0) b = 0;
                    if (b > 31) b = 31;
                    brightness = (uint8_t)b;
                    update_leds();
                    publish_state(event->client);
                } else if (strcmp(suffix, "/power/command") == 0) {
                    handled = 1;
                    if (strcasecmp(data, "on") == 0 || strcmp(data, "1") == 0 || strcasecmp(data, "true") == 0) {
                        power_on = 1;
                    } else if (strcasecmp(data, "off") == 0 || strcmp(data, "0") == 0 || strcasecmp(data, "false") == 0) {
                        power_on = 0;
                    }
                    update_leds();
                    publish_state(event->client);
                }
            }
            (void)handled;
            break;
        }
        case MQTT_EVENT_ERROR:
            ESP_LOGI(TAG, "MQTT error");
            break;
        default:
            break;
    }
}

static void publish_state(esp_mqtt_client_handle_t client) {
    /* Calls from other tasks pass NULL; skip while offline so we never block on
       the client's API lock during a reconnect attempt. State is republished
       on MQTT_EVENT_CONNECTED. */
    if (!client) {
        if (!g_mqtt_connected) return;
        client = g_mqtt;
    }
    if (!client) return;
    init_device_id();
    char color_str[16];
    if (custom_color) {
        snprintf(color_str, sizeof(color_str), "#%02X%02X%02X", custom_r, custom_g, custom_b);
    } else {
        strncpy(color_str, color_names[color_index >= 0 && color_index < color_count ? color_index : 0], sizeof(color_str) - 1);
        color_str[sizeof(color_str) - 1] = '\0';
    }
    char topic[96];
    snprintf(topic, sizeof(topic), "nightlight/%s/color/state", g_device_id);
    esp_mqtt_client_publish(client, topic, color_str, 0, 0, 1);

    char bbuf[8];
    snprintf(bbuf, sizeof(bbuf), "%u", (unsigned)brightness);
    snprintf(topic, sizeof(topic), "nightlight/%s/brightness/state", g_device_id);
    esp_mqtt_client_publish(client, topic, bbuf, 0, 0, 1);

    snprintf(topic, sizeof(topic), "nightlight/%s/power/state", g_device_id);
    esp_mqtt_client_publish(client, topic, power_on ? "on" : "off", 0, 0, 1);
}

static void publish_info(esp_mqtt_client_handle_t client) {
    if (!client) {
        if (!g_mqtt_connected) return;
        client = g_mqtt;
    }
    if (!client) return;
    init_device_id();
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char ip_str[16] = "0.0.0.0";
    tcpip_adapter_ip_info_t ip_info;
    if (tcpip_adapter_get_ip_info(TCPIP_ADAPTER_IF_STA, &ip_info) == ESP_OK) {
        snprintf(ip_str, sizeof(ip_str), "%s", ip4addr_ntoa(&ip_info.ip));
    }
    wifi_ap_record_t ap;
    int rssi = 0;
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) rssi = ap.rssi;
    unsigned uptime = (unsigned)(xTaskGetTickCount() / configTICK_RATE_HZ);
    char topic[96];
    snprintf(topic, sizeof(topic), "nightlight/%s/info", g_device_id);
    char payload[384];
    snprintf(payload, sizeof(payload),
        "{\"status\":\"online\",\"version\":\"%s\",\"heap\":%u,\"uptime\":%u,\"rssi\":%d,\"ip\":\"%s\",\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\"}",
        esp_get_idf_version(), (unsigned)esp_get_free_heap_size(), uptime, rssi, ip_str,
        mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    esp_mqtt_client_publish(client, topic, payload, 0, 0, 1);
}

/* Only called from mqtt_task, which owns the client's lifecycle. */
static void mqtt_create(void) {
    if (strlen(g_cfg.mqtt_uri) == 0) return;
    init_device_id();
    snprintf(g_lwt_topic, sizeof(g_lwt_topic), "nightlight/%s/availability", g_device_id);
    char uri[192];
    if (strncmp(g_cfg.mqtt_uri, "mqtt://", 7) != 0 &&
        strncmp(g_cfg.mqtt_uri, "mqtts://", 8) != 0) {
        snprintf(uri, sizeof(uri), "mqtt://%s", g_cfg.mqtt_uri);
    } else {
        strncpy(uri, g_cfg.mqtt_uri, sizeof(uri) - 1);
        uri[sizeof(uri) - 1] = '\0';
    }
    esp_mqtt_client_config_t mqtt_cfg = {
        .uri = uri,
        .username = g_cfg.mqtt_user,
        .password = g_cfg.mqtt_pass,
        .keepalive = 30,  /* dead connection detected in ~30s instead of ~120s */
        .lwt_topic = g_lwt_topic,
        .lwt_msg = "offline",
        .lwt_msg_len = 7,
        .lwt_qos = 0,
        .lwt_retain = 1,
    };
    g_mqtt = esp_mqtt_client_init(&mqtt_cfg);
    if (g_mqtt) {
        esp_mqtt_client_register_event(g_mqtt, ESP_EVENT_ANY_ID, mqtt_event_handler, g_mqtt);
        esp_mqtt_client_start(g_mqtt);
    }
}

static void mqtt_destroy(void) {
    if (!g_mqtt) return;
    g_mqtt_connected = 0;
    esp_mqtt_client_stop(g_mqtt);
    esp_mqtt_client_destroy(g_mqtt);
    g_mqtt = NULL;
}

#define MQTT_STUCK_TIMEOUT_MS (5 * 60 * 1000)

/* Owns the MQTT client. The client auto-reconnects on its own; this task only
   creates it on first IP, nudges it when WiFi comes back, and rebuilds it if
   it has been offline for too long while WiFi is up (last-resort recovery). */
static void mqtt_task(void *pv) {
    TickType_t down_since = xTaskGetTickCount();
    while (1) {
        uint32_t got_ip = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10000));
        TickType_t now = xTaskGetTickCount();

        if (!g_sta_has_ip || g_mqtt_connected) {
            down_since = now;
            continue;
        }
        if (!g_mqtt) {
            mqtt_create();
            down_since = now;
            continue;
        }
        if (got_ip) {
            /* Skip the client's reconnect back-off now that the network is back. */
            esp_mqtt_client_reconnect(g_mqtt);
        }
        if ((now - down_since) >= pdMS_TO_TICKS(MQTT_STUCK_TIMEOUT_MS)) {
            ESP_LOGW(TAG, "MQTT offline for too long, recreating client");
            mqtt_destroy();
            mqtt_create();
            down_since = xTaskGetTickCount();
        }
    }
}

static TaskHandle_t s_wifi_reconnect_task = NULL;

static void wifi_reconnect_task(void *arg) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    /* The scan restarts the connection itself when it finishes. */
    if (strlen(g_cfg.ssid) && !g_scan_busy) esp_wifi_connect();
    s_wifi_reconnect_task = NULL;
    vTaskDelete(NULL);
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        if (strlen(g_cfg.ssid)) esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        g_sta_has_ip = 0;
        if (strlen(g_cfg.ssid) && s_wifi_reconnect_task == NULL) {
            xTaskCreate(wifi_reconnect_task, "wifi_reconnect", 2048, NULL, 5, &s_wifi_reconnect_task);
        }
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STACONNECTED) {
        g_ap_clients++;
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        if (g_ap_clients > 0) g_ap_clients--;
    }
}

static void ip_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
    if (event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "Got IP: %s", ip4addr_ntoa(&event->ip_info.ip));
        g_sta_has_ip = 1;
        /* Don't touch the MQTT client here: this runs on the small system event
           task, and client calls can block for the full network timeout. */
        if (s_mqtt_task) xTaskNotifyGive(s_mqtt_task);
    }
}

static void configure_setup_ap(void) {
    wifi_config_t ap_config = {
        .ap = {
            .ssid = SETUP_AP_SSID,
            .ssid_len = strlen(SETUP_AP_SSID),
            .password = "",
            .max_connection = 4,
            .authmode = WIFI_AUTH_OPEN
        },
    };
    esp_wifi_set_config(ESP_IF_WIFI_AP, &ap_config);
}

static void wifi_init(void) {
    tcpip_adapter_init();
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &ip_event_handler, NULL));

    if (g_setup_enabled) {
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));

        configure_setup_ap();
    } else {
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    }

    if (strlen(g_cfg.ssid)) {
        ESP_LOGI(TAG, "STA SSID: %s (len=%d, pass len=%d)", g_cfg.ssid, (int)strlen(g_cfg.ssid), (int)strlen(g_cfg.pass));
        wifi_config_t sta_config;
        memset(&sta_config, 0, sizeof(sta_config));
        strncpy((char *)sta_config.sta.ssid, g_cfg.ssid, sizeof(sta_config.sta.ssid) - 1);
        strncpy((char *)sta_config.sta.password, g_cfg.pass, sizeof(sta_config.sta.password) - 1);
        sta_config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
        sta_config.sta.threshold.rssi = -127;
        if (strlen(g_cfg.pass)) {
            sta_config.sta.threshold.authmode = WIFI_AUTH_OPEN;
        }
        ESP_ERROR_CHECK(esp_wifi_set_config(ESP_IF_WIFI_STA, &sta_config));
    }

    ESP_ERROR_CHECK(esp_wifi_start());
    /* Mains-powered: disable modem sleep, which can drop packets on some APs. */
    esp_wifi_set_ps(WIFI_PS_NONE);
}

static int append_json_str(char *buf, size_t size, int pos, const char *s) {
    if (pos < 0 || (size_t)pos >= size - 1) return pos;
    if ((size_t)pos + 1 < size) buf[pos++] = '"';
    for (const char *p = s; p && *p && (size_t)pos < size - 2; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '"' || c == '\\') {
            if ((size_t)pos + 2 >= size - 1) break;
            buf[pos++] = '\\';
            buf[pos++] = (char)c;
        } else if (c == '<') {
            if ((size_t)pos + 6 >= size - 1) break;
            memcpy(buf + pos, "\\u003c", 6);
            pos += 6;
        } else if (c < 0x20) {
        } else {
            buf[pos++] = (char)c;
        }
    }
    if ((size_t)pos < size - 1) buf[pos++] = '"';
    buf[pos] = '\0';
    return pos;
}

static void scan_resume_sta(void) {
    g_scan_busy = 0;
    if (!g_sta_has_ip && strlen(g_cfg.ssid)) esp_wifi_connect();
}

static esp_err_t scan_aps_json(char *buf, size_t size) {
    wifi_scan_config_t scfg;
    memset(&scfg, 0, sizeof(scfg));
    scfg.scan_type = WIFI_SCAN_TYPE_ACTIVE;
    scfg.scan_time.active.min = 100;
    scfg.scan_time.active.max = 300;

    /* The driver refuses to scan while the STA is mid-connect, which is the
       normal state when the saved network is wrong or out of range. Stop the
       connect attempts for the duration of the scan, then resume them. */
    g_scan_busy = 1;
    esp_err_t err = esp_wifi_scan_start(&scfg, true);
    for (int attempt = 0; err != ESP_OK && attempt < 3; attempt++) {
        ESP_LOGW(TAG, "Scan refused (0x%x), pausing STA connect and retrying", err);
        esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(500));
        err = esp_wifi_scan_start(&scfg, true);
    }
    if (err != ESP_OK) {
        scan_resume_sta();
        ESP_LOGE(TAG, "WiFi scan failed (0x%x)", err);
        return err;
    }

    uint16_t num = 0;
    esp_wifi_scan_get_ap_num(&num);
    if (num > 40) num = 40;
    wifi_ap_record_t *recs = NULL;
    if (num > 0) recs = calloc(num, sizeof(wifi_ap_record_t));
    uint16_t got = num;
    if (!recs) got = 0;
    if (recs) esp_wifi_scan_get_ap_records(&got, recs);
    /* Only now resume connecting: a connect attempt discards the scan results. */
    scan_resume_sta();

    char seen[40][33];
    memset(seen, 0, sizeof(seen));
    int seen_count = 0;

    int pos = 0;
    if (size > 0) { buf[0] = '['; pos = 1; buf[1] = '\0'; }
    int first = 1;
    for (int i = 0; i < (int)got; i++) {
        char ssid[33];
        memset(ssid, 0, sizeof(ssid));
        strncpy(ssid, (const char *)recs[i].ssid, 32);
        if (strlen(ssid) == 0) continue;
        int dup = 0;
        for (int s = 0; s < seen_count; s++) {
            if (strcmp(seen[s], ssid) == 0) { dup = 1; break; }
        }
        if (dup) continue;
        if (seen_count < 40) {
            strncpy(seen[seen_count], ssid, 32);
            seen_count++;
        }
        if (!first) {
            if ((size_t)pos < size - 1) { buf[pos++] = ','; buf[pos] = '\0'; }
        }
        first = 0;
        if ((size_t)pos < size - 1) { buf[pos++] = '{'; buf[pos] = '\0'; }
        if ((size_t)pos + 7 < size) {
            memcpy(buf + pos, "\"ssid\":", 7); pos += 7; buf[pos] = '\0';
        }
        pos = append_json_str(buf, size, pos, ssid);
        if ((size_t)pos + 8 < size) {
            memcpy(buf + pos, ",\"rssi\":", 8); pos += 8; buf[pos] = '\0';
        }
        pos += snprintf(buf + pos, size - pos, "%d", recs[i].rssi);
        if ((size_t)pos < size - 1) { buf[pos++] = '}'; buf[pos] = '\0'; }
    }
    if ((size_t)pos < size - 1) { buf[pos++] = ']'; buf[pos] = '\0'; }
    if (recs) free(recs);
    ESP_LOGI(TAG, "WiFi scan found %d network(s)", seen_count);
    return ESP_OK;
}

static esp_err_t scan_get_handler(httpd_req_t *req) {
    setup_touch();
    char *buf = malloc(4096);
    if (!buf) return ESP_FAIL;
    if (scan_aps_json(buf, 4096) != ESP_OK) {
        free(buf);
        httpd_resp_set_status(req, "503 Service Unavailable");
        httpd_resp_send(req, "scan failed", 11);
        return ESP_OK;
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, buf, strlen(buf));
    free(buf);
    return ESP_OK;
}

static void html_escape(char *dst, size_t size, const char *src) {
    size_t di = 0;
    for (; src && *src; src++) {
        const char *ent = NULL;
        switch (*src) {
            case '&': ent = "&amp;"; break;
            case '<': ent = "&lt;"; break;
            case '>': ent = "&gt;"; break;
            case '"': ent = "&quot;"; break;
            case '\'': ent = "&#39;"; break;
        }
        size_t n = ent ? strlen(ent) : 1;
        if (di + n >= size) break;
        if (ent) memcpy(dst + di, ent, n); else dst[di] = *src;
        di += n;
    }
    dst[di] = '\0';
}

static const char PAGE_HEAD[] =
    "<!DOCTYPE html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-sca"
    "le=1'><title>NightLight Config</title><style>*{box-sizing:border-box}body{margin:0;font-family:system-ui,-appl"
    "e-system,Segoe UI,Roboto,sans-serif;background:linear-gradient(135deg,#0f2027,#203a43,#2c5364);min-height:100v"
    "h;display:flex;align-items:center;justify-content:center;padding:20px;color:#fff}.card{background:rgba(255,255"
    ",255,.08);backdrop-filter:blur(10px);border:1px solid rgba(255,255,255,.15);border-radius:16px;padding:28px 32"
    "px;max-width:420px;width:100%;box-shadow:0 10px 40px rgba(0,0,0,.4)}h1{margin:0 0 6px;font-size:24px}.sub{opac"
    "ity:.7;font-size:14px;margin-bottom:20px}label{display:block;font-size:13px;margin:12px 0 6px;opacity:.9}input"
    ",select{width:100%;padding:10px 12px;border-radius:8px;border:1px solid rgba(255,255,255,.2);background:rgba(0"
    ",0,0,.25);color:#fff;font-size:15px}input:focus,select:focus{outline:none;border-color:#4fc3f7;box-shadow:0 0 "
    "0 2px rgba(79,195,247,.25)}.hidden{display:none}button{margin-top:20px;width:100%;padding:12px;border:none;bor"
    "der-radius:8px;background:linear-gradient(90deg,#4fc3f7,#0288d1);color:#fff;font-size:16px;font-weight:600;cur"
    "sor:pointer}button:hover{filter:brightness(1.1)}.status{margin-top:12px;font-size:13px;opacity:.8;min-height:1"
    "8px}.spinner{display:inline-block;width:14px;height:14px;border:2px solid rgba(255,255,255,.3);border-top-colo"
    "r:#4fc3f7;border-radius:50%;animation:spin 1s linear infinite;vertical-align:middle;margin-right:6px}@keyframe"
    "s spin{to{transform:rotate(360deg)}}.info{background:rgba(0,0,0,.2);border-radius:10px;padding:10px 14px;margi"
    "n-bottom:8px;font-size:13px}.info div{display:flex;justify-content:space-between;gap:12px;padding:3px 0}.info "
    "span{opacity:.7}.info b{font-weight:600;text-align:right;word-break:break-all}.ok{color:#81c784}.bad{color:#ff"
    "b74d}</style></head><body><div class='card'><h1>NightLight</h1><p class='sub'>WiFi &amp; MQTT Configuration</p"
    ">";

static const char PAGE_TAIL[] =
    "const select=document.getElementById('ssidSelect');const custom=document.getElementById('ssidCustom');const hi"
    "dden=document.getElementById('ssidHidden');const status=document.getElementById('status');const form=document."
    "getElementById('form');function addOption(v,t,s){const o=document.createElement('option');o.value=v;o.textCont"
    "ent=t;if(s)o.selected=true;select.appendChild(o);}fetch('/scan').then(r=>{if(!r.ok)throw new Error('scan');ret"
    "urn r.json();}).then(list=>{select.innerHTML='';let found=false;list.forEach(ap=>{const sel=savedSsid&&ap.ssid"
    "===savedSsid;if(sel)found=true;addOption(ap.ssid,ap.ssid+' ('+ap.rssi+' dBm)',sel);});if(savedSsid&&!found)add"
    "Option(savedSsid,savedSsid+' (saved)',true);addOption('__custom__','Other (enter manually)...',!savedSsid&&!li"
    "st.length);if(!savedSsid&&!list.length)custom.classList.remove('hidden');status.textContent=list.length?('Foun"
    "d '+list.length+' network(s).'):'No networks found. Enter SSID manually.';}).catch(e=>{select.innerHTML='';if("
    "savedSsid)addOption(savedSsid,savedSsid+' (saved)',true);addOption('__custom__','Other (enter manually)...',!s"
    "avedSsid);if(!savedSsid)custom.classList.remove('hidden');status.textContent='Scan failed. Enter SSID manually"
    ".';});select.addEventListener('change',()=>{if(select.value==='__custom__'){custom.classList.remove('hidden');"
    "custom.focus();}else custom.classList.add('hidden');});form.addEventListener('submit',e=>{const s=select.value"
    "==='__custom__'?custom.value:select.value;if(!s){e.preventDefault();status.textContent='Choose a WiFi network "
    "(or enter one manually) before saving.';return;}hidden.value=s;if(!form.password.value&&s!==savedSsid&&!confir"
    "m('No WiFi password entered for \"'+s+'\". Save it as an open network?'))e.preventDefault();});</script></body"
    "></html>";

/* Sent in chunks so the page never needs one large heap buffer. Saved
   passwords are never sent: the setup AP is open, so anyone nearby could read
   them. A blank password field keeps the stored one (see save_post_handler). */
static esp_err_t root_get_handler(httpd_req_t *req) {
    setup_touch();
    init_device_id();
    char *buf = malloc(1536);
    /* Worst case each char expands to 6 ("&quot;"): uri 127 -> 763, user 63 -> 379. */
    char *esc = malloc(768 + 384);
    if (!buf || !esc) { free(buf); free(esc); return ESP_FAIL; }
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send_chunk(req, PAGE_HEAD, sizeof(PAGE_HEAD) - 1);

    /* Status panel */
    char ip_str[16] = "";
    tcpip_adapter_ip_info_t ip_info;
    if (g_sta_has_ip && tcpip_adapter_get_ip_info(TCPIP_ADAPTER_IF_STA, &ip_info) == ESP_OK) {
        snprintf(ip_str, sizeof(ip_str), "%s", ip4addr_ntoa(&ip_info.ip));
    }
    char ssid_esc[200];
    html_escape(ssid_esc, sizeof(ssid_esc), g_cfg.ssid);
    char wifi_str[300];
    if (!g_cfg.ssid[0]) {
        snprintf(wifi_str, sizeof(wifi_str), "<b class='bad'>Not configured</b>");
    } else if (g_sta_has_ip) {
        snprintf(wifi_str, sizeof(wifi_str), "<b class='ok'>%s (%s)</b>", ssid_esc, ip_str);
    } else {
        snprintf(wifi_str, sizeof(wifi_str), "<b class='bad'>Not connected to %s</b>", ssid_esc);
    }
    snprintf(buf, 1536,
        "<div class='info'>"
        "<div><span>Device ID</span><b>%s</b></div>"
        "<div><span>MQTT topics</span><b>nightlight/%s/...</b></div>"
        "<div><span>WiFi</span>%s</div>"
        "<div><span>MQTT</span>%s</div>"
        "</div>",
        g_device_id, g_device_id, wifi_str,
        g_mqtt_connected ? "<b class='ok'>Connected</b>" : "<b class='bad'>Not connected</b>");
    httpd_resp_send_chunk(req, buf, strlen(buf));

    /* Form */
    const char *keep = "Saved - leave blank to keep";
    char *uri_esc = esc, *user_esc = esc + 768;
    html_escape(uri_esc, 768, g_cfg.mqtt_uri);
    html_escape(user_esc, 384, g_cfg.mqtt_user);
    snprintf(buf, 1536,
        "<form id='form' method='POST' action='/save'>"
        "<label>WiFi Network</label><select id='ssidSelect'><option value='' disabled selected>Scanning...</option></select>"
        "<input id='ssidCustom' class='hidden' type='text' maxlength='32' placeholder='Enter SSID manually'>"
        "<input type='hidden' name='ssid' id='ssidHidden'>"
        "<label>WiFi Password</label><input name='password' type='password' maxlength='64' placeholder='%s'>"
        "<label>MQTT URI</label><input name='mqtt_uri' maxlength='127' value='%s' placeholder='mqtt://host:1883'>"
        "<label>MQTT Username</label><input name='mqtt_user' maxlength='63' value='%s'>"
        "<label>MQTT Password</label><input name='mqtt_pass' type='password' maxlength='63' placeholder='%s'>"
        "<button type='submit'>Save &amp; Reboot</button></form>"
        "<div class='status' id='status'><span class='spinner'></span>Scanning for networks...</div></div>"
        "<script>const savedSsid=",
        g_cfg.pass[0] ? keep : "", uri_esc, user_esc, g_cfg.mqtt_pass[0] ? keep : "");
    httpd_resp_send_chunk(req, buf, strlen(buf));

    int sp = append_json_str(buf, 1536, 0, g_cfg.ssid);
    buf[sp++] = ';';
    buf[sp] = '\0';
    httpd_resp_send_chunk(req, buf, sp);
    httpd_resp_send_chunk(req, PAGE_TAIL, sizeof(PAGE_TAIL) - 1);
    httpd_resp_send_chunk(req, NULL, 0);
    free(buf);
    free(esc);
    return ESP_OK;
}

static esp_err_t save_post_handler(httpd_req_t *req) {
    setup_touch();
    char body[1024];
    int remaining = req->content_len;
    int len = 0;
    while (remaining > 0 && len < (int)sizeof(body) - 1) {
        int to_read = remaining;
        if (to_read > (int)sizeof(body) - 1 - len) to_read = (int)sizeof(body) - 1 - len;
        int ret = httpd_req_recv(req, body + len, to_read);
        if (ret <= 0) {
            if (ret == HTTPD_SOCK_ERR_TIMEOUT) continue;
            return ESP_FAIL;
        }
        len += ret;
        remaining -= ret;
    }
    body[len] = '\0';

    app_config_t cfg = g_cfg;
    char ssid[sizeof(cfg.ssid)] = {0};
    if (get_field(body, "ssid", ssid, sizeof(ssid)) != 0 || ssid[0] == '\0') {
        /* Never save an empty SSID: the device could not join any network. */
        httpd_resp_set_status(req, "400 Bad Request");
        const char *err = "No WiFi network was selected. Go back and choose one.";
        httpd_resp_send(req, err, strlen(err));
        return ESP_OK;
    }
    int ssid_changed = strcmp(ssid, g_cfg.ssid) != 0;
    strcpy(cfg.ssid, ssid);

    /* Passwords are not sent to the page, so a blank field means "keep".
       For a different network a blank WiFi password means an open network;
       clearing the MQTT username also clears the MQTT password. */
    char pass[sizeof(cfg.pass)] = {0};
    get_field(body, "password", pass, sizeof(pass));
    if (pass[0] || ssid_changed) strcpy(cfg.pass, pass);

    get_field(body, "mqtt_uri", cfg.mqtt_uri, sizeof(cfg.mqtt_uri));
    get_field(body, "mqtt_user", cfg.mqtt_user, sizeof(cfg.mqtt_user));
    char mqtt_pass[sizeof(cfg.mqtt_pass)] = {0};
    get_field(body, "mqtt_pass", mqtt_pass, sizeof(mqtt_pass));
    if (mqtt_pass[0]) strcpy(cfg.mqtt_pass, mqtt_pass);
    else if (!cfg.mqtt_user[0]) cfg.mqtt_pass[0] = '\0';
    ESP_LOGI(TAG, "Saving config: ssid=%s (changed=%d, pass %s), mqtt_uri=%s",
             cfg.ssid, ssid_changed, pass[0] ? "new" : (ssid_changed ? "empty" : "kept"), cfg.mqtt_uri);

    save_config(&cfg);

    const char *resp = "Saved. Rebooting...";
    httpd_resp_send(req, resp, strlen(resp));

    /* Don't call httpd_stop() here: this runs on the server's own task and
       httpd_stop() waits forever for that task to exit. The reboot tears the
       server and AP down; setup_enabled is already cleared in NVS. */
    xTaskCreate(restart_task, "restart_task", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static httpd_handle_t start_webserver(void) {
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    if (httpd_start(&server, &config) == ESP_OK) {
        httpd_uri_t root = { .uri = "/", .method = HTTP_GET, .handler = root_get_handler, .user_ctx = NULL };
        httpd_uri_t scan = { .uri = "/scan", .method = HTTP_GET, .handler = scan_get_handler, .user_ctx = NULL };
        httpd_uri_t save = { .uri = "/save", .method = HTTP_POST, .handler = save_post_handler, .user_ctx = NULL };
        httpd_register_uri_handler(server, &root);
        httpd_register_uri_handler(server, &scan);
        httpd_register_uri_handler(server, &save);
        return server;
    }
    return NULL;
}

static void set_setup_flag(uint8_t en) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "setup_enabled", en);
        nvs_commit(h);
        nvs_close(h);
    }
}

/* enable/disable are only called from buttons_task, never from an httpd handler. */
static void enable_setup_mode(void) {
    ESP_LOGI(TAG, "Entering setup mode");
    set_setup_flag(1);
    g_ap_clients = 0;
    setup_touch();
    g_setup_enabled = 1;
    esp_wifi_set_mode(WIFI_MODE_APSTA);
    configure_setup_ap();
    if (!g_server) g_server = start_webserver();
}

static void disable_setup_mode(void) {
    ESP_LOGI(TAG, "Leaving setup mode");
    if (g_server) {
        httpd_stop(g_server);
        g_server = NULL;
    }
    esp_wifi_set_mode(WIFI_MODE_STA);
    g_ap_clients = 0;
    set_setup_flag(0);
    g_setup_enabled = 0;  /* led_blink_task restores normal output */
}

static void buttons_task(void *pvParameters) {
    gpio_config_t btn_conf = {
        .pin_bit_mask = (1ULL << BTN_COLOR_GPIO) |
                        (1ULL << BTN_BRIGHT_UP_GPIO) |
                        (1ULL << BTN_BRIGHT_DOWN_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&btn_conf);

    int last_color = 1;
    int last_up = 1;
    int last_down = 1;
    TickType_t both_since = 0;
    int both_tracking = 0;
    int hold_fired = 0;

    while (1) {
        int color = gpio_get_level(BTN_COLOR_GPIO);
        int up = gpio_get_level(BTN_BRIGHT_UP_GPIO);
        int down = gpio_get_level(BTN_BRIGHT_DOWN_GPIO);

        if (last_color == 1 && color == 0) {
            color_index = (color_index + 1) % color_count;
            custom_color = 0;
            update_leds();
            publish_state(NULL);
        }

        if (last_up == 1 && up == 0 && down == 1) {
            if (brightness + 4 > 31) brightness = 31; else brightness += 4;
            update_leds();
            publish_state(NULL);
        }

        if (last_down == 1 && down == 0 && up == 1) {
            if (brightness < 4) brightness = 0; else brightness -= 4;
            update_leds();
            publish_state(NULL);
        }

        if (up == 0 && down == 0) {
            if (!both_tracking) {
                both_tracking = 1;
                both_since = xTaskGetTickCount();
            } else if (!hold_fired &&
                       (xTaskGetTickCount() - both_since) >= pdMS_TO_TICKS(SETUP_HOLD_MS)) {
                /* Fire once per hold; buttons must be released before the next toggle. */
                hold_fired = 1;
                if (g_setup_enabled) disable_setup_mode(); else enable_setup_mode();
            }
        } else {
            both_tracking = 0;
            hold_fired = 0;
        }

        if (g_setup_enabled) {
            if (g_ap_clients > 0) {
                setup_touch();
            } else if ((TickType_t)(xTaskGetTickCount() - g_setup_activity) >=
                       pdMS_TO_TICKS(SETUP_IDLE_TIMEOUT_MS)) {
                ESP_LOGI(TAG, "Setup mode idle timeout");
                disable_setup_mode();
            }
        }

        last_color = color;
        last_up = up;
        last_down = down;

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

static void led_blink_task(void *pvParameters) {
    int was_active = 0;
    int on = 1;
    while (1) {
        if (setup_mode_active()) {
            if (!was_active) {
                was_active = 1;
                on = 1;
            }
            if (on) {
                sk9822_set_color(255, 0, 0, brightness ? brightness : 16);
            } else {
                sk9822_set_color(0, 0, 0, 0);
            }
            on = !on;
            vTaskDelay(pdMS_TO_TICKS(500));
        } else {
            if (was_active) {
                was_active = 0;
                update_leds();
            }
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
}

static void info_task(void *pv) {
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(60000));
        publish_info(NULL);
    }
}

void app_main(void) {
    sk9822_init();
    update_leds();

    nvs_init_safe();
    load_config();

    xTaskCreate(buttons_task, "buttons_task", 3072, NULL, 5, NULL);
    xTaskCreate(led_blink_task, "led_blink_task", 2048, NULL, 5, NULL);
    xTaskCreate(info_task, "info_task", 2048, NULL, 5, NULL);
    xTaskCreate(mqtt_task, "mqtt_mgr", 3072, NULL, 5, &s_mqtt_task);

    wifi_init();

    if (g_setup_enabled) {
        setup_touch();
        g_server = start_webserver();
    }
}
