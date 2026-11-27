#pragma once

#include <windows.h>
#include <sddl.h>
#include <vector>
#include <string>
#include <filesystem>

namespace dxvk::war3::tools {
class WinHandle {
public:
  explicit WinHandle(HANDLE value = INVALID_HANDLE_VALUE) : m_value(value) {}
  WinHandle(const WinHandle&) = delete;
  WinHandle& operator=(const WinHandle&) = delete;
  WinHandle(WinHandle&& other) noexcept : m_value(other.m_value) { other.m_value = INVALID_HANDLE_VALUE; }
  ~WinHandle() { if (valid()) CloseHandle(m_value); }
  bool valid() const { return m_value && m_value != INVALID_HANDLE_VALUE; }
  HANDLE get() const { return m_value; }
private:
  HANDLE m_value;
};

inline std::filesystem::path GameFolder() {
  std::wstring path(32768, L'\0');
  DWORD size = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
  if (!size || size >= path.size()) return {};
  path.resize(size);
  return std::filesystem::path(path).parent_path();
}

// Both pipe servers fail closed if a protected DACL cannot be built.
class LocalPipeAccess {
public:
  LocalPipeAccess() {
    HANDLE token;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return;
    WinHandle owner(token);
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    if (!size) return;
    std::vector<BYTE> data(size);
    if (!GetTokenInformation(token, TokenUser, data.data(), size, &size)) return;
    LPWSTR sid = nullptr;
    if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(data.data())->User.Sid, &sid)) return;
    const std::wstring acl = std::wstring(L"D:P(A;;GA;;;SY)(A;;GA;;;") + sid + L")";
    LocalFree(sid);
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(acl.c_str(), SDDL_REVISION_1,
        &m_sa.lpSecurityDescriptor, nullptr))
      m_sa.nLength = sizeof(m_sa);
  }
  LocalPipeAccess(const LocalPipeAccess&) = delete;
  ~LocalPipeAccess() { LocalFree(m_sa.lpSecurityDescriptor); }
  SECURITY_ATTRIBUTES* get() { return m_sa.nLength ? &m_sa : nullptr; }
private:
  SECURITY_ATTRIBUTES m_sa{};
};
}
