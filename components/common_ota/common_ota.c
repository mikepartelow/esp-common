#include "common_ota.h"

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "common_ota_image.h"
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "freertos/task.h"

#define OTA_BUFFER_SIZE 1024
#define OTA_URL_MAX_LEN 512
// The app descriptor sits after the image header and the first segment header.
#define OTA_DESC_OFFSET (sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t))
#define OTA_IMAGE_INFO_SIZE (OTA_DESC_OFFSET + sizeof(esp_app_desc_t))

_Static_assert(sizeof(((esp_app_desc_t *)0)->project_name) == COMMON_OTA_PROJECT_NAME_LEN, "project_name size");
_Static_assert(sizeof(((esp_app_desc_t *)0)->app_elf_sha256) == COMMON_OTA_ELF_SHA256_LEN, "app_elf_sha256 size");
_Static_assert(OTA_IMAGE_INFO_SIZE <= OTA_BUFFER_SIZE, "image info must fit the staging buffer");

static const char *DEFAULT_TAG = "common_ota";

static bool s_ota_task_started;
static common_ota_http_config_t s_ota_config;
static char s_ota_url[OTA_URL_MAX_LEN];

static const char *tag(void)
{
    if ((s_ota_config.log_tag == NULL) || (s_ota_config.log_tag[0] == '\0')) {
        return DEFAULT_TAG;
    }
    return s_ota_config.log_tag;
}

static bool url_uses_https(const char *url)
{
    return (url != NULL) && (strncmp(url, "https://", strlen("https://")) == 0);
}

static void log_app_desc(const char *what, const esp_app_desc_t *desc)
{
    ESP_LOGI(
        tag(),
        "%s image: project=%.*s version=%.*s built=%.*s %.*s",
        what,
        (int)sizeof(desc->project_name), desc->project_name,
        (int)sizeof(desc->version), desc->version,
        (int)sizeof(desc->date), desc->date,
        (int)sizeof(desc->time), desc->time);
}

typedef enum {
    IMAGE_NEED_MORE = 0,
    IMAGE_ACCEPT,
    IMAGE_SKIP,
    IMAGE_REJECT,
} image_check_t;

// Looks at the first bytes of a download and decides whether to install it.
static image_check_t inspect_candidate_image(const uint8_t *data, size_t len)
{
    if (len < OTA_IMAGE_INFO_SIZE) {
        return IMAGE_NEED_MORE;
    }

    const esp_image_header_t *header = (const esp_image_header_t *)data;
    if (header->magic != ESP_IMAGE_HEADER_MAGIC) {
        ESP_LOGE(tag(), "OTA image header magic is invalid: 0x%02x", header->magic);
        return IMAGE_REJECT;
    }

    const esp_app_desc_t *candidate = (const esp_app_desc_t *)(data + OTA_DESC_OFFSET);
    if (candidate->magic_word != ESP_APP_DESC_MAGIC_WORD) {
        ESP_LOGE(tag(), "OTA app descriptor magic is invalid: 0x%08" PRIx32, candidate->magic_word);
        return IMAGE_REJECT;
    }
    log_app_desc("Candidate", candidate);

    const esp_app_desc_t *running = esp_app_get_description();
    if (running == NULL) {
        return IMAGE_ACCEPT;
    }
    log_app_desc("Running", running);

    switch (common_ota_image_verdict(candidate->project_name, candidate->app_elf_sha256,
                                     running->project_name, running->app_elf_sha256)) {
    case COMMON_OTA_IMAGE_REJECT_PROJECT:
        ESP_LOGE(tag(), "Refusing OTA for different project: candidate=%.*s running=%.*s",
                 (int)sizeof(candidate->project_name), candidate->project_name,
                 (int)sizeof(running->project_name), running->project_name);
        return IMAGE_REJECT;
    case COMMON_OTA_IMAGE_SKIP_SAME:
        ESP_LOGI(tag(), "Skipping OTA because the device already runs this image");
        return IMAGE_SKIP;
    case COMMON_OTA_IMAGE_ACCEPT:
    default:
        return IMAGE_ACCEPT;
    }
}

