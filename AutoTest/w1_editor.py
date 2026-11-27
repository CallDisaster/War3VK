"""Exercise WarVK's local editor pipe, either with the x86 fixture or through the sandbox runner."""
import argparse
import ctypes
import msvcrt
import json
import os
from pathlib import Path
import queue
import secrets
import struct
import subprocess
import sys
import threading
import time

from w1_build import BUILD, OUTPUT
from w1_game import SANDBOX, SURVEYS, THRESHOLD_ARMS, launch_plan
from rt_stage_e2 import available

OBJECT = "18446744073709551613"
FIXTURE = BUILD / "src/d3d9/war3_live_link_test.exe"


def connect(path, timeout):
    until = time.monotonic() + timeout
    while True:
        try:
            return open(path, "r+b", buffering=0)
        except OSError:
            if time.monotonic() >= until:
                raise
            time.sleep(.03)


def receive(stream):
    def exact(n):
        data = bytearray()
        while len(data) < n:
            part = stream.read(n - len(data))
            if not part:
                raise EOFError("pipe closed")
            data.extend(part)
        return data
    length, = struct.unpack("<I", exact(4))
    if not 0 < length <= 1 << 20:
        raise ValueError("bad reply length")
    return json.loads(exact(length))


def send(stream, message):
    data = json.dumps(message, separators=(",", ":")).encode()
    packet = struct.pack("<I", len(data)) + data
    while packet:
        size = stream.write(packet)
        if not size:
            raise EOFError("short write")
        packet = packet[size:]


def negative(path, timeout):
    with connect(path, timeout) as stream:
        try:
            send(stream, {"type": "hello", "version": 1})
            receive(stream)
        except (OSError, EOFError):
            return
        raise AssertionError("unpaired PID received a reply")


def echo_picture(pid, tag, folder):
    from PIL import Image
    from w1_game import SANDBOX
    request = dict(command="capture_final_frame", requestId=tag,
                   payload=dict(outputPath=tag+".bmp", timeoutMs=3000))
    with connect(r"\\.\pipe\War3ControlPlane_" + str(pid), 3) as ctl:
        raw = json.dumps(request).encode()
        assert ctl.write(raw) == len(raw)
        reply = json.loads(ctl.read(65536))
        captured = time.monotonic()
    if not reply["ok"] or reply["requestId"] != tag:
        raise RuntimeError(f"control capture failed: {reply.get('error')}")
    bmp = Path(reply["result"]["outputPath"]).resolve(strict=True)
    parent = bmp.relative_to((SANDBOX / "_AutoTestInstances").resolve())
    if (parent.parts[-3:] != ("WarVK","Temp",tag+".bmp") or not parent.parts[0].startswith("va-auto-w1echo-")):
        raise RuntimeError("unexpected capture destination")
    with Image.open(bmp) as source:
        image = source.convert("RGB")
    image.save(folder / (tag+".png"))
    return image, captured


