#include "common_wifi.h"
#include "common_wifi_credentials.h"

#include <stdio.h>
#include <limits.h>
#include <string.h>

#include "esp_event.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT BIT1
#define WIFI_SSID_MAX_LEN COMMON_WIFI_SSID_MAX_LEN
#define WIFI_PASSWORD_MAX_LEN COMMON_WIFI_PASSWORD_MAX_LEN

static const char *DEFAULT_TAG = "common_wifi";

static EventGroupHandle_t s_wifi_event_group;
static bool s_wifi_connected;
static bool s_wifi_started;
static bool s_handlers_registered;
static bool s_sta_netif_created;
static int s_wifi_retry_count;
static esp_timer_handle_t s_retry_timer;
static common_wifi_sta_config_t s_config;
static char s_ssid[WIFI_SSID_MAX_LEN + 1];
static char s_password[WIFI_PASSWORD_MAX_LEN + 1];

static const char *tag(void)
{
    if ((s_config.log_tag == NULL) || (s_config.log_tag[0] == '\0')) {
        return DEFAULT_TAG;
    }

    return s_config.log_tag;
}

static const char *wifi_disconnect_reason_to_string(wifi_err_reason_t reason)
{
    switch (reason) {
    case WIFI_REASON_AUTH_EXPIRE:
        return "auth expired";
    case WIFI_REASON_AUTH_FAIL:
        return "auth failed";
    case WIFI_REASON_ASSOC_FAIL:
        return "association failed";
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
        return "handshake timeout";
    case WIFI_REASON_NO_AP_FOUND:
        return "access point not found";
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
        return "AP not found in RSSI threshold";
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
        return "AP security not compatible";
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        return "4-way handshake timeout";
    case WIFI_REASON_CONNECTION_FAIL:
        return "connection failed";
    case WIFI_REASON_ASSOC_LEAVE:
        return "association leave";
    default:
        return "other";
    }
}

static const char *wifi_auth_mode_to_string(wifi_auth_mode_t authmode)
{
    switch (authmode) {
    case WIFI_AUTH_OPEN:
        return "open";
    case WIFI_AUTH_WEP:
        return "WEP";
    case WIFI_AUTH_WPA_PSK:
        return "WPA-PSK";
    case WIFI_AUTH_WPA2_PSK:
        return "WPA2-PSK";
    case WIFI_AUTH_WPA_WPA2_PSK:
        return "WPA/WPA2-PSK";
    case WIFI_AUTH_WPA2_ENTERPRISE:
        return "WPA2-Enterprise";
    case WIFI_AUTH_WPA3_PSK:
        return "WPA3-PSK";
    case WIFI_AUTH_WPA2_WPA3_PSK:
        return "WPA2/WPA3-PSK";
    case WIFI_AUTH_WAPI_PSK:
        return "WAPI-PSK";
    case WIFI_AUTH_OWE:
        return "OWE";
    case WIFI_AUTH_WPA3_ENT_192:
        return "WPA3-Enterprise-192";
    case WIFI_AUTH_DPP:
        return "DPP";
    default:
        return "unknown";
    }
}

static void scan_and_log_target_ap(void)
{
    wifi_scan_config_t scan_config = {
        .ssid = (uint8_t *)s_ssid,
        .show_hidden = true,
    };
    wifi_ap_record_t ap_records[8];
    uint16_t ap_count = 8;
    esp_err_t err;

    ESP_LOGI(tag(), "Scanning for SSID \"%s\" before connect", s_ssid);
    err = esp_wifi_scan_start(&scan_config, true);
    if (err != ESP_OK) {
        ESP_LOGW(tag(), "Wi-Fi scan failed: %s", esp_err_to_name(err));
        return;
    }

    err = esp_wifi_scan_get_ap_records(&ap_count, ap_records);
    if (err != ESP_OK) {
        ESP_LOGW(tag(), "Failed to read scan results: %s", esp_err_to_name(err));
        return;
    }

    if (ap_count == 0) {
        ESP_LOGW(tag(), "SSID \"%s\" not found in scan results", s_ssid);
        return;
    }

    for (uint16_t i = 0; i < ap_count; i++) {
        ESP_LOGI(
            tag(),
            "AP match: ssid=\"%s\" rssi=%d channel=%u auth=%s",
            ap_records[i].ssid,
            ap_records[i].rssi,
            ap_records[i].primary,
            wifi_auth_mode_to_string(ap_records[i].authmode)
        );
    }
}

static uint32_t retry_delay_seconds(int retry_count)
{
    return retry_count >= 7 ? 60U : (1U << (retry_count - 1));
}

