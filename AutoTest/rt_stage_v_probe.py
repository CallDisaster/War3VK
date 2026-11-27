"""Launch one explicit film capture in a disposable offline 1.27a sandbox."""
import argparse
from dataclasses import replace
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import threading
import time

from autotest_sessions import _iter_runtime_files, build_instance_layout, materialize_instance_root, deploy_content_addressed_map
from isolated_render_desktop import IsolatedRenderDesktop, validate_probe_receipt
from run_native_d3d9_survey import NativeObserver, loadfile_argument, launch_identity, identity
from run_x64_game_proxy_probe import ENV_ALLOW, PROFILES, PROBES, WindowApi, kill_own_host, window_act
from rt_stage_v_build import ART, DLL, HOST, prior

SANDBOX = Path("E:/Work/War3_AutoTestSandbox")
PRODUCT = Path("E:/Work/War3/d3d9.dll")
FRONT = Path("E:/Work/War3/WarVK/x64/warvk-d3d9-front.dll")
POOL = prior.BUILD / "film-sandbox" / "_AutoTestInstances"

def save(path, data):
    pending = path.with_suffix(".pending")
    pending.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf-8")
    pending.replace(path)

def label(value):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,65}", value):
        raise ValueError("unsafe run, shot or map label")
    return value

def prepare(output, name, map_path, module_sha):
    layout = build_instance_layout(SANDBOX, output, name, "film")
    instance = POOL / (name + "-" + secrets.token_hex(4)) / "root"
    layout = replace(layout, pool_root=POOL, instance_root=instance, artifact_dir=output)
    if instance.parent.exists():
        raise ValueError("instance already exists")
    # Source archives are read-only. A restricted session cannot create a hard
    # link to them; copy each MPQ privately, then reuse the normal runtime list.
    # Keep instance ownership with the caller even if setup fails part way.
    instance.mkdir(parents=True)
    try:
        for archive,relative in _iter_runtime_files(SANDBOX):
            if archive.suffix.lower()==".mpq":
                target=instance/relative
                target.parent.mkdir(parents=True,exist_ok=True)
                shutil.copyfile(archive,target)
        status = materialize_instance_root(layout,reuse_existing=True)
        if not status["ok"]:
            raise RuntimeError(status["error"])
        return install(instance,map_path,module_sha)
    except BaseException:
        remove_instance(instance)
        raise

def remove_instance(instance):
    owned=instance.parent.resolve()
    if owned.parent!=POOL.resolve() or instance.name!="root":
        raise RuntimeError("refusing to remove unexpected instance")
    shutil.rmtree(owned)

def install(instance,map_path,module_sha):
    allow = instance / "WarVK/modules/allowed.txt"
    allow.parent.mkdir(parents=True, exist_ok=True)
    allow.unlink(missing_ok=True)
    allow.write_text("wvk_film " + module_sha + "\n", encoding="ascii")
    target = instance / "d3d9.dll"
    target.unlink(missing_ok=True)
    shutil.copy2(PRODUCT, target)
    if identity(target)["sha256"] != identity(PRODUCT)["sha256"]:
        raise ValueError("sandbox product copy differs")
    mapping = deploy_content_addressed_map(instance, map_path)
    return instance, loadfile_argument(instance, mapping, False)

def monitor(desktop, index, instance, output, kill, stop, receipt):
    native = NativeObserver()
    try:
        until = time.monotonic() + 20
        while not stop.wait(.05) and time.monotonic() < until:
            launches = desktop.receipt["launches"]
            if len(launches) > index:
                try:
                    proc = launch_identity(launches[index], instance / "war3.exe")
                    break
                except ValueError:
                    pass
        else:
            return
        native.bind(proc)
        receipt["ownedGame"] = proc
        path = output / "capture/capture_manifest.json"
        while not stop.wait(.04):
            if not path.is_file():
                continue
            try:
                doc = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            if kill and doc["frames"] and not doc["complete"]:
                result = kill_own_host(proc["pid"], output / "host.exe")
                if result["posted"]:
                    receipt["killedAfterCommit"] = len(doc["frames"])
                    receipt["close"] = WindowApi(native, window_act("close")).close_window(native, proc, desktop.input_before)
                    return
            if doc["complete"] or doc.get("failure"):
                receipt["close"] = WindowApi(native, window_act("close")).close_window(native, proc, desktop.input_before)
                return
    except Exception as exc:
        receipt["observerError"] = str(exc)
    finally:
        native.close()

