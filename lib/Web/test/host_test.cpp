// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later
// Host test: c++ -std=c++17 -Ilib/Web/src lib/Web/test/host_test.cpp lib/Web/src/RequestCheck.cpp
//            -o /tmp/web_test && /tmp/web_test
#include <stdio.h>
#include <string>
#include "RequestCheck.h"
using R = RequestCheck::Result;
static int fails = 0;
static constexpr size_t CAP = 4096;
static R chk(const std::string& s) { return RequestCheck::check(s.data(), s.size(), CAP, "/api/update"); }
static void is(const char* name, R got, R want) {
  if (got != want) { printf("FAIL %s: %d, want %d\n", name, (int)got, (int)want); fails++; }
}
// Ready exactly when byte number `at` is in, Wait on every shorter piece.
static void readyAt(const char* name, const std::string& s, size_t at) {
  for (size_t n = 0; n <= s.size(); n++) {
    const R want = n >= at ? R::Ready : R::Wait;
    if (chk(s.substr(0, n)) != want) { printf("FAIL %s at %zu bytes\n", name, n); fails++; return; }
  }
}
int main() {
  const std::string get = "GET /api/state HTTP/1.1\r\nHost: ign-mc.local\r\nAccept: */*\r\n\r\n";
  readyAt("GET", get, get.size());
  const std::string ph = "POST /api/display HTTP/1.1\r\nHost: x\r\ncontent-length:  9\r\nX-IGN-MC: 1\r\n\r\n";
  readyAt("POST with a body", ph + "rs=2&vm=0", ph.size() + 9);
  readyAt("POST, bytes after the body", ph + "rs=2&vm=0GET", ph.size() + 9);
  const std::string pe = "POST /api/wifi HTTP/1.1\r\nHost: x\r\nContent-Length: 0\r\n\r\n";
  readyAt("POST, empty body", pe, pe.size());

  auto multi = [](const char* path, size_t len) {
    return std::string("POST ") + path + " HTTP/1.1\r\nContent-Type: multipart/form-data; boundary=b\r\nContent-Length: " +
           std::to_string(len) + "\r\n\r\n";
  };
  const std::string part = "--b\r\nContent-Disposition: form-data; name=\"f\"; filename=\"x.m5fw\"\r\n\r\n";
  const std::string up = multi("/api/update", 1500000);
  readyAt("upload", up + part + std::string(500, 'x'), up.size() + part.size());
  const std::string upq = multi("/api/update?a=1", 1500000);
  readyAt("upload with a query", upq + part, upq.size() + part.size());
  is("upload, part headers never end", chk(up + std::string(CAP - up.size(), 'x')), R::TooBig);
  is("upload without a part", chk(multi("/api/update", 5) + "--b--"), R::Bad);
  // Multipart the upload handler would never see: refused, the server would wait for its end.
  auto field = std::string("--b\r\nContent-Disposition: form-data; name=\"x\"\r\n\r\n");
  is("upload, first part is a field", chk(up + field), R::Bad);
  is("upload, no Content-Disposition", chk(up + "--b\r\nX: a=b; c=d\r\n\r\n"), R::Bad);
  is("upload, lone CR in the part", chk(up + "--b\r\nContent-Disposition: form-data\r; name=\"f\"; filename=\"x\"\r\n\r\n"), R::Bad);
  is("multipart elsewhere", chk(multi("/api/display", part.size()) + part), R::Bad);
  is("multipart elsewhere, big", chk(multi("/api/display", 1500000)), R::Bad);
  is("similar path", chk(multi("/api/updates", 1500000)), R::Bad);
  is("PUT to the upload path", chk("PUT" + up.substr(4) + part), R::Bad);
  for (const char* t : {"Multipart/form-data", "multipart/Form-Data", "MULTIPART/FORM-DATA"})   // the server doesn't know these
    is(t, chk(std::string("POST /api/update HTTP/1.1\r\nContent-Type: ") + t + "; boundary=b\r\nContent-Length: 900000\r\n\r\n" + part), R::Bad);
  is("multipart/mixed", chk("POST /api/update HTTP/1.1\r\nContent-Type: multipart/mixed; boundary=b\r\nContent-Length: 900\r\n\r\n" + part), R::Bad);

  // Headers the server reads another way.
  auto post = [](const std::string& h) { return "POST /api/display HTTP/1.1\r\n" + h + "\r\n\r\n"; };
  is("two lengths", chk(post("Content-Length: 0\r\nContent-Length: 40")), R::Bad);
  is("two types", chk(post("Content-Type: a/b\r\nContent-Type: multipart/form-data; boundary=b")), R::Bad);
  is("negative length", chk(post("Content-Length: -5")), R::Bad);
  is("plus sign", chk(post("Content-Length: +40")), R::Bad);
  is("empty length", chk(post("Content-Length:")), R::Bad);
  is("trailing space", chk(post("Content-Length: 0 ")), R::Ready);
  is("lone CR", chk(post("X: a\rContent-Length: 40")), R::Bad);
  is("lone LF", chk(post("X: a\nContent-Length: 40")), R::Bad);
  is("control character", chk(post("Content-Length: \v40")), R::Bad);
  is("line without a colon", chk(post("Content-Length: 0\r\nabc\r\nX: y")), R::Bad);

  is("body over the limit", chk("POST / HTTP/1.1\r\nContent-Length: 5000\r\n\r\n"), R::TooBig);
  is("huge length doesn't wrap", chk("POST / HTTP/1.1\r\nContent-Length: 99999999999999999999999\r\n\r\n"), R::TooBig);
  is("headers over the limit", chk("GET / HTTP/1.1\r\nX: " + std::string(CAP, 'a')), R::TooBig);
  is("name inside a value", chk("POST / HTTP/1.1\r\nX: Content-Length: 50\r\n\r\n"), R::Ready);
  printf(fails ? "RequestCheck: %d FAILED\n" : "RequestCheck: all tests passed\n", fails);
  return fails != 0;
}
