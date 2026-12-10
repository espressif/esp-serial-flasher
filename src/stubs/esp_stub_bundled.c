// SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0 OR MIT

// auto-generated from esp-flasher-stub v2.1.0
// Source: https://github.com/espressif/esp-flasher-stub/releases/tag/v2.1.0

#include "esp_loader_stubs.h"
#include "esp_targets.h"

/** @brief Bundled flasher stubs with the SPI plugin. */
extern const esp_stub_t esp_stub_esp32s2_spi;
extern const esp_stub_t esp_stub_esp32c3_spi;
extern const esp_stub_t esp_stub_esp32s3_spi;
extern const esp_stub_t esp_stub_esp32c2_spi;
extern const esp_stub_t esp_stub_esp32h2_spi;
extern const esp_stub_t esp_stub_esp32p4_spi;
extern const esp_stub_t esp_stub_esp32h21_spi;
extern const esp_stub_t esp_stub_esp32p4rev1_spi;

static const esp_stub_t *bundled_provider(esp_loader_t *loader, target_chip_t chip, void *ctx)
{
    (void)ctx;

    switch (chip) {
    case ESP8266_CHIP:
        return &esp_stub_esp8266;
    case ESP32_CHIP:
        return &esp_stub_esp32;
    case ESP32S2_CHIP:
        return &esp_stub_esp32s2;
    case ESP32C3_CHIP:
        return &esp_stub_esp32c3;
    case ESP32S3_CHIP:
        return &esp_stub_esp32s3;
    case ESP32C2_CHIP:
        return &esp_stub_esp32c2;
    case ESP32C5_CHIP:
        return &esp_stub_esp32c5;
    case ESP32H2_CHIP:
        return &esp_stub_esp32h2;
    case ESP32C6_CHIP:
        return &esp_stub_esp32c6;
    case ESP32P4_CHIP: {
        esp_loader_target_security_info_t info;
        bool got_info = (esp_loader_get_security_info(loader, &info) == ESP_LOADER_SUCCESS);
        return (got_info && info.eco_version >= ESP32P4_ECO_REV3_MIN)
               ? &esp_stub_esp32p4 : &esp_stub_esp32p4rev1;
    }
    case ESP32C61_CHIP:
        return &esp_stub_esp32c61;
    case ESP32S31_CHIP:
        return &esp_stub_esp32s31;
    case ESP32H21_CHIP:
        return &esp_stub_esp32h21;
    case ESP32H4_CHIP:
        return &esp_stub_esp32h4;
    default:
        return NULL;
    }
}

const esp_stub_t *esp_loader_spi_stub_provider(esp_loader_t *loader, target_chip_t chip, void *ctx)
{
    (void)ctx;

    switch (chip) {
    case ESP32S2_CHIP:
        return &esp_stub_esp32s2_spi;
    case ESP32C3_CHIP:
        return &esp_stub_esp32c3_spi;
    case ESP32S3_CHIP:
        return &esp_stub_esp32s3_spi;
    case ESP32C2_CHIP:
        return &esp_stub_esp32c2_spi;
    case ESP32H2_CHIP:
        return &esp_stub_esp32h2_spi;
    case ESP32P4_CHIP: {
        /* GET_SECURITY_INFO is not served by the ROM over SPI, so select by the
         * eFuse chip revision instead of the ECO version. */
        uint16_t revision;
        bool got_rev = (esp_loader_get_chip_revision(loader, &revision) == ESP_LOADER_SUCCESS);
        return (got_rev && revision >= 300)
               ? &esp_stub_esp32p4_spi : &esp_stub_esp32p4rev1_spi;
    }
    case ESP32H21_CHIP:
        return &esp_stub_esp32h21_spi;
    default:
        return NULL;
    }
}

esp_loader_error_t esp_loader_connect_with_stub(esp_loader_t *loader,
        esp_loader_connect_args_t *connect_args)
{
    if (loader->_protocol_type == ESP_LOADER_PROTOCOL_SPI || loader->_protocol_type == ESP_LOADER_PROTOCOL_SDIO) {
        return ESP_LOADER_ERROR_UNSUPPORTED_FUNC;
    }

    return esp_loader_connect_with_stub_provider(loader, connect_args, bundled_provider, NULL);
}
