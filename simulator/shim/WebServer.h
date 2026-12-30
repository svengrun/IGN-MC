// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The part of Arduino's WebServer that WebUi and GatedWebServer use, on sockets of this Mac.
#include <Arduino.h>
#include <IPAddress.h>
#include <functional>
#include <map>
#include <memory>
#include <vector>

class NetworkClient : public Stream {
public:
  NetworkClient() {}
  explicit NetworkClient(int fd);
  int  fd() const { return _s ? *_s : -1; }
  int  available() override;
  int  read() override;
  virtual int read(uint8_t* b, size_t n);
  virtual size_t readBytes(char* b, size_t n);        // waits up to 5 s, like the ESP32's
  int  peek() override;
  virtual void stop() { _s.reset(); }                 // the last copy closes the socket
  virtual uint8_t connected();
  using Print::write;
  size_t write(const uint8_t* d, size_t n) override;  // waits
  IPAddress remoteIP() const { return IPAddress(127, 0, 0, 1); }
  operator bool() { return connected(); }
private:
  std::shared_ptr<int> _s;
};

class NetworkServer {
public:
  void begin() {}
  NetworkClient accept();
  bool hasClient();
};

enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST };
enum HTTPUploadStatus { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
#define HTTP_UPLOAD_BUFLEN 1436
struct HTTPUpload { HTTPUploadStatus status; String filename, name, type; size_t totalSize, currentSize; uint8_t buf[HTTP_UPLOAD_BUFLEN]; };

class WebServer {
public:
  using Fn = std::function<void()>;
  explicit WebServer(int) {}
  virtual ~WebServer() {}
  virtual void begin() { _server.begin(); }
  void handleClient();
  void on(const char* uri, HTTPMethod m, Fn f, Fn upload = nullptr) { _routes.push_back({uri, m, f, upload}); }
  void onNotFound(Fn f) { _notFound = f; }
  void collectHeaders(const char**, size_t) {}
  String header(const char* n) const;
  bool   hasArg(const String& n) const { return _args.count(n) > 0; }
  String arg(const String& n) const { auto i = _args.find(n); return i == _args.end() ? String() : i->second; }
  String hostHeader() const;
  int    clientContentLength() const { return _length; }
  HTTPUpload& upload() { return *_upload; }
  virtual NetworkClient& client() = 0;
  void sendHeader(const String& n, const String& v) { _headers += n + ": " + v + "\r\n"; }
  void setContentLength(size_t n) { _setLength = (long)n; }
  void send(int code, const char* type = "", const String& body = String());
  void send_P(int code, const char* type, const char* body) { send(code, type, String(body)); }
  void sendContent(const char* b, size_t n) { _currentClientWrite(b, n); }
protected:
  virtual NetworkClient& acceptClient() = 0;
  virtual void   closeClient() {}
  virtual size_t _currentClientWrite(const char* b, size_t l) = 0;
  virtual size_t _currentClientWrite_P(PGM_P b, size_t l) = 0;
  NetworkServer _server;
private:
  struct Route { String uri; HTTPMethod m; Fn f, up; };
  struct NoCase { bool operator()(const std::string& a, const std::string& b) const { return strcasecmp(a.c_str(), b.c_str()) < 0; } };
  bool readLine(String& l);
  void parseArgs(const std::string& s);
  bool readUpload(const Fn& up, const std::string& boundary);
  std::vector<Route> _routes;
  Fn _notFound;
  std::map<std::string, String> _args;
  std::map<std::string, String, NoCase> _in;
  std::unique_ptr<HTTPUpload> _upload;
  String _headers;
  long _setLength = -1;
  int  _length = 0;
};
