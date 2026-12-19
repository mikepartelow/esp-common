#include "common_ota_image.h"

#include <string.h>

common_ota_image_verdict_t common_ota_image_verdict(
    const char candidate_project[COMMON_OTA_PROJECT_NAME_LEN],
    const uint8_t candidate_elf_sha256[COMMON_OTA_ELF_SHA256_LEN],
    const char running_project[COMMON_OTA_PROJECT_NAME_LEN],
    const uint8_t running_elf_sha256[COMMON_OTA_ELF_SHA256_LEN])
{
    if (strncmp(candidate_project, running_project, COMMON_OTA_PROJECT_NAME_LEN) != 0) {
        return COMMON_OTA_IMAGE_REJECT_PROJECT;
    }
    if (memcmp(candidate_elf_sha256, running_elf_sha256, COMMON_OTA_ELF_SHA256_LEN) == 0) {
        return COMMON_OTA_IMAGE_SKIP_SAME;
    }
    return COMMON_OTA_IMAGE_ACCEPT;
}
