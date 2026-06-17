# Minimal ESP-IDF example for esp_obd_ii.
#   idf.py set-target esp32c3 && idf.py menuconfig && idf.py build flash monitor
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(obd_demo)
