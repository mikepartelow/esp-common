#pragma once

// Boot-time HTTP(S) OTA for ESP-IDF apps with two OTA slots.
//
// The fleet pattern: publish a build to the firmware server, reboot the
// device remotely, and let it check the URL once at boot. A download is
// installed only when it is a different build of the same ESP-IDF project:
// an image from another project is refused, and the running build is skipped.
// A freshly installed image stays "pending" until the app confirms it with
// common_ota_mark_running_partition_valid_if_needed(); a reset before that
// rolls back (needs CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE).

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *log_tag;          // NULL for "common_ota"
    const char *url;              // e.g. http://ota.localdomain/esp32/<device>/current.bin
    int timeout_ms;               // 0 for 10 s
    bool auto_check;              // false: do nothing
    uint32_t task_stack_size;     // 0 for 8 KiB
    UBaseType_t task_priority;    // 0 for 5
} common_ota_http_config_t;

// True when the running image was just installed by OTA and is not yet
// confirmed: a reset now rolls back to the previous image.
bool common_ota_running_image_pending(void);

// Confirms a pending image. Call once the app has proven itself healthy,
// for example after Wi-Fi and the app's own services are up.
esp_err_t common_ota_mark_running_partition_valid_if_needed(const char *log_tag);

// Logs partitions, the URL and whether the running image is pending.
void common_ota_log_status(const char *log_tag, const char *url, bool auto_check);

// Starts one background check of config->url. On success the device
// reboots into the new image; otherwise the task ends quietly.
esp_err_t common_ota_start_background_if_configured(const common_ota_http_config_t *config);

#ifdef __cplusplus
}
#endif
