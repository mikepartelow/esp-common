# esp-common

Shared ESP-IDF components for FPT's ESP32 devices. Used by
[clocky](https://github.com/mikepartelow/clocky) (bedroom clocks) and
[knobby](https://github.com/mikepartelow/knobby) (the knob), each its own
Claude project. This file is the one place both projects read, so the rules
every device follows live here.

## Working here

```sh
just test                 # host tests, needs only a C compiler
just build esp32s3        # test app; needs ESP-IDF (version in .esp-idf-version)
just build-all
```

CI runs host tests and builds the test app for esp32s3, esp32c3 and esp32 in
the `espressif/idf` image named in `.github/workflows/ci.yml`.

## Rules

- **This repo is public.** Never commit Wi-Fi or MQTT credentials, hostnames
  beyond `ota.localdomain`, house details, or flash dumps.
- **Releases are tags.** To release, bump `version:` in every
  `components/*/idf_component.yml` (they move together) and add a matching
  `## vX.Y.Z` section to CHANGELOG.md in the same PR. After it merges, FPT
  publishes the GitHub release for that tag (Claude can't create tags from
  its sessions); give FPT the prefilled link
  `https://github.com/mikepartelow/esp-common/releases/new?tag=vX.Y.Z&target=main&title=vX.Y.Z`. Breaking API changes bump the
  minor version while we're below 1.0. Apps opt in by bumping their pin;
  nothing here may assume an app has upgraded.
- **Keep the OTA contract.** Devices fetch
  `http://ota.localdomain/esp32/<device>/current.bin` (served by 901-infra; a
  plain file, never a redirect). OTA refuses an image whose ESP-IDF project
  name differs from the running one, and skips one with the same ELF SHA-256.
  Renaming an app's project strands deployed devices.
- **Don't change NVS namespaces or keys** (`common_wifi`: `ssid`,
  `password`). Configured devices would lose their settings.
- **Pure logic gets host tests.** Put decisions in functions with no ESP-IDF
  includes (see `common_ota_image.c`) and test them in `tests/host`.
- **One toolchain for every app.** esp-common, clocky and knobby use the same
  ESP-IDF version and the same layout (`justfile`, `scripts/`, CI in the
  `espressif/idf` image). Renovate keeps them current using the shared preset
  in `renovate/default.json`.
- **A change here is a cross-project change.** Say so in the PR, and check that
  clocky and knobby still build against it before tagging.
