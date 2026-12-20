#pragma once
#include <map>
#include "Arduino.h"
extern std::map<std::string, std::string> nvs;
struct Preferences {
  void begin(const char *, bool) {}
  size_t getBytes(const char *k, void *d, size_t n) { auto &v = nvs[k]; if (v.empty() || v.size() > n) return 0; memcpy(d, v.data(), v.size()); return v.size(); }
  size_t putBytes(const char *k, const void *d, size_t n) { nvs[k] = std::string((const char *)d, n); return n; }
  size_t getString(const char *k, char *d, size_t n) { auto &v = nvs[k]; if (v.empty() || v.size() + 1 > n) return 0; strcpy(d, v.c_str()); return v.size() + 1; }
  String getString(const char *k, const char *) { return String(nvs[k]); }
  size_t putString(const char *k, const char *s) { nvs[k] = s; return strlen(s); }
  uint8_t getUChar(const char *k, uint8_t v) { return nvs.count(k) ? (uint8_t)nvs[k][0] : v; }
  size_t putUChar(const char *k, uint8_t v) { nvs[k] = std::string(1, (char)v); return 1; }
  size_t putLong64(const char *k, int64_t v) { nvs[k] = std::to_string(v); return 8; }
  uint32_t getUInt(const char *k, uint32_t v) { return nvs.count(k) ? (uint32_t)std::stoul(nvs[k]) : v; }
  void putUInt(const char *k, uint32_t v) { nvs[k] = std::to_string(v); }
  void remove(const char *k) { nvs.erase(k); }
};
