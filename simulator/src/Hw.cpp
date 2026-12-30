// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// The unit's hardware: pins, ADC, NVS, SD card, flash slots, power chip, light sensor,
// accelerometer, display and touch.
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#include <map>
#include <ESPmDNS.h>
#include <M5Unified.h>
#include <Preferences.h>
#include <SdFat.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include "LightGain.h"
#include "Net.h"
#include "Sim.h"
#include "World.h"

SimM5 M5;
HardwareSerial Serial(0), Serial1(1), Serial2(2);
EspClass ESP;
SPIClass SPI;
UpdateClass Update;
WiFiClass WiFi;
MDNSClass MDNS;

// --- Time ------------------------------------------------------------------
uint32_t millis() { return (uint32_t)(uint64_t)(Sim::upSeconds() * 1e3); }
uint32_t micros() { return (uint32_t)(uint64_t)(Sim::upSeconds() * 1e6); }
int64_t  esp_timer_get_time() { return (int64_t)(Sim::upSeconds() * 1e6); }
void delayMicroseconds(uint32_t us) { Sim::netSleep(us * 1e-6); }
void yield() { Sim::tick(); }
void delay(uint32_t ms) {
  const double end = Sim::upSeconds() + ms / 1000.0;
  do {
    Sim::tick();
    const double left = end - Sim::upSeconds();
    if (left > 0) Sim::netSleep(min(left, 0.001));
  } while (Sim::upSeconds() < end);
}
void EspClass::restart() { Sim::relaunch("--restart"); }
esp_reset_reason_t esp_reset_reason() { return Sim::restarted ? ESP_RST_SW : ESP_RST_POWERON; }

// --- Pins (main.cpp's PIN CONFIG) ------------------------------------------
namespace {
constexpr int TX_EN = 5, BUS = 10, STATUS = 9, DIMMER = 8;
constexpr double DIV = 7.4875, OFF_A = 0.513, OFF_B = 0.667;    // BusVoltage.cpp
int statusMode = INPUT;
}  // namespace

void pinMode(int pin, int mode) { if (pin == STATUS) statusMode = mode; }
int digitalRead(int pin) {
  if (pin != STATUS || world.s.revB) return LOW;     // rev B: 4.7k to ground
  return statusMode == INPUT_PULLUP ? HIGH : LOW;
}
void digitalWrite(int pin, int v) {
  if (pin == TX_EN) world.txEnabled = v;
  if (pin == STATUS) world.statusOut = v;
}
uint32_t analogReadMilliVolts(int pin) {
  double v = 0;
  if (pin == BUS) v = (world.busNow() - (world.s.revB ? OFF_B : OFF_A)) / DIV;
  if (pin == DIMMER) v = world.s.dimmer * 15 / 115;
  return v > 0 ? (uint32_t)lround(v * 1000) : 0;
}

int HardwareSerial::available() { return _n ? (int)world.rx[_n - 1].size() : (int)world.usbIn.size(); }
int HardwareSerial::read() {
  if (!available()) return -1;
  uint8_t c;
  if (_n) { c = world.rx[_n - 1].front(); world.rx[_n - 1].pop_front(); }
  else    { c = (uint8_t)world.usbIn[0]; world.usbIn.erase(0, 1); }
  return c;
}
size_t HardwareSerial::write(const uint8_t* d, size_t n) {
  if (_n) { world.fromUnit(_n - 1, d, n); return n; }
  world.usbOut.append((const char*)d, n);
  if (world.usbOut.size() > 400000) world.usbOut.erase(0, 200000);
  return n;
}

