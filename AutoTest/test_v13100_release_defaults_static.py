"""1.31 player defaults (source contracts only).

On by default: the oblique CSM fit down to a 2 degree sun, the enlarged geoset rings and the
x64 host's deferred depth-only clear (KK shadows).
PCSS: on in 1.31.00/1.31.01, off since 1.31.02 (PCF; players found the default too soft). With
it on the penumbra is world-scale and its softness is the player's Shadows.PcssSoftness.
Off by default: the KK depth and big-texture diagnostics (WarVK\\x64\\diag.txt or
WarVK_EvidenceStart.cmd diag turn them on), the physical sky and the editor live link.
The player package carries no diag.txt.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(relative):
    return (ROOT / relative).read_text(encoding="utf-8").replace("\r\n", "\n")


class ShadowDefaultTests(unittest.TestCase):
    def test_oblique_fit_is_on_down_to_two_degrees(self):
        csm = read("src/d3d9/d3d9_war3_csm.cpp")
        self.assertIn('env::getEnvVar("WARVK_CSM_OBLIQUE");\n    return v.empty() || std::atoi(v.c_str()) > 0;', csm)
        self.assertIn("float deg = v.empty() ? 2.0f : float(std::atof(v.c_str()));", csm)
        self.assertIn("if (!(std::isfinite(deg) && deg >= 2.0f && deg <= 45.0f))\n      deg = 2.0f;", csm)

    def test_pcss_is_off_and_its_softness_is_a_player_setting(self):
        settings = read("src/d3d9/d3d9_war3_settings.h")
        self.assertIn("bool pcssEnabled = false;", settings)
        self.assertNotIn("bool pcssEnabled = true;", settings)
        self.assertIn("float pcssLightAngle = 1.0f;", settings)
        self.assertIn("return std::isfinite(degrees) ? std::clamp(degrees, 0.25f, 3.0f) : 1.0f;", settings)
        scene = read("src/d3d9/war3/effects/war3_shadow_scene.h")
        self.assertIn("B(pcssEnabled, shadows.pcssEnabled, 0)", scene)
        self.assertIn("F(pcssLightAngle, shadows.pcssLightAngle, 1.0f)", scene)
        player = read("src/d3d9/war3/platform/war3_player_settings.cpp")
        self.assertIn('F_BOOL("Shadows.Pcss", shadows.pcssEnabled),', player)
        self.assertIn('F("Shadows.PcssSoftness", shadows.pcssLightAngle, 0.25, 3),', player)
        shadow = read("src/d3d9/d3d9_war3_shadow.cpp")
        # The setting gives the angle unless WARVK_PCSS_LIGHT_ANGLE does; search, min and
        # max are world units at 1 degree, and search and max grow with the angle.
        self.assertIn("std::array<float, 4> v = {-1.0f, 12.0f, 0.75f, 16.0f}; // v[0] < 0: the setting", shadow)
        self.assertIn(": PcssLightAngleFromSetting(settings->shadows.pcssLightAngle);", shadow)
        self.assertIn("w.search = std::clamp(search1 * degrees, 0.5f, 128.0f);", settings)
        self.assertIn("w.maxRadius = std::clamp(max1 * degrees, std::max(min1, 0.5f), 128.0f);", settings)
        panel = read("src/d3d9/war3/ui/war3_imgui.cpp")
        self.assertIn('ImGui::SliderFloat("软阴影程度", &settings.shadows.pcssLightAngle,', panel)


class GameDefaultTests(unittest.TestCase):
    def test_large_geosets_are_on_unless_zero(self):
        rings = read("src/d3d9/war3/game/war3_geoset_rings.cpp")
        self.assertIn("return !(GetEnvironmentVariableW(L\"WARVK_LARGE_GEOSETS\",value,2)==1 && value[0]==L'0');",
                      rings)

    def test_live_link_is_off_unless_asked_for(self):
        link = read("src/d3d9/war3/tools/war3_live_transport.cpp")
        self.assertIn('if (const char* env = std::getenv("WARVK_LIVELINK")) return std::strcmp(env, "1") == 0;', link)
        self.assertIn('GetPrivateProfileIntW(L"Dev", L"LiveLink", 0,', link)

    def test_physical_sky_is_off(self):
        sky = read("src/d3d9/war3/effects/war3_game_sky.h")
        self.assertIn("struct Options { bool enabled=false, clouds=false, volumetric=false; };", sky)
        self.assertIn('if (key=="physicalSky.enabled") result.enabled=value=="1" || value=="true";', sky)


class HostDefaultTests(unittest.TestCase):
    def test_depth_only_clear_waits_for_the_shadows_unless_zero(self):
        host = read("tools/render_host/dxvk_core/d3d9_host_main.cpp")
        self.assertIn('const bool enabled=Env("WARVK_D3D9_HOST_DEFER_DEPTH_CLEAR",true);', host)
        self.assertIn('const bool testInject=Env("WARVK_D3D9_HOST_TEST_DEPTH_CLEAR_AFTER_WORLD",false);', host)

    def test_kk_diagnostics_are_off_unless_asked_for(self):
        host = read("tools/render_host/dxvk_core/d3d9_host_main.cpp")
        self.assertIn("return v&&*v&&!(v[0]=='0'&&!v[1]);}", host)
        self.assertIn('const bool enabled=EnvOn("WARVK_D3D9_HOST_DIAG_DEPTH");', host)
        self.assertIn('const bool enabled=DepthDiag::EnvOn("WARVK_D3D9_HOST_DIAG_BIGTEX");', host)
        auto = read("src/d3d9/war3/platform/war3_proxy_auto.cpp")
        table = auto.split("const wchar_t* const kSettings[][2] = {", 1)[1].split("};", 1)[0]
        self.assertNotIn("DIAG", table)
        self.assertIn('if (IsFile(kit + L"\\\\diag.txt")) {\n'
                      '    SetIfUnset(L"WARVK_D3D9_HOST_DIAG_DEPTH", L"1");\n'
                      '    SetIfUnset(L"WARVK_D3D9_HOST_DIAG_BIGTEX", L"1");\n  }', auto)

    def test_player_package_has_no_diag_file(self):
        import sys
        sys.path.insert(0, str(ROOT / "AutoTest"))
        import package_v122_release as package
        names = set(package.PLAYER) | set(package.PLAYER_SOURCES) | set(package.PLAYER_SOURCES.values())
        self.assertFalse([name for name in names if name.lower().endswith("diag.txt")])
        self.assertFalse((ROOT / "tools/player/x64/diag.txt").exists())
        self.assertFalse((ROOT / "tools/player/diag.txt").exists())


if __name__ == "__main__":
    unittest.main()
