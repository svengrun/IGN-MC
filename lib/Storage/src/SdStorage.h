// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// SD card in the unit's slot (SPI: Core2 SCK G18, MISO G38, MOSI G23; CoreS3 SCK G36,
// MISO G35, MOSI G37; CS G4 on both; the bus is shared with the display). SdFat, so FAT16, FAT32 and exFAT all work
// (the Arduino SD library in this core is built without exFAT).
// Only this file's .cpp includes SdFat.h: its File type would clash with
// Arduino's fs::File elsewhere. No UI code in here.

#include <stddef.h>
#include <stdint.h>

class SdStorage {
public:
  static constexpr int NAME_LEN = 64;
  using Name = char[NAME_LEN];

  explicit SdStorage(int csPin) : _cs(csPin) {}

  // (Re)mounts the card. No card-detect pin on either board, so call it when the
  // card is needed. While the log file is open it only reports the state.
  bool mount();
  bool mounted() const { return _mounted; }
  // Cheap check, for polling: a mounted card is asked for its CID (harmless;
  // no answer = removed, then everything is closed and it reports unmounted),
  // an empty slot gets the CMD0 probe. True = a card is there. Doesn't mount.
  bool checkPresent();
  void info(char* buf, size_t len) const;   // "SD: 32 GB exFAT" / "No SD card"

  // Files in the root folder ending in ext (case-insensitive), sorted by name,
  // last first (dated names = newest first). Returns the count.
  int listFiles(const char* ext, Name* names, int max);

  // Log file: the next free LOGnnnn.TXT in the root folder.
  bool openLog(char* nameOut, size_t len);
  bool logOpen() const;
  bool appendLog(const uint8_t* data, size_t len);   // false = write error (log closed)
  bool syncLog();
  bool full() const { return _full; }   // the last openLog() / appendLog() failed without a card error: no room

  // Reading one file (firmware update).
  bool openRead(const char* name, uint32_t* size);
  int  read(uint8_t* buf, size_t len);   // < 0 = error
  void closeRead();

  // Log files for the web page: LOGnnnn.TXT in the root folder, newest (highest number)
  // first, at most max. seconds = the time stamp of the file's last line (seconds since
  // that power-on, so about how long the unit ran), -1 if none was found. listLogs() only
  // reads the directory and what is cached: STAMP_UNREAD = not read yet. readStamp()
  // reads it from the file's end, one file per call (with hundreds of logs, reading all
  // of them at once held loop() for over 8 s).
  struct LogInfo {
    char     name[13];
    uint32_t size;
    float    seconds;
    uint32_t index;     // place in the directory: opening by name searches all of it
  };
  static constexpr float STAMP_UNREAD = -2;
  static constexpr int LOG_LIST_MAX = 200;   // listLogs() returns at most this many (all cached)
  int listLogs(LogInfo* out, int max);
  bool readStamp(LogInfo& e);   // false = was cached already, the card wasn't read
  static bool isLogName(const char* name);   // LOGnnnn.TXT (any case), nothing else

  // A second reader for web downloads, so it never disturbs the firmware reader above.
  bool openDownload(const char* name, uint32_t* size);
  int  readDownload(uint8_t* buf, size_t len);   // < 0 = error
  void closeDownload();

private:
  void lost();   // card error: close everything, unmounted
  void startSpi();
  void endCard();   // sd.end(), then the SPI bus back on for the display

  int  _cs;
  bool _mounted = false;
  bool _full = false;
  bool _spiStarted = false;
};
