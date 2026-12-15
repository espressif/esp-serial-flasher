/*
 * SPDX-FileCopyrightText: 2020-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "esp_loader_error.h"
#include "esp_loader_io.h"
#include "md5_ctx.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Macro which can be used to check the error code,
 * and return in case the code is not ESP_LOADER_SUCCESS.
 */
#define RETURN_ON_ERROR(x) do {         \
    esp_loader_error_t _err_ = (x);     \
    if (_err_ != ESP_LOADER_SUCCESS) {  \
        return _err_;                   \
    }                                   \
} while(0)

/**
 * @brief Supported targets
 */
typedef enum {
    ESP8266_CHIP = 0,
    ESP32_CHIP   = 1,
    ESP32S2_CHIP = 2,
    ESP32C3_CHIP = 3,
    ESP32S3_CHIP = 4,
    ESP32C2_CHIP = 5,
    ESP32C5_CHIP = 6,
    ESP32H2_CHIP = 7,
    ESP32C6_CHIP = 8,
    ESP32P4_CHIP = 9,
    ESP32C61_CHIP = 10,
    ESP32S31_CHIP = 11,
    ESP32H21_CHIP = 12,
    ESP32H4_CHIP = 13,
    ESP_MAX_CHIP = 14,
    ESP_UNKNOWN_CHIP = 14
} target_chip_t;

/**
 * @brief Forward declarations for internal types used only as pointers inside
 * struct esp_loader.  Full definitions live in private headers.
 */
struct esp_loader_protocol_ops_s;
struct target_registers_t;

/**
 * @brief Application binary image header (8-byte common header).
 */
typedef struct {
    uint8_t magic;
    uint8_t segments;
    uint8_t flash_mode;
    uint8_t flash_size_freq;
    uint32_t entrypoint;
} esp_loader_bin_header_t;

/**
 * @brief Segment descriptor within an application binary.
 */
typedef struct {
    uint32_t addr;
    uint32_t size;
    const uint8_t *data;
} esp_loader_bin_segment_t;

/**
 * @brief Flasher stub binary descriptor.
 *
 * Describes the code and data segments of a flasher stub. The built-in stubs
 * bundled with this library use this type. An application can construct its own
 * descriptor from a stub loaded at runtime, e.g. from external storage, and
 * return it from an @c esp_loader_stub_provider_t callback.
 *
 * @note  The segment array and its data pointers must remain valid until the
 *        connection call that invoked the provider returns. At least one
 *        segment is required.
 */
typedef struct {
    esp_loader_bin_header_t header;                /*!< Stub binary header; only the entry point is used */
    const esp_loader_bin_segment_t *segments;      /*!< Stub code and data segments */
    size_t segment_count;                          /*!< Number of entries in @c segments */
} esp_stub_t;

typedef struct {
    target_chip_t target_chip;
    uint32_t eco_version; // Not present on ESP32-S2
    bool secure_boot_enabled;
    bool secure_boot_aggressive_revoke_enabled;
    bool secure_download_mode_enabled;
    bool secure_boot_revoked_keys[3];
    bool jtag_software_disabled;
    bool jtag_hardware_disabled;
    bool usb_disabled;
    bool flash_encryption_enabled;
    bool dcache_in_uart_download_disabled;
    bool icache_in_uart_download_disabled;
    bool sdc_enabled;             // Secure Debug Controller enabled; ESP32-S31 only
    bool sdc_use_nonce;           // Secure Debug Controller uses a nonce; ESP32-S31 only
    uint8_t flash_crypt_cnt;      // Flash encryption counter eFuse; enabled when an odd number of bits is set
    uint8_t key_purposes[7];      // KEY_PURPOSE of eFuse key blocks; all zero on ESP32-C2
} esp_loader_target_security_info_t;

/**
 * @brief The target's security state, the same on every chip. See esp_loader_get_security_state().
 */
typedef struct {
    bool flash_encryption;            /*!< Flash encryption enabled */
    bool secure_boot_v1;              /*!< ESP32 Secure Boot V1: the bootloader digest uses an on-chip key,
                                           so flash 0x0-0x8000 cannot be written */
    bool secure_boot_v2;              /*!< Secure Boot V2: only signed images boot; a signed bootloader
                                           can still be written */
    bool secure_download_mode;        /*!< Secure download mode: eFuses cannot be read, so
                                           encrypted_download_disabled reads false and
                                           key_manager_flash_key is assumed where the chip has it */
    bool encrypted_download_disabled; /*!< Release mode: the target won't encrypt in download mode.
                                           Only read with flash_encryption */
    bool key_manager_flash_key;       /*!< Flash encryption key from the Key Manager: flash 0x0-0x2000
                                           cannot be written. Only read with flash_encryption */
} esp_loader_security_state_t;

