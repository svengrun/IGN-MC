// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Arduino's WebServer without its waits on the network. The stock server reads a
// request and writes the reply inside handleClient(), that is inside loop(): a
// packet lost on Wi-Fi stopped the display, the touch and the TD for up to 5 s
// (measured 2026-12-18), and a reply bigger than the socket's buffer could too.
//
//   Receiving: new connections are held here and read without waiting. The server
//   gets one only once its request is complete (RequestCheck); until then, the
//   others go first. One that stays incomplete for IDLE_MS is dropped.
//   Sending: what the socket doesn't take at once is kept (PSRAM) and sent by
//   pumpReplies(), a little per loop pass.
//
// Exception: the file in a firmware upload is still read inside handleClient().

#include <WebServer.h>

// A connection whose first bytes were already read: plays them back, then goes on
// with the socket.
class GatedClient : public NetworkClient {
public:
  void attach(const NetworkClient& c) { NetworkClient::operator=(c); _len = _off = 0; }
  void release() { attach(NetworkClient()); }

  int     available() override;
  int     read() override;
  int     read(uint8_t* buf, size_t size) override;
  size_t  readBytes(char* buf, size_t size) override;
  int     peek() override;
  void    stop() override;
  uint8_t connected() override;

  char*  buf = nullptr;   // GatedWebServer::REQ_MAX bytes
  size_t have() const { return _len; }
  void   got(size_t n) { _len += n; }

private:
  size_t _len = 0, _off = 0;
};

class GatedWebServer : public WebServer {
public:
  // uploadPath: the route that takes a multipart file (its body isn't waited for).
  GatedWebServer(int port, const char* uploadPath) : WebServer(port), _uploadPath(uploadPath) {}

  void begin() override;      // call this one, not begin(port)
  void pumpReplies();         // every loop
  bool sending(const NetworkClient& c) const;   // part of this connection's reply is still kept here

  NetworkClient& client() override;

protected:
  NetworkClient& acceptClient() override;
  void   closeClient() override;
  size_t _currentClientWrite(const char* b, size_t l) override { return put(b, l); }
  size_t _currentClientWrite_P(PGM_P b, size_t l) override { return put(b, l); }

private:
  static constexpr int      CONNS     = 5;       // held at the same time; more wait in the listen queue
  static constexpr int      REPLIES   = 4;       // unfinished replies; requests wait while all are taken
  static constexpr size_t   REQ_MAX   = 4096;    // headers + form body
  static constexpr uint32_t IDLE_MS   = 5000;    // nothing received this long: dropped
  static constexpr uint32_t SPARE_MS  = 500;     // a silent one may be dropped for a newcomer after this
  static constexpr uint32_t TOTAL_MS  = 15000;   // not complete after this long: dropped
  static constexpr uint32_t STUCK_MS  = 20000;   // nothing sent this long: dropped
  static constexpr uint32_t SLICE_US  = 3000;    // pumpReplies(): at most about this long

  struct Conn {
    GatedClient c;
    bool     used = false;
    uint32_t seq = 0;              // order of arrival
    uint32_t since = 0, last = 0;  // accepted, last byte (ms)
  };
  struct Reply {
    NetworkClient c;
    char*    buf = nullptr;        // nullptr = free
    size_t   len = 0, off = 0;
    uint32_t last = 0;
  };

  size_t put(const char* b, size_t l);
  void   drop(Conn& k);
  void   refuse(Conn& k, const char* status);   // short answer, then drop
  static void clear(Reply& r);

  const char* _uploadPath;
  Conn        _conns[CONNS];
  Conn*       _active = nullptr;   // handed to the server
  GatedClient _none;
  Reply       _cur;                // rest of the active connection's reply
  Reply       _replies[REPLIES];
  uint32_t    _seq = 0;
};
