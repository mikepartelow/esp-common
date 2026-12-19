#pragma once

// Pure credential checks, with no ESP-IDF dependency (host-testable).

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define COMMON_WIFI_SSID_MAX_LEN 32
#define COMMON_WIFI_PASSWORD_MAX_LEN 64

// True when ssid/password are acceptable to a WPA2/WPA3 station: an SSID of
// 1 to 32 bytes, and either no password (open network), a passphrase of 8 to
// 63 bytes, or exactly 64 hex digits.
bool common_wifi_credentials_valid(const char *ssid, const char *password);

#ifdef __cplusplus
}
#endif
