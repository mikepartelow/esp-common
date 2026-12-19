#!/usr/bin/env bash
# Builds and runs the host tests for the parts of esp-common that don't need ESP-IDF.
set -euo pipefail

cd "$(dirname "$0")/.."
out=build/host-tests
mkdir -p "$out"
sanitize=(-fsanitize=address,undefined)
if ! echo 'int main(void){return 0;}' | "${CC:-cc}" "${sanitize[@]}" -x c - -o "$out/probe" 2>/dev/null; then
  sanitize=()
fi
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -g "${sanitize[@]}" \
  -Icomponents/common_ota/include -Icomponents/common_wifi/include \
  -DESP_PLATFORM_HOST_TEST \
  components/common_ota/common_ota_image.c \
  components/common_wifi/common_wifi_credentials_valid.c \
  tests/host/test_main.c -o "$out/esp_common_tests"
"$out/esp_common_tests"
