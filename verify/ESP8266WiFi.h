#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <queue>
#include <iostream>

#define PROGMEM
#define pgm_read_word(addr) (*(const uint16_t*)(addr))

template <typename T>
inline T constrain(T x, T a, T b) {
  return (x < a) ? a : ((x > b) ? b : x);
}

extern unsigned long g_mock_millis;
inline unsigned long millis() { return g_mock_millis; }
inline void delay(unsigned long ms) { g_mock_millis += ms; }
inline void yield() {}

class MockSerial {
public:
  std::queue<char> rx;
  std::string tx;
  void begin(unsigned long) {}
  int available() { return (int)rx.size(); }
  int read() {
    if (rx.empty()) return -1;
    char c = rx.front();
    rx.pop();
    return (unsigned char)c;
  }
  void feed(const char* s) {
    while (*s) rx.push(*s++);
  }
  template <typename T> void print(const T&) {}
  template <typename T> void println(const T&) {}
};

extern MockSerial Serial;

class IPAddress {
public:
  IPAddress(uint8_t, uint8_t, uint8_t, uint8_t) {}
};

enum WiFiMode { WIFI_AP = 2 };

class MockWiFi {
public:
  void mode(WiFiMode) {}
  void softAPConfig(IPAddress, IPAddress, IPAddress) {}
  void softAP(const char*, const char*) {}
  IPAddress softAPIP() { return IPAddress(192, 168, 1, 101); }
};

extern MockWiFi WiFi;

struct MockClientState {
  bool connected = false;
  std::queue<char> rx;
};

class WiFiClient {
public:
  MockClientState* state = nullptr;
  WiFiClient() = default;
  explicit WiFiClient(MockClientState* s) : state(s) {}
  explicit operator bool() const { return state != nullptr && (state->connected || !state->rx.empty()); }
  bool connected() const { return state != nullptr && state->connected; }
  int available() const { return state ? (int)state->rx.size() : 0; }
  int read() {
    if (!state || state->rx.empty()) return -1;
    char c = state->rx.front();
    state->rx.pop();
    return (unsigned char)c;
  }
  void stop() {
    if (state) {
      state->connected = false;
      while (!state->rx.empty()) state->rx.pop();
    }
    state = nullptr;
  }
};

class WiFiServer {
public:
  std::queue<MockClientState*> pending;
  explicit WiFiServer(uint16_t) {}
  void begin() {}
  WiFiClient available() {
    if (pending.empty()) return WiFiClient();
    MockClientState* s = pending.front();
    pending.pop();
    return WiFiClient(s);
  }
};
