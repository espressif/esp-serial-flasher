/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * The target's security state and the checks the flash write and erase paths make
 * on it. GET_SECURITY_INFO is the primary source, as it also answers in secure download
 * mode. eFuses fill the gaps, read with plain register reads, never through the eFuse
 * module, so flashing does not link it: the bits come from the target table in
 * esp_targets.c, and for ESP32 from the functions that need them.
 */

#include <inttypes.h>
#include <stddef.h>
#include <string.h>
#include "esp_loader.h"
#include "esp_loader_security.h"
#include "esp_targets.h"
#include "loader_log.h"

/* KEY_PURPOSE values of the flash encryption keys, the same on every chip with the field */
#define KEY_PURPOSE_XTS_AES_256_KEY_1 2u
#define KEY_PURPOSE_XTS_AES_256_KEY_2 3u
#define KEY_PURPOSE_XTS_AES_128_KEY   4u

/* The Key Manager keeps its flash encryption key recovery data in 0x0 and 0x1000 */
#define KEY_MANAGER_AREA_END    0x2000u
/* Secure Boot V1 checks the bootloader against a digest at 0x0 made with an on-chip key,
 * so a new bootloader cannot be made valid */
#define SECURE_BOOT_V1_AREA_END 0x8000u

static esp_loader_error_t read_efuse_reg(esp_loader_t *loader, uint32_t offset, uint32_t *value)
{
    return esp_loader_read_register(loader, esp_targets_get_efuse_base(loader->_target) + offset, value);
}

static esp_loader_error_t read_bit(esp_loader_t *loader, efuse_reg_bit_t bit, bool *set)
{
    *set = false;
    if (bit.bit == EFUSE_REG_BIT_NONE) {
        return ESP_LOADER_SUCCESS;
    }

    uint32_t reg;
    RETURN_ON_ERROR(read_efuse_reg(loader, bit.offset, &reg));
    *set = (reg >> bit.bit) & 1u;
    return ESP_LOADER_SUCCESS;
}

static bool has_flash_key_purpose(const esp_loader_target_security_info_t *info)
{
    bool key_256_1 = false;
    bool key_256_2 = false;
    for (size_t i = 0; i < sizeof(info->key_purposes); i++) {
        switch (info->key_purposes[i]) {
        case KEY_PURPOSE_XTS_AES_128_KEY:
            return true;
        case KEY_PURPOSE_XTS_AES_256_KEY_1:
            key_256_1 = true;
            break;
        case KEY_PURPOSE_XTS_AES_256_KEY_2:
            key_256_2 = true;
            break;
        default:
            break;
        }
    }
    return key_256_1 && key_256_2;
}

/* ESP32: no GET_SECURITY_INFO in ROM or stub, and no secure download mode */
static esp_loader_error_t read_esp32(esp_loader_t *loader, esp_loader_security_state_t *state)
{
    /* BLK0 read registers, offset from the eFuse base */
    const uint32_t crypt_cnt_reg = 0x000;     /* FLASH_CRYPT_CNT = bits 20..26 */
    const uint32_t crypt_cnt_shift = 20;
    const uint32_t crypt_cnt_mask = 0x7F;
    const uint32_t abs_done_reg = 0x018;
    const uint32_t abs_done_0_bit = 4;        /* Secure Boot V1 */
    const uint32_t abs_done_1_bit = 5;        /* Secure Boot V2 */

    uint32_t crypt_cnt_word, abs_done_word;
    RETURN_ON_ERROR(read_efuse_reg(loader, crypt_cnt_reg, &crypt_cnt_word));
    RETURN_ON_ERROR(read_efuse_reg(loader, abs_done_reg, &abs_done_word));

    state->flash_encryption = security_crypt_cnt_enabled((crypt_cnt_word >> crypt_cnt_shift) & crypt_cnt_mask);

    state->secure_boot_v1 = (abs_done_word >> abs_done_0_bit) & 1u;
    state->secure_boot_v2 = (abs_done_word >> abs_done_1_bit) & 1u;
    if (state->secure_boot_v2) {
        /* Secure Boot V2 exists from chip revision v3.0 */
        uint16_t revision;
        RETURN_ON_ERROR(loader_read_chip_revision(loader, ESP32_CHIP, &revision));
        state->secure_boot_v2 = revision >= 300;
    }
    return ESP_LOADER_SUCCESS;
}

/* ESP32 encrypts with the FLASH_CRYPT_CONFIG key tweak, which ESP-IDF always burns
 * to 0xF. A read-protected value is assumed to be 0xF, as esptool does. */