// Downloads the configured URL and installs it into the next OTA slot.
// Returns ESP_OK only when a new image was written and set to boot.
// ESP_ERR_NOT_FINISHED means the download was skipped on purpose.
static esp_err_t download_and_install(const esp_partition_t *update_partition)
{
    static uint8_t buffer[OTA_BUFFER_SIZE];
    static uint8_t staged[OTA_BUFFER_SIZE];
    esp_http_client_config_t http_config = {
        .url = s_ota_config.url,
        .timeout_ms = s_ota_config.timeout_ms,
        .keep_alive_enable = true,
    };
    if (url_uses_https(s_ota_config.url)) {
        http_config.crt_bundle_attach = esp_crt_bundle_attach;
    }

    esp_http_client_handle_t client = esp_http_client_init(&http_config);
    if (client == NULL) {
        ESP_LOGE(tag(), "Failed to create HTTP client");
        return ESP_ERR_NO_MEM;
    }

    esp_ota_handle_t ota_handle = 0;
    bool ota_started = false;
    size_t staged_len = 0;
    size_t total = 0;
    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        ESP_LOGE(tag(), "Failed to open OTA URL: %s", esp_err_to_name(err));
        goto done;
    }

    esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    if (status != 200) {
        ESP_LOGE(tag(), "Unexpected OTA HTTP status: %d", status);
        err = ESP_ERR_INVALID_RESPONSE;
        goto done;
    }

    for (;;) {
        int n = esp_http_client_read(client, (char *)buffer, sizeof(buffer));
        if (n < 0) {
            ESP_LOGE(tag(), "OTA download read failed");
            err = ESP_FAIL;
            goto done;
        }
        if (n == 0) {
            break;
        }

        if (ota_started) {
            err = esp_ota_write(ota_handle, buffer, (size_t)n);
            if (err != ESP_OK) {
                ESP_LOGE(tag(), "esp_ota_write failed: %s", esp_err_to_name(err));
                goto done;
            }
            total += (size_t)n;
            continue;
        }

        // Stage the start of the image until its descriptor can be checked.
        if (staged_len + (size_t)n > sizeof(staged)) {
            ESP_LOGE(tag(), "Received too much data before OTA image validation");
            err = ESP_ERR_INVALID_SIZE;
            goto done;
        }
        memcpy(staged + staged_len, buffer, (size_t)n);
        staged_len += (size_t)n;

        switch (inspect_candidate_image(staged, staged_len)) {
        case IMAGE_NEED_MORE:
            continue;
        case IMAGE_SKIP:
            err = ESP_ERR_NOT_FINISHED;
            goto done;
        case IMAGE_REJECT:
            err = ESP_ERR_INVALID_VERSION;
            goto done;
        case IMAGE_ACCEPT:
            break;
        }

        err = esp_ota_begin(update_partition, OTA_WITH_SEQUENTIAL_WRITES, &ota_handle);
        if (err != ESP_OK) {
            ESP_LOGE(tag(), "esp_ota_begin failed: %s", esp_err_to_name(err));
            goto done;
        }
        ota_started = true;
        err = esp_ota_write(ota_handle, staged, staged_len);
        if (err != ESP_OK) {
            ESP_LOGE(tag(), "esp_ota_write failed during image preflight flush: %s", esp_err_to_name(err));
            goto done;
        }
        total += staged_len;
    }

    if (!ota_started) {
        ESP_LOGE(tag(), "OTA response ended before a valid image header was received");
        err = ESP_ERR_INVALID_SIZE;
        goto done;
    }
    if (!esp_http_client_is_complete_data_received(client)) {
        ESP_LOGE(tag(), "OTA download ended before the full image was received");
        err = ESP_ERR_INVALID_SIZE;
        goto done;
    }

    err = esp_ota_end(ota_handle);
    ota_started = false; // esp_ota_end releases the handle, even on failure
    if (err != ESP_OK) {
        ESP_LOGE(tag(), "esp_ota_end failed: %s", esp_err_to_name(err));
        goto done;
    }
    err = esp_ota_set_boot_partition(update_partition);
    if (err != ESP_OK) {
        ESP_LOGE(tag(), "esp_ota_set_boot_partition failed: %s", esp_err_to_name(err));
        goto done;
    }
    ESP_LOGI(tag(), "OTA complete, wrote %u bytes into %s", (unsigned)total, update_partition->label);

