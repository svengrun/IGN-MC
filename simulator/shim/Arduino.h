// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The part of Arduino-ESP32 the firmware uses. C files of M5GFX include this too.
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "sdkconfig.h"

#define IRAM_ATTR
#define PROGMEM
#define PGM_P const char*
#define memcpy_P memcpy
#define memcmp_P memcmp
#define pgm_read_byte(a) (*(const uint8_t*)(a))
#define pgm_read_word(a) (*(const uint16_t*)(a))
#define pgm_read_dword(a) (*(const uint32_t*)(a))
#define pgm_read_ptr(a) (*(void* const*)(a))
#define SERIAL_8N1 0
#define constrain(v, a, b) ((v) < (a) ? (a) : ((v) > (b) ? (b) : (v)))
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define INPUT_PULLDOWN 3
#define HIGH 1
#define LOW 0
#define ADC_11db 3

#ifdef __cplusplus
#include <algorithm>
#include <deque>
#include <string>
#include "esp_system.h"
using std::max;
using std::min;

// 32 bit like the ESP32's, so differences wrap the same way.
uint32_t millis();                 // since this power-on
uint32_t micros();
void delay(uint32_t ms);           // the simulated world goes on meanwhile
void delayMicroseconds(uint32_t us);
void yield();
void pinMode(int pin, int mode);
int  digitalRead(int pin);
void digitalWrite(int pin, int v);
inline void analogSetPinAttenuation(int, int) {}
uint32_t analogReadMilliVolts(int pin);

class String : public std::string {
public:
  String() {}
  String(const char* s) : std::string(s ? s : "") {}
  String(const std::string& s) : std::string(s) {}
  explicit String(char c) : std::string(1, c) {}
  explicit String(int v) : std::string(std::to_string(v)) {}
  explicit String(unsigned v) : std::string(std::to_string(v)) {}
  explicit String(long v) : std::string(std::to_string(v)) {}
  explicit String(unsigned long v) : std::string(std::to_string(v)) {}
  explicit String(double v, int digits = 2) { char b[40]; snprintf(b, sizeof(b), "%.*f", digits, v); assign(b); }
  // Numbers are written out, as on Arduino (std::string would append one character).
  String& operator+=(const String& s) { append(s); return *this; }
  String& operator+=(const char* s) { append(s ? s : ""); return *this; }
  String& operator+=(char c) { push_back(c); return *this; }
  String& operator+=(int v) { append(std::to_string(v)); return *this; }
  String& operator+=(unsigned v) { append(std::to_string(v)); return *this; }
  String& operator+=(long v) { append(std::to_string(v)); return *this; }
  String& operator+=(unsigned long v) { append(std::to_string(v)); return *this; }
  String& operator+=(double v) { append(String(v)); return *this; }
  long  toInt() const { return atol(c_str()); }
  float toFloat() const { return (float)atof(c_str()); }
  int   indexOf(char c, size_t from = 0) const { const size_t p = find(c, from); return p == npos ? -1 : (int)p; }
  int   indexOf(const char* s, size_t from = 0) const { const size_t p = find(s, from); return p == npos ? -1 : (int)p; }
  String substring(size_t a, size_t b = npos) const { return a >= size() ? String() : String(substr(a, b == npos ? npos : b - a)); }
  bool  startsWith(const char* s) const { return compare(0, strlen(s), s) == 0; }
  bool  endsWith(const char* s) const { const size_t n = strlen(s); return size() >= n && compare(size() - n, n, s) == 0; }
  bool  equalsIgnoreCase(const String& s) const { return strcasecmp(c_str(), s.c_str()) == 0; }
  void  remove(size_t i, size_t n = npos) { if (i < size()) erase(i, n); }
  void  toLowerCase() { for (char& c : *this) c = (char)tolower((unsigned char)c); }
  void  trim() { while (size() && isspace((unsigned char)back())) pop_back(); while (size() && isspace((unsigned char)front())) erase(0, 1); }
};
inline String operator+(const String& a, const String& b) { return String((const std::string&)a + (const std::string&)b); }
inline String operator+(const String& a, const char* b) { return String((const std::string&)a + b); }
inline String operator+(const char* a, const String& b) { return String(a + (const std::string&)b); }
inline String operator+(const String& a, char b) { return String((const std::string&)a + b); }

class Print {
public:
  virtual ~Print() {}
  virtual size_t write(uint8_t c) { return write(&c, 1); }
  virtual size_t write(const uint8_t*, size_t n) { return n; }
  size_t write(const char* s) { return write((const uint8_t*)s, strlen(s)); }
  size_t write(const char* b, size_t n) { return write((const uint8_t*)b, n); }
  size_t print(const char* s) { return write(s); }
  size_t print(const String& s) { return write(s.c_str()); }
  size_t println(const char* s = "") { return print(s) + print("\r\n"); }
  size_t printf(const char* fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    return write(b);
  }
};

class Stream : public Print {
public:
  virtual int available() { return 0; }
  virtual int read() { return -1; }
  virtual int peek() { return -1; }
  virtual void flush() {}
};

// Serial = the USB port (0), Serial1 / Serial2 = the two ignitions (1, 2): Hw.cpp.
class HardwareSerial : public Stream {
public:
  explicit HardwareSerial(int n) : _n(n) {}
  void   setRxBufferSize(size_t) {}
  void   begin(uint32_t, uint32_t = 0, int = -1, int = -1) {}
  int    available() override;
  int    read() override;
  using  Print::write;
  size_t write(const uint8_t* d, size_t n) override;
private:
  int _n;
};
extern HardwareSerial Serial, Serial1, Serial2;

struct EspClass { [[noreturn]] void restart(); };
extern EspClass ESP;
#include "esp32-hal-psram.h"
#endif
