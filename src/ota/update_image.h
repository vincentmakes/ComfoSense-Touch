#pragma once

/*
 * Is this the start of an application image (a firmware update file)?
 *
 * The update page (/update, ota.cpp) checks the first bytes of an upload
 * with it before anything is written. A release also has a factory image
 * (bootloader, partition table, ..., application): it starts with 0xE9 too,
 * but with the bootloader's header. Written into the OTA slot, the
 * bootloader would refuse that slot and the old firmware would run again,
 * with nothing telling the user why.
 *
 * scripts/release/make_factory.py checks the release's application with the
 * same rule (check_before()), so a release never has an update file that
 * this page refuses. Change both together.
 *
 * Header only, no Arduino include (host test: test/host/update_image_test.cpp).
 */

#include <stddef.h>
#include <stdint.h>

namespace comfoair {

// First byte of every ESP image: ESP_IMAGE_HEADER_MAGIC
// (ESP-IDF bootloader_support/include/esp_app_format.h).
static const uint8_t UPDATE_IMAGE_MAGIC = 0xE9;

// Chip id: esp_image_header_t.chip_id, 2 bytes little-endian at offset 12
// (24-byte header, esp_app_format.h). ESP_CHIP_ID_ESP32S3 = 0x0009.
static const size_t UPDATE_IMAGE_CHIP_ID_OFFSET = 12;
static const uint16_t UPDATE_IMAGE_CHIP_ID_ESP32S3 = 0x0009;

// The application description esp_app_desc_t comes right after the image
// header (24 bytes) and the header of the first segment (8 bytes). ESP-IDF
// reads it from there: esp_ota_get_partition_description() (esp_ota_ops.c)
// and bootloader_common_get_partition_description()
// (bootloader_common_loader.c), offset
// sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t).
// Its first word is ESP_APP_DESC_MAGIC_WORD 0xABCD5432 (esp_app_format.h),
// stored little-endian: bytes 32 54 CD AB.
static const size_t UPDATE_IMAGE_APP_DESC_OFFSET = 24 + 8;
static const uint32_t UPDATE_IMAGE_APP_DESC_MAGIC = 0xABCD5432;

// Bytes needed to decide
static const size_t UPDATE_IMAGE_CHECK_LEN = UPDATE_IMAGE_APP_DESC_OFFSET + 4;

// True only for the start of an ESP32-S3 application image: first byte
// 0xE9, chip id 9, the application description's magic at offset 32.
inline bool updateImageIsApp(const uint8_t* data, size_t len) {
  if (data == nullptr || len < UPDATE_IMAGE_CHECK_LEN) return false;
  if (data[0] != UPDATE_IMAGE_MAGIC) return false;
  uint16_t chip = (uint16_t)(data[UPDATE_IMAGE_CHIP_ID_OFFSET] |
                             (data[UPDATE_IMAGE_CHIP_ID_OFFSET + 1] << 8));
  if (chip != UPDATE_IMAGE_CHIP_ID_ESP32S3) return false;
  const uint8_t* m = data + UPDATE_IMAGE_APP_DESC_OFFSET;
  uint32_t magic = (uint32_t)m[0] | ((uint32_t)m[1] << 8) |
                   ((uint32_t)m[2] << 16) | ((uint32_t)m[3] << 24);
  return magic == UPDATE_IMAGE_APP_DESC_MAGIC;
}

}  // namespace comfoair
