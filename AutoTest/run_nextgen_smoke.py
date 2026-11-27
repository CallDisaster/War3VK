"""Isolated f8 + x64 cinema smoke. The probe owns its private desktop and game copy."""
import argparse
import hashlib
import json
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOCK = Path(r"D:\tmp\AppData\Administrator\Local\Temp\claude\a66d1abe2490ff62\0261171f-6707-49c0-8309-6ba7b932d19e\scratchpad\locks\lock.py")
BASE = ROOT / "AutoTest/artifacts/nextgen_smoke"
HOST = ROOT / "build64_render_host_f16_20261119_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe"
FRONT = ROOT / "AutoTest/artifacts/v13000-final-20261121b-weather-proxy/wv130/proxy/front.dll"
PRODUCT = Path(r"E:\WarVK-Builds\v1.30.00-release-20261121\build32-product\src\d3d9\d3d9.dll")


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")

def add_file_assets(case):
    """Exercise external glTF + PNG, GLB image buffer views and repeated instances on the GPU."""
    from PIL import Image
    normal=case/"relief.png"
    im=Image.new("RGB",(8,8))
    im.putdata([(162 if x%4<2 else 93,145 if y%4<2 else 112,249) for y in range(8) for x in range(8)])
    im.save(normal)
    vertices=b"".join(struct.pack("<5f",*v) for v in [
        (-45,0,0,0,1),(45,0,0,1,1),(45,0,135,1,0),(-45,0,135,0,0)])
    indices=struct.pack("<6H",0,1,2,0,2,3)
    geometry=vertices+indices
    (case/"relief.bin").write_bytes(geometry)
    doc={"asset":{"version":"2.0"},"buffers":[{"byteLength":len(geometry),"uri":"relief.bin"}],
        "bufferViews":[{"buffer":0,"byteLength":len(vertices),"byteStride":20},
                       {"buffer":0,"byteOffset":len(vertices),"byteLength":len(indices)}],
        "accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[-45,0,0],"max":[45,0,135]},
                     {"bufferView":0,"byteOffset":12,"componentType":5126,"count":4,"type":"VEC2"},
                     {"bufferView":1,"componentType":5123,"count":6,"type":"SCALAR"}],
        "images":[{"uri":"relief.png"}],"textures":[{"source":0}],
        "materials":[{"normalTexture":{"index":0},"doubleSided":True,
                      "pbrMetallicRoughness":{"baseColorFactor":[.34,.58,.78,1],"metallicFactor":.25,"roughnessFactor":.43}}],
        "meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2,"material":0}]}],
        "nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0}
    write_json(case/"relief.gltf",doc)
    png=normal.read_bytes()
    raw=geometry+png
    doc["buffers"]=[{"byteLength":len(raw)}]
    doc["bufferViews"].append({"buffer":0,"byteOffset":len(geometry),"byteLength":len(png)})
    doc["images"]=[{"bufferView":2,"mimeType":"image/png"}]
    header=json.dumps(doc,separators=(",",":")).encode()
    header+=b" "*(-len(header)%4)
    raw+=b"\0"*(-len(raw)%4)
    chunks=struct.pack("<II",len(header),0x4e4f534a)+header+struct.pack("<II",len(raw),0x004e4942)+raw
    (case/"relief.glb").write_bytes(struct.pack("<III",0x46546c67,2,12+len(chunks))+chunks)
    scene=json.loads((case/"cinematic_scene.json").read_text())
    scene["assets"]=[{"id":ext,"path":"relief."+ext,"upAxis":"Z"} for ext in ("gltf","glb")]
    scene["instances"]=[{"asset":ext,"pos":[x,-265,660]} for ext,x in (("gltf",-435),("glb",510),("glb",625))]
    write_json(case/"cinematic_scene.json",scene)