done:
    if (ota_started) {
        esp_ota_abort(ota_handle);
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return err;
}

static void ota_update_task(void *arg)
{
    (void)arg;
    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_partition_t *update = esp_ota_get_next_update_partition(NULL);

    if (update == NULL) {
        ESP_LOGE(tag(), "No OTA partition available");
    } else {
        ESP_LOGI(tag(), "Starting OTA from %s while running %s @ 0x%08" PRIx32, s_ota_config.url,
                 running != NULL ? running->label : "unknown", running != NULL ? running->address : 0);
        ESP_LOGI(tag(), "Writing update into %s @ 0x%08" PRIx32, update->label, update->address);
        if (download_and_install(update) == ESP_OK) {
            ESP_LOGI(tag(), "Rebooting into %s", update->label);
            esp_restart();
        }
    }

    s_ota_task_started = false;
    vTaskDelete(NULL);
}

bool common_ota_running_image_pending(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;

    return (running != NULL) &&
           (esp_ota_get_state_partition(running, &state) == ESP_OK) &&
           (state == ESP_OTA_IMG_PENDING_VERIFY);
}

esp_err_t common_ota_mark_running_partition_valid_if_needed(const char *log_tag)
{
    s_ota_config.log_tag = log_tag;
    if (!common_ota_running_image_pending()) {
        return ESP_OK;
    }
    ESP_LOGI(tag(), "Marking running OTA image as valid");
    return esp_ota_mark_app_valid_cancel_rollback();
}

void common_ota_log_status(const char *log_tag, const char *url, bool auto_check)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_partition_t *boot = esp_ota_get_boot_partition();
    const esp_partition_t *next = esp_ota_get_next_update_partition(NULL);

    s_ota_config.log_tag = log_tag;
    ESP_LOGI(tag(), "Running partition: %s @ 0x%08" PRIx32,
             running != NULL ? running->label : "unknown", running != NULL ? running->address : 0);
    ESP_LOGI(tag(), "Configured boot partition: %s @ 0x%08" PRIx32,
             boot != NULL ? boot->label : "unknown", boot != NULL ? boot->address : 0);
    if (next != NULL) {
        ESP_LOGI(tag(), "Next OTA target partition: %s @ 0x%08" PRIx32, next->label, next->address);
    }
    if ((url == NULL) || (url[0] == '\0')) {
        ESP_LOGI(tag(), "OTA URL: not configured");
    } else {
        ESP_LOGI(tag(), "OTA URL: %s", url);
    }
    ESP_LOGI(tag(), "OTA auto-check on boot: %s", auto_check ? "enabled" : "disabled");
    if (common_ota_running_image_pending()) {
        ESP_LOGW(tag(), "Running image is unconfirmed: a reset before the network is up rolls back");
    }
}

esp_err_t common_ota_start_background_if_configured(const common_ota_http_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    const char *log_tag = (config->log_tag != NULL) ? config->log_tag : DEFAULT_TAG;

    if (!config->auto_check) {
        ESP_LOGI(log_tag, "OTA auto-check is disabled; continuing with normal startup.");
        return ESP_OK;
    }
    if ((config->url == NULL) || (config->url[0] == '\0')) {
        ESP_LOGW(log_tag, "OTA auto-check is enabled but OTA URL is empty.");
        return ESP_ERR_INVALID_STATE;
    }
    if (strlen(config->url) >= sizeof(s_ota_url)) {
        return ESP_ERR_INVALID_SIZE;
    }
    if (s_ota_task_started) {
        return ESP_OK;
    }

    s_ota_config = *config;
    snprintf(s_ota_url, sizeof(s_ota_url), "%s", config->url);
    s_ota_config.url = s_ota_url;
    if (s_ota_config.timeout_ms <= 0) {
        s_ota_config.timeout_ms = 10000;
    }
    if (s_ota_config.task_stack_size == 0U) {
        s_ota_config.task_stack_size = 8192U;
    }
    if (s_ota_config.task_priority == 0U) {
        s_ota_config.task_priority = 5U;
    }

    s_ota_task_started = true;
    if (xTaskCreate(ota_update_task, "ota_update", s_ota_config.task_stack_size, NULL,
                    s_ota_config.task_priority, NULL) != pdPASS) {
        s_ota_task_started = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
