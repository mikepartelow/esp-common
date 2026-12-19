#pragma once

// Wi-Fi station lifecycle: connect, reconnect with optional exponential
// backoff (1 s doubling to 60 s), and a connection-state query.
//
// Credentials come from the config, or, when config->ssid is NULL or empty,
// from NVS (see common_wifi_credentials.h). Prefer NVS: it keeps passwords
// out of firmware images.

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *log_tag;          // NULL for "common_wifi"
    const char *ssid;             // NULL or "" to use credentials saved in NVS
    const char *password;
    int max_retry_count;          // negative: retry forever
    bool block_until_connected;
    bool scan_before_connect;     // log matching APs before connecting
    bool retry_with_backoff;
} common_wifi_sta_config_t;

// Initializes NVS, erasing it only if its layout is from an incompatible version.
esp_err_t common_wifi_init_nvs(void);
esp_err_t common_wifi_sta_start(const common_wifi_sta_config_t *config);
bool common_wifi_sta_is_connected(void);

#ifdef __cplusplus
}
#endif