def exercise(stream, fixture):
    inbox = queue.Queue()
    def read_loop():
        try:
            handle = ctypes.c_void_p(msvcrt.get_osfhandle(stream.fileno()))
            while True:
                count = ctypes.c_ulong()
                if not ctypes.windll.kernel32.PeekNamedPipe(handle, None, 0, None, ctypes.byref(count), None):
                    raise EOFError("pipe closed")
                if count.value >= 4:
                    inbox.put(receive(stream))
                else:
                    time.sleep(.003)
        except (OSError, EOFError, ValueError) as e:
            inbox.put(e)
    threading.Thread(target=read_loop, daemon=True).start()
    states, receipts, epochs = [], {}, []
    def wait(predicate, timeout=5):
        until = time.monotonic() + timeout
        while True:
            message = inbox.get(timeout=max(0, until-time.monotonic()))
            if isinstance(message, Exception):
                raise message
            typ = message["type"]
            if typ == "cameraState":
                assert len(message["view"]) == len(message["projection"]) == 16
                states.append(message)
            if typ == "ack":
                receipts[message["seq"]] = message
            if typ == "epoch":
                epochs.append(message["mapEpoch"])
            if predicate(message):
                return message

    send(stream, {"type": "hello", "version": 1})
    welcome = wait(lambda m: m["type"] == "welcome", 70)
    epoch = welcome["mapEpoch"]
    assert welcome["version"] == 1 and min(welcome["width"], welcome["height"]) > 0
    def post(typ, seq, **body):
        send(stream, dict(type=typ, seq=seq, mapEpoch=epoch, **body))
    def ack(seq):
        if seq not in receipts:
            wait(lambda m: m["type"] == "ack" and m["seq"] == seq)
        return receipts[seq]["results"]

    x=y=0.
    z=200.
    if not fixture:
        if not states:
            wait(lambda m: m["type"] == "cameraState")
        x,y,z = (states[-1][key] for key in ("targetX","targetY","targetZ"))
        z += 120.
    create = {"id": OBJECT, "command": f"warvk:v1;pointLight.create;r:{x:.3f};r:{y:.3f};r:{z:.3f};r:700;r:1;r:0.2;r:0.1;r:2"}
    radius = {"id": OBJECT, "command": f"warvk:v1;pointLight.setRadius;d:{OBJECT};r:900"}
    sun = {"id": "0", "command": "warvk:v1;sun.setEnabled;b:0"}
    color = {"id": OBJECT, "command": f"warvk:v1;pointLight.setColorIntensity;d:{OBJECT};r:0.2;r:0.7;r:1;r:3"}
    post("batch", 1, entries=[create, sun])
    rows = ack(1)
    assert all(r["ok"] for r in rows) and rows[0]["warvkId"] > 0
    evidence = {}
    if not fixture:
        import numpy as np
        folder = OUTPUT / ("echo-pictures-" + str(time.time_ns()))
        folder.mkdir()
        time.sleep(.15)
        red,_ = echo_picture(welcome["gamePid"], "w1-red", folder)
    changed = time.monotonic()
    post("batch", 3, entries=[radius, radius, color])
    rows = ack(3)
    assert all(r["ok"] for r in rows) and rows[0]["coalesced"]
    if not fixture:
        blue,t = echo_picture(welcome["gamePid"], "w1-blue", folder)
        def color_axis(image):
            w,h = image.size
            rgb = np.array(image.crop((w//4,h//5,3*w//4,3*h//5)), dtype=np.int16)
            return rgb[:,:,2]-rgb[:,:,0]
        evidence = dict(folder=str(folder), changedPixels=int(((color_axis(blue)-color_axis(red))>=12).sum()),
                        secondsToCapture=t-changed)
        (folder/"follow.json").write_text(json.dumps(evidence,indent=2),encoding="utf-8")
        assert evidence["changedPixels"] >= 100 and t-changed < .5, evidence
    post("batch", 2, entries=[dict(radius, id="123")])
    assert not ack(2)[0]["ok"]
    start = time.monotonic()
    for i in range(600):
        post("camera", 10+i, targetX=x+i, targetY=y, zOffset=0, rotation=90,
             angleOfAttack=305, targetDistance=1200, roll=0, fieldOfView=70, farZ=15000, nearZ=10, aspect=1.975)
        time.sleep(max(0, start + (i+1)/60 - time.monotonic()))
    last = ack(609)
    assert all(r["ok"] for r in last)
    if fixture:
        assert last == [{"ok": True, "clamped": []}]
    if not states or abs(states[-1]["targetX"]-x-599) >= 1:
        wait(lambda m: m["type"] == "cameraState" and abs(m["targetX"]-x-599)<1)
    tail = time.monotonic() - (start+10)
    assert tail < .5 and all(seq in receipts for seq in range(10,610))
    post("reset", 610)
    assert ack(610)[0]["ok"]
    post("batch", 611, entries=[radius])
    assert not ack(611)[0]["ok"]
    # The fixture simulates a VM rebuild after the second light. The Echo
    # copy calls the game native RestartGame on its map timer.
    post("batch", 612, entries=[create])
    assert ack(612)[0]["ok"]
    next_epoch = wait(lambda m: m["type"] == "epoch", 5 if fixture else 75)["mapEpoch"]
    assert next_epoch > epoch

    post("batch", 613, entries=[create])
    assert not ack(613)[0]["ok"]
    epoch = next_epoch
    post("batch", 614, entries=[create, sun] if fixture else [create, radius, color, sun])
    assert all(r["ok"] for r in ack(614))
    if not fixture:
        time.sleep(.15)
        echo_picture(welcome["gamePid"], "w1-reentered", folder)
    # Closing without reset exercises disconnect cleanup.
    return {"fixture": fixture, "receivedCameraStates": len(states), "cameraAcks": 600,
            "settleSeconds": tail, "epochs": epochs, "welcome": welcome, "pixelEvidence": evidence}


def first_threshold_camera(message, pitch):
    return (message.get("type") == "cameraState"
            and abs(message["targetX"] + 3466) < .1 and abs(message["targetY"] - 1297.3) < .1
            and abs(message["targetZ"] - 1949.6) < .1 and abs(message["nearZ"] - 4) < .01
            and abs(message["targetDistance"] - 260) < .1 and abs(message["rotation"] - 90) < .02
            and abs(message["angleOfAttack"] - pitch) < .02 and abs(message["fieldOfView"] - 96.013) < .02)


def survey(stream, path, request=None, pitch=335):
    # A passive paired client. The map script remains the sole camera writer.
    send(stream, {"type":"hello", "version":1})
    seen = 0
    with path.open("x", encoding="utf-8") as log:
        while True:
            try:
                message = receive(stream)
            except (EOFError, OSError):
                break
            message["receivedUnixNs"] = time.time_ns()
            if message["type"] == "cameraState":
                seen += 1
                if request and first_threshold_camera(message, pitch):
                    request.parent.mkdir(exist_ok=True)
                    request.touch(exist_ok=False)
                    message["requestedFrameEvidence"] = True
                    request = None
            log.write(json.dumps(message, separators=(",", ":")) + "\n")
            log.flush()
    if not seen:
        raise RuntimeError(f"no world matrix observed: {path}")
    print(path, seen, "world matrices")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wrong-peer")
    arm = parser.add_mutually_exclusive_group()
    arm.add_argument("--game", action="store_true")
    arm.add_argument("--survey", choices=SURVEYS)
    parser.add_argument("--large-geosets", choices=("on","off"), help="use the W1c package with an explicit ring setting")
    parser.add_argument("--far-types", choices=("on","off"), help="select the G2 map registration arm")
    parser.add_argument("--w1e", action="store_true", help="use the W1 round 5 product package")
    parser.add_argument("--shadow-evidence", action="store_true", help="save WarVK's frame ring at the first settled threshold camera")
    parser.add_argument("--dry-run", action="store_true", help="prepare the real runner and receipt without starting a desktop or game")
    args = parser.parse_args()
    if args.far_types:
        if args.survey!="g2-pitch":
            parser.error("--far-types requires --survey g2-pitch")
        if args.far_types=="on":
            args.survey="g2-pitch-far"
    if args.wrong_peer:
        negative(args.wrong_peer, 65 if args.game else 5)
        return
    real = bool(args.game or args.survey)
    if args.shadow_evidence and args.survey not in THRESHOLD_ARMS:
        parser.error("--shadow-evidence requires a threshold survey")
    if args.large_geosets and not real:
        parser.error("--large-geosets requires --survey or --game")
    if args.dry_run and not real:
        parser.error("--dry-run requires --survey or --game")
    if not args.dry_run:
        available()
    name = f"WarVKLiveLink_{os.getpid()}_{secrets.token_hex(16)}"
    path = "\\\\.\\pipe\\" + name
    env = dict(os.environ, WARVK_LIVELINK="1", WARVK_LIVELINK_PEER=str(os.getpid()), WARVK_LIVELINK_PIPE=name)
    receipt_path = None
    cmd = [str(FIXTURE), "--serve"]
    if real:
        token = secrets.token_hex(6)
        selection = args.survey or "echo"
        plan = launch_plan(selection, token, bool(args.far_types))
        receipt_path = Path(plan["serverReceipt"])
        print("W1 server receipt:", receipt_path, flush=True)
        cmd = [sys.executable, "-B", str(Path(__file__).with_name("w1_game.py")), selection, "--run-id", token]
        if args.large_geosets:
            cmd.extend(["--large-geosets",args.large_geosets])
        if args.w1e:
            cmd.append("--w1e")
        if args.far_types:
            cmd.append("--w1f")
        if args.shadow_evidence:
            cmd.append("--shadow-evidence")
        if args.dry_run:
            subprocess.run(cmd + ["--dry-run"], env=env, check=True)
            print(receipt_path.read_text(encoding="utf-8"))
            return
    with subprocess.Popen(cmd, env=env) as server:
        wait_start = time.monotonic()
        while not ctypes.windll.kernel32.WaitNamedPipeW(path, 100):
            if server.poll() is not None or time.monotonic()-wait_start > (645 if real else 8):
                detail = receipt_path.read_text(encoding="utf-8") if receipt_path and receipt_path.exists() else ""
                raise RuntimeError(f"paired pipe did not open; child exit={server.poll()}, receipt={receipt_path}\n{detail}")
            time.sleep(.05)
        subprocess.run([sys.executable, "-B", __file__, "--wrong-peer", path], check=True, timeout=10)
        with connect(path, 8) as stream:
            if args.survey:
                request = (SANDBOX / "_AutoTestInstances" / plan["run"] / "probe-01/root/WarVK/Temp/evidence_request.txt"
                           if args.shadow_evidence else None)
                survey(stream, receipt_path.with_name("camera.jsonl"), request,
                       pitch=325 if args.survey == "threshold4-clear" else 335)
            else:
                result = exercise(stream, not real)
        if server.wait(timeout=150) != 0:
            raise RuntimeError(f"server failed: exit={server.returncode}, receipt={receipt_path}")
    if args.survey:
        return
    receipt = OUTPUT / ("editor-echo.json" if args.game else "editor-test.json")
    receipt.write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(receipt, result)


if __name__ == "__main__":
    main()
