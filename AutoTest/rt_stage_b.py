"""Leased build and no-game device/film fixture runs for stage B (Windows)."""
import argparse
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / "AutoTest/artifacts/rt_stage_b"
BUILD = ROOT / "build64_render_host_rt_20261123_a"
HOST = BUILD / "tools/render_host/dxvk_core/warvk-rt-device-test.exe"
SDK = Path("E:/Dev/Vulkan SDK/Bin")
LLVM = Path("E:/Dev/Toolchains/warvk-rh0-llvm-mingw-20260616/portable/llvm-mingw-20260616-ucrt-x86_64/bin")


MISSING = ("VK_KHR_acceleration_structure", "VK_KHR_deferred_host_operations",
                "VK_KHR_ray_query", "bufferDeviceAddress", "accelerationStructure", "rayQuery", "computeQueue",
                "vertexFormat", "limits", "dispatch", "create")


def check_accounting(receipt):
    # One BLAS, one TLAS, eight buffers and seven pipeline/descriptor/timer objects.
    handles = dict.fromkeys(("vertices", "instances", "materials", "rays", "results", "scratch"), 2)
    handles.update(blas=3, tlas=3)
    handles.update(dict.fromkeys(("descriptor_layout", "descriptor_pool", "descriptor_set",
                                 "pipeline_layout", "shader", "pipeline", "timestamps"), 1))
    resources = receipt["resources"]
    if resources.keys() != handles.keys():
        raise ValueError("missing or unexpected resource kind")
    for name, n in handles.items():
        row = resources[name]
        if row["created"] != n or row["destroyed"] != n or row["driver_host_live_bytes"] != 0:
            raise ValueError("resource lifetime differs for " + name)
    allocated = sum(r["allocation_bytes"] for r in resources.values())
    if not allocated or receipt["live_device_bytes"] or receipt["peak_device_bytes"] != allocated:
        raise ValueError("unbalanced allocation bytes on the single dispatch")
    for name in ("cpu_ms", "gpu_ms"):
        values = receipt[name]
        if len(values) != 3 or not all(math.isfinite(v) and v >= 0 for v in values):
            raise ValueError("invalid BLAS, TLAS or dispatch times in " + name)