def exercise_reload(case, child):
    """Edit private copies after capture. The forwarding host must survive both errors."""
    def wait_for(predicate, label):
        until=time.monotonic()+95
        while not predicate():
            if child.poll() is not None or time.monotonic()>=until:
                raise RuntimeError(f"missing reload evidence: {label}")
            time.sleep(.15)

    def logged(message):
        return any(message in log.read_text(encoding="utf8",errors="replace")
                   for log in (case/"probe").glob("host.log*"))

    wait_for(lambda:(case/"frames/frame_000003.png").exists(),"frame 3")
    cfg=case/"cinematic_config.json"
    original=cfg.read_bytes()
    cfg.write_bytes(b'{"enabled":')
    wait_for(lambda:logged("Cinema reload:"),"JSON error")
    cfg.write_bytes(original)
    wait_for(lambda:logged("Cinema accepted config revision"),"JSON recovery")
    shader=case/"shaders/war3_cinematic_grade.frag"
    original=shader.read_bytes()
    shader.write_bytes(original+b"\ninvalid_shader_test;\n")
    wait_for(lambda:logged("Cinema retained war3_cinematic_grade.frag") and logged("ERROR:"),"compiler diagnostic")
    shader.write_bytes(original+b"\n// Same interface, new source revision.\n")
    wait_for(lambda:logged("Cinema reloaded war3_cinematic_grade.frag"),"live shader replacement")
    water=case/"shaders/war3_water_in_place.frag.in"
    water.write_bytes(water.read_bytes()+b"\n// Verify the inherited fixed-function shader layout.\n")
    wait_for(lambda:logged("Cinema reloaded war3_water_in_place.frag.in"),"live Water v4 variant replacement")
    (case/"reload-proof.txt").write_text("JSON rejected and recovered\nGLSL compiler error retained previous shader; valid edit registered\nWater v4 cinematic shader replaced live\n")