/**
 * @brief Connection arguments
 */
typedef struct {
    uint32_t sync_timeout;  /*!< Maximum time to wait for response from serial interface. */
    int32_t trials;         /*!< Number of trials to connect to target. If greater than 1,
                               a delay is inserted after each try: 10 milliseconds on the serial
                               interface (UART, USB), 100 milliseconds on SPI and SDIO. */
} esp_loader_connect_args_t;

#define ESP_LOADER_CONNECT_DEFAULT() { \
  .sync_timeout = 100, \
  .trials = 10, \
}

/**
 * @brief Flash operation context.
 *
 * Allocate on the stack, fill the public fields, then pass to
 * esp_loader_flash_start() / esp_loader_flash_write() / esp_loader_flash_finish().
 * Fields inside _state are managed by the library; do not access them directly.
 */
typedef struct {
    uint32_t offset;      /*!< Flash address to write to. Must be 4-byte aligned. */
    uint32_t image_size;  /*!< Total size of the image. Must be 4-byte aligned. */
    uint32_t block_size;  /*!< Size of each block passed to esp_loader_flash_write(). */
    bool     skip_verify; /*!< When true, MD5 accumulation and verification in esp_loader_flash_finish() are skipped.
                               *   Defaults to false (i.e. verification is enabled by default). */
    bool     encrypt;     /*!< Target encrypts the data, MD5 is skipped. 16-byte aligned (32 on ESP32) */
    struct {
        uint32_t          _sequence_number;
        struct MD5Context _md5_context;
    } _state;
} esp_loader_flash_cfg_t;

/**
 * @brief Compressed flash operation context (DEFLATE/zlib stream).
 *
 * Allocate on the stack, fill the public fields, then pass to
 * esp_loader_flash_deflate_start() / esp_loader_flash_deflate_write() / esp_loader_flash_deflate_finish().
 * Fields inside _state are managed by the library; do not access them directly.
 */
typedef struct {
    uint32_t offset;           /*!< Flash address to write to. Must be 4-byte aligned. */
    uint32_t image_size;       /*!< Size of the uncompressed image in bytes. */
    uint32_t compressed_size;  /*!< Size of the compressed data in bytes. */
    uint32_t block_size;       /*!< Size of each compressed block. */
    bool     encrypt;          /*!< Target encrypts the decompressed data; needs the stub. 16-byte aligned (32 on ESP32) */
    struct {
        uint32_t _sequence_number;
    } _state;
} esp_loader_flash_deflate_cfg_t;

/**
 * @brief RAM load operation context.
 *
 * Allocate on the stack, fill the public fields, then pass to
 * esp_loader_mem_start() / esp_loader_mem_write() / esp_loader_mem_finish().
 * Fields inside _state are managed by the library; do not access them directly.
 */
typedef struct {
    uint32_t offset;      /*!< RAM address to load to. */
    uint32_t size;        /*!< Total size of the data to load. */
    uint32_t block_size;  /*!< Size of each block passed to esp_loader_mem_write(). */
    struct {
        uint32_t _sequence_number;
    } _state;
} esp_loader_mem_cfg_t;

/**
 * @brief Protocol type stored in the loader context.
 *
 * Used internally to gate protocol-specific behaviour (e.g. baud-rate changes
 * are not available on SDIO; SPI does not support flash operations).
 */
typedef enum {
    ESP_LOADER_PROTOCOL_SERIAL, /*!< SLIP over a byte stream (UART, USB CDC-ACM, …) */
    ESP_LOADER_PROTOCOL_SPI,    /*!< SPI */
    ESP_LOADER_PROTOCOL_SDIO,   /*!< SDIO */
} esp_loader_protocol_t;

/**
 * @brief Loader context.
 *
 * Declare on the stack or as a static and pass its address to every
 * esp_loader_*() call.  All fields are prefixed with _ and must not be
 * accessed directly — they are private implementation details.
 */