// --- NVS -------------------------------------------------------------------
namespace {
std::map<std::string, std::string>& nvs() {
  static std::map<std::string, std::string> m;
  static bool loaded = false;
  if (!loaded) {
    loaded = true;
    if (FILE* f = fopen((Sim::boardDir + "/nvs.bin").c_str(), "rb")) {
      uint32_t n[2];
      while (fread(n, sizeof(n), 1, f) == 1 && n[0] < 100 && n[1] < 100000) {
        std::string k(n[0], 0), v(n[1], 0);
        if (fread(&k[0], 1, n[0], f) != n[0] || fread(&v[0], 1, n[1], f) != n[1]) break;
        m[k] = v;
      }
      fclose(f);
    } else {
      m["wifi/mode"] = std::string(1, 1);     // a new simulated unit has its Wi-Fi on (AP): the web page works at once
    }
  }
  return m;
}
void saveNvs() {
  const std::string to = Sim::boardDir + "/nvs.bin", tmp = to + ".tmp";
  FILE* f = fopen(tmp.c_str(), "wb");
  if (!f) return;
  for (auto& e : nvs()) {
    const uint32_t n[2] = {(uint32_t)e.first.size(), (uint32_t)e.second.size()};
    fwrite(n, sizeof(n), 1, f);
    fwrite(e.first.data(), 1, n[0], f);
    fwrite(e.second.data(), 1, n[1], f);
  }
  if (fclose(f) == 0) rename(tmp.c_str(), to.c_str());
}
}  // namespace

bool Preferences::begin(const char* ns, bool readOnly) {
  _ns = std::string(ns) + "/";
  if (!readOnly) return true;
  auto i = nvs().lower_bound(_ns);              // like the ESP32: read-only needs it to exist
  return i != nvs().end() && i->first.compare(0, _ns.size(), _ns) == 0;
}
bool Preferences::clear() {
  auto& m = nvs();
  for (auto i = m.lower_bound(_ns); i != m.end() && i->first.compare(0, _ns.size(), _ns) == 0;) i = m.erase(i);
  saveNvs();
  return true;
}
bool Preferences::isKey(const char* k) { return nvs().count(_ns + k); }
bool Preferences::remove(const char* k) { const bool had = nvs().erase(_ns + k); if (had) saveNvs(); return had; }
size_t Preferences::getBytesLength(const char* k) { auto i = nvs().find(_ns + k); return i == nvs().end() ? 0 : i->second.size(); }
size_t Preferences::getBytes(const char* k, void* b, size_t n) {
  auto i = nvs().find(_ns + k);
  if (i == nvs().end() || i->second.size() > n) return 0;
  memcpy(b, i->second.data(), i->second.size());
  return i->second.size();
}
size_t Preferences::putBytes(const char* k, const void* b, size_t n) {
  std::string v((const char*)b, n);
  std::string& to = nvs()[_ns + k];
  if (to != v || !n) { to = v; saveNvs(); }
  return n;
}
size_t Preferences::getString(const char* k, char* b, size_t n) { return getBytes(k, b, n); }

// --- SD card: the folder data/sd -------------------------------------------
namespace {
std::string sdPath(const std::string& n) { return Sim::data + "/sd/" + n; }
}
uint8_t SPIClass::transfer(uint8_t) { return world.s.cardIn ? 0x01 : 0xFF; }
bool SdFs::begin(const SdSpiConfig&) { return world.s.cardIn; }
bool SdCard::readCID(cid_t*) { return world.s.cardIn; }
int  SdCard::errorCode() { return world.s.cardIn ? 0 : 1; }

bool FsFile::openPath(const std::string& n, int flags) {
  if (!world.s.cardIn || n.find('/') != std::string::npos) return false;
  if ((flags & O_CREAT) && world.s.cardFull) return false;
  _fd = ::open(sdPath(n).c_str(), flags | O_CLOEXEC, 0644);
  _name = n;
  return _fd >= 0;
}
bool FsFile::open(const char* n, int flags) {
  close();
  if (strcmp(n, "/")) return openPath(n, flags);
  if (!world.s.cardIn) return false;
  DIR* d = opendir(sdPath("").c_str());
  if (!d) return false;
  while (dirent* e = readdir(d)) if (e->d_type == DT_REG) _list.push_back(e->d_name);
  closedir(d);
  std::sort(_list.begin(), _list.end());
  return _dir = true;
}
bool FsFile::open(FsFile* dir, uint32_t i, int flags) {
  close();
  if (i >= dir->_list.size() || !openPath(dir->_list[i], flags)) return false;
  _index = i;
  return true;
}
bool FsFile::openNext(FsFile* dir, int flags) {
  while (dir->_next < dir->_list.size()) if (open(dir, dir->_next++, flags)) return true;
  return false;
}
bool FsFile::close() {
  if (_fd >= 0) ::close(_fd);
  *this = FsFile();
  return true;
}
size_t FsFile::getName(char* b, size_t n) const { snprintf(b, n, "%s", _name.c_str()); return strlen(b); }
uint64_t FsFile::fileSize() const { struct stat st; return _fd >= 0 && fstat(_fd, &st) == 0 ? st.st_size : 0; }
bool FsFile::seekSet(uint64_t p) { return lseek(_fd, p, SEEK_SET) >= 0; }
int  FsFile::read(void* b, size_t n) { return world.s.cardIn && _fd >= 0 ? (int)::read(_fd, b, n) : -1; }
size_t FsFile::write(const void* b, size_t n) {
  if (!world.s.cardIn || world.s.cardFull || _fd < 0) return 0;
  const ssize_t r = ::write(_fd, b, n);
  return r < 0 ? 0 : r;
}
bool FsFile::sync() { return world.s.cardIn && _fd >= 0; }

