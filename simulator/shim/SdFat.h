// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// SdFat on a folder of the Mac (data/sd): Hw.cpp.
#include <fcntl.h>
#include <string>
#include <vector>
#include <SPI.h>
#define FAT_TYPE_EXFAT 64
#define SHARED_SPI 0
#define SD_SCK_MHZ(x) (x)
struct SdSpiConfig { SdSpiConfig(int, int, int, SPIClass*) {} };
struct cid_t {};
class FsFile {
public:
  bool open(const char* name, int flags = O_RDONLY);
  bool open(FsFile* dir, uint32_t index, int flags);
  bool openNext(FsFile* dir, int flags);
  bool close();
  bool isOpen() const { return _dir || _fd >= 0; }
  bool isDir() const { return _dir; }
  size_t getName(char* b, size_t n) const;
  uint64_t fileSize() const;
  uint32_t dirIndex() const { return _index; }
  bool seekSet(uint64_t p);
  int  read(void* b, size_t n);
  size_t write(const void* b, size_t n);
  bool sync();
private:
  bool openPath(const std::string& name, int flags);
  bool _dir = false;
  int  _fd = -1;
  uint32_t _index = 0, _next = 0;
  std::string _name;
  std::vector<std::string> _list;
};
struct SdCard { bool readCID(cid_t*); int errorCode(); uint32_t sectorCount() { return 62333952; } };
class SdFs {
public:
  bool begin(const SdSpiConfig&);
  void end() {}
  SdCard* card() { return &_card; }
  uint8_t fatType() const { return 32; }
private:
  SdCard _card;
};
