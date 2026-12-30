// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "RequestCheck.h"
#include <string.h>
#include <strings.h>

namespace {
// Position just after the first empty line at or after `from`, 0 = none yet.
size_t afterBlankLine(const char* d, size_t len, size_t from) {
  for (size_t i = from; i + 4 <= len; i++)
    if (memcmp(d + i, "\r\n\r\n", 4) == 0) return i + 4;
  return 0;
}

// End of the line starting at `from` (its CR), within `end`.
size_t lineEnd(const char* d, size_t from, size_t end) {
  while (from < end && d[from] != '\r') from++;
  return from;
}

// Lines end in CR LF only, and no other control characters but tabs.
bool plainText(const char* d, size_t from, size_t end) {
  for (size_t i = from; i < end; i++) {
    if (d[i] == '\r' && i + 1 < end && d[i + 1] == '\n') { i++; continue; }
    if ((unsigned char)d[i] < 0x20 && d[i] != '\t') return false;
  }
  return true;
}

// Every line after the first (the request line) up to the empty one is "name: value".
bool headerLines(const char* d, size_t headLen) {
  for (size_t p = lineEnd(d, 0, headLen) + 2; p + 2 < headLen; ) {
    const size_t e = lineEnd(d, p, headLen);
    if (!memchr(d + p, ':', e - p)) return false;
    p = e + 2;
  }
  return true;
}

// Value of header `name` (with its colon), spaces skipped; `count` = how often it's there.
const char* header(const char* d, size_t headLen, const char* name, size_t* valueLen, int* count) {
  const size_t n = strlen(name);
  const char* found = nullptr;
  *count = 0;
  *valueLen = 0;
  for (size_t p = lineEnd(d, 0, headLen) + 2; p < headLen; ) {
    const size_t e = lineEnd(d, p, headLen);
    if (e - p >= n && strncasecmp(d + p, name, n) == 0) {
      size_t v = p + n, end = e;
      while (v < end && (d[v] == ' ' || d[v] == '\t')) v++;
      while (end > v && (d[end - 1] == ' ' || d[end - 1] == '\t')) end--;
      found = d + v;
      *valueLen = end - v;
      (*count)++;
    }
    p = e + 2;
  }
  return found;
}

// The part headers from..end describe a file, by the server's own rule: the first
// Content-Disposition line has a second '=' (name="..."; filename="...").
bool filePart(const char* d, size_t from, size_t end) {
  static const char NAME[] = "Content-Disposition";
  const size_t n = sizeof(NAME) - 1;
  for (size_t p = from; p < end; ) {
    const size_t e = lineEnd(d, p, end);
    if (e - p > n && strncasecmp(d + p, NAME, n) == 0) {
      const char* eq = (const char*)memchr(d + p, '=', e - p);
      return eq && d + e > eq + 2 && memchr(eq + 2, '=', d + e - (eq + 2));
    }
    p = e + 2;
  }
  return false;
}

// The request line's path (without a query) is `path`.
bool pathIs(const char* d, size_t headLen, const char* path) {
  const char* sp = (const char*)memchr(d, ' ', headLen);
  if (!sp) return false;
  const size_t at = sp - d + 1, n = strlen(path);
  if (at + n >= headLen || memcmp(d + at, path, n) != 0) return false;
  return d[at + n] == ' ' || d[at + n] == '?';
}
}  // namespace

RequestCheck::Result RequestCheck::check(const char* d, size_t len, size_t cap, const char* uploadPath) {
  const size_t head = afterBlankLine(d, len, 0);
  if (!head) return len >= cap ? Result::TooBig : Result::Wait;

  if (!plainText(d, 0, head) || !headerLines(d, head)) return Result::Bad;

  size_t n = 0, body = 0;
  int count = 0;
  const char* v = header(d, head, "Content-Length:", &n, &count);
  if (count > 1 || (v && n == 0)) return Result::Bad;
  for (size_t i = 0; i < n; i++) {
    if (v[i] < '0' || v[i] > '9') return Result::Bad;   // "-5" would make the server wait
    if (body < 100000000) body = body * 10 + (v[i] - '0');   // far beyond any upload: no wrap
  }

  v = header(d, head, "Content-Type:", &n, &count);
  if (count > 1) return Result::Bad;
  if (v && n >= 10 && strncasecmp(v, "multipart/", 10) == 0) {
    // Exactly in lower case: the server knows no other spelling and would read the whole body.
    static const char FORM[] = "multipart/form-data";
    const size_t f = sizeof(FORM) - 1;
    if (n < f || memcmp(v, FORM, f) != 0 || memcmp(d, "POST ", 5) != 0 || !pathIs(d, head, uploadPath))
      return Result::Bad;
    const size_t part = afterBlankLine(d, len, head);
    if (part) return plainText(d, head, part) && filePart(d, head, part) ? Result::Ready : Result::Bad;
    if (len >= head + body) return Result::Bad;   // all there, and no part in it
    return len >= cap ? Result::TooBig : Result::Wait;
  }

  if (len >= head + body) return Result::Ready;
  return head + body > cap ? Result::TooBig : Result::Wait;
}