static void retry_timer_callback(void *arg)
{
    (void)arg;
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        ESP_LOGW(tag(), "Wi-Fi reconnect request failed: %s; retrying in 60 seconds", esp_err_to_name(err));
        ESP_ERROR_CHECK(esp_timer_start_once(s_retry_timer, 60ULL * 1000000ULL));
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;

    if ((event_base == WIFI_EVENT) && (event_id == WIFI_EVENT_STA_DISCONNECTED)) {
        wifi_event_sta_disconnected_t *disconnected = (wifi_event_sta_disconnected_t *)event_data;
        bool can_retry = (s_config.max_retry_count < 0) || (s_wifi_retry_count < s_config.max_retry_count);

        s_wifi_connected = false;
        if (can_retry) {
            if (s_wifi_retry_count < INT_MAX) s_wifi_retry_count++;
            if (s_config.max_retry_count < 0) {
                ESP_LOGW(
                    tag(),
                    "Wi-Fi disconnected, reason=%d (%s), retrying (%d)",
                    disconnected->reason,
                    wifi_disconnect_reason_to_string(disconnected->reason),
                    s_wifi_retry_count
                );
            } else {
                ESP_LOGW(
                    tag(),
                    "Wi-Fi disconnected, reason=%d (%s), retrying (%d/%d)",
                    disconnected->reason,
                    wifi_disconnect_reason_to_string(disconnected->reason),
                    s_wifi_retry_count,
                    s_config.max_retry_count
                );
            }
            if (s_config.retry_with_backoff) {
                uint32_t delay = retry_delay_seconds(s_wifi_retry_count);
                ESP_LOGI(tag(), "Retrying Wi-Fi in %lu seconds", (unsigned long)delay);
                esp_timer_stop(s_retry_timer);
                ESP_ERROR_CHECK(esp_timer_start_once(s_retry_timer, (uint64_t)delay * 1000000ULL));
            } else {
                esp_wifi_connect();
            }
        } else {
            ESP_LOGE(tag(), "Failed to connect to Wi-Fi after %d attempts", s_config.max_retry_count);
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        }
        return;
    }

    if ((event_base == IP_EVENT) && (event_id == IP_EVENT_STA_GOT_IP)) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;

        s_wifi_retry_count = 0;
        s_wifi_connected = true;
        if (s_retry_timer != NULL) esp_timer_stop(s_retry_timer);
        ESP_LOGI(tag(), "got ip:" IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

esp_err_t common_wifi_init_nvs(void)
{
    esp_err_t err = nvs_flash_init();

    if ((err == ESP_ERR_NVS_NO_FREE_PAGES) || (err == ESP_ERR_NVS_NEW_VERSION_FOUND)) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }

    return err;
}

esp_err_t common_wifi_sta_start(const common_wifi_sta_config_t *config)
{
    wifi_init_config_t wifi_init_config = WIFI_INIT_CONFIG_DEFAULT();
    wifi_config_t wifi_config = {
        .sta = {
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {
                .capable = true,
                .required = false,
            },
        },
    };
    EventBits_t bits;
    esp_err_t err;
    size_t ssid_len;
    size_t password_len;

    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_wifi_started) {
        return ESP_OK;
    }

    if ((config->ssid != NULL) && (config->ssid[0] != '\0')) {
        snprintf(s_ssid, sizeof(s_ssid), "%s", config->ssid);
        snprintf(s_password, sizeof(s_password), "%s", config->password != NULL ? config->password : "");
    } else {
        // No compiled-in SSID: use the credentials saved on the device.
        err = common_wifi_credentials_load(s_ssid, sizeof(s_ssid), s_password, sizeof(s_password));
        if (err != ESP_OK) {
            ESP_LOGW(DEFAULT_TAG, "No Wi-Fi credentials configured (%s); skipping Wi-Fi startup",
                     esp_err_to_name(err));
            return ESP_ERR_INVALID_STATE;
        }
    }
    s_config = *config;
    s_config.ssid = s_ssid;
    s_config.password = s_password;
    s_wifi_connected = false;
    s_wifi_retry_count = 0;

    if (s_config.retry_with_backoff && s_retry_timer == NULL) {
        const esp_timer_create_args_t timer_args = {
            .callback = retry_timer_callback,
            .name = "wifi_retry",
        };
        ESP_RETURN_ON_ERROR(esp_timer_create(&timer_args, &s_retry_timer), DEFAULT_TAG, "create retry timer failed");
    }

    if (strlen(s_password) == 0U) {
        wifi_config.sta.threshold.authmode = WIFI_AUTH_OPEN;
    }

    ssid_len = strnlen(s_ssid, sizeof(wifi_config.sta.ssid));
    password_len = strnlen(s_password, sizeof(wifi_config.sta.password));
    memcpy(wifi_config.sta.ssid, s_ssid, ssid_len);
    memcpy(wifi_config.sta.password, s_password, password_len);

    if (s_wifi_event_group == NULL) {
        s_wifi_event_group = xEventGroupCreate();
        if (s_wifi_event_group == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    err = esp_netif_init();
    if ((err != ESP_OK) && (err != ESP_ERR_INVALID_STATE)) {
        return err;
    }

    err = esp_event_loop_create_default();
    if ((err != ESP_OK) && (err != ESP_ERR_INVALID_STATE)) {
        return err;
    }

    if (!s_sta_netif_created) {
        if (esp_netif_create_default_wifi_sta() == NULL) {
            return ESP_FAIL;
        }
        s_sta_netif_created = true;
    }

    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init_config));
    if (!s_handlers_registered) {
        ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
        ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));
        s_handlers_registered = true;
    }
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    if (s_config.scan_before_connect) {
        scan_and_log_target_ap();
    }

    ESP_ERROR_CHECK(esp_wifi_connect());
    s_wifi_started = true;
    ESP_LOGI(tag(), "Connecting to Wi-Fi SSID \"%s\"", s_ssid);

    if (!s_config.block_until_connected) {
        return ESP_OK;
    }

    bits = xEventGroupWaitBits(
        s_wifi_event_group,
        WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
        pdFALSE,
        pdFALSE,
        portMAX_DELAY
    );

    if ((bits & WIFI_CONNECTED_BIT) != 0) {
        return ESP_OK;
    }

    return ESP_FAIL;
}

bool common_wifi_sta_is_connected(void)
{
    return s_wifi_connected;
}
