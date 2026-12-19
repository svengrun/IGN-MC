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
constexpr int SD_SCK = 36, SD_MISO = 35, SD_MOSI = 37;   // CoreS3
#else
constexpr int SD_SCK = 18, SD_MISO = 38, SD_MOSI = 23;   // Core2
#endif
constexpr uint32_t SD_MHZ = 20;

SdFs   sd;
FsFile logFile;
FsFile readFile;
FsFile dlFile;   // web log download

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
  // An open log file or web download keeps the card as it is (a remount would end them).
  if (logFile.isOpen() || dlFile.isOpen()) return _mounted;
  startSpi();
  readFile.close();
  dlFile.close();
  endCard();
  _mounted = cardAnswers(_cs) && sd.begin(SdSpiConfig(_cs, SHARED_SPI, SD_SCK_MHZ(SD_MHZ), &SPI));
  return _mounted;
}

void SdStorage::lost() {
  logFile.close();
  readFile.close();
  dlFile.close();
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
  // Every entry is looked at; the list keeps the max highest names, sorted descending
  // (insertion into a sorted list: once full, a name lower than the last one is skipped).
  int n = 0;
  if (max <= 0) { root.close(); return 0; }
  while (f.openNext(&root, O_RDONLY)) {
    char name[NAME_LEN];
    if (!f.isDir() && f.getName(name, sizeof(name)) && name[0] != '.' && endsWith(name, ext) &&
        (n < max || strcasecmp(name, names[n - 1]) > 0)) {
      int j = n < max ? n++ : max - 1;   // full: the lowest (last) one goes
      for (; j > 0 && strcasecmp(names[j - 1], name) < 0; j--) memcpy(names[j], names[j - 1], NAME_LEN);
      strncpy(names[j], name, NAME_LEN - 1);
      names[j][NAME_LEN - 1] = 0;
    }
    f.close();
  }
  root.close();
  return n;
}

bool SdStorage::openLog(char* nameOut, size_t len) {
  if (logFile.isOpen()) return true;
  _full = false;
  if (!_mounted && !mount()) return false;
  // Next number after the highest LOGnnnn.TXT on the card.
  int highest = 0;
  FsFile root, f;
  if (!root.open("/")) { lost(); return false; }
  while (f.openNext(&root, O_RDONLY)) {
    char name[NAME_LEN];
    if (f.getName(name, sizeof(name)) && isLogName(name)) {   // LOGnnnn.TXT, four digits
      const int num = atoi(name + 3);
      if (num > highest) highest = num;
    }
    f.close();
  }
  root.close();
  if (highest >= 9999) return false;
  snprintf(nameOut, len, "LOG%04d.TXT", highest + 1);
  if (!logFile.open(nameOut, O_WRONLY | O_CREAT | O_EXCL)) {   // card full or write-protected: still there
    _full = !sd.card()->errorCode();
    return false;
  }
  return true;
}

bool SdStorage::logOpen() const { return logFile.isOpen(); }

