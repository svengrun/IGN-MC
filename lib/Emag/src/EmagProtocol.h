// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// E-Mag / P-Mag ignition serial protocol.
// 9600 baud, 8N1, no flow control. A command is "/" + chars + CR (0x0D).
// Upper case = command, lower case = data request.
// Request replies:  "<letter><2 hex digits>" + line end, e.g. "n14", "cFD".
// Pure protocol code: no Arduino, port or UI code in here, so it builds on the host.

#include <stddef.h>
#include <stdint.h>

namespace Emag {

constexpr uint32_t BAUD = 9600;

// Advance values (stream, /N, /n, /C, /c, S+/S-) count in steps of 1.4 deg.
constexpr float DEG_PER_STEP = 1.4f;
// Prop angle (/p) steps.
constexpr float PROP_DEG_PER_STEP = 1.406f;
// Max RPM limit (/M, /m) counts in steps of 256 rpm (not 100).
constexpr uint16_t RPM_PER_STEP = 256;

inline float    stepsToDeg(int steps)      { return steps * DEG_PER_STEP; }
inline uint16_t rpmLimit(uint8_t index)    { return (uint16_t)(index * RPM_PER_STEP); }
// /c reply: negative shifts are one's complement, 0xFF - steps: 0xFE = -1,
// 0xFC = -3, 0xF6 = -9; 0xFF is 0 like 0x00 (checked on real P-Mags: /C-3 is
// read back as FC). Bytes above 0xF5 are negative; /C itself takes decimal.
inline int8_t   shiftSteps(uint8_t raw)    { return raw > 0xF5 ? (int8_t)(raw - 0xFF) : (int8_t)raw; }
inline uint8_t  shiftRaw(int8_t steps)     { return steps < 0 ? (uint8_t)(0xFF + steps) : (uint8_t)steps; }
// P-Mag volts (/w reply and the stream's volt byte): what the ignition runs on.
// That is its own generator, or the aircraft bus while the generator gives less
// (automatic switch-over), e.g. engine stopped or slow. Not the bus voltage.
// raw / 10 + 0.5 V: measured with a meter on real P-Mags, raw 0x86 (134) at
// 13.9 V (2026-11-13). One point only, so the scale is assumed to be 0.1 V.
inline float    pMagVolts(uint8_t raw)      { return raw / 10.0f + 0.5f; }   // /w reply
inline float    propAngleDeg(uint8_t raw)  { return raw * PROP_DEG_PER_STEP; }   // /p reply, 0..360
inline int      celsiusToF(int c)          { return c * 9 / 5 + 32; }

enum class StreamMode : uint8_t { Off = 0, Hex = 1, Binary = 2 };
enum class Rotation : uint8_t { RightHand = 0, LeftHand = 1 };
// 0 Kill, 1 Mode, 2 Diag, 3 Sens; 3 is the normal setting.
enum class LedMode : uint8_t { KillInput = 0, StartRun = 1, Diagnostic = 2, PositionSensor = 3 };

// Lower-case data requests ("/<c>\r"), answered with "<c>XX" (hex).
// Ranges are the valid settings.
enum class Request : char {
  TargetAdvance      = 'b',   // not used
  ConstellationShift = 'c',   // signed steps of 1.4 deg, -9..9 (shiftSteps())
  CycleDelay         = 'd',   // start delay ("RMSD"), 0..8
  Temperature        = 'e',   // degrees C
  FlashZeroIndex     = 'f',
  MapCalibration     = 'g',
  RunTime            = 'h',   // format unclear
  ConstellationOff   = 'j',   // 1 = disabled; not used
  CoilDischargeTime  = 'k',
  LedMode            = 'l',   // 0..3, see LedMode
  MaxRpm             = 'm',   // index 0..16, rpm = index * 256 (rpmLimit())
  MaxAdvance         = 'n',   // steps of 1.4 deg, range 14..35 (19.6..49 deg)
  AngularPosition    = 'p',   // prop angle, propAngleDeg(); only with the engine stopped.
                              // The reply has 4 hex digits ("pBD00"); the first byte is used.
  ShaftPosition      = 'q',   // 32 bit, reply format unknown
  RotationDirection  = 'r',
  TachPpr            = 't',   // pulses per revolution 0..2, default 2
  FirmwareRev        = 'u',   // read first to confirm contact
  TachVolts          = 'v',   // removed from firmware 31+
  PMagVolts          = 'w',   // pMagVolts(): raw / 10 + 0.5, generator or bus (see there)
  Rpm                = 'x',   // reply format unknown
  Map                = 'y',
  MaxTemperature     = 'z',   // highest temperature ever, degrees C
};

// A complete command ready to send: "/" + body + "\r".
struct Command {
  char    text[10] = {};   // NUL-terminated
  uint8_t len = 0;
};

Command command(const char* body);   // raw: body without "/" and CR, max 7 chars
Command request(Request r);

// Parameters are decimal.
Command bypassSetup();                        // "/*"   leave setup mode; sent before every session
Command fullConfig();                         // "/F"   send full config info
Command streamMode(StreamMode m);             // "/I0" off, "/I1" hex, "/I2" binary (run mode only)
Command constellationShiftEnable(bool on);    // "/J0" = enabled, "/J1" = disabled
Command constellationShift(int8_t steps);     // "/C-9".."/C9", steps of 1.4 deg
Command cycleDelay(uint8_t value);            // "/D0".."/D8" start delay
Command ledMode(LedMode m);                   // "/L0".."/L3"
Command maxRpmIndex(uint8_t index, bool lineFeed = false);   // "/M14": 14 * 256 rpm, 0..16.
                                              // Plain CR; lineFeed adds LF before CR.
Command maxAdvance(uint8_t steps);            // "/N14" = 19.6 deg
Command tachPpr(uint8_t ppr);                 // "/T0".."/T2"
Command resetIndexZero();                     // "/PZ"  index zero = current position
Command rotation(Rotation r);                 // "/R0" right hand (default), "/R1" left hand
Command manualAdvanceMode();                  // "/SM"
Command autoAdvanceMode();                    // "/SA"
Command advanceUp();                          // "/S+"  manual advance +1.4 deg (range 0..45)
Command advanceDown();                        // "/S-"  manual advance -1.4 deg
Command writeFlash();                         // "/W"   store settings; causes a brief engine miss
Command watchdogTest();                       // "/Z"   locks up the CPU, ignition restarts
Command mapCalibrationSet();                  // "/G"   ASSUMPTION: no parameter (format unknown)
// A (multi-drop address) has no documented parameter format: use command("A...").

// Parses a request reply "<letter><2 hex digits>" (leading CR/LF/space skipped).
bool parseReply(const char* line, char& letter, uint8_t& value);


// ---------------------------------------------------------------------------
// Stream data ("/I1" or "/I2"):
//   hex:    '=' + hex byte pairs, ended by CR or the next '='
//           (normally no spaces; spaces are accepted anyway)
//   binary: '-' + 9 raw bytes + CR
//   bytes:  rpm rpm targetAdv byte3 mode volt temp coil1 coil2
// The short form has 7 bytes and no coil data, the shortest only rpm and advance (3). Other lengths (characters lost) and an
// impossible rpm are no frame. count says how many bytes are valid.
// ---------------------------------------------------------------------------
constexpr size_t FRAME_BYTES = 9;
constexpr size_t SHORT_FRAME_BYTES = 7;
constexpr size_t MIN_FRAME_BYTES = 3;
constexpr uint16_t FRAME_RPM_MAX = 6000;   // the ignitions' highest limit is 4096

struct StreamFrame {
  uint8_t  count          = 0;   // bytes received (3, 7 or 9)
  uint16_t rpm            = 0;   // high byte first
  uint8_t  targetAdvance  = 0;   // RPM-based advance, steps of 1.4 deg. This is the advance to display.
  uint8_t  byte3          = 0;   // not an advance: 0x1F stopped, 0x00 running (live capture); meaning unknown
  uint8_t  mode           = 0;   // 1 = this ignition is switched off (switchedOff()), 0 = on
  uint8_t  volt           = 0;   // pMagVolts()
  uint8_t  temp           = 0;   // degrees C
  uint8_t  coil1          = 0;   // coil charge time, cylinders 1/2. Raw 18..31 running (mostly 21..25), 0 = stopped.
  uint8_t  coil2          = 0;   // cylinders 3/4. Displayed as raw * 2. Unreliable above ~1800 rpm.
  uint8_t  raw[FRAME_BYTES] = {};

