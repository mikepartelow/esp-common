#include "common_wifi_credentials.h"

#include <string.h>

#include "nvs.h"

// NVS namespace and keys. Changing them strands every configured device.
#define NVS_NAMESPACE "common_wifi"
#define KEY_SSID "ssid"
#define KEY_PASSWORD "password"

esp_err_t common_wifi_credentials_load(char *ssid, size_t ssid_size, char *password, size_t password_size)
{
    if (ssid == NULL || password == NULL || ssid_size < COMMON_WIFI_SSID_MAX_LEN + 1 ||
        password_size < COMMON_WIFI_PASSWORD_MAX_LEN + 1) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_ERR_NOT_FOUND;
    }
    if (err != ESP_OK) {
        return err;
    }

    size_t len = ssid_size;
    err = nvs_get_str(nvs, KEY_SSID, ssid, &len);
    if (err == ESP_OK) {
        len = password_size;
        err = nvs_get_str(nvs, KEY_PASSWORD, password, &len);
        if (err == ESP_ERR_NVS_NOT_FOUND) {
            password[0] = '\0';
            err = ESP_OK;
        }
    }
    nvs_close(nvs);

    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_ERR_NOT_FOUND;
    }
    if (err == ESP_OK && !common_wifi_credentials_valid(ssid, password)) {
        return ESP_ERR_INVALID_STATE;
    }
    return err;
}

esp_err_t common_wifi_credentials_save(const char *ssid, const char *password)
{
    if (!common_wifi_credentials_valid(ssid, password)) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_str(nvs, KEY_SSID, ssid);
    if (err == ESP_OK) {
        err = nvs_set_str(nvs, KEY_PASSWORD, password != NULL ? password : "");
    }
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    return err;
}

esp_err_t common_wifi_credentials_erase(void)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_OK;
    }
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_erase_all(nvs);
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    return err;
}

bool common_wifi_credentials_present(void)
{
    char ssid[COMMON_WIFI_SSID_MAX_LEN + 1];
    char password[COMMON_WIFI_PASSWORD_MAX_LEN + 1];
    bool present = common_wifi_credentials_load(ssid, sizeof(ssid), password, sizeof(password)) == ESP_OK;
    memset(password, 0, sizeof(password));
    return present;
}