def verify_case(case,case_name):
    receipt=json.loads((case/"probe/receipt.json").read_text(encoding="utf-8"))
    host=receipt["host"]
    effects=json.loads(host["statistics"]["scene-effects-host"])
    # The generic receipt truncates long host statistics for display. Parse the authoritative line.
    host_log=(case/"probe"/host["log"]).read_text(encoding="utf-8",errors="replace")
    shadow_line=next(line for line in host_log.splitlines() if line.startswith("D3D9 shadow-host: "))
    shadows=json.loads(shadow_line.split(": ",1)[1])
    assert receipt["ok"] and receipt["checks"]["gameReady"] and all(receipt["checks"].values())
    assert effects["beforeUiRuns"]>0 and shadows["receiverDraws"]>0
    if case_name=="froxel":
        assert shadows["last"]["volumetric"] and shadows["last"]["volumetricComposite"]
    assert host["summary"]["rejected"]==0 and host["summary"]["liveResources"]==0
    if case_name=="off":
        assert "Cinema enabled:" not in host_log and not (case/"frames").exists()
    else:
        casters=6 if case_name=="material" else 3
        assert f"accepted={casters} masked=1 refused=0" in host_log
    if case_name != "off":
        from PIL import Image, ImageStat
        manifest = json.loads((case / "frames/capture_manifest.json").read_text())
        assert manifest["complete"] and manifest["beforeUi"] and len(manifest["frames"]) == 3
        for i, frame in enumerate(manifest["frames"]):
            assert abs(frame["t"] - (102 + i / 60)) < 1e-9
            assert frame["finiteComponents"] > 100_000
            path = case / "frames" / frame["file"]
            with Image.open(path) as png:
                assert png.format == "PNG" and png.size == (frame["width"],frame["height"])
                assert max(ImageStat.Stat(png.convert("RGB")).stddev) > 6
            print(path, hashlib.sha256(path.read_bytes()).hexdigest())
    print("PASS", case_name, case)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=("off", "on", "no-clouds", "flat-normal", "froxel", "material"))
    parser.add_argument("run", type=int)
    parser.add_argument("--host", type=Path, default=HOST)
    parser.add_argument("--proxy", type=Path, default=FRONT)
    parser.add_argument("--product", type=Path, default=PRODUCT)
    parser.add_argument("--lock", type=Path, default=LOCK)
    parser.add_argument("--exercise-reload", action="store_true")
    parser.add_argument("--verify-only", action="store_true",help="Check an existing probe receipt and its original images")
    args = parser.parse_args()
    short = {"off":"off", "on":"on", "no-clouds":"clear", "flat-normal":"flat", "froxel":"froxel", "material":"material"}[args.case]
    case = BASE / f"{short}-{args.run:02}"
    if args.verify_only:
        verify_case(case,args.case)
        return
    case.mkdir(parents=True)
    cmd = [sys.executable, str(ROOT / "AutoTest/run_x64_game_proxy_probe.py"),
           "--proxy", str(args.proxy), "--host", str(args.host), "--product-dll", str(args.product),
           "--output", str(case / "probe"), "--instance-id", f"ng{short}{args.run:02}",
           "--profile", "product-async-delta", "--env", "WARVK_D3D9_EVIDENCE=0",
           "--seconds", "90", "--timeout-seconds", "175", "--dump-every", "512" if args.case=="froxel" else "3000", "--png-scale", "2"]
    if args.case != "off":
        config = case / "cinematic_config.json"
        write_json(config, {"enabled": True, "scene": "cinematic_scene.json", "timeline": "cinematic_timeline.json",
            "sun": {"elevationDeg": 2.5, "azimuthDeg": 90, "intensity": 10},
            "clouds": {"enabled": args.case != "no-clouds", "baseZ": 260, "topZ": 580, "coverage": 0.71,
                       "density": 1.15, "primarySteps": 56, "lightSteps": 6, "noiseScale": 0.0011,
                       "warmScatterTint": [1,0.21,0.07], "warmScatterDepthStrength": 1,
                       "cirrusCoverage": 0.42},
            "camera": {"enabled": True, "eye": [0, -1050, 825], "target": [0, 800, 760], "fovDeg": 54},
            "grade": {"tonemap": "aces", "letterboxAspect": 2.39},
            "capture": {"enabled": True, "outputDir": "frames", "warmupFrames": 4, "startTime": 102,
                        "fps": 60, "maxFrames": 3, "beforeUi": True, "verifyFinite": True}})
        write_json(case / "cinematic_scene.json", {"proceduralTestScene": True, "proceduralOrigin":[0,-265,645],
                                                  "proceduralNormalStrength":0 if args.case=="flat-normal" else 1})
        write_json(case / "cinematic_timeline.json", [{"t": 102, "sun": {"elevationDeg": 2.5}}])
        if args.case=="material":
            add_file_assets(case)
            write_json(case/"cinematic_timeline.json",[{"t":102,"sun":{"azimuthDeg":225,"elevationDeg":18,"intensity":7}}])
        if args.case=="froxel":
            settings=json.loads(config.read_text())
            settings["camera"]["enabled"]=False
            settings["hideUiOverlay"]=True
            settings["clouds"].update(fullRes=True,primarySteps=64,lightSteps=6)
            settings["volumetric"]={"overrideEnabled":True,"intensity":1.15,"density":0.25,"anisotropy":0.12,"tint":[1,.82,.65]}
            settings["grade"]["tonemap"]="agx"
            write_json(config,settings)
        if args.exercise_reload:
            shutil.copytree(ROOT/"subprojects/war3fx/shaders",case/"shaders")
            settings=json.loads(config.read_text())
            settings.update(shaderHotReload=True,shaderSourceDir="shaders",
                            glslangValidator=shutil.which("glslangValidator") or "E:/Dev/Vulkan SDK/Bin/glslangValidator.exe")
            write_json(config,settings)
        cmd += ["--env", f"WARVK_CINEMATIC_CONFIG={config}"]
    lock = [sys.executable, str(args.lock)]
    subprocess.run([*lock, "acquire", "game", "astra-gurre", "600"], check=True)
    try:
        with (case / "probe-console.log").open("w", encoding="utf-8") as log:
            with subprocess.Popen(cmd,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT) as result:
                if args.exercise_reload:
                    exercise_reload(case,result)
                result.wait()
        if result.returncode:
            raise RuntimeError(f"probe exit {result.returncode}, see {case / 'probe-console.log'}")
        verify_case(case,args.case)
    finally:
        subprocess.run([*lock, "release", "game", "astra-gurre"], check=True)


if __name__ == "__main__":
    main()
