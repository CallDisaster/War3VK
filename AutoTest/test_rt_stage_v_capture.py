"""Use the production director, WIC PNG and a same-session synthetic map peer."""
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile
import time

def run(exe,root,mode,start=426,lag=0):
    dest=root/f"{mode}-{start}-{lag}"
    env=dict(os.environ,WARVK_FILM_ACTOR_SESSION=secrets.token_hex(16))
    args=[exe,dest,str(start),mode,str(lag)]
    if mode=="kill":
        with subprocess.Popen(args,env=env) as p:
            try:
                end=time.monotonic()+3
                while not (dest/"first-committed").exists():
                    if p.poll() is not None or time.monotonic()>end:
                        raise RuntimeError("director never published first sample")
                    time.sleep(.01)
                p.terminate()
            finally:
                if p.poll() is None:
                    p.kill()
            p.wait(3)
    else:
        subprocess.run(args,env=env,check=True,timeout=10)
    m=json.loads((dest/"capture_manifest.json").read_text())
    rows=m["frames"]
    assert m["warmupFrames"]==2
    assert [r["file"] for r in rows]==sorted(p.name for p in dest.glob("frame_*.png"))
    assert not list(dest.glob("*.pending"))
    if mode=="ok":
        assert m["complete"] and len(rows)==3
        for i,row in enumerate(rows):
            frame=24*start+i
            offset=420500 if start==426 else 431500
            assert (row["absoluteFrame"],row["targetMs"],row["sequence"],row["phaseMs"])==(
                frame,frame*1000//24,22 if start==426 else 23,frame*1000//24-offset)
            assert row["poseAppliedGameFrame"]<row["gameFrame"]
            assert row["actorDraws"]==row["acceptedActorCasters"]==1
            assert (dest/row["file"]).read_bytes().startswith(b"\x89PNG\r\n\x1a\n")
    else:
        assert not m["complete"]
        if mode=="kill":
            assert len(rows)==1 and rows[-1]["absoluteFrame"]==10224
        else:
            assert rows==[] and {"slow":"deadline","missing":"timed out","lost-peer":"peer lost"}[mode] in m["failure"]
    return [(r["absoluteFrame"],r["phaseMs"]) for r in rows]

def cross_bitness(exe,root):
    peer=exe.parents[3]/"film-actor-i686/film-peer-test.exe"
    dest=root/"cross"
    env=dict(os.environ,WARVK_FILM_ACTOR_SESSION=secrets.token_hex(16))
    with subprocess.Popen([exe,dest,"432","cross","0"],env=env) as host:
        try:
            deadline=time.monotonic()+2
            while not (dest/"channel-ready").is_file():
                if host.poll() is not None or time.monotonic()>deadline:
                    raise RuntimeError("64-bit director failed to publish the sample")
                time.sleep(.005)
            subprocess.run([peer],env=env,timeout=2,check=True)
            assert host.wait(4)==0
        finally:
            if host.poll() is None:
                host.kill()
    manifest=json.loads((dest/"capture_manifest.json").read_text())
    assert manifest["complete"] and len(manifest["frames"])==1
    assert manifest["frames"][0]["evaluatedStampMs"]==352500

if __name__=="__main__":
    exe=Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        if "--peer" in sys.argv[2:]:
            cross_bitness(exe,root)
            print("PE32 module clip reader to PE64 production director passed")
            sys.exit(0)
        for cut in [426,432]:
            assert run(exe,root,"ok",cut,0)==run(exe,root,"ok",cut,24)
        for mode,delay in [("slow",22),("missing",0),("lost-peer",0),("kill",0)]:
            run(exe,root,mode,lag=delay)
    print("two cut starts, two publication delays, four incomplete-chunk cases passed")