// --- Firmware slots and the bootloader's rollback --------------------------
// The files hold what was installed, but the simulator always runs its own build.
namespace {
struct Ota { int boot = 0; int state[2] = {ESP_OTA_IMG_VALID, ESP_OTA_IMG_UNDEFINED}; };
Ota ota;
int running = 0;
esp_partition_t PARTS[2] = {{"app0", 0x640000, 0}, {"app1", 0x640000, 1}};
std::string slotFile(int n) { return Sim::boardDir + "/" + PARTS[n].label + ".bin"; }
void saveOta() {
  if (FILE* f = fopen((Sim::boardDir + "/otadata.bin").c_str(), "wb")) { fwrite(&ota, sizeof(ota), 1, f); fclose(f); }
}
void bootloader() {
  static bool done = false;
  if (done) return;
  done = true;
  if (FILE* f = fopen((Sim::boardDir + "/otadata.bin").c_str(), "rb")) {
    Ota o;
    if (fread(&o, sizeof(o), 1, f) == 1 && (o.boot == 0 || o.boot == 1)) ota = o;
    fclose(f);
  }
  int& st = ota.state[ota.boot];
  if (st == ESP_OTA_IMG_NEW) st = ESP_OTA_IMG_PENDING_VERIFY;
  else if (st == ESP_OTA_IMG_PENDING_VERIFY) { st = ESP_OTA_IMG_ABORTED; ota.boot = 1 - ota.boot; }   // not confirmed last time
  running = ota.boot;
  saveOta();
}
}  // namespace

const esp_partition_t* esp_ota_get_running_partition() { bootloader(); return &PARTS[running]; }
const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*) { bootloader(); return &PARTS[1 - running]; }
esp_err_t esp_ota_get_state_partition(const esp_partition_t* p, esp_ota_img_states_t* st) {
  bootloader();
  *st = (esp_ota_img_states_t)ota.state[p->n];
  return *st == ESP_OTA_IMG_UNDEFINED ? ESP_FAIL : ESP_OK;
}
esp_err_t esp_ota_get_partition_description(const esp_partition_t* p, esp_app_desc_t*) {
  return access(slotFile(p->n).c_str(), R_OK) == 0 ? ESP_OK : ESP_FAIL;
}
esp_err_t esp_ota_set_boot_partition(const esp_partition_t* p) {
  uint8_t b[1];
  if (esp_partition_read(p, 0, b, 1) != ESP_OK || b[0] != 0xE9) return ESP_FAIL;
  ota.boot = p->n;
  ota.state[p->n] = ESP_OTA_IMG_NEW;
  saveOta();
  return ESP_OK;
}
esp_err_t esp_ota_mark_app_valid_cancel_rollback() { ota.state[running] = ESP_OTA_IMG_VALID; saveOta(); return ESP_OK; }
esp_err_t esp_partition_read(const esp_partition_t* p, size_t at, void* b, size_t n) {
  memset(b, 0xFF, n);
  FILE* f = fopen(slotFile(p->n).c_str(), "rb");
  if (!f) return ESP_FAIL;
  fseek(f, at, SEEK_SET);
  fread(b, 1, n, f);
  fclose(f);
  return ESP_OK;
}

