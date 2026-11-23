// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SdStorage.h"
#include <Arduino.h>
#include <SPI.h>
#include <SdFat.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace {
// SD slot, SPI shared with the display. Explicit pins: on the Core2, SPI.begin()
// without them would take the VSPI default MISO G19, the right RS-232 RX on the
// adapter PCBA.
#if defined(CONFIG_IDF_TARGET_ESP32S3)
constexpr int SD_SCK = 36, SD_MISO = 35, SD_MOSI = 37;   // CoreS3 / CoreS3 SE
#else
constexpr int SD_SCK = 18, SD_MISO = 38, SD_MOSI = 23;   // Core2
#endif
constexpr uint32_t SD_MHZ = 20;

SdFs   sd;
FsFile logFile;
FsFile readFile;

// Quick presence check before SdFat's begin(), which retries for its 2 s init
// timeout when no card is there. Sends CMD0 (go idle) at 400 kHz, a few times:
// a card answers with an R1 byte (bit 7 clear) within 8 bytes, an empty slot
// leaves MISO high (0xFF). Anything that looks like an answer counts as a card,
// so a doubtful reading falls back to the normal (slow) begin().
bool cardAnswers(int cs) {
  static constexpr uint8_t CMD0[6] = {0x40, 0, 0, 0, 0, 0x95};
  pinMode(cs, OUTPUT);
  digitalWrite(cs, HIGH);
  SPI.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));
  for (int i = 0; i < 10; i++) SPI.transfer(0xFF);   // >= 74 clocks with CS high
  bool answered = false;
  for (int attempt = 0; attempt < 5 && !answered; attempt++) {
    digitalWrite(cs, LOW);
    SPI.transfer(0xFF);
    for (uint8_t b : CMD0) SPI.transfer(b);
    for (int i = 0; i < 8 && !answered; i++)
      if (!(SPI.transfer(0xFF) & 0x80)) answered = true;
    digitalWrite(cs, HIGH);
    SPI.transfer(0xFF);
  }
  SPI.endTransaction();
  return answered;
}

bool endsWith(const char* s, const char* ext) {
  size_t n = strlen(s), e = strlen(ext);
  return n > e && strcasecmp(s + n - e, ext) == 0;
}
}  // namespace

void SdStorage::startSpi() {
  if (_spiStarted) return;
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, -1);
  _spiStarted = true;
}

// SdFat's end() calls SPI.end(), which disconnects SCK and MOSI from the pins.
// The display uses the same pins, so it would freeze until the bus is back.
void SdStorage::endCard() {
  sd.end();
  _spiStarted = false;
  startSpi();
}

bool SdStorage::checkPresent() {
  startSpi();
  if (_mounted) {
    cid_t cid;
    if (sd.card()->readCID(&cid)) return true;
    lost();
    return false;
  }
  return cardAnswers(_cs);
}

bool SdStorage::mount() {
  if (logFile.isOpen()) return _mounted;
  startSpi();
  readFile.close();
  endCard();
  _mounted = cardAnswers(_cs) && sd.begin(SdSpiConfig(_cs, SHARED_SPI, SD_SCK_MHZ(SD_MHZ), &SPI));
  return _mounted;
}

void SdStorage::lost() {
  logFile.close();
  readFile.close();
  endCard();
  _mounted = false;
}

void SdStorage::info(char* buf, size_t len) const {
  if (!_mounted) { snprintf(buf, len, "No SD card"); return; }
  const uint64_t bytes = (uint64_t)sd.card()->sectorCount() * 512;
  const uint8_t type = sd.fatType();
  const char* fs = type == FAT_TYPE_EXFAT ? "exFAT" : type == 32 ? "FAT32" : type == 16 ? "FAT16" : "FAT";
  if (bytes >= 1000000000ULL) snprintf(buf, len, "SD: %u GB %s", (unsigned)((bytes + 500000000ULL) / 1000000000ULL), fs);
  else                        snprintf(buf, len, "SD: %u MB %s", (unsigned)(bytes / 1000000ULL), fs);
}

int SdStorage::listFiles(const char* ext, Name* names, int max) {
  if (!_mounted) return 0;
  FsFile root, f;
  if (!root.open("/")) { lost(); return 0; }
  int n = 0;
  while (n < max && f.openNext(&root, O_RDONLY)) {
    char name[NAME_LEN];
    if (!f.isDir() && f.getName(name, sizeof(name)) && name[0] != '.' && endsWith(name, ext)) {
      strncpy(names[n], name, NAME_LEN - 1);
      names[n][NAME_LEN - 1] = 0;
      n++;
    }
    f.close();
  }
  root.close();
  // Insertion sort, descending (small lists).
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && strcasecmp(names[j - 1], names[j]) < 0; j--) {
      Name t;
      memcpy(t, names[j], NAME_LEN);
      memcpy(names[j], names[j - 1], NAME_LEN);
      memcpy(names[j - 1], t, NAME_LEN);
    }
  return n;
}

bool SdStorage::openLog(char* nameOut, size_t len) {
  if (logFile.isOpen()) return true;
  if (!_mounted && !mount()) return false;
  // Next number after the highest LOGnnnn.TXT on the card.
  int highest = 0;
  FsFile root, f;
  if (!root.open("/")) { lost(); return false; }
  while (f.openNext(&root, O_RDONLY)) {
    char name[NAME_LEN];
    int num;
    if (f.getName(name, sizeof(name)) && strlen(name) == 11 &&
        strncasecmp(name, "LOG", 3) == 0 && endsWith(name, ".TXT") &&
        sscanf(name + 3, "%4d", &num) == 1 && num > highest)
      highest = num;
    f.close();
  }
  root.close();
  if (highest >= 9999) return false;
  snprintf(nameOut, len, "LOG%04d.TXT", highest + 1);
  if (!logFile.open(nameOut, O_WRONLY | O_CREAT | O_EXCL)) { lost(); return false; }
  return true;
}

bool SdStorage::logOpen() const { return logFile.isOpen(); }

bool SdStorage::appendLog(const uint8_t* data, size_t len) {
  if (!logFile.isOpen()) return false;
  if (logFile.write(data, len) != len) { lost(); return false; }
  return true;
}

bool SdStorage::syncLog() {
  if (!logFile.isOpen()) return false;
  if (!logFile.sync()) { lost(); return false; }
  return true;
}

bool SdStorage::openRead(const char* name, uint32_t* size) {
  if (!_mounted) return false;
  readFile.close();
  if (!readFile.open(name, O_RDONLY)) return false;
  *size = (uint32_t)readFile.fileSize();
  return true;
}

int SdStorage::read(uint8_t* buf, size_t len) { return readFile.read(buf, len); }

void SdStorage::closeRead() { readFile.close(); }
