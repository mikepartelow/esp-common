# Changelog

Versions are git tags (`vMAJOR.MINOR.PATCH`). Apps pin a tag in their
`idf_component.yml`, so nothing here reaches an app until it bumps its pin.

## v0.1.0 (2026-12-19)

First release, seeded from clocky's copies of `common_ota` and `common_wifi`.

- Requires ESP-IDF 6.0 or later; built and tested against 6.1.1.
- `common_wifi`: credentials can live in NVS instead of the firmware image.
  Pass an empty or NULL `ssid` to use them. New `common_wifi_credentials.h`
  with load, save, erase and validation.
- `common_wifi`: dropped two auth-mode names that ESP-IDF 6 removed.
- `common_ota`: the project-and-build check is a pure function
  (`common_ota_image_verdict`) with host tests; one cleanup path instead of
  eleven. Behavior is unchanged.
