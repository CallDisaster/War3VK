#pragma once
#include <windows.h>
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <nlohmann/json.hpp>

namespace dxvk::war3::tools {
// Only complete validated envelopes cross this boundary. A generation changes
// on disconnect, invalidating queued work and replies from the previous editor.
class LiveTransport {
public:
  using Json = nlohmann::json;
  struct Inbox { uint64_t generation = 0; std::deque<Json> messages; };
  static bool requested();
  bool start();
  void stop();
  bool running() const { return enabled.load(std::memory_order_acquire); }
  Inbox take();
  void reply(uint64_t generation, const Json& message);
private:
  void serve(std::string name, DWORD pid);
  std::mutex mutex;
  std::atomic<bool> enabled{false};
  std::thread worker;
  Inbox inbox;
  std::deque<std::string> outgoing;
  size_t inboundBytes = 0, outboundBytes = 0;
  bool overrun = false;
};
}
