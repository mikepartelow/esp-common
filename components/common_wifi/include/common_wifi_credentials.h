#pragma once

// Wi-Fi credentials kept on the device in NVS, so firmware images carry no
// passwords and can be built anywhere, including CI. Set them once over USB
// (each app provides its own command for that) and they survive OTA updates.

#include <stdbool.h>
#include <stddef.h>

#include "common_wifi_credentials_valid.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// Reads saved credentials. ESP_ERR_NOT_FOUND when none are saved.
// Buffers must hold COMMON_WIFI_SSID_MAX_LEN + 1 and
// COMMON_WIFI_PASSWORD_MAX_LEN + 1 bytes.
esp_err_t common_wifi_credentials_load(char *ssid, size_t ssid_size, char *password, size_t password_size);

// Validates and saves credentials. ESP_ERR_INVALID_ARG when invalid.
esp_err_t common_wifi_credentials_save(const char *ssid, const char *password);

// Forgets saved credentials. ESP_OK when none were saved.
esp_err_t common_wifi_credentials_erase(void);

// True when credentials are saved.
bool common_wifi_credentials_present(void);

#ifdef __cplusplus
}
#endif