typedef struct esp_loader {
    const struct esp_loader_protocol_ops_s *_protocol;
    esp_loader_port_t                      *_port;
    esp_loader_protocol_t                   _protocol_type;
    target_chip_t                           _target;
    const struct target_registers_t        *_reg;
    uint32_t  _target_flash_size;
    bool      _stub_running;
    bool      _spi_attached;
    bool      _security_state_valid;
    esp_loader_security_state_t _security_state;
    bool      _flash_key_missing;
    union {
        struct {
            uint32_t sip_seq_tx;
            uint32_t mem_offset;
        } sdio;
        struct {
            uint8_t slave_seq_tx;
            uint8_t slave_seq_rx;
        } spi;
    } _proto_ctx;
} esp_loader_t;

/**
  * @brief Selects the flasher stub to upload for the detected chip.
  *
  * The callback runs after the target has been detected. It may return a
  * bundled stub, construct or load a custom stub, or return NULL to reject the
  * attached chip. The returned descriptor and its segment data must remain
  * valid until the connection call that invoked the provider returns.
  *
  * @param loader[in] Pointer to the initialized loader context.
  * @param chip[in]   Detected target chip.
  * @param ctx[in]    Caller-owned provider context.
  *
  * @return Stub descriptor to upload, or NULL if no stub is available for the
  *         detected chip.
  */
typedef const esp_stub_t *(*esp_loader_stub_provider_t)(esp_loader_t *loader,
        target_chip_t chip, void *ctx);

/**
  * @brief Initialize the loader context for the serial (SLIP) protocol.
  *
  * Use with any byte-stream port: UART (@c esp32_uart_ops), USB CDC-ACM
  * (@c esp32_usb_cdc_acm_ops), Linux @c /dev/tty*, etc.  Hardware initialisation
  * is performed automatically by calling @c port->ops->init(port) inside this
  * function — no separate port init call is needed.
  *
  * @code
  *   esp32_port_t port = {
  *       .port.ops          = &esp32_uart_ops,
  *       .baud_rate         = 115200,
  *       .uart_port         = UART_NUM_1,
  *       .uart_rx_pin       = GPIO_NUM_5,
  *       .uart_tx_pin       = GPIO_NUM_4,
  *       .reset_pin         = GPIO_NUM_25,
  *       .boot_pin          = GPIO_NUM_26,
  *   };
  *   esp_loader_t loader;
  *   esp_loader_init_serial(&loader, &port.port);
  *   esp_loader_connect(&loader, &connect_args);
  *
  *   // Two devices in parallel — declare two port instances
  *   esp32_port_t port_a = { .port.ops = &esp32_uart_ops, ... };
  *   esp32_port_t port_b = { .port.ops = &esp32_uart_ops, ... };
  *   esp_loader_init_serial(&loader_a, &port_a.port);
  *   esp_loader_init_serial(&loader_b, &port_b.port);
  * @endcode
  *
  * @param loader[in]  Pointer to a caller-allocated esp_loader_t instance.
  * @param port[in]    Pointer to the port base handle (@c ops must be populated).
  *
  * @return ESP_LOADER_SUCCESS on success, or the error returned by @c ops->init.
  */
esp_loader_error_t esp_loader_init_serial(esp_loader_t *loader, esp_loader_port_t *port);

/**
  * @brief Initialize the loader context for SPI protocol.
  *
  * @param loader[in]  Pointer to a caller-allocated esp_loader_t instance.
  * @param port[in]    Pointer to the port handle.
  *
  * @return ESP_LOADER_SUCCESS on success.
  */
esp_loader_error_t esp_loader_init_spi(esp_loader_t *loader, esp_loader_port_t *port);

/**
  * @brief Initialize the loader context for SDIO protocol.
  *
  * @param loader[in]  Pointer to a caller-allocated esp_loader_t instance.
  * @param port[in]    Pointer to the port handle.
  *
  * @return ESP_LOADER_SUCCESS on success.
  */
esp_loader_error_t esp_loader_init_sdio(esp_loader_t *loader, esp_loader_port_t *port);

/**
  * @brief Deinitializes the loader and releases hardware resources.
  *
  * Calls the port's @c ops->deinit() callback (if non-NULL), which tears down
  * any peripheral drivers that were initialised by @c esp_loader_init_*(). Safe
  * to call even if @c ops->deinit is NULL — it is a no-op in that case.
  *
  * After this call the @p loader instance must not be used until re-initialized.
  *
  * @param loader[in] Pointer to an initialized loader context.
  */
