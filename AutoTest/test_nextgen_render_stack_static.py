"""Compile the x64 cinematic shaders and inspect their actual SPIR-V descriptors and matrix ABI."""
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FX = ROOT / "subprojects/war3fx/shaders"
HOST = ROOT / "tools/render_host/dxvk_core"
NG = HOST / "nextgen"
FRAME = ["viewProj", "invViewProj", "previousViewProj", "eyeTime", "viewport", "depthRange",
         "sun", "sunTint", "moon", "night", "atmosphere", "altitude", "aerial", "cloudLayer",
         "cloudWind", "cloudTint", "cloudShadow", "cloudPhase", "cloudQuality", "valley", "cirrus",
         "grade", "film", "lift", "gamma", "gain"]
BINDINGS = {
    "war3_sky_transmittance.comp": {0, 8},
    "war3_sky_multiscatter.comp": {0, 4, 8, 15},
    "war3_sky_view.comp": {0, 4, 5, 8, 15},
    "war3_sky_composite.frag": {0, 1, 2, 4, 6, 15},
    "war3_cloud_noise_gen.comp": {8, 9, 10},
    "war3_volumetric_clouds.comp": {0, 2, 3, 4, 5, 6, 7, 8, 9, 15},
    "war3_volumetric_clouds_temporal.comp": {0, 1, 2, 3, 8, 15},
    "war3_volumetric_clouds_composite.frag": {0, 1, 2, 3, 15},
    "war3_cinematic_grade.frag": {0, 1, 15},
    "war3_gltf_pbr.vert": {0},
    "war3_gltf_pbr.frag": {0, 1, 4, 6, 9, 10, 11, 12, 13, 15},
    "war3_gltf_shadow.vert": {0},
    "war3_gltf_shadow.frag": {0, 1, 9, 15},
    # 1.31.00: the product sky (game sky) shares the nextgen shader list.
    "warvk_game_sky.frag": {0, 1, 2, 3, 4, 5, 6, 7, 15},
    "warvk_game_sky_bank.comp": {8},
}


def string(words):
    return struct.pack(f"<{len(words)}I", *words).split(b"\0", 1)[0].decode()


def interface(path):
    data = path.read_bytes()
    words = struct.unpack(f"<{len(data)//4}I", data)
    assert words[0] == 0x07230203
    i = 5
    names, members, bindings, sets = {}, {}, set(), set()
    while i < len(words):
        count, op = words[i] >> 16, words[i] & 65535
        assert count and i + count <= len(words)
        ins = words[i + 1:i + count]
        if op == 5:
            names[ins[0]] = string(ins[1:])
        elif op == 6:
            members.setdefault((ins[0], ins[1]), {})["name"] = string(ins[2:])
        elif op == 72:
            members.setdefault((ins[0], ins[1]), {})[ins[2]] = ins[3:]
        elif op == 71 and ins[1] == 33:
            bindings.add(ins[2])
        elif op == 71 and ins[1] == 34:
            sets.add(ins[2])
        i += count
    return bindings, sets, names, members


