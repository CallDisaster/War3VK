// war3_editor_d3d9.cpp - see war3_editor_d3d9.h

#include "war3_editor_d3d9.h"

#include "../../../util/log/log.h"
#include "../../../util/util_string.h"

#include <cwchar>
#include <string>

namespace dxvk::war3::editor {

bool IsEditor(const wchar_t* path, bool storm, bool game) {
  if (path == nullptr || game)
    return false;
  const wchar_t* name = path;
  for (const wchar_t* p = path; *p; ++p)
    if (*p == L'\\' || *p == L'/')
      name = p + 1;
  if (::_wcsnicmp(name, L"worldedit", 9) == 0)
    return true;
  // The game's own programs before Game.dll is there: an overlay may ask first.
  for (const wchar_t* own : {L"war3.exe", L"warcraft iii.exe", L"frozen throne.exe"})
    if (::_wcsicmp(name, own) == 0)
      return false;
  return storm;
}

namespace {

HMODULE LoadWindows() {
  // The system directory of this process's bitness, by full path: the name alone
  // would find this very DLL again.
  wchar_t directory[MAX_PATH] = {};
  const UINT size = ::GetSystemDirectoryW(directory, MAX_PATH);
  if (size == 0 || size >= MAX_PATH)
    return nullptr;
  return ::LoadLibraryExW((std::wstring(directory, size) + L"\\d3d9.dll").c_str(), nullptr,
                          LOAD_WITH_ALTERED_SEARCH_PATH);
}

// Asked every time: a renamed game may be taken for the editor as long as its
// Game.dll is not there.
bool ThisIsEditor() {
  std::wstring path(32768, L'\0');
  path.resize(::GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
  return IsEditor(path.c_str(), ::GetModuleHandleW(L"Storm.dll") != nullptr,
                  ::GetModuleHandleW(L"Game.dll") != nullptr);
}

// Never unloaded: the editor holds its objects.
HMODULE Windows() {
  static const HMODULE module = [] {
    const HMODULE windows = LoadWindows();
    if (windows != nullptr)
      Logger::info("WarVK: this is the World Editor, it draws through Windows' own d3d9.dll");
    else
      Logger::warn(str::format("WarVK: the World Editor could not get Windows' own d3d9.dll, error ", ::GetLastError()));
    return windows;
  }();
  return module;
}

template<typename Function> Function Find(const char* name) {
  const HMODULE windows = ThisIsEditor() ? Windows() : nullptr;
  return windows ? reinterpret_cast<Function>(reinterpret_cast<void*>(::GetProcAddress(windows, name))) : nullptr;
}

} // namespace

bool CreateFromWindows(UINT sdk, IDirect3D9*& result) {
  const auto create = Find<IDirect3D9*(WINAPI*)(UINT)>("Direct3DCreate9");
  if (create == nullptr)
    return false;
  result = create(sdk);
  return true;
}

bool CreateExFromWindows(UINT sdk, IDirect3D9Ex** out, HRESULT& result) {
  const auto create = Find<HRESULT(WINAPI*)(UINT, IDirect3D9Ex**)>("Direct3DCreate9Ex");
  if (create == nullptr)
    return false;
  result = create(sdk, out);
  return true;
}

} // namespace dxvk::war3::editor
