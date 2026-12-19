# esp-common

Shared [ESP-IDF](https://github.com/espressif/esp-idf) components for my
ESP32 devices.

| Component | What it does |
| --- | --- |
| `common_ota` | Boot-time HTTP(S) OTA into two OTA slots. Installs only a different build of the same project, and leaves a new image pending until the app confirms it, so a bad build rolls back. |
| `common_wifi` | Wi-Fi station with reconnect backoff. Credentials can live in NVS, set once over USB, so firmware images contain no passwords. |

Requires ESP-IDF 6.0 or later. Tested against ESP-IDF 6.1.1 on esp32s3,
esp32c3 and esp32.

## Using it

In your app's `main/idf_component.yml`:

```yaml
dependencies:
  common_ota:
    git: https://github.com/mikepartelow/esp-common.git
    path: components/common_ota
    version: v0.1.0
  common_wifi:
    git: https://github.com/mikepartelow/esp-common.git
    path: components/common_wifi
    version: v0.1.0
```

The app's partition table needs `otadata`, `ota_0` and `ota_1`, and
`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` for rollback.

## Staying up to date

Each repo extends the shared Renovate preset:

```json
{ "extends": ["local>mikepartelow/esp-common//renovate/default"] }
```

It opens a weekly PR for ESP-IDF, GitHub Actions, registry components and
esp-common tags. Patch updates merge on green CI; ESP-IDF minor releases wait
14 days and are always reviewed. Merging never deploys: publishing firmware
is a separate step.
