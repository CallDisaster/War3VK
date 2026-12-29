// war3_editor_d3d9.h - the World Editor draws through Windows' own Direct3D
//
// The World Editor of 1.27a looks for d3d9.dll in its own directory, which is
// the game's, and finds this one. (YDWE and other older editors use d3d8.dll and
// never see it.) Its views are child windows of one main window. A Vulkan
// swap chain on the main window covers all of them, and the editor misses its
// own resize messages: black views, panels that stay where they were. WarVK has
// nothing to offer there, so the editor gets what it would get without WarVK.
#pragma once

#include <windows.h>

struct IDirect3D9;
struct IDirect3D9Ex;

namespace dxvk::war3::editor {

// `path`: this process's executable. The two flags: whether Storm.dll and
// Game.dll are loaded. Only the game loads Game.dll; the editor carries the
// engine itself and shares nothing but Storm.dll with it, so a renamed editor is
// recognised too. Other programs, such as our tests, load neither.
bool IsEditor(const wchar_t* path, bool storm, bool game);

// False: this is not the editor, or Windows' d3d9.dll could not be loaded; the
// caller goes on as before. True: `result` is Windows' answer.
bool CreateFromWindows(UINT sdk, IDirect3D9*& result);
bool CreateExFromWindows(UINT sdk, IDirect3D9Ex** out, HRESULT& result);

}  // namespace dxvk::war3::editor
