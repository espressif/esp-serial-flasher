/*
 * SPDX-FileCopyrightText: 2020-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <sys/param.h>
#include <assert.h>
#include "esp_loader.h"
#include "example_common.h"

#define BIN_HEADER_SIZE    0x8
#define BIN_HEADER_EXT_SIZE 0x18
// Maximum block sized for RAM and Flash writes, respectively.
#define ESP_RAM_BLOCK               0x1800

// Only bootloader addresses vary by chip
// DO NOT specify array size - let compiler determine it from initializers
static const uint32_t bootloader_addresses[] = {
    [ESP8266_CHIP] = 0x0,
    [ESP32_CHIP]   = 0x1000,
    [ESP32S2_CHIP] = 0x1000,
    [ESP32C3_CHIP] = 0x0,
    [ESP32S3_CHIP] = 0x0,
    [ESP32C2_CHIP] = 0x0,
    [ESP32C5_CHIP] = 0x2000,
    [ESP32H2_CHIP] = 0x0,
    [ESP32C6_CHIP] = 0x0,
    [ESP32P4_CHIP] = 0x2000,
    [ESP32C61_CHIP] = 0x0,
    [ESP32S31_CHIP] = 0x2000,
    [ESP32H21_CHIP] = 0x0,
    [ESP32H4_CHIP] = 0x2000
};

// If someone adds a new chip but forgets to update the array, compilation FAILS
_Static_assert(sizeof(bootloader_addresses) / sizeof(bootloader_addresses[0]) == ESP_MAX_CHIP,
               "bootloader_addresses array size mismatch! "
               "If you added a new chip to target_chip_t, you MUST add its address to bootloader_addresses[]");

static const char *get_error_string(const esp_loader_error_t error)
{
    switch (error) {
    case ESP_LOADER_SUCCESS:                           return "NONE";
    case ESP_LOADER_ERROR_FAIL:                        return "UNKNOWN";
    case ESP_LOADER_ERROR_TIMEOUT:                     return "TIMEOUT";
    case ESP_LOADER_ERROR_IMAGE_SIZE:                  return "IMAGE SIZE";
    case ESP_LOADER_ERROR_INVALID_MD5:                 return "INVALID MD5";
    case ESP_LOADER_ERROR_INVALID_PARAM:               return "INVALID PARAMETER";
    case ESP_LOADER_ERROR_INVALID_TARGET:              return "INVALID TARGET";
    case ESP_LOADER_ERROR_UNSUPPORTED_CHIP:            return "UNSUPPORTED CHIP";
    case ESP_LOADER_ERROR_UNSUPPORTED_FUNC:            return "UNSUPPORTED FUNCTION";
    case ESP_LOADER_ERROR_INVALID_RESPONSE:            return "INVALID RESPONSE";
    case ESP_LOADER_ERROR_EFUSE_BLOCK_IN_USE:          return "EFUSE BLOCK IN USE";
    case ESP_LOADER_ERROR_EFUSE_BURN_FAILED:           return "EFUSE BURN FAILED";
    case ESP_LOADER_ERROR_FLASH_ENCRYPTION_DISABLED:   return "FLASH ENCRYPTION DISABLED";
    case ESP_LOADER_ERROR_FLASH_ENCRYPTION_KEY:        return "FLASH ENCRYPTION KEY";
    case ESP_LOADER_ERROR_ENCRYPTED_DOWNLOAD_DISABLED: return "ENCRYPTED DOWNLOAD DISABLED";
    case ESP_LOADER_ERROR_FLASH_AREA_PROTECTED:        return "FLASH AREA PROTECTED";
    }
    return "UNKNOWN ERROR";
}

esp_loader_error_t connect_to_target(esp_loader_t *loader, uint32_t higher_transmission_rate)
{
    esp_loader_connect_args_t connect_config = ESP_LOADER_CONNECT_DEFAULT();

    esp_loader_error_t err = esp_loader_connect(loader, &connect_config);
    if (err != ESP_LOADER_SUCCESS) {
        printf("Cannot connect to target. Error: %s\n", get_error_string(err));

        if (err == ESP_LOADER_ERROR_TIMEOUT) {
            printf("Check if the host and the target are properly connected.\n");
        } else if (err == ESP_LOADER_ERROR_INVALID_TARGET) {
            printf("You could be using an unsupported chip, or chip revision.\n");
        } else if (err == ESP_LOADER_ERROR_INVALID_RESPONSE) {
            printf("Try lowering the transmission rate or using shorter wires to connect the host and the target.\n");
        }

        return err;
    }
    printf("Connected to target\n");

    if (higher_transmission_rate && esp_loader_get_target(loader) != ESP8266_CHIP) {
        err = esp_loader_change_transmission_rate(loader, higher_transmission_rate);
        if (err == ESP_LOADER_ERROR_UNSUPPORTED_FUNC) {
            printf("Interface does not support changing transmission rate.\n");
        } else if (err != ESP_LOADER_SUCCESS) {
            printf("Unable to change transmission rate. Error: %s\n", get_error_string(err));
            return err;
        } else {
            printf("Transmission rate changed.\n");
        }
    }

    return ESP_LOADER_SUCCESS;
}

esp_loader_error_t connect_to_target_with_stub(esp_loader_t *loader, uint32_t higher_transmission_rate)
{
    esp_loader_connect_args_t connect_config = ESP_LOADER_CONNECT_DEFAULT();

    esp_loader_error_t err = esp_loader_connect_with_stub(loader, &connect_config);
    if (err != ESP_LOADER_SUCCESS) {
        printf("Cannot connect to target. Error: %s\n", get_error_string(err));

        if (err == ESP_LOADER_ERROR_TIMEOUT) {
            printf("Check if the host and the target are properly connected.\n");
        } else if (err == ESP_LOADER_ERROR_INVALID_TARGET) {
            printf("You could be using an unsupported chip, or chip revision.\n");
        } else if (err == ESP_LOADER_ERROR_INVALID_RESPONSE) {
            printf("Try lowering the transmission rate or using shorter wires to connect the host and the target.\n");
        } else if (err == ESP_LOADER_ERROR_UNSUPPORTED_FUNC) {
            printf("Stub is not supported by this interface.\n");
        }

        return err;
    }
    printf("Connected to target\n");

    if (higher_transmission_rate && esp_loader_get_target(loader) != ESP8266_CHIP) {
        err = esp_loader_change_transmission_rate(loader, higher_transmission_rate);
        if (err == ESP_LOADER_ERROR_UNSUPPORTED_FUNC) {
            printf("Interface does not support changing transmission rate.\n");
        } else if (err != ESP_LOADER_SUCCESS) {
            printf("Unable to change transmission rate. Error: %s\n", get_error_string(err));
            return err;
        } else {
            printf("Transmission rate changed.\n");
        }
    }

    return ESP_LOADER_SUCCESS;
}

esp_loader_error_t flash_binary(esp_loader_t *loader, const uint8_t *bin, size_t size,
                                size_t address)
{
    esp_loader_error_t err;
    static uint8_t payload[1024];
    const uint8_t *bin_addr = bin;

    printf("Erasing flash (this may take a while)...\n");
    esp_loader_flash_cfg_t flash_cfg = {
        .offset = address,
        .image_size = size,
        .block_size = sizeof(payload),
    };
    err = esp_loader_flash_start(loader, &flash_cfg);
    if (err != ESP_LOADER_SUCCESS) {
        printf("Erasing flash failed with error: %s.\n", get_error_string(err));

        if (err == ESP_LOADER_ERROR_INVALID_PARAM) {
            printf("If using Secure Download Mode, double check that the specified "
                   "target flash size is correct.\n");
        }
        return err;
    }
    printf("Start programming\n");

    size_t binary_size = size;
    size_t written = 0;

    while (size > 0) {
        size_t to_read = MIN(size, sizeof(payload));
        memcpy(payload, bin_addr, to_read);

        err = esp_loader_flash_write(loader, &flash_cfg, payload, to_read);
        if (err != ESP_LOADER_SUCCESS) {
            printf("\nPacket could not be written! Error %s.\n", get_error_string(err));
            return err;
        }

        size -= to_read;
        bin_addr += to_read;
        written += to_read;

        int progress = (int)(((float)written / binary_size) * 100);
        printf("\rProgress: %d %%", progress);
    };

    printf("\nFinished programming\n");

    err = esp_loader_flash_finish(loader, &flash_cfg);
    if (err == ESP_LOADER_ERROR_INVALID_MD5) {
        printf("MD5 does not match. Flash verification failed.\n");
        return err;
    } else if (err != ESP_LOADER_SUCCESS) {
        printf("Flash finish failed with error: %s\n", get_error_string(err));
        return err;
    }

    if (!flash_cfg.skip_verify) {
        printf("Flash verified\n");
    }

    return ESP_LOADER_SUCCESS;
}

uint32_t get_bootloader_address(target_chip_t chip)
{
    return bootloader_addresses[chip];
}


esp_loader_error_t load_ram_binary(esp_loader_t *loader, const uint8_t *bin)
{
    printf("Start loading\n");
    esp_loader_error_t err;
    const esp_loader_bin_header_t *header = (const esp_loader_bin_header_t *)bin;
    esp_loader_bin_segment_t segments[header->segments];

    // Parse segments
    uint32_t seg;
    uint32_t *cur_seg_pos;
    // ESP8266 does not have extended header
    uint32_t offset = esp_loader_get_target(loader) == ESP8266_CHIP ? BIN_HEADER_SIZE : BIN_HEADER_EXT_SIZE;
    for (seg = 0, cur_seg_pos = (uint32_t *)(&bin[offset]);
            seg < header->segments;
            seg++) {
        segments[seg].addr = *cur_seg_pos++;
        segments[seg].size = *cur_seg_pos++;
        segments[seg].data = (uint8_t *)cur_seg_pos;
        cur_seg_pos += (segments[seg].size) / 4;
    }

    // Download segments
    esp_loader_mem_cfg_t mem_cfg = {0};
    for (seg = 0; seg < header->segments; seg++) {
        printf("Downloading %"PRIu32" bytes at 0x%08"PRIx32"...\n", segments[seg].size, segments[seg].addr);

        mem_cfg = (esp_loader_mem_cfg_t) {
            .offset = segments[seg].addr,
            .size = segments[seg].size,
            .block_size = ESP_RAM_BLOCK,
        };
        err = esp_loader_mem_start(loader, &mem_cfg);
        if (err != ESP_LOADER_SUCCESS) {
            printf("Loading to RAM could not be started. Error: %s.\n", get_error_string(err));

            if (err == ESP_LOADER_ERROR_INVALID_PARAM) {
                printf("Check if the chip has Secure Download Mode enabled.\n");
            }
            return err;
        }

        size_t remain_size = segments[seg].size;
        const uint8_t *data_pos = segments[seg].data;
        while (remain_size > 0) {
            size_t data_size = MIN(ESP_RAM_BLOCK, remain_size);
            err = esp_loader_mem_write(loader, &mem_cfg, data_pos, data_size);
            if (err != ESP_LOADER_SUCCESS) {
                printf("\nPacket could not be written! Error: %s.\n", get_error_string(err));
                return err;
            }
            data_pos += data_size;
            remain_size -= data_size;
        }
    }

    err = esp_loader_mem_finish(loader, &mem_cfg, header->entrypoint);
    if (err != ESP_LOADER_SUCCESS) {
        printf("\nLoading to RAM finished with error: %s.\n", get_error_string(err));
        return err;
    }
    printf("\nFinished loading\n");

    return ESP_LOADER_SUCCESS;
}
