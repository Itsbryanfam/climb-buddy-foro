// Host stand-in for the ESP32 Arduino Preferences (NVS) library, used only by tools/sim.
#pragma once

#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace sim
{
  using Namespace = std::map<std::string, std::vector<uint8_t>>;
  std::map<std::string, Namespace> &nvs(void);
  extern uint64_t nvsWrites;
  extern uint32_t clockMs;
  // An ESP32 NVS set and commit that changes a value programs flash, a few ms.
  constexpr uint32_t kNvsWriteMs = 3;
  // One NVS key write is atomic, so power can fail only between writes. This
  // many more writes land, then the power is gone: later writes are dropped and
  // nvsCut is set. -1 keeps the power on.
  extern int nvsWritesBeforeCut;
  extern bool nvsCut;
  extern void (*nvsWrote)(void);
}

class Preferences
{
public:
  // Only a read-write open creates a namespace, so on an ESP32 a read-only open
  // of one never written fails.
  bool begin(const char *name, bool readOnly = false)
  {
    if (readOnly && !sim::nvs().count(name)) { return false; }
    _ns = &sim::nvs()[name];
    _readOnly = readOnly;
    return true;
  }
  void end(void) { _ns = nullptr; }

  size_t putInt(const char *key, int32_t value) { return put(key, &value, sizeof(value)); }
  size_t putUInt(const char *key, uint32_t value) { return put(key, &value, sizeof(value)); }
  size_t putUChar(const char *key, uint8_t value) { return put(key, &value, sizeof(value)); }
  size_t putBytes(const char *key, const void *value, size_t len) { return put(key, value, len); }

  int32_t getInt(const char *key, int32_t fallback = 0) { return get(key, fallback); }
  uint32_t getUInt(const char *key, uint32_t fallback = 0) { return get(key, fallback); }
  uint8_t getUChar(const char *key, uint8_t fallback = 0) { return get(key, fallback); }
  size_t getBytes(const char *key, void *buf, size_t maxLen)
  {
    auto it = _ns ? _ns->find(key) : decltype(_ns->end()){};
    if (!_ns || it == _ns->end() || it->second.size() > maxLen) { return 0; }
    memcpy(buf, it->second.data(), it->second.size());
    return it->second.size();
  }
  size_t getBytesLength(const char *key)
  {
    if (!_ns) { return 0; }
    auto it = _ns->find(key);
    return it == _ns->end() ? 0 : it->second.size();
  }
  bool isKey(const char *key) { return _ns && _ns->count(key); }
  bool remove(const char *key) { return _ns && !_readOnly && _ns->erase(key); }
  bool clear(void)
  {
    if (!_ns || _readOnly) { return false; }
    _ns->clear();
    return true;
  }

private:
  sim::Namespace *_ns = nullptr;
  bool _readOnly = false;

  size_t put(const char *key, const void *value, size_t len)
  {
    if (!_ns || _readOnly) { return 0; }
    auto bytes = static_cast<const uint8_t *>(value);
    std::vector<uint8_t> next(bytes, bytes + len);
    auto slot = _ns->find(key);
    if (slot != _ns->end() && slot->second == next) { return len; }
    if (sim::nvsWritesBeforeCut == 0)
    {
      sim::nvsCut = true;
      return len;
    }
    if (sim::nvsWritesBeforeCut > 0) { sim::nvsWritesBeforeCut -= 1; }
    (*_ns)[key] = next;
    sim::nvsWrites += 1;
    sim::clockMs += sim::kNvsWriteMs;
    if (sim::nvsWrote) { sim::nvsWrote(); }
    return len;
  }

  template <typename T>
  T get(const char *key, T fallback)
  {
    if (!_ns) { return fallback; }
    auto it = _ns->find(key);
    if (it == _ns->end() || it->second.size() != sizeof(T)) { return fallback; }
    T value;
    memcpy(&value, it->second.data(), sizeof(T));
    return value;
  }
};
