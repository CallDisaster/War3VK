#include "war3_live_transport.h"
#include "war3_local_pipe.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <cstring>

namespace dxvk::war3::tools {
namespace {
constexpr DWORD messageLimit = 1u << 20;
constexpr size_t queueBudget = 2u << 20;
bool desired() {
  if (const char* env = std::getenv("WARVK_LIVELINK")) return std::strcmp(env, "1") == 0;
  const auto folder = GameFolder();
  return !folder.empty() && GetPrivateProfileIntW(L"Dev", L"LiveLink", 0,
      (folder / "WarVK" / "warvk.ini").c_str()) == 1;
}
bool parse(const std::string& body, LiveTransport::Json& result) {
  // Bound nesting before the DOM parser or its destructor sees the input.
  bool quoted = false, escaped = false;
  int depth = 0;
  unsigned separators = 0;
  for (char c : body) {
    if (!quoted && (c == ',' || c == '{' || c == '[') && ++separators > 4096) return false;
    if (quoted && escaped) escaped = false;
    else if (quoted && c == '\\') escaped = true;
    else if (c == '"') quoted = !quoted;
    else if (!quoted && (c == '{' || c == '[') && ++depth > 10) return false;
    else if (!quoted && (c == '}' || c == ']')) --depth;
  }
  result = LiveTransport::Json::parse(body, nullptr, false);
  return result.is_object() && result.contains("type") && result["type"].is_string();
}
}

bool LiveTransport::requested() { return desired(); }
bool LiveTransport::start() {
  if (worker.joinable()) return false;
  const char* peer = std::getenv("WARVK_LIVELINK_PEER");
  const char* pipe = std::getenv("WARVK_LIVELINK_PIPE");
  if (!peer || !pipe) return false;
  DWORD pid = 0;
  const char* end = peer + std::strlen(peer);
  const auto number = std::from_chars(peer, end, pid);
  if (number.ec != std::errc() || number.ptr != end || !pid) return false;
  const std::string prefix = "WarVKLiveLink_" + std::to_string(pid) + "_", name(pipe);
  if (name.size() != prefix.size() + 32 || name.compare(0,prefix.size(),prefix) ||
      name.find_first_not_of("0123456789abcdefABCDEF", prefix.size()) != name.npos) return false;
  enabled = true;
  worker = std::thread([this, name, pid] {
    try { serve(name, pid); } catch (const std::exception&) {}
    { std::lock_guard<std::mutex> lock(mutex); ++inbox.generation; inbox.messages.clear(); }
    enabled = false;
  });
  return true;
}
void LiveTransport::stop() {
  enabled = false;
  if (worker.joinable()) worker.join();
}
LiveTransport::Inbox LiveTransport::take() {
  std::lock_guard<std::mutex> lock(mutex);
  Inbox result;
  result.generation = inbox.generation;
  result.messages.swap(inbox.messages);
  inboundBytes = 0;
  return result;
}
void LiveTransport::reply(uint64_t generation, const Json& message) {
  std::string data = message.dump();
  std::lock_guard<std::mutex> lock(mutex);
  if (generation != inbox.generation) return;
  if (data.size() > messageLimit || outboundBytes + data.size() > queueBudget || outgoing.size() >= 128) {
    overrun = true;
    return;
  }
  DWORD len = DWORD(data.size());
  data.insert(0, reinterpret_cast<const char*>(&len), sizeof(len));
  outboundBytes += data.size();
  outgoing.push_back(std::move(data));
}
void LiveTransport::serve(std::string name, DWORD pid) {
  // Hold a reference to the editor process and reject connections after its exit.
  WinHandle editor(OpenProcess(SYNCHRONIZE, FALSE, pid));
  LocalPipeAccess access;
  if (!editor.valid() || !access.get()) {
    OutputDebugStringA("WarVK LiveLink: peer process or private DACL unavailable\n"); return;
  }
  WinHandle pipe(CreateNamedPipeA(("\\\\.\\pipe\\" + name).c_str(),
      PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS,
      1, 65536, 65536, 0, access.get()));
  if (!pipe.valid()) { OutputDebugStringA("WarVK LiveLink: exclusive local pipe unavailable\n"); return; }
  const auto alive = [&] { return enabled && WaitForSingleObject(editor.get(), 0) == WAIT_TIMEOUT; };
  while (alive()) {
    if (!ConnectNamedPipe(pipe.get(), nullptr)) {
      const DWORD error = GetLastError();
      if (error == ERROR_PIPE_LISTENING) { Sleep(3); continue; }
      if (error != ERROR_PIPE_CONNECTED) { DisconnectNamedPipe(pipe.get()); Sleep(3); continue; }
    }
    ULONG actual = 0;
    if (GetNamedPipeClientProcessId(pipe.get(), &actual) && actual == pid && alive()) {
      std::string pending, sending;
      size_t offset = 0;
      while (alive()) {
        DWORD count = 0;
        if (!PeekNamedPipe(pipe.get(), nullptr, 0, nullptr, &count, nullptr)) break;
        if (count) {
          std::array<char, 16384> buffer;
          DWORD received = 0;
          if (!ReadFile(pipe.get(), buffer.data(), std::min<DWORD>(count, buffer.size()), &received, nullptr) || !received) break;
          pending.append(buffer.data(), received);
        }
        bool bad = false;
        while (pending.size() >= sizeof(DWORD)) {
          DWORD len = 0;
          std::memcpy(&len, pending.data(), 4);
          if (!len || len > messageLimit) { bad = true; break; }
          if (pending.size() - 4 < len) break;
          Json message;
          if (!parse(pending.substr(4, len), message)) { bad = true; break; }
          pending.erase(0, 4 + len);
          std::lock_guard<std::mutex> lock(mutex);
          if (inbox.messages.size() >= 128 || inboundBytes + len > queueBudget) { bad = true; break; }
          inboundBytes += len;
          inbox.messages.push_back(std::move(message));
        }
        if (bad) break;
        {
          std::lock_guard<std::mutex> lock(mutex);
          if (overrun) break;
          if (sending.empty() && !outgoing.empty()) {
            sending.swap(outgoing.front());
            outgoing.pop_front();
            outboundBytes -= sending.size();
            offset = 0;
          }
        }
        if (!sending.empty()) {
          DWORD sent = 0;
          if (!WriteFile(pipe.get(), sending.data()+offset,
              DWORD(std::min<size_t>(16384, sending.size()-offset)), &sent, nullptr)) break;
          offset += sent;
          if (offset == sending.size()) sending.clear();
          if (sent) continue;
        }
        if (!count) Sleep(3);
      }
    }
    DisconnectNamedPipe(pipe.get());
    std::lock_guard<std::mutex> lock(mutex);
    ++inbox.generation;
    inbox.messages.clear();
    outgoing.clear();
    inboundBytes = outboundBytes = 0;
    overrun = false;
  }
}
}