class Nextgen(unittest.TestCase):
    def test_registered_shaders_compile_validate_and_match_host_abi(self):
        compiler, validator = shutil.which("glslangValidator"), shutil.which("spirv-val")
        self.assertTrue(compiler and validator, "Vulkan SDK Bin must be on PATH")
        meson = (FX.parent / "meson.build").read_text(encoding="utf-8").split("war3fx_nextgen_shaders =")[1]
        self.assertEqual(set(re.findall(r"'shaders/([^']+)'", meson)), set(BINDINGS))
        with tempfile.TemporaryDirectory() as tmp:
            for filename, expected in BINDINGS.items():
                with self.subTest(shader=filename):
                    out = Path(tmp) / "shader.spv"
                    subprocess.run([compiler, "--quiet", "-V", "--target-env", "vulkan1.3", f"-I{FX}",
                                    str(FX / filename), "-o", str(out)], check=True, capture_output=True)
                    subprocess.run([validator, "--target-env", "vulkan1.3", str(out)], check=True, capture_output=True)
                    bindings, sets, names, members = interface(out)
                    self.assertEqual(bindings, expected)
                    self.assertEqual(sets, {0,1} if 15 in expected else {0})
                    for block, name in names.items():
                        if name == "CinemaFrame":
                            for i, field in enumerate(FRAME):
                                member = members[block, i]
                                offset = i * 64 if i < 3 else 192 + (i - 3) * 16
                                self.assertEqual((member["name"], member[35]), (field, (offset,)))
                                if i < 3:
                                    self.assertIn(4, member)  # RowMajor
                                    self.assertEqual(member[7], (16,))  # MatrixStride
                        if name == "GltfMaterial":
                            self.assertEqual([members[block, i][35][0] for i in range(7)], [0,16,32,48,64,80,208])

    def test_off_discovery_and_pipeline_order(self):
        source = (NG / "nextgen_runtime.cpp").read_text(encoding="utf-8")
        # Discovery returns no config when there is no file or it is off; the backend builds
        # the runtime only from a config (and never with the product sky on).
        entry = source.split("NextGenRuntime::openConfig(")[1].split("void NextGenRuntime::beginFrame")[0]
        self.assertLess(entry.index("if (path.empty()) return"), entry.index("loadConfig("))
        self.assertLess(entry.index("if (!cfg.enabled) return"), entry.index("return cfg;"))
        backend = (HOST / "d3d9_backend.cpp").read_text(encoding="utf-8")
        self.assertIn("auto cinemaConfig=owner.productSky.enabled ? std::nullopt : cinema::NextGenRuntime::openConfig(windowProcessId);", backend)
        build = backend.index("owner.cinema=std::make_unique<cinema::NextGenRuntime>(std::move(*cinemaConfig)")
        self.assertEqual(backend.count("std::make_unique<cinema::NextGenRuntime>("), 1)
        self.assertLess(backend.rindex("if(cinemaConfig){", 0, build), build)
        self.assertLess(backend.index("cinema::NextGenRuntime::openConfig("), build)
        self.assertLess(backend.index("->preWater("), backend.index("owner.water->bind("))
        before = backend.split("BeforeUiOutcome D3D9Backend::runBeforeUi")[1]
        markers = ["->preWater(", "owner.shadow->run(", "owner.beforeUi->run(", "cinematic->grade(",
                   "copyImageToBuffer(", "owner.settle(", "director.writeFrame("]
        self.assertEqual(sorted(markers, key=before.index), markers)
        shadow = (HOST / "shadow_before_ui.cpp").read_text(encoding="utf-8")
        markers = ["->gltf.renderShadowCasters(", "fx::SealShadowScene(", "m_state->pass->Run(",
                   "cinematic->compose(", "m_state->volumetric->Run("]
        self.assertEqual(sorted(markers, key=shadow.index), markers)

    def test_release_water_has_no_extra_descriptor(self):
        ff = ROOT / "src/d3d9/shaders"
        stock = (ff / "d3d9_fixed_function_frag.frag").read_text(encoding="utf-8").replace("void main()", "void gameFixedFunction()")
        template = (FX / "war3_water_in_place.frag.in").read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "water.frag"
            source.write_text(template.replace("@FIXED_FUNCTION@",stock), encoding="utf-8")
            layouts = []
            for flags in ([],["-DWARVK_CINEMATIC_SKY=1"]):
                out = Path(tmp) / "water.spv"
                subprocess.run(["glslangValidator","--quiet","-V","--target-env","vulkan1.3",f"-I{ff}",f"-I{FX}",
                                *flags,str(source),"-o",str(out)],check=True,capture_output=True)
                layouts.append(interface(out)[0])
            self.assertFalse({35,36,37} & layouts[0])
            self.assertEqual(layouts[1]-layouts[0],{35,36,37})


if __name__ == "__main__":
    unittest.main()
