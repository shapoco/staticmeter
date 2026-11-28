# UART monitor for the rev.4 Electrostatic Level Meter on an M5Stack CoreS3
# (ESP32-S3, 320x240). See ../README.md.
#
#   ./build.sh            # ESP-IDF from $IDF_ROOT
#   ./upload.sh [PORT]    # flash (default /dev/ttyACM0)
#
# M5Unified / M5GFX are fetched by the IDF component manager on the first
# build (main/idf_component.yml).

cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(staticmeter_monitor)