void esp_loader_deinit(esp_loader_t *loader);

/**
  * @brief Connects to the target
  *
  * @param loader[in]       Pointer to initialized loader context.
  * @param connect_args[in] Timing parameters to be used for connecting to target.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_TARGET Connected target is invalid
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  */
esp_loader_error_t esp_loader_connect(esp_loader_t *loader, esp_loader_connect_args_t *connect_args);

/**
  * @brief   Returns attached target chip.
  *
  * @warning This function can only be called after a connection with the
  *          target has been successfully established.
  *
  * @param loader[in] Pointer to initialized loader context.
  *
  * @return  One of target_chip_t
  */
target_chip_t esp_loader_get_target(esp_loader_t *loader);

/**
  * @brief Connects to the target using a caller-selected flasher stub.
  *
  * @note  Supported on the serial (SLIP) and SPI interfaces. Over SPI, the
  *        provider must return a stub with the SPI transport plugin, such as
  *        the ones selected by @c esp_loader_spi_stub_provider from esp_loader_stubs.h.
  *
  * @param loader[in]       Pointer to initialized loader context.
  * @param connect_args[in] Timing parameters to be used for connecting to target.
  * @param provider[in]     Callback that selects or loads the stub after chip detection.
  * @param ctx[in]          Opaque caller context passed to @p provider.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  *     - ESP_LOADER_ERROR_INVALID_PARAM Invalid provider or stub configuration
  *     - ESP_LOADER_ERROR_INVALID_TARGET Connected target is invalid
  *     - ESP_LOADER_ERROR_UNSUPPORTED_CHIP Provider has no stub for the attached chip
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Not supported by the protocol
  */
esp_loader_error_t esp_loader_connect_with_stub_provider(esp_loader_t *loader,
        esp_loader_connect_args_t *connect_args, esp_loader_stub_provider_t provider, void *ctx);

/**
  * @brief Connects to the target using the bundled flasher stub
  *
  * @note  Only supported on the serial (SLIP) interface. Over SPI, call
  *        esp_loader_connect_with_stub_provider() with @c esp_loader_spi_stub_provider from
  *        esp_loader_stubs.h, which selects a bundled stub with the SPI
  *        transport plugin.
  *
  * @param loader[in]       Pointer to initialized loader context.
  * @param connect_args[in] Timing parameters to be used for connecting to target.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  *     - ESP_LOADER_ERROR_INVALID_PARAM Invalid stub configuration
  *     - ESP_LOADER_ERROR_INVALID_TARGET Connected target is invalid
  *     - ESP_LOADER_ERROR_UNSUPPORTED_CHIP Attached chip is not supported
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Not supported by the protocol
  */
esp_loader_error_t esp_loader_connect_with_stub(esp_loader_t *loader, esp_loader_connect_args_t *connect_args);

/**
  * @brief Connects to the target running in secure download mode
  *
  * @note  Only supported on the serial (SLIP) interface.
  * @note  Not supported on ESP8266 and ESP32.
  *
  * @param loader[in]       Pointer to initialized loader context.
  * @param connect_args[in] Timing parameters to be used for connecting to target.
  * @param flash_size[in]   Flash size of the target chip in bytes.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  *     - ESP_LOADER_ERROR_INVALID_TARGET Connected target is invalid
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Not supported by the protocol
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Chip does not support secure download mode
  */
esp_loader_error_t esp_loader_connect_secure_download_mode(esp_loader_t *loader,
        esp_loader_connect_args_t *connect_args,
        uint32_t flash_size);