static esp_loader_error_t esp32_crypt_config_valid(esp_loader_t *loader, bool *valid)
{
    /* BLK0 read registers, offset from the eFuse base */
    const uint32_t rd_dis_reg = 0x000;
    const uint32_t rd_dis_crypt_config_bit = 19;  /* RD_DIS bit 3 */
    const uint32_t crypt_config_reg = 0x014;      /* FLASH_CRYPT_CONFIG = bits 28..31 */
    const uint32_t crypt_config_shift = 28;
    const uint32_t crypt_config_all = 0xF;

    uint32_t rd_dis_word;
    RETURN_ON_ERROR(read_efuse_reg(loader, rd_dis_reg, &rd_dis_word));
    if ((rd_dis_word >> rd_dis_crypt_config_bit) & 1u) {
        *valid = true;
        return ESP_LOADER_SUCCESS;
    }

    uint32_t config_word;
    RETURN_ON_ERROR(read_efuse_reg(loader, crypt_config_reg, &config_word));
    *valid = (config_word >> crypt_config_shift) == crypt_config_all;
    return ESP_LOADER_SUCCESS;
}

/* Reads the security state from the target, bypassing the loader's copy. flash_key_missing
 * is set when an encrypted write has no usable key: on ESP32 when FLASH_CRYPT_CONFIG is not
 * 0xF, never on ESP32-C2. */
static esp_loader_error_t security_read(esp_loader_t *loader, esp_loader_security_state_t *state,
                                        bool *flash_key_missing)
{
    memset(state, 0, sizeof(*state));
    *flash_key_missing = false;

    if (loader->_target == ESP8266_CHIP) {
        return ESP_LOADER_SUCCESS;
    }

    bool xts_key_purpose = false;
    if (loader->_target == ESP32_CHIP) {
        RETURN_ON_ERROR(read_esp32(loader, state));
    } else {
        esp_loader_target_security_info_t info;
        RETURN_ON_ERROR(esp_loader_get_security_info(loader, &info));
        state->flash_encryption = info.flash_encryption_enabled;
        /* Only ESP32 has Secure Boot V1 */
        state->secure_boot_v2 = info.secure_boot_enabled;
        state->secure_download_mode = info.secure_download_mode_enabled;
        xts_key_purpose = has_flash_key_purpose(&info);
    }

    /* The rest only matters with flash encryption on */
    if (!state->flash_encryption) {
        return ESP_LOADER_SUCCESS;
    }

    const target_security_bits_t bits = esp_targets_get_security_bits(loader->_target);
    if (state->secure_download_mode) {
        /* Assumed: these chips keep 0x0-0x2000 free for it anyway, the bootloader is at 0x2000 */
        state->key_manager_flash_key = bits.km_xts_key.bit != EFUSE_REG_BIT_NONE;
    } else {
        RETURN_ON_ERROR(read_bit(loader, bits.dis_dl_manual_encrypt, &state->encrypted_download_disabled));
        RETURN_ON_ERROR(read_bit(loader, bits.km_xts_key, &state->key_manager_flash_key));
    }

    if (loader->_target == ESP32_CHIP) {
        bool valid;
        RETURN_ON_ERROR(esp32_crypt_config_valid(loader, &valid));
        *flash_key_missing = !valid;
        return ESP_LOADER_SUCCESS;
    }

    /* ESP32-C2 has no key purposes, so its key is taken as present. The key can also be
     * in the Key Manager. */
    const bool has_key_purposes = loader->_target != ESP32C2_CHIP;
    *flash_key_missing = has_key_purposes && !xts_key_purpose && !state->key_manager_flash_key;
    return ESP_LOADER_SUCCESS;
}

esp_loader_error_t esp_loader_get_security_state(esp_loader_t *loader,
        esp_loader_security_state_t *state)
{
    if (loader == NULL || state == NULL) {
        return ESP_LOADER_ERROR_INVALID_PARAM;
    }

    if (!loader->_security_state_valid) {
        RETURN_ON_ERROR(security_read(loader, &loader->_security_state, &loader->_flash_key_missing));
        loader->_security_state_valid = true;
    }
    *state = loader->_security_state;
    return ESP_LOADER_SUCCESS;
}

/* Both protected areas start at 0 and end on a sector boundary, so a range touches one
 * when its start is below the end */
