// Exercises the public API of each component. Not meant to be flashed.
#include "common_ota.h"
#include "common_wifi.h"
#include "common_wifi_credentials.h"
#include "esp_log.h"

void app_main(void)
{
    ESP_ERROR_CHECK(common_wifi_init_nvs());
    ESP_LOGI("test_app", "credentials saved: %d", common_wifi_credentials_present());

    const common_wifi_sta_config_t wifi = {
        .log_tag = "test_app",
        .ssid = NULL, // use NVS
        .max_retry_count = -1,
        .retry_with_backoff = true,
    };
    if (common_wifi_sta_start(&wifi) != ESP_OK) {
        return;
    }

    const char *url = "http://ota.localdomain/esp32/esp_common_test_app/current.bin";
    common_ota_log_status("test_app", url, true);
    ESP_ERROR_CHECK(common_ota_mark_running_partition_valid_if_needed("test_app"));
    const common_ota_http_config_t ota = {.log_tag = "test_app", .url = url, .auto_check = true};
    ESP_ERROR_CHECK(common_ota_start_background_if_configured(&ota));
}
