# Builds both components into a minimal app, so CI proves they compile and
# link for every supported chip with the pinned ESP-IDF.
cmake_minimum_required(VERSION 3.22)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../components")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esp_common_test_app)
