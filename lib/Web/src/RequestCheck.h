// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Tells whether the bytes received so far make up a whole HTTP request, so the
// web server (which waits inside loop() for whatever is missing) only ever gets
// complete ones. No Arduino dependencies: see test/host_test.cpp.

#include <stddef.h>

namespace RequestCheck {

enum class Result {
  Wait,     // more to come
  Ready,    // headers and body are here
  TooBig,   // can't be complete within `cap` bytes
  Bad,      // refuse: the server could read it differently and wait for more
};

// `data` / `len`: received so far; `cap`: the most the caller can hold.
// A multipart/form-data POST to `uploadPath` whose first part is a file (far bigger
// than `cap`) is Ready once that part's own headers are in: from there the upload
// handler decides, and refuses at once if it has to. Any other multipart request is
// Bad: the server would look for its end in loop(), past the length given.
// Also Bad: what our page, browsers and curl never send, but the server takes another
// way than this check (repeated or odd Content-Length, lone CR or LF, ...).
Result check(const char* data, size_t len, size_t cap, const char* uploadPath);

}  // namespace RequestCheck
