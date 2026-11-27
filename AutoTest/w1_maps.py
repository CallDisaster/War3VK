"""Create checked Sonne camera test maps from the existing S3 choreography."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from rt_stage_e2 import available
from w1_build import OUTPUT, ROOT

SOURCE = Path("D:/Video/GurreLieder_Cinema/claude/sonne_maps/r2/sonne_gu.w3x")
S3 = Path("D:/tmp/AppData/Administrator/Local/Temp/claude/a66d1abe2490ff62/"
          "7f8b45fd-f5f4-4c42-ab52-fb3f2e6fe281/scratchpad/sonne/s3")
STAGING = ROOT / "AutoTest/artifacts/v122_visual_api_20260914"
MAPS = OUTPUT / "maps"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("arms", nargs="+", choices=["stock", "4", "10", "25", "highz", "line", "line-wide", "echo"])
    args = parser.parse_args()
    MAPS.mkdir(parents=True, exist_ok=True)
    STAGING.mkdir(parents=True, exist_ok=True)
    for arm in args.arms:
        available()
        source = SOURCE if arm != "echo" else Path("E:/Work/War3_AutoTestSandbox/Maps/FrozenThrone/(2)EchoIsles.w3x")
        if arm == "line-wide":
            source = MAPS / "w1-sonne-line.w3x"
        out = MAPS / ("w1-echo.w3x" if arm == "echo" else "w1-sonne-" + arm + ".w3x")
        if out.exists():
            receipt = json.loads(out.with_suffix(".json").read_text(encoding="utf-8"))
            if (receipt["input_sha256"] != digest(source) or receipt["arm"] != arm or
                    receipt["output_sha256"] != digest(out)):
                raise RuntimeError(f"existing map differs from its receipt: {out}")
            print("verified", out)
            continue
        if arm == "line-wide":
            with tempfile.TemporaryDirectory(prefix="w1-", dir=STAGING) as temp:
                stage = Path(temp)
                subprocess.run(["C:/Windows/SysWOW64/WindowsPowerShell/v1.0/powershell.exe", "-NoProfile",
                                "-ExecutionPolicy", "Bypass", "-File", str(ROOT/"AutoTest/w1_ring_bounds.ps1"),
                                "-Stage", str(stage)], check=True)
                if (stage/"line.j").read_bytes() != source.with_suffix(".j").read_bytes():
                    raise RuntimeError("line control script differs")
                receipt = {"arm":arm, "input":str(source), "input_sha256":digest(source),
                           "output_sha256":digest(stage/out.name),
                           "models":json.loads((stage/"bounds.json").read_text(encoding="utf-8-sig"))}
                shutil.copyfile(stage/out.name, out)
                out.with_suffix(".json").write_text(json.dumps(receipt, indent=2), encoding="utf-8")
            print(out, receipt["output_sha256"])
            continue
        scene_name = {"highz":"scene_s3e", "line":"scene_line"}.get(arm, "scene_gu")
        scene = (S3 / (scene_name + ".j")).read_text(encoding="utf-8")
        scene = scene.replace("    call SetCameraBoundsToRect(GetWorldBounds())\n", "")
        if arm == "echo":
            scene = ("function W1Restart takes nothing returns nothing\n"
                     "    call RestartGame(false)\nendfunction\n"
                     "function WarVKS3Start takes nothing returns nothing\n"
                     "    call TimerStart(CreateTimer(), 40.0, false, function W1Restart)\nendfunction\n")
        # A map author places this line in init. Here it is injected directly
        # into main, after InitBlizzard and before the first S3 camera timer.
        with tempfile.TemporaryDirectory(prefix="w1-", dir=STAGING) as temp:
            stage = Path(temp)
            generator = (S3 / "make_s3_map.py").read_text(encoding="utf-8")
            if arm not in ("stock", "echo"):
                anchor = "    call TimerStart(CreateTimer(), 2.0, false, function WarVKS3Start)"
                assert generator.count(anchor) == 1
                near = arm if arm in ("4", "10", "25") else "100"
                generator = generator.replace(anchor,
                    f'    call Preloader("warvk:v1;camera.setLimits;r:300000;r:{near}")\\n' + anchor)
            (stage / "scene.j").write_text(scene, encoding="utf-8")
            (stage / "build_map.py").write_text(generator, encoding="utf-8")
            target = stage / out.name
            subprocess.run([sys.executable, "-B", str(stage / "build_map.py"), str(source),
                            str(stage / "scene.j"), str(target)], check=True)
            shutil.copyfile(target.with_suffix(".j"), out.with_suffix(".j"))
            shutil.copyfile(target, out)
        receipt = {"input": str(source), "input_sha256": digest(source), "output_sha256": digest(out),
                   "views": None if arm == "echo" else str(S3 / (scene_name + ".j")), "arm": arm, "bytes": out.stat().st_size}
        out.with_suffix(".json").write_text(json.dumps(receipt, indent=2), encoding="utf-8")
        print(out, receipt["output_sha256"])


if __name__ == "__main__":
    main()
