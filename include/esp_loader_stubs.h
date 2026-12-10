// SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// auto-generated from esp-flasher-stub v2.1.0
// Source: https://github.com/espressif/esp-flasher-stub/releases/tag/v2.1.0

#pragma once

#include "esp_loader.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Bundled per-chip flasher stubs. */
extern const esp_stub_t esp_stub_esp8266;
extern const esp_stub_t esp_stub_esp32;
extern const esp_stub_t esp_stub_esp32s2;
extern const esp_stub_t esp_stub_esp32c3;
extern const esp_stub_t esp_stub_esp32s3;
extern const esp_stub_t esp_stub_esp32c2;
extern const esp_stub_t esp_stub_esp32c5;
extern const esp_stub_t esp_stub_esp32h2;
extern const esp_stub_t esp_stub_esp32c6;
extern const esp_stub_t esp_stub_esp32p4;
extern const esp_stub_t esp_stub_esp32c61;
extern const esp_stub_t esp_stub_esp32s31;
extern const esp_stub_t esp_stub_esp32h21;
extern const esp_stub_t esp_stub_esp32h4;
extern const esp_stub_t esp_stub_esp32p4rev1;

/**
  * @brief Selects a bundled flasher stub with the SPI transport plugin for the detected chip.
  *
  * Pass to esp_loader_connect_with_stub_provider() to connect over SPI.
  */
const esp_stub_t *esp_loader_spi_stub_provider(esp_loader_t *loader, target_chip_t chip, void *ctx);

#ifdef __cplusplus
}
#endif
