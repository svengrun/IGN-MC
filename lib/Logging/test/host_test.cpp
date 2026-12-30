// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later
// The SD log through card errors: the real SerialLogger on a simulated card slot.
#include <string>
#include "SerialLogger.h"
#define CHECK(x) do { if (!(x)) { printf("line %d: %s (at %u ms)\n", __LINE__, #x, (unsigned)simMs); exit(1); } } while (0)

uint32_t simMs = 0;
namespace {
int slot = 1;            // card in the slot, 0 = none
bool bad = false;        // in, but not ready
bool full = false;       // nothing but a line end fits
bool isOpen = false;
int logCard = 0, files = 0, tries = 0;
std::string data;        // what reached the card
}  // namespace

bool SdStorage::mount() { return _mounted = slot != 0 && !bad; }
void SdStorage::lost() { isOpen = false; _mounted = false; }
bool SdStorage::checkPresent() {
  if (_mounted && !slot) { lost(); return false; }
  return slot != 0;
}
bool SdStorage::openLog(char* n, size_t l) {
  tries++;
  _full = false;
  if (!_mounted && !mount()) return false;
  snprintf(n, l, "LOG%04d.TXT", ++files);
  logCard = slot;
  return isOpen = true;
}
bool SdStorage::logOpen() const { return isOpen; }
bool SdStorage::appendLog(const uint8_t* p, size_t n) {
  if (!isOpen) return false;
  if (!slot || slot != logCard || (::full && n > 2)) { _full = slot && slot == logCard; lost(); return false; }
  data.append((const char*)p, n);
  return true;
}
bool SdStorage::syncLog() { return isOpen; }

int main() {
  SdStorage sd(4);
  Print usb;
  Rs232Port a, b;
  SerialLogger* log = nullptr;
  auto run = [&](uint32_t ms) {
    for (const uint32_t end = simMs + ms; simMs < end; simMs += 10) {
      if (simMs % 1000 == 0) log->record("TD", "x");
      log->update();
    }
  };
  auto start = [&] {
    slot = 1; full = false; isOpen = false; files = tries = 0; data.clear();
    sd.mount();
    delete log;
    log = new SerialLogger(sd, usb);
    log->begin(a, b);
    run(5000);
    CHECK(isOpen && files == 1);
  };

  start();                                  // pulled and put back: a new file, nothing lost but the gap
  slot = 0;
  run(25000);
  CHECK(log->sdState() == SerialLogger::SdState::NoCard);
  slot = 1;
  run(11000);
  CHECK(isOpen && files == 2 && data.find("SD log interrupted") != std::string::npos);
  CHECK(!strcmp(log->fileName(), "LOG0002.TXT"));

  start();                                  // out for longer than the tries: back with the Setup page
  slot = 0;
  run(120000);
  CHECK(tries == 1 + 5);
  slot = 1;
  run(60000);
  CHECK(!isOpen && tries == 1 + 5);
  log->retrySd();
  CHECK(isOpen && files == 2);

  start();                                  // pulled with the Setup page open (it looks first), back later
  slot = 0;
  CHECK(!sd.checkPresent());
  log->retrySd();
  run(15000);
  slot = 2;                                 // another card
  run(11000);
  CHECK(isOpen && files == 2 && data.find("SD log interrupted") != std::string::npos);

  start();                                  // full card: quiet at once; one try per Setup visit
  full = true;
  run(1200000);
  CHECK(tries == 1 && !isOpen);
  CHECK(log->sdState() == SerialLogger::SdState::Error);
  log->retrySd();
  run(1200000);
  CHECK(tries == 1 + 1 && !isOpen);
  // Not ready at the start: tried again, and the lines since power-on are in the file
  auto cold = [&] {
    slot = 1; full = isOpen = false; bad = true; files = tries = 0; data.clear();
    sd.mount();
    delete log;
    log = new SerialLogger(sd, usb);
    log->begin(a, b);
    log->record("FW", "first line");
    CHECK(tries == 1 && log->sdState() == SerialLogger::SdState::Error);
  };
  cold();
  run(1000);
  bad = false;
  run(12000);
  CHECK(isOpen && files == 1 && data.find("first line") != std::string::npos);
  CHECK(data.find("interrupted") == std::string::npos);
  slot = 0;                                 // later errors have all their tries
  tries = 0;
  run(120000);
  CHECK(tries == 5);
  cold();                                   // never ready: a few tries only, then the Setup page
  run(1200000);
  CHECK(tries == 1 + 3 && !isOpen);
  bad = false;
  log->retrySd();
  run(2000);
  CHECK(isOpen && data.find("first line") != std::string::npos);
  printf("SerialLogger: all tests passed\n");
}
