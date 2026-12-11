# WebServer (patched copy)

Copy of the `WebServer` library from Arduino-ESP32 2.0.17 (platform espressif32 7.1.3,
`framework-arduinoespressif32/libraries/WebServer/src`), LGPL 2.1 like the original.
PlatformIO takes this one instead of the framework's (same name, project `lib/` first).

One change, in `Parsing.cpp` (`_parseForm`): a multipart boundary longer than 70 characters
(RFC 2046's maximum) is refused and the connection dropped. The original copies the boundary
into a stack array sized by its length (CVE-2026-42854), so a long `boundary=` crashed the
device; fixed in Arduino-ESP32 3.3.8.

Remove this folder when moving to espressif32 8.0+ (Arduino 3.3.12).