bool SdStorage::appendLog(const uint8_t* data, size_t len) {
  if (!logFile.isOpen()) return false;
  if (logFile.write(data, len) != len) {
    _full = !sd.card()->errorCode();   // SdFat found no free cluster, the card itself answered
    lost();
    return false;
  }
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

bool SdStorage::isLogName(const char* name) {
  if (strlen(name) != 11 || strncasecmp(name, "LOG", 3) != 0 || strcasecmp(name + 7, ".TXT") != 0) return false;
  for (int i = 3; i < 7; i++) if (name[i] < '0' || name[i] > '9') return false;
  return true;
}

namespace {
// Seconds in the last line's time stamp: lines start "XX: 123.456 " (SerialLogger).
float lastStamp(FsFile& f) {
  constexpr int TAIL = 400;   // longer than any line (content splits at 120 chars)
  char buf[TAIL + 1];
  const uint32_t size = (uint32_t)f.fileSize();
  const uint32_t from = size > TAIL ? size - TAIL : 0;
  if (!f.seekSet(from)) return -1;
  const int n = f.read(buf, size - from);
  if (n <= 0) return -1;
  buf[n] = 0;
  for (int i = n - 1; i >= 0; i--) {   // line starts, last first
    if (i > 0 && buf[i - 1] != '\n') continue;
    const char* l = buf + i;
    if (l[0] >= 'A' && l[0] <= 'Z' && l[1] >= 'A' && l[1] <= 'Z' && l[2] == ':' && l[3] == ' ') {
      char* end;
      const float s = strtof(l + 4, &end);
      if (end != l + 4) return s;
    }
  }
  return -1;
}

constexpr int STAMP_CACHE = SdStorage::LOG_LIST_MAX;   // a whole list stays cached
SdStorage::LogInfo stampCache[STAMP_CACHE];
int stampNext = 0;

int stampOf(const char* name) {   // its place in the cache, -1 = not there
  for (int c = 0; c < STAMP_CACHE; c++)
    if (strcasecmp(stampCache[c].name, name) == 0) return c;
  return -1;
}
}  // namespace

int SdStorage::listLogs(LogInfo* out, int max) {
  if (!_mounted) return 0;
  if (max > LOG_LIST_MAX) max = LOG_LIST_MAX;   // more would miss the stamp cache every time
  FsFile root, f;
  if (!root.open("/")) { lost(); return 0; }
  int n = 0;
  while (f.openNext(&root, O_RDONLY)) {
    char name[NAME_LEN];
    if (!f.isDir() && f.getName(name, sizeof(name)) && isLogName(name)) {
      // Keep the newest max: replace the lowest number once full.
      int slot = n < max ? n++ : -1;
      if (slot < 0) {
        int low = 0;
        for (int i = 1; i < max; i++) if (strcasecmp(out[i].name, out[low].name) < 0) low = i;
        if (strcasecmp(name, out[low].name) > 0) slot = low;
      }
      if (slot >= 0) {
        LogInfo& e = out[slot];
        strncpy(e.name, name, sizeof(e.name) - 1);
        e.name[sizeof(e.name) - 1] = 0;
        e.size = (uint32_t)f.fileSize();
        e.seconds = STAMP_UNREAD;
        e.index = f.dirIndex();
      }
    }
    f.close();
  }
  root.close();
  for (int i = 1; i < n; i++)   // newest first
    for (int j = i; j > 0 && strcasecmp(out[j - 1].name, out[j].name) < 0; j--) {
      LogInfo t = out[j]; out[j] = out[j - 1]; out[j - 1] = t;
    }
  for (int i = 0; i < n; i++) {
    // The open log has a new size every time: its last known stamp will do until it's read
    // again. A smaller file is another one (other card).
    const int c = stampOf(out[i].name);
    if (c >= 0 && stampCache[c].size <= out[i].size) out[i].seconds = stampCache[c].seconds;
  }
  return n;
}

bool SdStorage::readStamp(LogInfo& e) {
  const int c = stampOf(e.name);
  if (c >= 0 && stampCache[c].size == e.size) { e.seconds = stampCache[c].seconds; return false; }
  if (!_mounted) return false;
  FsFile root, f;
  char name[NAME_LEN];
  // By its place in the directory; by name if that holds another file by now.
  bool ok = root.open("/") && f.open(&root, e.index, O_RDONLY) && f.getName(name, sizeof(name)) && strcasecmp(name, e.name) == 0;
  if (!ok) { f.close(); ok = f.open(e.name, O_RDONLY); }
  if (!ok && !checkPresent()) return true;   // card pulled: nothing to remember
  e.seconds = ok ? lastStamp(f) : -1;
  f.close();
  root.close();
  if (c >= 0) stampCache[c] = e;   // updated in place, so it never pushes others out
  else { stampCache[stampNext] = e; stampNext = (stampNext + 1) % STAMP_CACHE; }
  return true;
}

bool SdStorage::openDownload(const char* name, uint32_t* size) {
  if (!_mounted || !isLogName(name)) return false;
  dlFile.close();
  if (!dlFile.open(name, O_RDONLY)) return false;
  *size = (uint32_t)dlFile.fileSize();
  return true;
}

int SdStorage::readDownload(uint8_t* buf, size_t len) { return dlFile.isOpen() ? dlFile.read(buf, len) : -1; }

void SdStorage::closeDownload() { dlFile.close(); }