def run_case(args, env, check_pause, deadline):
    if not args.name or Path(args.name).name != args.name or args.name in (".", ".."):
        raise ValueError("name must be one directory component")
    folder = ART / args.name
    folder.mkdir()
    env.update(WARVK_RT_DEVICE=str(int(args.enable)), WARVK_RT_MEASURE=str(int(args.measure)),
               DXVK_LOG_PATH=str(folder), DXVK_SHADER_CACHE_PATH=str(folder))
    if getattr(args, "unset", False):
        env.pop("WARVK_RT_DEVICE", None)
        env.pop("WARVK_RT_MEASURE", None)
    timeout = max(0,deadline-time.monotonic())
    if args.action == "audit" or getattr(args, "audit", False):
        env.update(VK_INSTANCE_LAYERS="VK_LAYER_LUNARG_api_dump", VK_LAYER_PATH=str(SDK),
                   VK_APIDUMP_LOG_FILENAME=str(folder / "api.txt"), VK_APIDUMP_NO_ADDR="true",
                   VK_APIDUMP_DETAILED="true")
    if args.action == "device":
        cmd = [str(HOST), "--rt-device-test", args.missing or "none"]
        cfg = folder / "dxvk.conf"
        if args.descriptor == "sets":
            cfg.write_text("dxvk.enableDescriptorBuffer = False\n", encoding="utf8")
            env["DXVK_CONFIG_FILE"] = str(cfg)
        if args.validation:
            settings = folder / "vk_layer_settings.txt"
            settings.write_text("khronos_validation.validate_sync = true\n", encoding="ascii")
            env["VK_LAYER_SETTINGS_PATH"] = str(settings)
            env.update(DXVK_DEBUG="validation", VK_LAYER_PATH=str(SDK),
                       VK_LAYER_VALIDATE_SYNC="1",
                       VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation")
    elif args.action == "audit":
        import hashlib
        host = HOST
        if args.stage_a:
            host = ROOT / "AutoTest/artifacts/rt_stage_a/cv1-parity-1/effects-candidate/host.exe"
            if hashlib.sha256(host.read_bytes()).hexdigest() != "d186f94569813274ce9b8a72bd6848b8285d5adf56259145ecaee7191bccb473":
                raise ValueError("stage A control hash differs")
        config = folder / "config.json"
        config.write_text(json.dumps({"enabled": True, "capture": {"maxFrames": 1, "warmupFrames": 0}}))
        cmd = [str(host), "--rt-film-fixture", str(config), str(folder / "capture"), "64", "64", "lh", "off"]
    elif args.action == "film":
        product = Path("E:/Work/War3")
        cmd = [sys.executable, "-B", str(ROOT / "AutoTest/run_x64_game_proxy_probe.py"),
               "--product-dll", str(product / "d3d9.dll"), "--proxy", str(product / "WarVK/x64/warvk-d3d9-front.dll"),
               "--host", str(args.host.resolve()), "--profile", "stream-fixed-cmdring", "--output", str(folder / "probe"),
               "--instance-id", args.name, "--seconds", "190", "--timeout-seconds", "220", "--dump-every", "600",
               "--map", str(product / "Maps/GL_Dawn.w3x"),
               "--env", f"WARVK_RT_DEVICE={int(args.enable)}", "--env", "WARVK_RT_FILM_TIMERS=0",
               "--env", f"WARVK_CINEMATIC_CONFIG={args.config.resolve()}",
               "--env", f"WARVK_CINEMATIC_CAPTURE_DIR={folder / 'capture'}"]
        timeout = None  # The owner's probe owns the watchdog and its cleanup.
    else:
        cmd = [str(HOST), "--rt-film-fixture", str(args.config.resolve()), str(folder / "capture"),
               "1902", "963"]
        if args.hand:
            cmd.append(args.hand)
    with (folder / "stdout.log").open("w") as out, (folder / "stderr.log").open("w") as err:
        check_pause()
        if timeout is not None:
            timeout = deadline-time.monotonic()
            if timeout <= 0: raise TimeoutError("game lease budget exhausted")
        subprocess.run(cmd, cwd=ROOT if args.action == "film" else folder, env=env, timeout=timeout, check=True, stdout=out, stderr=err,
                       creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
    if args.action == "device":
        lines = (folder / "stdout.log").read_text().splitlines()
        receipt = json.loads(next(line for line in reversed(lines) if line.startswith("{")))
        expected = args.enable and not args.missing and not args.expect_unavailable
        if receipt["enabled"] != expected or receipt["stock_equal_bytes"] != 64*64*4:
            raise ValueError("unexpected device negotiation or stock draw")
        if expected and (("resources" in receipt) != args.measure or
                         (args.measure and not receipt["gpu_ms"])):
            raise ValueError("missing/unexpected dispatch measurement")
        if expected and args.measure:
            check_accounting(receipt)
        if args.descriptor == "sets" and receipt["descriptor_buffer"]:
            raise ValueError("stock descriptor set mode did not take effect")
        (folder / "result.json").write_text(json.dumps(receipt, indent=2))
        print(folder.name, "enabled", receipt["enabled"], "hits", receipt.get("hits"),
              "GPU ms", receipt.get("gpu_ms"), flush=True)
        host_log = next(folder.glob("*warvk-d3d9-host.log")).read_text(errors="replace")
        if args.enable and not expected:
            reason = "optional vkCreateDevice" if args.missing == "create" else args.missing or ""
            if "Ray query unavailable; using stock device: " + reason not in host_log:
                raise ValueError("missing fallback reason")

        if args.validation:
            logs = "\n".join(p.read_text(errors="replace") for p in folder.glob("*.log"))
            if "Enabled instance layers:" not in host_log or "VK_LAYER_KHRONOS_validation" not in host_log:
                raise ValueError("validation layer did not load")
            if "SYNC-HAZARD" in logs or "VUID-" in logs:
                raise RuntimeError("Vulkan validation diagnostic in " + str(folder))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lock", required=True, type=Path)
    sub = parser.add_subparsers(dest="action", required=True)
    build = sub.add_parser("build")
    build.add_argument("--target")
    matrix = sub.add_parser("matrix")
    matrix.add_argument("--name", required=True)
    for mode in ("device", "fixture", "film", "audit"):
        run = sub.add_parser(mode)
        run.add_argument("--name", required=True)
        run.add_argument("--enable", action="store_true")
        run.add_argument("--measure", action="store_true")
        if mode == "film":
            run.add_argument("--host", type=Path, default=HOST)
        if mode == "device":
            run.add_argument("--missing", choices=MISSING)
            run.add_argument("--expect-unavailable", action="store_true")
            run.add_argument("--audit", action="store_true")
            run.add_argument("--validation", action="store_true")
            run.add_argument("--descriptor", choices=("auto", "sets"), default="auto")
        elif mode == "audit":
            run.add_argument("--stage-a", action="store_true", help="use the owner-verified stage A binary")
            run.add_argument("--unset", action="store_true", help="remove both RT variables for a default startup")
        else:
            run.add_argument("--config", required=True, type=Path)
            run.add_argument("--hand", choices=("lh", "rh"))
    args = parser.parse_args()
    lock = args.lock.resolve()
    def check_pause():
        if lock.with_name("PAUSE_HEAVY").exists():
            raise SystemExit("PAUSE_HEAVY: heavy work deferred")
    check_pause()
    ART.mkdir(exist_ok=True, parents=True)
    env = dict(os.environ)
    env["PATH"] = os.pathsep.join((str(LLVM), str(SDK), env["PATH"]))
    kind = "build" if args.action == "build" else "game"
    command = [sys.executable, "-I", str(lock)]
    holder = "owner-stage-b" if args.action == "film" else "astra-rt"
    subprocess.run(command + ["acquire", kind, holder, "600"], check=True)
    try:
        if args.action == "build":
            ninja = [shutil.which("ninja"), "-C", str(BUILD), "-j2"]
            with (ART / "build.log").open("a", encoding="utf8") as log:
                for flags in ([args.target],) if args.target else ([], ["-n"]):
                    check_pause()
                    subprocess.run(ninja + flags, env=env, stdout=log, stderr=subprocess.STDOUT,
                                   creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS, check=True)
            return
        deadline = time.monotonic() + 108
        if args.action == "matrix":
            cases = [("on", True, True, True, "auto", None), ("sets", True, True, True, "sets", None),
                     ("off", False, True, False, "auto", None), ("unmeasured", True, False, False, "auto", None)]
            cases.extend((m, True, True, False, "auto", m) for m in MISSING)
            for name, enabled, measure, validation, descriptor, missing in cases:
                run_case(argparse.Namespace(action="device", name=args.name+"-"+name, enable=enabled,
                         measure=measure, validation=validation, descriptor=descriptor, missing=missing,
                         expect_unavailable=False, audit=bool(missing) or not enabled or not measure),
                         env.copy(), check_pause, deadline)
            for tag, stage_a, enable in (("reference", True, False), ("stock", False, False),
                                         ("default", False, False), ("idle", False, True)):
                run_case(argparse.Namespace(action="audit", name=args.name+"-"+tag, enable=enable,
                         measure=False, stage_a=stage_a, unset=tag=="default"), env.copy(), check_pause, deadline)
        else:
            run_case(args, env, check_pause, deadline)
    finally:
        subprocess.run(command + ["release", kind, holder], check=True)


if __name__ == "__main__":
    main()
