// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "FwTrial.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include "FwImage.h"

namespace FwTrial {

namespace {
constexpr const char* NS = "fw";
constexpr const char* KEY_NEW = "new";
constexpr size_t SCAN_MAX = 3 * 1024 * 1024;   // the tag is well inside the first 3 MB

bool     _pending = false;
uint32_t _startMs = 0;

void clearNew() {
  Preferences p;
  if (p.begin(NS, false)) { p.remove(KEY_NEW); p.end(); }
}

const esp_partition_t* otherSlot() {
  return esp_ota_get_next_update_partition(nullptr);   // two OTA slots: the one not running
}

// The bootloader gave up on the other slot's image (it didn't confirm itself).
// Not set after a USB flash (otadata reset) or for firmware that confirms at once.
bool otherFailed() {
  const esp_partition_t* part = otherSlot();
  esp_ota_img_states_t st;
  return part && esp_ota_get_state_partition(part, &st) == ESP_OK &&
         (st == ESP_OTA_IMG_ABORTED || st == ESP_OTA_IMG_INVALID);
}
}  // namespace

void begin(const char* running, char* msg, size_t len) {
  msg[0] = 0;
  _startMs = millis();
  esp_ota_img_states_t st;
  _pending = esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
             st == ESP_OTA_IMG_PENDING_VERIFY;

  char installed[FwImage::VERSION_LEN + 1] = "";
  Preferences p;
  if (p.begin(NS, true)) {
    p.getString(KEY_NEW, installed, sizeof(installed));
    p.end();
  }
  if (_pending)
    snprintf(msg, len, "Firmware %s: first start, confirmed after %lu s", running,
             (unsigned long)(CONFIRM_MS / 1000));
  else if (installed[0] && strcmp(installed, running) != 0 && otherFailed())
    snprintf(msg, len, "Firmware %s failed to start: back to %s", installed, running);
  if (!_pending && installed[0]) clearNew();
}

bool update() {
  if (!_pending || millis() - _startMs < CONFIRM_MS) return false;
  confirm();
  return true;
}

bool pending() { return _pending; }

const char* slot() {
  const esp_partition_t* p = esp_ota_get_running_partition();
  return p ? p->label : "?";
}

void confirm() {
  if (!_pending) return;
  esp_ota_mark_app_valid_cancel_rollback();
  _pending = false;
  clearNew();
}

void installed(const char* version) {
  Preferences p;
  if (p.begin(NS, false)) { p.putString(KEY_NEW, version); p.end(); }
}

bool other(char* version, size_t len, bool* failed) {
  version[0] = 0;
  *failed = false;
  const esp_partition_t* part = otherSlot();
  esp_app_desc_t desc;
  if (!part || esp_ota_get_partition_description(part, &desc) != ESP_OK) return false;
  *failed = otherFailed();
  FwImage img;
  img.reset();
  static uint8_t buf[4096];
  const size_t end = part->size < SCAN_MAX ? part->size : SCAN_MAX;
  for (size_t at = 0; at < end && !img.found(); at += sizeof(buf)) {
    if (esp_partition_read(part, at, buf, sizeof(buf)) != ESP_OK) return false;
    // Update writes an image's first 16 bytes last: without them an upload was cancelled or cut off.
    if (at == 0 && buf[0] != 0xE9) return false;
    img.feed(buf, sizeof(buf));
  }
  if (!img.found()) return false;
  snprintf(version, len, "%s", img.version());
  return true;
}

void startOther() {
  const esp_partition_t* part = otherSlot();
  if (!part || esp_ota_set_boot_partition(part) != ESP_OK) return;   // checks the image first
  delay(200);
  ESP.restart();
}

}  // namespace FwTrial
