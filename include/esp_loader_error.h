/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Error codes returned by the esp-serial-flasher library.
 */
typedef enum {
    ESP_LOADER_SUCCESS,                /*!< Success */
    ESP_LOADER_ERROR_FAIL,             /*!< Unspecified error */
    ESP_LOADER_ERROR_TIMEOUT,          /*!< Timeout elapsed */
    ESP_LOADER_ERROR_IMAGE_SIZE,       /*!< Image size to flash is larger than flash size */
    ESP_LOADER_ERROR_INVALID_MD5,      /*!< Computed and received MD5 does not match */
    ESP_LOADER_ERROR_INVALID_PARAM,    /*!< Invalid parameter passed to function */
    ESP_LOADER_ERROR_INVALID_TARGET,   /*!< Connected target is invalid */
    ESP_LOADER_ERROR_UNSUPPORTED_CHIP, /*!< Attached chip is not supported */
    ESP_LOADER_ERROR_UNSUPPORTED_FUNC, /*!< Function is not supported on attached target */
    ESP_LOADER_ERROR_INVALID_RESPONSE, /*!< Internal error */
    ESP_LOADER_ERROR_EFUSE_BLOCK_IN_USE, /*!< eFuse block cannot receive the write: already
                                              written with different content, write/read
                                              protected, or its KEY_PURPOSE is already set */
    ESP_LOADER_ERROR_EFUSE_BURN_FAILED, /*!< eFuse programming was attempted but the chip
                                             reported an error or failed read-back
                                             verification; fuses may be partially burned */
    ESP_LOADER_ERROR_FLASH_ENCRYPTION_DISABLED,   /*!< Encrypted write, but flash encryption is off */
    ESP_LOADER_ERROR_FLASH_ENCRYPTION_KEY,        /*!< Encrypted write, but no usable flash encryption key */
    ESP_LOADER_ERROR_ENCRYPTED_DOWNLOAD_DISABLED, /*!< Encrypted write, but disabled by eFuse (Release mode) */
    ESP_LOADER_ERROR_FLASH_AREA_PROTECTED         /*!< Write or erase touches flash that cannot be written again */
} esp_loader_error_t;

#ifdef __cplusplus
}
#endif
