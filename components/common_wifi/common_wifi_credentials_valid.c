#include "common_wifi_credentials_valid.h"

#include <ctype.h>
#include <stddef.h>

// bounded_len() without relying on POSIX feature macros.
static size_t bounded_len(const char *s, size_t max)
{
    size_t n = 0;
    while (n < max && s[n] != '\0') {
        n++;
    }
    return n;
}

bool common_wifi_credentials_valid(const char *ssid, const char *password)
{
    if (ssid == NULL) {
        return false;
    }
    size_t ssid_len = bounded_len(ssid, COMMON_WIFI_SSID_MAX_LEN + 1);
    if (ssid_len == 0 || ssid_len > COMMON_WIFI_SSID_MAX_LEN) {
        return false;
    }

    if (password == NULL) {
        return true; // open network
    }
    size_t len = bounded_len(password, COMMON_WIFI_PASSWORD_MAX_LEN + 1);
    if (len == 0) {
        return true; // open network
    }
    if (len >= 8 && len <= 63) {
        return true; // WPA passphrase
    }
    if (len == 64) {
        for (size_t i = 0; i < len; i++) {
            if (!isxdigit((unsigned char)password[i])) {
                return false;
            }
        }
        return true; // raw 256-bit PSK
    }
    return false;
}
