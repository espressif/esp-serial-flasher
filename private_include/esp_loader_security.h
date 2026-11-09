/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_loader.h"

/* Flash encryption is on when FLASH_CRYPT_CNT has an odd number of bits set */
static inline bool security_crypt_cnt_enabled(uint8_t crypt_cnt)
{
    uint8_t bits = 0;
    for (; crypt_cnt != 0; crypt_cnt >>= 1) {
        bits += crypt_cnt & 1u;
    }
    return bits % 2 != 0;
}

/* Data written encrypted is encrypted in blocks of this size */
static inline uint32_t security_encrypted_write_alignment(target_chip_t target)
{
    return target == ESP32_CHIP ? 32u : 16u;
}

/* Checks a write against the security state; refusals and notes are logged at INFO */
esp_loader_error_t security_check_write(esp_loader_t *loader, uint32_t offset, uint32_t size, bool encrypt,
                                        bool compressed);

/* Same for an erase (size UINT32_MAX: the whole chip) */
esp_loader_error_t security_check_erase(esp_loader_t *loader, uint32_t offset, uint32_t size);