bool UpdateClass::begin(size_t size, int) {
  bootloader();
  if (_f || (size != UPDATE_SIZE_UNKNOWN && size > PARTS[0].size)) return false;
  _n = 0;
  ota.state[1 - running] = ESP_OTA_IMG_UNDEFINED;
  saveOta();
  return _f = fopen(slotFile(1 - running).c_str(), "wb");
}
size_t UpdateClass::write(uint8_t* d, size_t n) {
  if (!_f || _n + n > PARTS[0].size) return 0;
  for (size_t i = 0; i < n; i++) {               // the first 16 bytes are written last, as on the unit
    if (_n + i < sizeof(_head)) { _head[_n + i] = d[i]; fputc(0xFF, _f); }
    else fputc(d[i], _f);
  }
  _n += n;
  delay(1);                                      // the flash takes its time: the progress bar can be seen
  return n;
}
bool UpdateClass::end(bool) {
  if (!_f) return false;
  const bool ok = _n > sizeof(_head) && _head[0] == 0xE9;
  if (ok) { fseek(_f, 0, SEEK_SET); fwrite(_head, 1, sizeof(_head), _f); }
  fclose(_f);
  _f = nullptr;
  return ok && esp_ota_set_boot_partition(&PARTS[1 - running]) == ESP_OK;
}
void UpdateClass::abort() { if (_f) fclose(_f); _f = nullptr; }

// --- Wi-Fi -----------------------------------------------------------------
void WiFiClass::event(arduino_event_id_t id) {
  arduino_event_info_t i = {};
  i.got_ip.ip_info.ip.addr = (uint32_t)localIP();
  if (_cb) _cb(id, i);
}
void WiFiClass::mode(int m) {
  if (_mode == WIFI_AP && m != WIFI_AP) event(ARDUINO_EVENT_WIFI_AP_STOP);
  if (m == WIFI_AP) event(ARDUINO_EVENT_WIFI_AP_START);
  _mode = m;
}
void WiFiClass::begin(const char* ssid, const char*) { _up = false; _joinAt = *ssid ? millis() + 2000 : 0; }
wl_status_t WiFiClass::status() {
  if (!_up && _joinAt && (int32_t)(millis() - _joinAt) >= 0) {
    _up = true;
    event(ARDUINO_EVENT_WIFI_STA_CONNECTED);
    event(ARDUINO_EVENT_WIFI_STA_GOT_IP);
  }
  return _up ? WL_CONNECTED : WL_DISCONNECTED;
}
int WiFiClass::softAPgetStationNum() const { return Sim::webRequestAge() < 10000 ? 1 : 0; }
int esp_wifi_get_config(int, wifi_config_t* c) {
  c->ap.channel = 1;
  c->ap.authmode = 3;
  snprintf((char*)c->ap.password, sizeof(c->ap.password), "%s", WiFi.apPw);
  return 0;
}

