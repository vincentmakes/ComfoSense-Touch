// Host-side test for the update page's file check (application image or not).
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/update_image_test test/host/update_image_test.cpp && /tmp/update_image_test

#include <cstdio>
#include <cstring>
#include "../../src/ota/update_image.h"

using namespace comfoair;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

// First 40 bytes of a real application image (comfosense-touch-2.0.0-update.bin
// of this project's build): 24-byte image header, 8-byte header of the first
// segment (DROM), start of esp_app_desc_t
static const uint8_t APP_HEAD[40] = {
  0xE9, 0x05, 0x02, 0x4F, 0xF4, 0x75, 0x37, 0x40,   // magic, segments, dio, 16MB/80m, entry
  0xEE, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00,   // wp pin, drive, chip id 9, rev
  0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x01,   // revs, reserved, hash appended
  0x20, 0x00, 0x0E, 0x3C, 0x0C, 0xFE, 0x1A, 0x00,   // segment: load address, length
  0x32, 0x54, 0xCD, 0xAB, 0x00, 0x00, 0x00, 0x00,   // esp_app_desc_t: magic, secure version
};

// First 40 bytes of the factory image of the same build: the bootloader's header
static const uint8_t FACTORY_HEAD[40] = {
  0xE9, 0x03, 0x02, 0x4F, 0xD0, 0x98, 0x3C, 0x40,
  0xEE, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00,
  0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x01,
  0x08, 0x38, 0xCE, 0x3F, 0xBC, 0x04, 0x00, 0x00,
  0xFF, 0xFF, 0xFF, 0xFF, 0x1B, 0x00, 0x00, 0x00,
};

static void appHeader(uint8_t* b, size_t len) {
  memset(b, 0, len);
  memcpy(b, APP_HEAD, len < sizeof(APP_HEAD) ? len : sizeof(APP_HEAD));
}

int main() {
  uint8_t b[64];

  TEST("application header: accepted");
  {
    appHeader(b, sizeof(b));
    CHECK(updateImageIsApp(b, sizeof(b)));
    CHECK(updateImageIsApp(b, 36));   // exactly the bytes needed
  }

  TEST("bootloader header (start of a factory image): refused");
  {
    CHECK(!updateImageIsApp(FACTORY_HEAD, sizeof(FACTORY_HEAD)));
    appHeader(b, sizeof(b));
    b[32] = 0xFF; b[33] = 0xFF; b[34] = 0xFF; b[35] = 0xFF;
    CHECK(!updateImageIsApp(b, sizeof(b)));
  }

  TEST("wrong first byte: refused");
  {
    appHeader(b, sizeof(b));
    b[0] = 0xE8;
    CHECK(!updateImageIsApp(b, sizeof(b)));
    b[0] = 0x00;
    CHECK(!updateImageIsApp(b, sizeof(b)));
    b[0] = 0xFF;
    CHECK(!updateImageIsApp(b, sizeof(b)));
  }

  TEST("wrong chip id: refused");
  {
    appHeader(b, sizeof(b));
    b[12] = 0x00;                       // ESP32
    CHECK(!updateImageIsApp(b, sizeof(b)));
    b[12] = 0x05;                       // ESP32-C3
    CHECK(!updateImageIsApp(b, sizeof(b)));
    b[12] = 0x02;                       // ESP32-S2
    CHECK(!updateImageIsApp(b, sizeof(b)));
    b[12] = 0x09; b[13] = 0x01;         // 0x0109: high byte counts too
    CHECK(!updateImageIsApp(b, sizeof(b)));
    b[12] = 0x00; b[13] = 0x09;         // 0x0900: byte order counts
    CHECK(!updateImageIsApp(b, sizeof(b)));
  }

  TEST("too short: refused");
  {
    appHeader(b, sizeof(b));
    CHECK(!updateImageIsApp(b, 35));
    CHECK(!updateImageIsApp(b, 1));
    CHECK(!updateImageIsApp(b, 0));
    CHECK(!updateImageIsApp(nullptr, 0));
    CHECK(!updateImageIsApp(nullptr, 64));
  }

  TEST("magic off by one bit or byte in each position: refused");
  {
    for (int pos = 32; pos < 36; pos++) {
      appHeader(b, sizeof(b));
      b[pos] ^= 0x01;
      CHECK(!updateImageIsApp(b, sizeof(b)));
      appHeader(b, sizeof(b));
      b[pos] = (uint8_t)(b[pos] + 1);
      CHECK(!updateImageIsApp(b, sizeof(b)));
    }
    // Magic in big-endian order (AB CD 54 32): refused
    appHeader(b, sizeof(b));
    b[32] = 0xAB; b[33] = 0xCD; b[34] = 0x54; b[35] = 0x32;
    CHECK(!updateImageIsApp(b, sizeof(b)));
    // Magic one byte too late (at 33): refused
    appHeader(b, sizeof(b));
    b[32] = 0x00; b[33] = 0x32; b[34] = 0x54; b[35] = 0xCD; b[36] = 0xAB;
    CHECK(!updateImageIsApp(b, sizeof(b)));
  }

  TEST("bytes after 36 do not matter");
  {
    appHeader(b, sizeof(b));
    memset(b + 36, 0xFF, sizeof(b) - 36);
    CHECK(updateImageIsApp(b, sizeof(b)));
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