/**
  * @brief Initiates flash operation
  *
  * @note  Must be followed by esp_loader_flash_finish() after all esp_loader_flash_write()
  *        calls, even when @p cfg->skip_verify is @c true. Skipping esp_loader_flash_finish()
  *        causes the flash-end command to never be sent and, when @p cfg->skip_verify is @c false,
  *        silently skips MD5 verification.
  *
  * @note  With @p cfg->encrypt, refused when the target cannot encrypt (see the return values).
  *        In secure download mode the target itself refuses it in Release mode
  *        (ESP_LOADER_ERROR_INVALID_RESPONSE).
  *
  * @note  Without @p cfg->encrypt on a flash-encrypted target, the data must already be encrypted.
  *
  * @param loader[in]  Pointer to initialized loader context.
  * @param cfg[in,out] Flash operation context. Caller fills offset, image_size and block_size
  *                    before calling. The _state sub-struct is initialized by this function
  *                    and must not be modified by the caller.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  *     - ESP_LOADER_ERROR_INVALID_PARAM offset or image_size not 4-byte aligned, or misaligned
  *       encrypted write (offset, image_size or block_size)
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Without the stub: SPI, offset of 16 MB or more, or MD5
  *       verification on ESP8266; or encrypted write not supported on this target
  *     - ESP_LOADER_ERROR_FLASH_ENCRYPTION_DISABLED Encrypted write, flash encryption not enabled
  *     - ESP_LOADER_ERROR_FLASH_ENCRYPTION_KEY Encrypted write, no usable flash encryption key
  *     - ESP_LOADER_ERROR_ENCRYPTED_DOWNLOAD_DISABLED Encrypted write disabled by eFuse
  *     - ESP_LOADER_ERROR_FLASH_AREA_PROTECTED Write touches a protected flash area
  */
esp_loader_error_t esp_loader_flash_start(esp_loader_t *loader, esp_loader_flash_cfg_t *cfg);

/**
  * @brief Writes supplied data to target's flash memory.
  *
  * @param loader[in,out]  Pointer to initialized loader context.
  * @param cfg[in,out]     Flash operation context initialized by esp_loader_flash_start().
  * @param payload[in]     Data to be flashed into target's memory.
  * @param size[in]        Size of payload in bytes. For an encrypted write, must be 16-byte
  *                        aligned (32-byte on ESP32).
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  *     - ESP_LOADER_ERROR_INVALID_PARAM Payload larger than block_size, or misaligned encrypted write
  */
esp_loader_error_t esp_loader_flash_write(esp_loader_t *loader, esp_loader_flash_cfg_t *cfg, const void *payload, uint32_t size);

/**
  * @brief Ends flash operation.
  *
  * When @p cfg->skip_verify is @c false, this function verifies flash integrity by comparing the
  * MD5 digest accumulated during esp_loader_flash_write() calls against the digest computed
  * by the target over the same flash region. Verification runs before the flash-end command
  * is issued; if it fails, @c ESP_LOADER_ERROR_INVALID_MD5 is returned immediately and the
  * flash-end command is not sent (the target stays in the loader).
  *
  * @param loader[in]  Pointer to initialized loader context.
  * @param cfg[in]     Flash operation context initialized by esp_loader_flash_start().
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_INVALID_MD5 MD5 mismatch (only when skip_verify was false)
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC MD5 verify unsupported on this target/protocol
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  */
esp_loader_error_t esp_loader_flash_finish(esp_loader_t *loader, esp_loader_flash_cfg_t *cfg);

/**
  * @brief Initiates compressed flash operation (DEFLATE/zlib stream).
  *
  * @note  The deflate path does not accumulate an MD5 digest internally (the compressed
  *        data stream cannot be hashed to match the plaintext MD5). Use
  *        esp_loader_flash_verify_known_md5() after flashing to verify the uncompressed
  *        content.
  *
  * @note  @p cfg->encrypt needs the stub; the security checks are the same as for
  *        esp_loader_flash_start().
  *
  * @param loader[in]  Pointer to initialized loader context.
  * @param cfg[in,out] Compressed flash operation context. Caller fills offset, image_size,
  *                    compressed_size and block_size before calling. The _state sub-struct
  *                    is initialized by this function and must not be modified by the caller.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Not supported by the protocol, or encrypted write
  *       without the stub or on ESP8266
  *     - ESP_LOADER_ERROR_INVALID_PARAM Misaligned encrypted write
  *     - ESP_LOADER_ERROR_FLASH_ENCRYPTION_DISABLED Encrypted write, flash encryption not enabled
  *     - ESP_LOADER_ERROR_FLASH_ENCRYPTION_KEY Encrypted write, no usable flash encryption key
  *     - ESP_LOADER_ERROR_ENCRYPTED_DOWNLOAD_DISABLED Encrypted write disabled by eFuse
  *     - ESP_LOADER_ERROR_FLASH_AREA_PROTECTED Write touches a protected flash area
  */
