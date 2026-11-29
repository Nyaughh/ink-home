# Ink OS firmware for ESP32-S3 boards (ESP-IDF 5.3 or newer).
#
#   idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/waveshare-s3-epaper-3in97.defaults" \
#          set-target esp32s3 build flash monitor
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(inkos)
