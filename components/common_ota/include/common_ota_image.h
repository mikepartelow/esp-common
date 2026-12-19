#pragma once

// Pure decision logic for an OTA candidate image, with no ESP-IDF
// dependencies, so it can be unit-tested on the host.

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    COMMON_OTA_IMAGE_ACCEPT = 0,       // different build of the same project: install it
    COMMON_OTA_IMAGE_SKIP_SAME,        // identical build to the running one: nothing to do
    COMMON_OTA_IMAGE_REJECT_PROJECT,   // built for a different project: never install
} common_ota_image_verdict_t;

#define COMMON_OTA_PROJECT_NAME_LEN 32
#define COMMON_OTA_ELF_SHA256_LEN 32

// Compares a candidate image with the running one. Project names are
// fixed-size, possibly unterminated fields, as in esp_app_desc_t.
common_ota_image_verdict_t common_ota_image_verdict(
    const char candidate_project[COMMON_OTA_PROJECT_NAME_LEN],
    const uint8_t candidate_elf_sha256[COMMON_OTA_ELF_SHA256_LEN],
    const char running_project[COMMON_OTA_PROJECT_NAME_LEN],
    const uint8_t running_elf_sha256[COMMON_OTA_ELF_SHA256_LEN]);

#ifdef __cplusplus
}
#endif