esp_loader_error_t esp_loader_flash_deflate_start(esp_loader_t *loader, esp_loader_flash_deflate_cfg_t *cfg);

/**
  * @brief Writes a compressed data block to target flash memory.
  *
  * @param loader[in,out]  Pointer to initialized loader context.
  * @param cfg[in,out]     Compressed flash context initialized by esp_loader_flash_deflate_start().
  * @param payload[in]     Data buffer containing a zlib-compressed block.
  * @param size[in]        Size of payload in bytes.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  */
esp_loader_error_t esp_loader_flash_deflate_write(esp_loader_t *loader, esp_loader_flash_deflate_cfg_t *cfg, void *payload, uint32_t size);

/**
  * @brief Ends compressed flash operation.
  *
  * @param loader[in]  Pointer to initialized loader context.
  * @param cfg[in]     Compressed flash context initialized by esp_loader_flash_deflate_start().
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  */
esp_loader_error_t esp_loader_flash_deflate_finish(esp_loader_t *loader, esp_loader_flash_deflate_cfg_t *cfg);

/**
  * @brief Detects the size of the flash chip used by target
  *
  * @param loader[in]       Pointer to initialized loader context.
  * @param flash_size[out] Flash size detected in bytes
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_UNSUPPORTED_CHIP The target flash chip is not known
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Not supported by the protocol
  */
esp_loader_error_t esp_loader_flash_detect_size(esp_loader_t *loader, uint32_t *flash_size);

/**
  * @brief Reads from the target flash.
  *
  * @param loader[in]  Pointer to initialized loader context.
  * @param buf[out] Buffer to read into
  * @param address[in] Flash address to read from.
  * @param length[in] Read length in bytes.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Not supported by the protocol
  */
esp_loader_error_t esp_loader_flash_read(esp_loader_t *loader, uint8_t *buf, uint32_t address, uint32_t length);

/**
  * @brief Erase the whole flash chip
  *
  * @note  Refused with a protected flash area (see esp_loader_flash_erase_region()).
  *
  * @param loader[in] Pointer to initialized loader context.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  *     - ESP_LOADER_ERROR_FLASH_AREA_PROTECTED The flash holds a protected area
  */
esp_loader_error_t esp_loader_flash_erase(esp_loader_t *loader);

/**
  * @brief Erase a region of the flash
  *
  * @note  Refused when touching 0x0-0x2000 with a Key Manager flash key, or 0x0-0x8000 on
  *        ESP32 with Secure Boot V1.
  *
  * @param loader[in]  Pointer to initialized loader context.
  * @param offset[in]  The offset of the region to erase (must be 4096 byte aligned)
  * @param size[in]    The size of the region to erase (must be 4096 byte aligned)
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  *     - ESP_LOADER_ERROR_FLASH_AREA_PROTECTED Region touches a protected flash area
  */
esp_loader_error_t esp_loader_flash_erase_region(esp_loader_t *loader, uint32_t offset, uint32_t size);

/**
  * @brief Get the target's security state
  *
  * The flash write and erase functions check against the same value. Unlike
  * esp_loader_get_security_info(), it is the same on every chip, including ESP32.
  *
  * @note  Read from the target on the first call after connect, esp_loader_reset_target()
  *        or esp_loader_efuse_commit(), and kept in the loader after that.
  *
  * @param loader[in] Pointer to initialized loader context.
  * @param state[out] The target's security state.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Not supported by the protocol
  */
esp_loader_error_t esp_loader_get_security_state(esp_loader_t *loader,
        esp_loader_security_state_t *state);

/**
  * @brief Get the security info of the target chip
  *
  * @param loader[in]        Pointer to initialized loader context.
  * @param security_info[out] The security info structure
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Not supported by the protocol
  */
esp_loader_error_t esp_loader_get_security_info(esp_loader_t *loader,
        esp_loader_target_security_info_t *security_info);

/**
  * @brief Get the silicon revision of the target chip
  *
  * The revision is encoded as major * 100 + minor (v3.0 -> 300), matching ESP-IDF's
  * esp_chip_info_t.revision and the revision argument of
  * esp_loader_efuse_get_field_info(). The value is read from the chip on every call.
  *
  * @param loader[in]     Pointer to initialized loader context.
  * @param revision[out]  The chip revision.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_PARAM Invalid argument
  *     - ESP_LOADER_ERROR_UNSUPPORTED_CHIP The target has no chip revision (ESP8266)
  */
