// The program that gets Windows' own Direct3D (war3_editor_d3d9.h).
#include "../war3_editor_d3d9.h"

#include "../../../../util/log/log.h"

#include <cstdio>

namespace dxvk { Logger Logger::s_instance("war3_editor_d3d9_test.log"); }

using dxvk::war3::editor::CreateExFromWindows;
using dxvk::war3::editor::CreateFromWindows;
using dxvk::war3::editor::IsEditor;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
  if (!ok) {
    ++failures;
    std::printf("FAIL %s\n", what);
  }
}
} // namespace

int main() {
  check(IsEditor(L"E:\\Warcraft III\\WorldEdit.exe", true, false), "the editor");
  check(IsEditor(L"worldedit.exe", false, false), "by its name alone");
  check(IsEditor(L"C:/war3/WORLDEDIT - copy.exe", true, false), "a copy of it");
  check(IsEditor(L"E:\\Warcraft III\\WE.exe", true, false), "renamed: Storm.dll without Game.dll");
  check(!IsEditor(L"E:\\Warcraft III\\war3.exe", true, true), "the game");
  check(!IsEditor(L"E:\\Warcraft III\\War3.exe", true, false), "the game before Game.dll");
  check(!IsEditor(L"E:\\Warcraft III\\war3-2.exe", true, true), "the game renamed");
  check(!IsEditor(L"E:\\Warcraft III\\Warcraft III.exe", true, false), "its starter");
  check(!IsEditor(L"E:\\Warcraft III\\Frozen Throne.exe", true, false), "its other starter");
  check(!IsEditor(L"D:\\worldedit\\test.exe", false, false), "a directory is not a name");
  check(!IsEditor(nullptr, true, false) && !IsEditor(L"", false, false), "no name");
  // This test is no editor: nothing is asked of Windows.
  IDirect3D9* plain = nullptr;
  IDirect3D9Ex* ex = nullptr;
  HRESULT result = S_OK;
  check(!CreateFromWindows(32u, plain) && !plain, "the caller goes on");
  check(!CreateExFromWindows(32u, &ex, result) && !ex, "the caller goes on (Ex)");
  std::printf("editor d3d9: %s\n", failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