static esp_loader_error_t check_protected_areas(esp_loader_t *loader, const esp_loader_security_state_t *state,
        uint32_t offset, uint32_t size)
{
    if (size == 0) {
        return ESP_LOADER_SUCCESS;
    }
    if (state->key_manager_flash_key && offset < KEY_MANAGER_AREA_END) {
        LOADER_LOGI(loader, "Refused: flash 0x0-0x2000 holds Key Manager key recovery data");
        return ESP_LOADER_ERROR_FLASH_AREA_PROTECTED;
    }
    if (state->secure_boot_v1 && offset < SECURE_BOOT_V1_AREA_END) {
        LOADER_LOGI(loader, "Refused: flash 0x0-0x8000 holds the Secure Boot V1 bootloader");
        return ESP_LOADER_ERROR_FLASH_AREA_PROTECTED;
    }
    return ESP_LOADER_SUCCESS;
}

/* The refusals an encrypted write needs no target reads for */
static esp_loader_error_t check_encrypted_write_supported(esp_loader_t *loader, uint32_t offset, uint32_t size,
        bool compressed)
{
    if (loader->_target == ESP8266_CHIP) {
        LOADER_LOGI(loader, "Encrypted write: ESP8266 has no flash encryption");
        return ESP_LOADER_ERROR_UNSUPPORTED_FUNC;
    }

    /* The ESP32 ROM has no encrypted write, and no ROM decompresses into one */
    if (!loader->_stub_running && (loader->_target == ESP32_CHIP || compressed)) {
        LOADER_LOGI(loader, "Encrypted write: needs the stub");
        return ESP_LOADER_ERROR_UNSUPPORTED_FUNC;
    }

    const uint32_t align = security_encrypted_write_alignment(loader->_target);
    if (offset % align != 0 || size % align != 0) {
        LOADER_LOGI(loader, "Encrypted write: offset and size must be %" PRIu32 "-byte aligned", align);
        return ESP_LOADER_ERROR_INVALID_PARAM;
    }
    return ESP_LOADER_SUCCESS;
}

static esp_loader_error_t check_encrypted_write(esp_loader_t *loader, const esp_loader_security_state_t *state)
{
    if (!state->flash_encryption) {
        LOADER_LOGI(loader, "Encrypted write: flash encryption is off");
        return ESP_LOADER_ERROR_FLASH_ENCRYPTION_DISABLED;
    }
    if (loader->_flash_key_missing) {
        if (loader->_target == ESP32_CHIP) {
            LOADER_LOGI(loader, "Encrypted write: FLASH_CRYPT_CONFIG is not 0xF");
        } else {
            LOADER_LOGI(loader, "Encrypted write: no flash encryption key");
        }
        return ESP_LOADER_ERROR_FLASH_ENCRYPTION_KEY;
    }
    if (state->encrypted_download_disabled) {
        LOADER_LOGI(loader, "Encrypted write: disabled in download mode (Release mode)");
        return ESP_LOADER_ERROR_ENCRYPTED_DOWNLOAD_DISABLED;
    }
    return ESP_LOADER_SUCCESS;
}

esp_loader_error_t security_check_write(esp_loader_t *loader, uint32_t offset, uint32_t size, bool encrypt,
                                        bool compressed)
{
    if (encrypt) {
        RETURN_ON_ERROR(check_encrypted_write_supported(loader, offset, size, compressed));
    }

    esp_loader_security_state_t state;
    RETURN_ON_ERROR(esp_loader_get_security_state(loader, &state));
    RETURN_ON_ERROR(check_protected_areas(loader, &state, offset, size));

    if (encrypt) {
        return check_encrypted_write(loader, &state);
    }
    /* Pre-encrypted data is the normal way to flash in Release mode, and cannot be told apart */
    if (state.flash_encryption) {
        LOADER_LOGI(loader, "Flash encryption is on: data is written as is, so it must already be encrypted "
                    "with the device key, or set encrypt to have the target encrypt it");
    }
    return ESP_LOADER_SUCCESS;
}

esp_loader_error_t security_check_erase(esp_loader_t *loader, uint32_t offset, uint32_t size)
{
    esp_loader_security_state_t state;
    RETURN_ON_ERROR(esp_loader_get_security_state(loader, &state));
    RETURN_ON_ERROR(check_protected_areas(loader, &state, offset, size));

    if (state.flash_encryption || state.secure_boot_v1 || state.secure_boot_v2) {
        LOADER_LOGI(loader, "Erasing with flash encryption or secure boot on: only encrypted or signed "
                    "images will boot afterwards");
    }
    return ESP_LOADER_SUCCESS;
}
