// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// Host test for FwImage (no Arduino needed):
//   c++ -std=c++17 -Ilib/Storage/src lib/Storage/test/host_test.cpp lib/Storage/src/FwImage.cpp -o /tmp/fwimage_test && /tmp/fwimage_test
#include "FwImage.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

// Feeds s in chunks of `chunk` bytes, returns the version found ("" if none).
static std::string scan(const std::string& s, size_t chunk) {
  FwImage f;
  f.reset();
  for (size_t i = 0; i < s.size(); i += chunk)
    f.feed((const uint8_t*)s.data() + i, std::min(chunk, s.size() - i));
  return f.version();
}

static void expect(const std::string& s, const char* want) {
  for (size_t chunk : {1, 2, 3, 7, 16, 4096}) {
    const std::string got = scan(s, chunk);
    if (got != want) {
      std::printf("FAIL chunk %zu: want '%s' got '%s'\n", chunk, want, got.c_str());
      assert(false);
    }
  }
}

int main() {
  std::string bin(5000, '\xFF');
  bin[0] = (char)0xE9;

  // Plain tag in the middle of binary data
  std::string a = bin + "IGN-MC-FW-VERSION:2026-11-20-1450" + std::string(1, '\0') + bin;
  expect(a, "2026-11-20-1450");

  // Old name
  expect(bin + "EMAG-FW-VERSION:2026-11-10-1146" + bin, "2026-11-10-1146");

  // No tag
  expect(bin + bin, "");
  expect("", "");

  // Prefix without a valid version (e.g. the scanner's own copy), then the real one
  expect(bin + "IGN-MC-FW-VERSION:" + std::string(1, '\0') + "xx" + bin +
             "IGN-MC-FW-VERSION:2026-01-02-0304" + bin,
         "2026-01-02-0304");

  // A real tag starting inside the 15 characters after a bogus prefix
  expect("IGN-MC-FW-VERSION:IGN-MC-FW-VERSION:2026-01-02-0304", "2026-01-02-0304");

  // Bad versions
  expect("IGN-MC-FW-VERSION:2026-11-20-14x0", "");
  expect("IGN-MC-FW-VERSION:2026/11/20-1450", "");
  expect("IGN-MC-FW-VERSION:2026-11-20", "");

  // Partial prefix match followed by the real one ("...VERSI" + restart)
  expect("IGN-MC-FW-VERSIIGN-MC-FW-VERSION:2026-12-31-2359", "2026-12-31-2359");

  // First tag wins
  expect("IGN-MC-FW-VERSION:2026-01-01-0000 IGN-MC-FW-VERSION:2027-01-01-0000", "2026-01-01-0000");

  // compare / validVersion
  assert(FwImage::compare("2026-11-18-1953", "2026-11-20-1450") < 0);
  assert(FwImage::compare("2026-11-20-1450", "2026-11-20-1450") == 0);
  assert(FwImage::compare("2027-01-01-0000", "2026-12-31-2359") > 0);
  assert(FwImage::validVersion("2026-11-20-1450"));
  assert(!FwImage::validVersion("2026-11-20-145"));
  assert(!FwImage::validVersion("2026-11-20-14500"));

  // chipId / chipName: header bytes 12..13
  uint8_t head[24] = {0xE9};
  assert(FwImage::chipId(head, sizeof(head)) == 0);
  head[12] = 9;
  assert(FwImage::chipId(head, sizeof(head)) == 9);
  assert(FwImage::chipId(head, 15) == -1);
  head[0] = 0x00;
  assert(FwImage::chipId(head, sizeof(head)) == -1);
  assert(std::strcmp(FwImage::chipName(0), "ESP32") == 0);
  assert(std::strcmp(FwImage::chipName(9), "ESP32-S3") == 0);
  assert(std::strcmp(FwImage::chipName(5), "chip 5") == 0);

  std::printf("FwImage host test: all passed\n");
  return 0;
}
