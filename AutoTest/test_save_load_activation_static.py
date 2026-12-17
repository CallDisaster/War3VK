"""WarVK 1.31.00: the runtime activates after a cold save load.

A save loaded from the menu runs no JASS ``main``; when no JASS thread resumes
either, MainRunner never activates the runtime and the game plays without
WarVK's lighting and shadows (cause found by an outside author, 2026-12-11).
The world-scene hook goes in at bootstrap in both modes; before activation it
draws the native scene and only records the wish; the next frame boundary
(after Present in process, at the Present observer in proxy mode) activates.
MainRunner and this path share ActivateWar3Runtime's once-guard.
"""
import pathlib
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def between(text, start, end):
    begin = text.index(start)
    return text[begin:text.index(end, begin + len(start))]


HOOK = read("src/d3d9/d3d9_war3_hook.cpp")
HOOK_H = read("src/d3d9/d3d9_war3_hook.h")
RENDER = read("src/d3d9/war3/hooks/war3_hook_render.cpp")
RENDER_H = read("src/d3d9/war3/hooks/war3_hook_render.h")
DEVICE = read("src/d3d9/d3d9_device.cpp")
SERVICES = read("src/d3d9/war3/platform/war3_proxy_services.cpp")


class SaveLoadActivationStaticTests(unittest.TestCase):
    def test_world_scene_hook_goes_in_at_bootstrap_in_both_modes(self):
        boot = between(HOOK, "void War3Hook::InstallHooks(IDirect3DDevice9 *device) {",
                       "void War3Hook::MaybeInstallNativeRendererTakeover(")
        install = boot.index("war3::hooks::War3HookRender::InstallWorldSceneHook(gameInfo.base)")
        self.assertLess(boot.index("if (!bootstrapMinimal) {"), install)
        # Not limited to proxy mode (the 12-11 patch was).
        self.assertNotIn("ConnectedDevice", boot)
        self.assertIn("static bool InstallWorldSceneHook(uintptr_t gameBase);", RENDER_H)

    def test_render_install_reuses_the_early_hook(self):
        install = between(RENDER, "void War3HookRender::Install(uintptr_t gameBase) {", "\n}\n")
        self.assertIn("InstallWorldSceneHook(gameBase);", install)
        self.assertNotIn("worldRenderSceneAddr", RENDER)
        early = between(RENDER, "bool War3HookRender::InstallWorldSceneHook(uintptr_t gameBase) {",
                        "void War3HookRender::Install(uintptr_t gameBase) {")
        self.assertIn("if (installed)", early)
        self.assertIn("return true;", early)
        self.assertIn("&g_trampolineWorldRenderScene", early)

    def test_scene_before_activation_only_records_the_wish(self):
        scene = between(RENDER, "int __fastcall Hook_WorldRenderScene(",
                        "int __fastcall Hook_SceneSubmitBatch(")
        branch = between(scene, "if (!g_war3_runtime_activated.load(std::memory_order_acquire)) {",
                         "War3RenderState::OnWorldRenderSceneEnter();")
        native = branch.index("result = native(thisPtr, edx);")
        wish = branch.index("NoteWar3WorldSceneBeforeActivation();")
        self.assertLess(native, wish)
        self.assertIn("WorldSceneReadyForActivation(thisPtr)", branch)
        # The scene is stamped as live, so runner entries right after a cold load
        # are not taken for a map change (sandbox 12-17: six session resets).
        stamp = branch.index("War3RenderState::NoteWorldRenderSceneDrawnBeforeActivation();")
        self.assertLess(native, stamp)
        self.assertLess(stamp, wish)
        state = read("src/d3d9/war3/render/war3_render_state.cpp")
        note = between(state, "void War3RenderState::NoteWorldRenderSceneDrawnBeforeActivation() {", "}")
        self.assertIn("g_lastWorldRenderSceneFrameStamp.store(", note)
        self.assertNotIn("g_worldRenderScene", note)
        # Activation never happens inside the world scene.
        self.assertNotIn("ActivateWar3Runtime", RENDER)
        self.assertNotIn("SetDeviceWorldLightingScope", branch)
        ready = between(RENDER, "static bool WorldSceneReadyForActivation(void *worldFrame) {",
                        "int __fastcall Hook_WorldRenderScene(")
        for fact in ("worldFrameVisible", "offsetof(World, camera)", ".gameWar3",
                     "offsetof(CGameWar3, game_state)"):
            self.assertIn(fact, ready)

    def test_frame_boundary_activation_is_guarded(self):
        self.assertIn("void NoteWar3WorldSceneBeforeActivation();", HOOK_H)
        self.assertIn("void ActivateWar3RuntimeAtFrameBoundary();", HOOK_H)
        boundary = between(HOOK, "void ActivateWar3RuntimeAtFrameBoundary() {",
                           "void ActivateWar3Runtime(uintptr_t gameBase, const char *source) {")
        consume = boundary.index("s_worldSceneActivationWanted.exchange(false")
        first = boundary.index("if (g_war3_runtime_activated.load(std::memory_order_acquire))")
        gap = boundary.index("if (gap < kWorldSceneActivationGapFrames)\n    return;")
        activate = boundary.index('ActivateWar3Runtime(gameBase, "WorldSceneAtFrameBoundary");')
        gate = boundary.index("ObserveWar3MainRunnerComplete();")
        self.assertLess(consume, first)
        self.assertLess(first, gap)
        self.assertLess(gap, activate)
        self.assertLess(activate, gate)
        # Active again: the gap starts over, so the tail frames of the next
        # game that ends cannot re-activate the runtime for it.
        self.assertIn("s_framesWithoutWorldBeforeActivation.store(0u", boundary[first:gap])
        self.assertIn("static constexpr uint32_t kWorldSceneActivationGapFrames = 8u;", HOOK)
        # The guard MainRunner shares: whoever comes first activates.
        runtime = between(HOOK, "void ActivateWar3Runtime(uintptr_t gameBase, const char *source) {",
                          "void TryInstallShadowHooksEarly(")
        self.assertIn("g_war3_runtime_activated.compare_exchange_strong(expected, true)", runtime)

    def test_game_exit_drops_a_stale_wish(self):
        reset = between(HOOK, "void ResetWar3RuntimeState() {", "bool ValidateGameModule(")
        self.assertIn("s_worldSceneActivationWanted.store(false", reset)
        self.assertLess(reset.index("s_worldSceneActivationWanted.store(false"),
                        reset.index("g_war3_runtime_activated.store(false"))

    def test_in_process_boundary_is_after_the_swap_chain_present(self):
        present = between(DEVICE, "HRESULT STDMETHODCALLTYPE D3D9DeviceEx::PresentEx(",
                          "HRESULT STDMETHODCALLTYPE D3D9DeviceEx::GetDisplayModeEx(")
        swap = present.index("const HRESULT presentResult = m_implicitSwapchain->Present(")
        activate = present.index("ActivateWar3RuntimeAtFrameBoundary();")
        self.assertLess(swap, activate)
        self.assertLess(activate, present.index("return presentResult;"))
        self.assertNotIn("return m_implicitSwapchain->Present(", present)

    def test_proxy_boundary_is_last_in_the_present_observer(self):
        observe = between(SERVICES, "void ObservePresent(IDirect3DDevice9* device) {",
                          "void ObserveResized(")
        self.assertIn('#include "../../d3d9_war3_hook.h"', SERVICES)
        activate = observe.index("ActivateWar3RuntimeAtFrameBoundary();")
        self.assertLess(observe.index("FramePresent(device);"), activate)
        self.assertLess(observe.index("render::ExecBatchProcessor::ResetFrameCaches();"), activate)
        tail = observe[activate + len("ActivateWar3RuntimeAtFrameBoundary();"):].strip()
        self.assertEqual(tail, "}")


if __name__ == "__main__":
    unittest.main()
