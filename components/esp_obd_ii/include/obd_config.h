// obd_config.h - resolves the component's tunables.
//
// Precedence for each value:
//   1. An explicit -D override on the compile line (highest).
//   2. The Kconfig value (CONFIG_OBD_*) from menuconfig.
//   3. A built-in default (lowest), so the library still compiles if used
//      without Kconfig.
//
// The link/transport SELECTION macros (OBD_LINK_ELM327 / OBD_LINK_CAN /
// OBD_TPT_BLE / OBD_TPT_SPP) are injected as compile definitions by the
// component CMakeLists from the Kconfig choice - they are NOT set here, because
// the source guards that test them run before this header is included.

#pragma once

#ifndef OBD_HOST_TEST
#include "sdkconfig.h"
#endif

// ---- ELM327 / Bluetooth ----------------------------------------------------
#if !defined(OBD_ELM_DEVICE_NAME) && defined(CONFIG_OBD_ELM_DEVICE_NAME)
#  define OBD_ELM_DEVICE_NAME CONFIG_OBD_ELM_DEVICE_NAME
#endif
#ifndef OBD_ELM_DEVICE_NAME
#  define OBD_ELM_DEVICE_NAME "OBDII"
#endif

#if !defined(OBD_ELM_CONNECT_TIMEOUT_MS) && defined(CONFIG_OBD_ELM_CONNECT_TIMEOUT_MS)
#  define OBD_ELM_CONNECT_TIMEOUT_MS CONFIG_OBD_ELM_CONNECT_TIMEOUT_MS
#endif
#ifndef OBD_ELM_CONNECT_TIMEOUT_MS
#  define OBD_ELM_CONNECT_TIMEOUT_MS 15000
#endif

#if !defined(OBD_ELM_CMD_TIMEOUT_MS) && defined(CONFIG_OBD_ELM_CMD_TIMEOUT_MS)
#  define OBD_ELM_CMD_TIMEOUT_MS CONFIG_OBD_ELM_CMD_TIMEOUT_MS
#endif
#ifndef OBD_ELM_CMD_TIMEOUT_MS
#  define OBD_ELM_CMD_TIMEOUT_MS 2000
#endif

// BLE GATT UUIDs (16-bit). Default FFF0/FFF1/FFF2; override for other adapters.
#if !defined(OBD_BLE_SERVICE_UUID) && defined(CONFIG_OBD_BLE_SERVICE_UUID)
#  define OBD_BLE_SERVICE_UUID CONFIG_OBD_BLE_SERVICE_UUID
#endif
#ifndef OBD_BLE_SERVICE_UUID
#  define OBD_BLE_SERVICE_UUID 0xFFF0
#endif

#if !defined(OBD_BLE_NOTIFY_UUID) && defined(CONFIG_OBD_BLE_NOTIFY_UUID)
#  define OBD_BLE_NOTIFY_UUID CONFIG_OBD_BLE_NOTIFY_UUID
#endif
#ifndef OBD_BLE_NOTIFY_UUID
#  define OBD_BLE_NOTIFY_UUID 0xFFF1
#endif

#if !defined(OBD_BLE_WRITE_UUID) && defined(CONFIG_OBD_BLE_WRITE_UUID)
#  define OBD_BLE_WRITE_UUID CONFIG_OBD_BLE_WRITE_UUID
#endif
#ifndef OBD_BLE_WRITE_UUID
#  define OBD_BLE_WRITE_UUID 0xFFF2
#endif

// write-without-response: 1 (default) unless Kconfig is present and set it off.
#ifndef OBD_BLE_WRITE_NO_RSP
#  if defined(CONFIG_OBD_TPT_BLE) && !defined(CONFIG_OBD_BLE_WRITE_NO_RSP)
#    define OBD_BLE_WRITE_NO_RSP 0   // Kconfig present, user chose 'n'
#  else
#    define OBD_BLE_WRITE_NO_RSP 1   // Kconfig 'y', or no Kconfig -> default on
#  endif
#endif

// ---- Direct CAN / TWAI -----------------------------------------------------
#if !defined(OBD_CAN_BITRATE_BPS) && defined(CONFIG_OBD_CAN_BITRATE_BPS)
#  define OBD_CAN_BITRATE_BPS CONFIG_OBD_CAN_BITRATE_BPS
#endif
#ifndef OBD_CAN_BITRATE_BPS
#  define OBD_CAN_BITRATE_BPS 500000
#endif

#if !defined(OBD_CAN_USE_EXTENDED_ID) && defined(CONFIG_OBD_CAN_USE_EXTENDED_ID)
#  define OBD_CAN_USE_EXTENDED_ID 1
#endif
#ifndef OBD_CAN_USE_EXTENDED_ID
#  define OBD_CAN_USE_EXTENDED_ID 0
#endif

#if !defined(OBD_CAN_TX_GPIO) && defined(CONFIG_OBD_CAN_TX_GPIO)
#  define OBD_CAN_TX_GPIO CONFIG_OBD_CAN_TX_GPIO
#endif
#ifndef OBD_CAN_TX_GPIO
#  ifdef CONFIG_IDF_TARGET_ESP32C3
#    define OBD_CAN_TX_GPIO 4
#  else
#    define OBD_CAN_TX_GPIO 5
#  endif
#endif

#if !defined(OBD_CAN_RX_GPIO) && defined(CONFIG_OBD_CAN_RX_GPIO)
#  define OBD_CAN_RX_GPIO CONFIG_OBD_CAN_RX_GPIO
#endif
#ifndef OBD_CAN_RX_GPIO
#  ifdef CONFIG_IDF_TARGET_ESP32C3
#    define OBD_CAN_RX_GPIO 5
#  else
#    define OBD_CAN_RX_GPIO 4
#  endif
#endif

// ---- Polling ---------------------------------------------------------------
#if !defined(OBD_POLL_PERIOD_MS) && defined(CONFIG_OBD_POLL_PERIOD_MS)
#  define OBD_POLL_PERIOD_MS CONFIG_OBD_POLL_PERIOD_MS
#endif
#ifndef OBD_POLL_PERIOD_MS
#  define OBD_POLL_PERIOD_MS 250
#endif