def verify_desktop(desktop,output,env):
    child = output / "desktop-child.log"
    probe = desktop.run([PROBES/"desktop-probe-32.exe","--expect-desktop",desktop.desktop_name,
        "--expect-station","WinSta0","--input-desktop",desktop.input_before,"--child",
        PROBES/"desktop-probe-64.exe","--child-log",child], cwd=output,
        stdout_path=output/"desktop.log", stderr_path=output/"desktop.err", timeout_s=12, env=env)
    records = [json.loads(l) for p in [output/"desktop.log",child] for l in p.read_text().splitlines() if l.startswith("{")]
    if len(records) != 2:
        raise RuntimeError("desktop probe pair incomplete")
    validate_probe_receipt(records[0], desktop=desktop.desktop_name, input_desktop=desktop.input_before,
        station="WinSta0", bits=32, child=records[1], launch=probe)

def run(args):
    for value in (args.name, args.shot, args.map):
        label(value)
    if not (args.sandbox_film or args.prepare_only or args.desktop_only):
        raise ValueError("select --sandbox-film or --prepare-only")
    config = ART / "shots" / args.shot / "config.json"
    doc = json.loads(config.read_text(encoding="utf-8"))
    module = json.loads((ART / "maps" / args.map / "map.json").read_text())
    version=module.get("protocol",2)
    if version not in (2,3):raise ValueError("unknown map protocol")
    expected=DLL if version==3 else ART/"module/wvk_film.dll"
    if doc["capture"].get("actorClock") and module["module"].lower()!=identity(expected)["sha256"].lower():
        raise ValueError("map module differs from the current film protocol build")
    map_path = ART / "maps" / args.map / (args.map + ".w3x")
    if identity(map_path)["sha256"].lower() != module["map"].lower():
        raise ValueError("map differs from its archive receipt")
    candidate = ART / ("host-r3" if version==3 else "host") / HOST.name
    if args.baseline_u:
        if doc["capture"].get("actorClock") or doc.get("nativeActorOnly"):
            raise ValueError("the U control requires a clock-off shot with ordinary native drawing")
        candidate=ART.parent/"rt_stage_u/host"/HOST.name
    if not candidate.is_file():
        raise ValueError("freeze the matching film host first")
    output = ART / "runs" / args.name
    output.mkdir(parents=True, exist_ok=False)
    receipt_file = output / "probe.json"
    receipt = dict(complete=False, status="preparing", map=module, host=identity(candidate),
                   configSHA256=identity(config)["sha256"], clock=doc["capture"].get("actorClock", False))
    save(receipt_file, receipt)
    instance = None
    try:
        if args.desktop_only:
            with IsolatedRenderDesktop(name_prefix="WarVK_FilmCPU",restricted_medium=True) as desktop:
                env={k:v for k,v in os.environ.items() if k.upper() in ENV_ALLOW}
                verify_desktop(desktop,output,env)
                receipt["desktop"]=desktop.receipt
            receipt["status"]="desktop-verified"
            return 0
        instance, loadfile = prepare(output, args.name, map_path, module["module"])
        receipt["instance"] = str(instance)
        if args.prepare_only:
            receipt["status"] = "prepared"
            return 0
        for src, dest in [(candidate, "host.exe"), (FRONT, "front.dll")]:
            shutil.copy2(src, output / dest)
            if identity(src)["sha256"] != identity(output / dest)["sha256"]:
                raise ValueError("film binary copy differs")
        (output / "logs").mkdir()
        (output / "pipeline.conf").write_text("", encoding="ascii")
        env = {k:v for k,v in os.environ.items() if k.upper() in ENV_ALLOW}
        env.update(PROFILES["stream-fixed-cmdring"])
        env.update(TEMP=str(instance/"WarVK/Temp"), TMP=str(instance/"WarVK/Temp"),
            DXVK_LOG_PATH=str(output/"logs"), DXVK_LOG_LEVEL="info", DXVK_CONFIG_FILE=str(output/"pipeline.conf"),
            DXVK_SHADER_CACHE="0", WARVK_D3D9_GAME="sandbox-isolated-v1", WARVK_D3D9_PROFILE="presenter-isolated-v1",
            WARVK_D3D9_HOST_EXE=str(output/"host.exe"), WARVK_D3D9_FRONT=str(output/"front.dll"),
            WARVK_D3D9_HOST_LOG=str(output/"host.log"), WARVK_D3D9_ANNOTATIONS="1",
            DXVK_WAR3_INTERNAL_TEST_API="1", DXVK_WAR3_INTERNAL_EXIT_TEST="1",
            DXVK_WAR3_AUTOTEST_DISABLE_BACKGROUND_THROTTLE="1", DXVK_WAR3_AUTOTEST_DISABLE_GAME_PAUSE="1",
            DXVK_WAR3_FRAME_EVIDENCE="0", WARVK_CINEMATIC_CONFIG=str(config),
            WARVK_CINEMATIC_CAPTURE_DIR=str(output/"capture"))
        if receipt["clock"]:
            env["WARVK_RT_FILM_TIMERS"] = "1"
            env["WARVK_FILM_ACTOR_SESSION"] = secrets.token_hex(16)
        if args.geometry:
            env["WARVK_FILM_CASTER_WITNESS"] = str(output/"casters.jsonl")
            env["WARVK_RT_GEOMETRY_FILE"] = str(output/"geometry.jsonl")
        with prior.lease("game"):
            prior.available()
            began = time.monotonic()
            with IsolatedRenderDesktop(name_prefix="WarVK_Film", restricted_medium=True) as desktop:
                verify_desktop(desktop,output,env)
                stop = threading.Event()
                observer = threading.Thread(target=monitor, args=(desktop,len(desktop.receipt["launches"]),
                    instance,output,args.kill_host,stop,receipt), daemon=True)
                receipt["status"] = "incomplete"; save(receipt_file,receipt)
                prior.available()
                observer.start()
                try:
                    receipt["launch"] = desktop.run([instance/"war3.exe","-window","-loadfile",loadfile], cwd=instance,
                        stdout_path=output/"game.out", stderr_path=output/"game.err",
                        timeout_s=min(args.seconds,155-(time.monotonic()-began)), env=env)
                finally:
                    stop.set()
                    observer.join(2)
            receipt["holdSeconds"] = time.monotonic()-began
        manifest = output/"capture/capture_manifest.json"
        if manifest.is_file():
            report = json.loads(manifest.read_text())
            receipt["committed"] = len(report["frames"])
            receipt["lastAbsoluteFrame"] = report["frames"][-1].get("absoluteFrame") if report["frames"] else None
            receipt["failure"] = report.get("failure","")
            receipt["complete"] = bool(report["complete"] and receipt["committed"] == doc["capture"]["maxFrames"]
                                       and not args.kill_host and not receipt.get("observerError") and
                                       all((manifest.parent/f["file"]).is_file() for f in report["frames"]))
        receipt["status"] = "complete" if receipt["complete"] else "incomplete"
        return 0 if receipt["complete"] else 2
    except Exception as exc:
        receipt["status"] = "incomplete"
        receipt["error"] = str(exc)
        manifest = output/"capture/capture_manifest.json"
        if manifest.is_file():
            try:
                journal = json.loads(manifest.read_text())
                rows = journal["frames"]
                receipt["committed"] = len(rows)
                receipt["lastAbsoluteFrame"] = rows[-1].get("absoluteFrame") if rows else None
                receipt["failure"] = journal.get("failure", "")
            except (OSError, ValueError, KeyError) as journal_error:
                receipt["manifestReadError"] = str(journal_error)
        return 2
    finally:
        if receipt["status"]=="incomplete":
            capture=output/"capture"
            if capture.is_dir():
                journal=capture/"capture_manifest.json"
                try:
                    rows=json.loads(journal.read_text())["frames"] if journal.is_file() else []
                    published={row["file"] for row in rows}
                    receipt["unjournaledFiles"]=[p.name for p in capture.glob("frame_*.png*") if p.name not in published]
                except (OSError,ValueError,KeyError) as exc:
                    receipt["manifestReadError"]=str(exc)
        # Publish the diagnosis even if a later cleanup operation fails.
        save(receipt_file,receipt)
        if instance is not None:
            remove_instance(instance)
        for copy in ("host.exe","front.dll"):
            (output/copy).unlink(missing_ok=True)
        save(receipt_file,receipt)
        print(receipt["status"], receipt.get("error",""), receipt_file)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--sandbox-film", action="store_true")
    action.add_argument("--prepare-only", action="store_true")
    action.add_argument("--desktop-only", action="store_true")
    parser.add_argument("--name", required=True)
    parser.add_argument("--shot", required=True)
    parser.add_argument("--map", default="nominal-r3")
    parser.add_argument("--kill-host", action="store_true")
    parser.add_argument("--geometry", action="store_true")
    parser.add_argument("--baseline-u",action="store_true",help="use the frozen U executable for a clock-off control")
    parser.add_argument("--seconds", type=int, choices=range(10,151), default=145, metavar="10..150")
    raise SystemExit(run(parser.parse_args()))
