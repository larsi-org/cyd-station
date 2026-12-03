// WiFiClientSecure.h
// A TLS client that answers from curl: the request line written to it names the path, and the
// response (status line, headers, body) is curl's for the same URL.
#pragma once
#include <Arduino.h>
#include <string>
class WiFiClientSecure : public Stream {
 public:
  void setCACertBundle(const uint8_t *, size_t) {}
  void setTimeout(unsigned long) {}
  bool connect(const char *host, int) { host_ = host; return true; }
  size_t write(uint8_t c) override { request_ += (char)c; return 1; }
  size_t write(const uint8_t *b, size_t n) override { request_.append((const char *)b, n); return n; }
  int available() override { load(); return pos_ < body_.size() ? (int)(body_.size() - pos_) : 0; }
  int read() override { load(); return pos_ < body_.size() ? (unsigned char)body_[pos_++] : -1; }
  int peek() override { load(); return pos_ < body_.size() ? (unsigned char)body_[pos_] : -1; }
  bool connected() { load(); return pos_ < body_.size(); }
  void stop() {}
 private:
  void load();
  std::string host_, request_, body_;
  size_t pos_ = 0;
  bool loaded_ = false;
};
typedef WiFiClientSecure NetworkClientSecure;