  float targetAdvanceDeg() const  { return stepsToDeg(targetAdvance); }
  bool  hasCoils() const          { return count >= FRAME_BYTES; }
  // Switched off (mag check, or the switch off with the engine stopped). Found in flight
  // logs (2026-11-26): mode 1 on the side that was off in every mag check, matching the
  // TD sign. The P-Mag keeps sending coil data while off; it isn't valid then.
  bool  switchedOff() const       { return count >= 5 && mode == 1; }
  // Same scale as the /w reply (raw / 10 + 0.5): generator or bus, whichever the
  // ignition runs on (see pMagVolts(uint8_t)). Live capture: 13.1 V stopped,
  // rising with rpm to 17.7 V at 1800 rpm on the generator.
  float pMagVolts() const          { return Emag::pMagVolts(volt); }
};

StreamFrame decodeFrame(const uint8_t* bytes, size_t count);

// Splits incoming bytes into stream frames and text lines (replies).
class Parser {
public:
  enum class Event : uint8_t { None, Frame, Line };

  static constexpr size_t MAX_LINE = 63;

  // Binary stream frames start with '-'. Only enable while "/I2" is active,
  // otherwise a text reply starting with '-' would be taken for a frame.
  void setBinary(bool on) { _binary = on; }
  void reset();

  Event feed(uint8_t c);

  const StreamFrame& frame() const { return _frame; }
  const char*        line() const { return _line; }   // last text line, without CR/LF

private:
  enum class State : uint8_t { Text, Binary, BinaryEnd };

  Event endLine();
  static size_t parseHex(const char* s, uint8_t out[FRAME_BYTES]);

  State       _state = State::Text;
  bool        _binary = false;
  char        _buf[MAX_LINE + 1] = {};
  size_t      _len = 0;
  char        _line[MAX_LINE + 1] = {};
  uint8_t     _bin[FRAME_BYTES] = {};
  size_t      _binLen = 0;
  StreamFrame _frame;
};

}  // namespace Emag
