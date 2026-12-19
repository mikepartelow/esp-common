set shell := ["bash", "-euo", "pipefail", "-c"]

# Host tests for the pure C parts (needs only a C compiler).
test:
    scripts/host_tests.sh

# Build the test app for one chip (needs an activated ESP-IDF; see .esp-idf-version).
build target="esp32s3":
    cd test_app && idf.py -B build-{{target}} -DIDF_TARGET={{target}} -DSDKCONFIG=build-{{target}}/sdkconfig build

# Build for every chip CI builds.
build-all: (build "esp32s3") (build "esp32c3") (build "esp32")