// --- I2C: power chip 0x34, light sensor 0x23, accelerometer 0x69 -----------
namespace {
uint8_t axp[256], ltr[256], bmi[256];

void put14(uint8_t* r, int v) { r[0] = v >> 8 & 0x3F; r[1] = v & 0xFF; }

void powerChip() {
  const double v5 = world.s.bus > 5.5 ? 4.93 + 0.01 * sin(Sim::upSeconds()) : 0, temp = 34;
  axp[0x00] = v5 > 0 ? 0x20 : 0;
  put14(axp + 0x38, (int)lround(v5 * 1000));
  put14(axp + 0x3C, (int)lround(7274 - (temp - 22) * 20));
}

// LTR-553: a reading every 500 ms at the gain set then.
void lightSensor() {
  static double next = 0;
  ltr[0x86] = 0x92;
  ltr[0x87] = 0x05;
  const int prox = world.s.hand ? 600 : 26;
  ltr[0x8D] = prox & 0xFF;
  ltr[0x8E] = prox >> 8;
  if (Sim::upSeconds() < next) return;
  next = Sim::upSeconds() + 0.5;
  const int code = ltr[0x80] >> 2 & 7;
  double gain = 1;
  for (int i = 0; i < LightGain::GAINS; i++) if (LightGain::code(i) == code) gain = LightGain::times(i);
  const double c = pow(world.s.lux / 2.9, 1.25) * gain / 4;      // LightGain's curve, the other way round
  const int ch0 = (int)min(65535.0, c), ch1 = (int)min(65535.0, c * 0.5);
  ltr[0x88] = ch1 & 0xFF; ltr[0x89] = ch1 >> 8;
  ltr[0x8A] = ch0 & 0xFF; ltr[0x8B] = ch0 >> 8;
  ltr[0x8C] = code << 4 | 0x04;
}

// BMI270: 800 samples/s into a 2 KB FIFO; gravity on Z plus 1x and 2x of the crankshaft.
struct Fifo {
  double from = -1;
  int64_t taken = 0;
  int have() {
    if (from < 0) return 0;
    const int64_t n = (int64_t)((Sim::upSeconds() - from) * 800) - taken;
    return (int)min<int64_t>(n, 341);
  }
  void flush() { from = Sim::upSeconds(); taken = 0; }
  void read(uint8_t* b, size_t n) {
    for (size_t i = 0; i + 6 <= n; i += 6, taken++) {
      const double t = taken / 800.0, w = 2 * M_PI * world.s.rpm / 60, a = world.s.rpm / 2400;
      const double x = a * (0.10 * sin(w * t) + 0.05 * sin(2 * w * t)) + 0.004 * (drand48() - 0.5);
      const double g[3] = {x, a * 0.3 * (drand48() - 0.5), 1 + 0.004 * (drand48() - 0.5)};
      for (int k = 0; k < 3; k++) {
        const int16_t v = (int16_t)lround(g[k] * 4096);
        b[i + 2 * k] = v & 0xFF;
        b[i + 2 * k + 1] = v >> 8 & 0xFF;
      }
    }
  }
} fifo;
}  // namespace

bool SimI2C::readRegister(uint8_t a, uint8_t reg, uint8_t* b, size_t n, uint32_t) {
  uint8_t* r = nullptr;
  if (a == 0x34) { powerChip(); r = axp; }
  if (a == 0x23) { lightSensor(); r = ltr; }
  if (a == 0x69) {
    if (reg == 0x26) { fifo.read(b, n); return true; }
    bmi[0x00] = 0x24;
    const int c = fifo.have() * 6;
    bmi[0x24] = c & 0xFF;
    bmi[0x25] = c >> 8;
    r = bmi;
  }
  if (!r) { memset(b, 0, n); return false; }
  for (size_t i = 0; i < n; i++) b[i] = r[(uint8_t)(reg + i)];
  return true;
}
bool SimI2C::writeRegister8(uint8_t a, uint8_t reg, uint8_t v, uint32_t) {
  if (a == 0x34) {
    axp[reg] = v;
    if (reg == 0x99) world.cd = 0.5f + 0.1f * v;   // DLDO1: the backlight
    return true;
  }
  if (a == 0x23) { ltr[reg] = v; return true; }
  if (a == 0x69) { if (reg == 0x7E && v == 0xB0) fifo.flush(); bmi[reg] = v; return true; }
  return false;
}

// --- M5Unified -------------------------------------------------------------
void SimM5::begin(const config_t&) {
  Display.setColorDepth(16);
  Display.createSprite(320, 240);
  axp[0x15] = 0x06; axp[0x16] = 0x04; axp[0x20] = 0x04; axp[0x24] = 0x00;
}
void SimM5::update() {
  Touch.d.pressed = false;
  if (world.touches.empty()) return;
  World::Touch t = world.touches.front();
  world.touches.pop_front();
  if (t.y >= 240 && !Touch.down) return;           // the CoreS3 has no buttons there
  t.y = min(t.y, 239);
  const bool pressed = t.down && !Touch.down;
  Touch.down = t.down;
  if (t.down) { Touch.d.x = t.x; Touch.d.y = t.y; }
  Touch.d.pressed = pressed;
}
m5::board_t SimM5::getBoard() const {
  return m5::board_t::board_M5StackCoreS3;
}
m5::Power_Class::pmic_t SimM5::PowerT::getType() const { return m5::Power_Class::pmic_axp2101; }
m5::imu_t SimM5::ImuT::getType() const { return m5::imu_t::imu_bmi270; }
void SimM5::SpeakerT::tone(float hz, uint32_t ms) {
  world.tones.push_back({++world.toneN, hz, ms});
  if (world.tones.size() > 20) world.tones.erase(world.tones.begin());
}