esp_loader_error_t esp_loader_get_chip_revision(esp_loader_t *loader, uint16_t *revision);

/**
  * @brief Initiates RAM load operation.
  *
  * @param loader[in]  Pointer to initialized loader context.
  * @param cfg[in,out] RAM load context. Caller fills offset, size and block_size before
  *                    calling. The _state sub-struct is initialized by this function and
  *                    must not be modified by the caller.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  */
esp_loader_error_t esp_loader_mem_start(esp_loader_t *loader, esp_loader_mem_cfg_t *cfg);

/**
  * @brief Writes supplied data to target's RAM.
  *
  * @param loader[in,out]  Pointer to initialized loader context.
  * @param cfg[in,out]     RAM load context initialized by esp_loader_mem_start().
  * @param payload[in]     Data to be loaded into target's memory.
  * @param size[in]        Size of data in bytes.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  */
esp_loader_error_t esp_loader_mem_write(esp_loader_t *loader, esp_loader_mem_cfg_t *cfg, const void *payload, uint32_t size);

/**
  * @brief Finishes RAM load operation and transfers control to the loaded program.
  *
  * @param loader[in]       Pointer to initialized loader context.
  * @param cfg[in]          RAM load context initialized by esp_loader_mem_start().
  * @param entrypoint[in]   Entry point address of the loaded program.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  */
esp_loader_error_t esp_loader_mem_finish(esp_loader_t *loader, esp_loader_mem_cfg_t *cfg, uint32_t entrypoint);

/**
  * @brief Reads the MAC address of the connected chip.
  *
  * @param loader[in] Pointer to initialized loader context.
  * @param mac[out] 6 byte MAC address of the chip
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  */
esp_loader_error_t esp_loader_read_mac(esp_loader_t *loader, uint8_t *mac);

/**
  * @brief Writes register.
  *
  * @param loader[in]       Pointer to initialized loader context.
  * @param address[in]      Address of register.
  * @param reg_value[in]    New register value.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  */
esp_loader_error_t esp_loader_write_register(esp_loader_t *loader, uint32_t address, uint32_t reg_value);

/**
  * @brief Reads register.
  *
  * @param loader[in]       Pointer to initialized loader context.
  * @param address[in]      Address of register.
  * @param reg_value[out]   Register value.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  */
esp_loader_error_t esp_loader_read_register(esp_loader_t *loader, uint32_t address, uint32_t *reg_value);

/**
  * @brief Change host and target transmission rate.
  *
  * Sends a change-baud command to the ROM bootloader or flasher stub, then updates
  * the host port via @c change_transmission_rate. Works after
  * @c esp_loader_connect() or either flasher-stub connection function.
  *
  * @note  Only supported on the serial (SLIP) interface. Not supported on ESP8266 or SDIO.
  *
  * @param loader[in]              Pointer to initialized loader context.
  * @param transmission_rate[in]   New baud rate to set.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Not supported by the protocol
  */
esp_loader_error_t esp_loader_change_transmission_rate(esp_loader_t *loader, uint32_t transmission_rate);

/**
  * @brief Verify target's flash integrity by checking with a known MD5 checksum
  * for a specified offset and length.
  *
  * @param loader[in] Pointer to initialized loader context.
  *
  * @return
  *     - ESP_LOADER_SUCCESS Success
  *     - ESP_LOADER_ERROR_INVALID_MD5 MD5 does not match
  *     - ESP_LOADER_ERROR_TIMEOUT Timeout
  *     - ESP_LOADER_ERROR_INVALID_RESPONSE Internal error
  *     - ESP_LOADER_ERROR_UNSUPPORTED_FUNC Unsupported on the target
  *     - ESP_LOADER_ERROR_IMAGE_SIZE Flash region specified is beyond the flash end
  */
esp_loader_error_t esp_loader_flash_verify_known_md5(esp_loader_t *loader,
        uint32_t address,
        uint32_t size,
        const uint8_t *expected_md5);

/**
  * @brief Toggles reset pin.
  *
  * @param loader[in] Pointer to initialized loader context.
  */
void esp_loader_reset_target(esp_loader_t *loader);

#ifdef __cplusplus
}
#endif
