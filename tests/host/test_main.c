// Host tests for the pure parts of esp-common. Run with scripts/host_tests.sh.
#include <stdio.h>
#include <string.h>

#include "common_ota_image.h"
#include "common_wifi_credentials_valid.h"

static int failures;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                 \
        }                                                               \
    } while (0)

static void test_ota_verdict(void)
{
    char a[COMMON_OTA_PROJECT_NAME_LEN] = "knobby";
    char b[COMMON_OTA_PROJECT_NAME_LEN] = "clockmatrix";
    uint8_t sha1[COMMON_OTA_ELF_SHA256_LEN] = {1};
    uint8_t sha2[COMMON_OTA_ELF_SHA256_LEN] = {2};

    CHECK(common_ota_image_verdict(a, sha1, a, sha2) == COMMON_OTA_IMAGE_ACCEPT);
    CHECK(common_ota_image_verdict(a, sha1, a, sha1) == COMMON_OTA_IMAGE_SKIP_SAME);
    CHECK(common_ota_image_verdict(b, sha1, a, sha2) == COMMON_OTA_IMAGE_REJECT_PROJECT);
    // Project check wins even when the build is identical.
    CHECK(common_ota_image_verdict(b, sha1, a, sha1) == COMMON_OTA_IMAGE_REJECT_PROJECT);

    // A full-width, unterminated project name compares correctly.
    char full1[COMMON_OTA_PROJECT_NAME_LEN];
    char full2[COMMON_OTA_PROJECT_NAME_LEN];
    memset(full1, 'x', sizeof(full1));
    memset(full2, 'x', sizeof(full2));
    CHECK(common_ota_image_verdict(full1, sha1, full2, sha2) == COMMON_OTA_IMAGE_ACCEPT);
    full2[COMMON_OTA_PROJECT_NAME_LEN - 1] = 'y';
    CHECK(common_ota_image_verdict(full1, sha1, full2, sha2) == COMMON_OTA_IMAGE_REJECT_PROJECT);
    // A prefix is a different project.
    char prefix[COMMON_OTA_PROJECT_NAME_LEN] = "clockmatrix-tc001";
    CHECK(common_ota_image_verdict(prefix, sha1, b, sha2) == COMMON_OTA_IMAGE_REJECT_PROJECT);
}

static void test_wifi_credentials_valid(void)
{
    CHECK(common_wifi_credentials_valid("home", "12345678"));
    CHECK(common_wifi_credentials_valid("home", ""));
    CHECK(common_wifi_credentials_valid("home", NULL));
    CHECK(!common_wifi_credentials_valid(NULL, "12345678"));
    CHECK(!common_wifi_credentials_valid("", "12345678"));
    CHECK(!common_wifi_credentials_valid("home", "1234567"));          // too short
    CHECK(common_wifi_credentials_valid("x", "123456789012345678901234567890123456789012345678901234567890123")); // 63
    char hex64[65];
    memset(hex64, 'a', 64);
    hex64[64] = '\0';
    CHECK(common_wifi_credentials_valid("home", hex64));
    hex64[10] = 'g';
    CHECK(!common_wifi_credentials_valid("home", hex64));              // 64 but not hex
    char long_pw[70];
    memset(long_pw, 'a', 69);
    long_pw[69] = '\0';
    CHECK(!common_wifi_credentials_valid("home", long_pw));
    CHECK(common_wifi_credentials_valid("12345678901234567890123456789012", "12345678"));   // 32-byte SSID
    CHECK(!common_wifi_credentials_valid("123456789012345678901234567890123", "12345678")); // 33
}

int main(void)
{
    test_ota_verdict();
    test_wifi_credentials_valid();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    puts("ok  esp-common host tests");
    return 0;
}
