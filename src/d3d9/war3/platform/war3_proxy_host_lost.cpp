// war3_proxy_host_lost.cpp - see war3_proxy_host_lost.h

#include "war3_proxy_host_lost.h"

#include "war3_player_notice.h"
#include "../../../util/log/log.h"
#include "../../../util/util_string.h"

#include <version.h>
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace dxvk::war3::proxy {

namespace {

constexpr uint32_t kDeviceLostResult = 0x88760868u; // D3DERR_DEVICELOST

// The first sentence of the dialog, by the cause (Connection::TerminalName).
// A host that stopped itself after its GPU device was lost is reported as a
// lost device, whatever the session saw (the host exited).
const char* Headline(const char* kind, bool deviceLost) {
  if (deviceLost || std::strcmp(kind, "host-device-lost") == 0)
    return "显卡设备丢失（显卡驱动崩溃或被重置），游戏画面无法继续显示。";
  if (std::strcmp(kind, "host-exited") == 0)
    return "WarVK 的渲染进程意外退出了，游戏画面无法继续显示。";
  if (std::strcmp(kind, "host-hung") == 0)
    return "WarVK 的渲染进程长时间没有响应，游戏画面无法继续显示。";
  return "WarVK 与渲染进程之间的连接出现内部错误，游戏画面无法继续显示。";
}

std::string Hex8(uint32_t value) {
  char buffer[16] = {};
  std::snprintf(buffer, sizeof(buffer), "0x%08X", value);
  return buffer;
}

std::string LocalTime() {
  SYSTEMTIME now = {};
  GetLocalTime(&now);
  char buffer[40] = {};
  std::snprintf(buffer, sizeof(buffer), "%04u-%02u-%02u %02u:%02u:%02u", now.wYear, now.wMonth, now.wDay,
                now.wHour, now.wMinute, now.wSecond);
  return buffer;
}

// At most `bytes` of a file, from its start or its end. The host may still be
// writing a log; a file that cannot be read gives nothing.
std::string ReadPart(const std::wstring& path, size_t bytes, bool fromEnd) {
  std::string text;
  const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    return text;
  LARGE_INTEGER size = {};
  if (GetFileSizeEx(file, &size) && size.QuadPart > 0) {
    const LONGLONG length = size.QuadPart > LONGLONG(bytes) ? LONGLONG(bytes) : size.QuadPart;
    LARGE_INTEGER at = {};
    at.QuadPart = fromEnd ? size.QuadPart - length : 0;
    if (SetFilePointerEx(file, at, nullptr, FILE_BEGIN)) {
      text.resize(size_t(length));
      DWORD read = 0;
      if (!ReadFile(file, text.data(), DWORD(text.size()), &read, nullptr))
        read = 0;
      text.resize(read);
    }
  }
  CloseHandle(file);
  return text;
}

std::vector<std::string> Lines(const std::string& text) {
  std::vector<std::string> lines;
  size_t begin = 0;
  while (begin < text.size()) {
    size_t end = text.find('\n', begin);
    if (end == std::string::npos)
      end = text.size();
    std::string line = text.substr(begin, end - begin);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
      line.pop_back();
    lines.push_back(line);
    begin = end + 1;
  }
  return lines;
}

std::string Cut(const std::string& line, size_t length) {
  return line.size() <= length ? line : line.substr(0, length) + "...";
}

std::string Trim(const std::string& text) {
  const size_t begin = text.find_first_not_of(" \t");
  if (begin == std::string::npos)
    return {};
  const size_t end = text.find_last_not_of(" \t");
  return text.substr(begin, end - begin + 1);
}

// "name":"value" or "name":number in a one-line JSON record, as text.
std::string JsonField(const std::string& line, const char* name) {
  const std::string key = std::string("\"") + name + "\":";
  const size_t at = line.find(key);
  if (at == std::string::npos)
    return {};
  size_t begin = at + key.size();
  if (begin < line.size() && line[begin] == '"') {
    const size_t end = line.find('"', begin + 1);
    return end == std::string::npos ? std::string() : line.substr(begin + 1, end - begin - 1);
  }
  size_t end = begin;
  while (end < line.size() && line[end] != ',' && line[end] != '}')
    ++end;
  return line.substr(begin, end - begin);
}

// What the host itself left about its end, in its run folder: the failure it
// wrote before it stopped, its last lines, and the GPU it ran on (from its DXVK
// log). The report carries these, so a player need not find the folder; a
// player's report of 12-19 held only the session's view ("host exited"), and
// the cause (VK_ERROR_DEVICE_LOST on an Intel GPU) was in host.log.2.
struct HostAccount {
  std::wstring folder;
  std::string failure;
  std::vector<std::string> tail;
  std::string gpu;
  std::string driver;
  bool deviceLost = false;
};

HostAccount ReadHostAccount(const wchar_t* hostLog) {
  HostAccount account;
  const std::wstring log = hostLog ? hostLog : L"";
  const size_t slash = log.find_last_of(L"\\/");
  if (log.empty() || slash == std::wstring::npos)
    return account;
  account.folder = log.substr(0, slash);

  std::vector<std::string> lines = Lines(ReadPart(log, 64u << 10, true));
  if (!lines.empty())
    lines.erase(lines.begin()); // usually cut in the middle
  for (auto line = lines.rbegin(); line != lines.rend() && account.failure.empty(); ++line) {
    for (const char* prefix : { "D3D9 host failure: ", "D3D9 host graphics failure: " }) {
      if (line->rfind(prefix, 0) == 0) {
        account.failure = Cut(line->substr(std::strlen(prefix)), 300);
        break;
      }
    }
    if (account.failure.empty() && line->find("\"schema\":\"warvk-d3d9-host-fault/v1\"") != std::string::npos) {
      const std::string result = JsonField(*line, "result");
      const uint32_t code = result.empty() ? 0u : uint32_t(std::strtoul(result.c_str(), nullptr, 10));
      account.failure = "host fault " + JsonField(*line, "faultKind") + " result=" + Hex8(code);
      account.deviceLost = code == kDeviceLostResult;
    }
  }
  if (account.failure.find("VK_ERROR_DEVICE_LOST") != std::string::npos
   || account.failure.find("wait failed: -4") != std::string::npos)
    account.deviceLost = true;
  for (auto line = lines.rbegin(); line != lines.rend() && account.tail.size() < 12; ++line) {
    if (line->empty() || line->find("exit-milestone") != std::string::npos)
      continue;
    account.tail.insert(account.tail.begin(), Cut(*line, 240));
  }

  // The host's DXVK log, <exe>_warvk-d3d9-host.log: in the same folder for a
  // player, in its logs folder for AutoTest's game probe.
  std::wstring dxvkLog;
  for (const std::wstring& folder : { account.folder, account.folder + L"\\logs" }) {
    WIN32_FIND_DATAW found = {};
    const HANDLE search = FindFirstFileW((folder + L"\\*warvk-d3d9-host.log").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE)
      continue;
    FindClose(search);
    dxvkLog = folder + L"\\" + found.cFileName;
    break;
  }
  if (!dxvkLog.empty()) {
    const std::vector<std::string> dxvk = Lines(ReadPart(dxvkLog, 64u << 10, false));
    for (size_t i = 0; i + 1 < dxvk.size(); ++i) {
      if (dxvk[i].find("Creating device:") == std::string::npos)
        continue;
      std::string name = Trim(dxvk[i + 1].substr(std::min<size_t>(dxvk[i + 1].size(), 6)));
      if (!name.empty() && name.back() == ':')
        name.pop_back();
      account.gpu = Cut(name, 120);
      for (size_t j = i + 2; j < dxvk.size() && j < i + 6; ++j) {
        const size_t colon = dxvk[j].find(':', 6);
        if (dxvk[j].find("Driver") != std::string::npos && colon != std::string::npos) {
          account.driver = Cut(Trim(dxvk[j].substr(colon + 1)), 120);
          break;
        }
      }
      break;
    }
  }
  return account;
}

} // namespace

void ReportRenderHostLostAndExit(const WarVKD3D9TerminalFacts& facts, const HostLostContext& context) {
  // Whatever fails below, the process still ends with this code.
  try {
    const char* kind = facts.kind ? facts.kind : "unknown";
    const HostAccount account = ReadHostAccount(facts.hostLog);
    const bool deviceLost = account.deviceLost || facts.result == kDeviceLostResult
      || std::strcmp(kind, "host-device-lost") == 0;
    const std::wstring reportPath = notice::EnsureLogDirectory() + L"\\render-host-lost.txt";
    const std::string reportPathUtf8 = notice::WideToUtf8(reportPath.c_str());
    const std::string folderUtf8 = notice::WideToUtf8(account.folder.c_str());

    const std::string title = "WarVK：渲染进程已停止";
    const std::string causes = deviceLost
      ? "可能的原因：显卡驱动崩溃或被重置，显卡过热或超频不稳；同一块显卡上其他程序出错也会引起。建议更新显卡驱动。\n"
      : "可能的原因：显卡驱动崩溃或被重置、显存或内存不足、渲染进程被安全软件或其他程序结束。\n";
    const std::string send = account.folder.empty()
      ? "重新启动游戏即可继续。如果反复出现，请把下面这份报告发给作者：\n\n" + reportPathUtf8
      : "重新启动游戏即可继续。如果反复出现，请把下面这个文件夹整个打包发给作者（里面有这份报告和渲染进程的日志）：\n\n"
          + folderUtf8;
    const std::string body = std::string(Headline(kind, deviceLost)) +
        "点击“确定”后游戏将关闭，当前这局游戏不会保存。\n\n" + causes + send;

    std::string technical =
        "---- 技术信息 ----\n"
        "time=" + LocalTime() + "\n" +
        "kind=" + kind + " detail=" + (facts.detail ? facts.detail : "") + " result=" + Hex8(facts.result) + "\n" +
        "hostExit=" + (facts.hostExitKnown ? std::to_string(facts.hostExit) + " (" + Hex8(facts.hostExit) + ")"
                                           : std::string("unknown (the host had not exited)")) + "\n" +
        "published=" + std::to_string(facts.published) + " applied=" + std::to_string(facts.applied) + "\n" +
        "hostLog=" + notice::WideToUtf8(facts.hostLog) + "\n" +
        "presents=" + std::to_string(context.presents) + " draws=" + std::to_string(context.draws) +
        " backBuffer=" + std::to_string(context.width) + "x" + std::to_string(context.height) + "\n" +
        "exitCode=" + Hex8(kRenderHostLostExitCode) + "\n" +
        "version=WarVK " DXVK_VERSION "\n" +
        "gpu=" + (account.gpu.empty() ? std::string("unknown") : account.gpu) +
        " driver=" + (account.driver.empty() ? std::string("unknown") : account.driver) + "\n" +
        "deviceLost=" + (deviceLost ? "yes" : "no") + "\n" +
        "hostFailure=" + (account.failure.empty() ? std::string("(none in the host log)") : account.failure) + "\n";

    const notice::DialogDecision dialog = notice::DecideDialog("DXVK_WAR3_HOST_LOST_DIALOG");
    std::string file = title + "\n\n" + body + "\n\n" + technical +
        "dialog=" + (dialog.show ? "shown" : "suppressed") + " desktop=" + dialog.desktop + "\n";
    if (!account.tail.empty()) {
      file += "\n---- 渲染进程日志的最后几行 ----\n";
      for (const std::string& line : account.tail)
        file += line + "\n";
    }
    const bool written = notice::WriteReportFile(reportPath, file);
    // A copy beside the host's logs, so the folder the player is asked for
    // holds everything.
    if (!account.folder.empty())
      notice::WriteReportFile(account.folder + L"\\render-host-lost.txt", file);

    Logger::err(str::format("WarVK proxy mode: render host lost: kind=", kind,
        " report=", written ? reportPathUtf8 : std::string("<write failed>"),
        " dialog=", dialog.show ? "shown" : "suppressed"));
    Logger::err(technical);

    if (dialog.show) {
      Logger::info("WarVK render host lost dialog: open");
      const int result = notice::ShowErrorDialog(title, body);
      Logger::info(str::format("WarVK render host lost dialog: closed result=", result));
    }
    Logger::info(str::format("WarVK proxy mode: ending the game process, exit code ", Hex8(kRenderHostLostExitCode)));
  } catch (...) {
    // The report could not be composed; the session's end is already logged.
  }
  TerminateProcess(GetCurrentProcess(), kRenderHostLostExitCode);
  // TerminateProcess on the current process does not return.
  for (;;)
    Sleep(INFINITE);
}

} // namespace dxvk::war3::proxy
