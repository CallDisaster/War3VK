#pragma once
#include "war3_local_pipe.h"

namespace dxvk::war3::tools {
// The BMP writer opens by path. Pin each directory and the verified leaf until
// the writer returns so a rename cannot redirect that second open.
class CaptureDestination {
public:
  bool pin(std::filesystem::path root, const std::filesystem::path& requested) {
    if (root.empty() || requested.empty()) return false;
    auto path = requested.is_absolute() ? requested : root / requested;
    path.make_preferred();
    root.make_preferred();
    const auto relative = path.lexically_relative(root);
    if (relative.empty() || relative.has_root_path()) return false;
    for (const auto& component : relative) {
      const auto s = component.wstring();
      if (s.empty() || s == L"." || s == L".." || s.back() == L'.' || s.back() == L' ' ||
          s.find_first_of(L"<>:\"|?*") != std::wstring::npos) return false;
      for (wchar_t c : s) if (c < 32) return false;
    }
    if (_wcsicmp(path.extension().c_str(), L".bmp") != 0) return false;
    auto dir = root.parent_path().parent_path(); // trusted executable directory
    if (!pinNode(dir, true)) return false;
    for (const auto& component : path.parent_path().lexically_relative(dir)) {
      dir /= component;
      if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
      if (!pinNode(dir, true)) return false;
    }
    if (!pinNode(path, false)) return false;
    output = path;
    return true;
  }
  std::filesystem::path output;
private:
  bool pinNode(const std::filesystem::path& path, bool dir) {
    WinHandle handle(CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, dir ? OPEN_EXISTING : OPEN_ALWAYS,
        FILE_FLAG_OPEN_REPARSE_POINT | (dir ? FILE_FLAG_BACKUP_SEMANTICS : 0), nullptr));
    BY_HANDLE_FILE_INFORMATION info{};
    if (!handle.valid() || GetFileType(handle.get()) != FILE_TYPE_DISK ||
        !GetFileInformationByHandle(handle.get(), &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        bool(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != dir ||
        (!dir && info.nNumberOfLinks != 1)) return false;
    nodes.push_back(std::move(handle));
    return true;
  }
  std::vector<WinHandle> nodes;
};
}
