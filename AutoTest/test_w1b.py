"""W1 follow-up offline checks. The runner is interrupted inside its argument parser."""
import argparse
import contextlib
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

import numpy as np
import w1_game
import w1_camera_audit
import w1_editor
import w1e_review
import w1f_archive
from w1b_maps import COUNTS, DATA, array, chunks, variant


class Parsed(BaseException):
    pass


class Harness(unittest.TestCase):
    def test_native_map_path_limit_matches_deployer(self):
        from autotest_sessions import deploy_content_addressed_map
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            for filename,valid in (("w1-sonne-g2-pitch.w3x",True),("w1-sonne-threshold.w3x",True),
                    ("w1-sonne-g2-pitch-far.w3x",False),("w1-sonne-threshold4-clear.w3x",False),
                    ("x"*19+".w3x",False),("w1pf.w3x",True),("w1tc.w3x",True)):
                source=root/filename
                source.write_bytes(b"W1 deployed name test")
                deployed=deploy_content_addressed_map(root,source)
                arg=deployed["loadfileArg"]
                self.assertEqual(valid,len(arg.encode("ascii"))<54)
                if valid:
                    self.assertEqual(arg,w1f_archive.checked_loadfile(filename,deployed["sha256"]))
                else:
                    with self.assertRaisesRegex(ValueError,"exceeds 53"):
                        w1f_archive.checked_loadfile(filename,deployed["sha256"])

    def test_pitch_arms_select_reviewed_map_and_rebuilt_alias(self):
        for arm in w1_game.PITCH_ARMS:
            plan=w1_game.launch_plan(arm,"0123456789ab",reviewed_pitch=True)
            name,sha=w1_game.REVIEWED_PITCH[arm]
            self.assertEqual(Path(plan["map"]),w1_game.MAP_FOLDER/name)
            self.assertEqual(w1_game.digest(Path(plan["map"])),sha)
        for arm,name in (("g2-pitch-far","w1pf.w3x"),("threshold4-clear","w1tc.w3x")):
            self.assertEqual(Path(w1_game.launch_plan(arm,"0123456789ab")["map"]).name,name)

    def test_pitch_report_keeps_missing_distinct_from_not_listed(self):
        self.assertEqual(w1e_review.pitch_view([[0,0,0,0]]*5+[[-0.9966,0.0456,-0.0686,0]]),"F2548g")
        self.assertIsNone(w1e_review.pitch_view([[0,0,0,0]]*6))
        obj=dict(type="L04W",terrain=0,gate="pass",listed=0)
        arm=dict(threadCpuMs={},threadCycles={},presentWallMs={},steadyLowUsableMiB=0,minLowUsableMiB=0,
                 worldFrameSamples=1,farViews=[dict(shot="F2548g",objects=[obj])])
        report=w1e_review.compare_pitch(arm,arm)["off"]
        self.assertEqual(report["samplesByTerrainGateListed"]["F2548g"]["L04W"],{"0/pass/0":1})
        self.assertNotIn("F2548g/L04W",report["missingViewTypes"])
        self.assertIn("F7440g/L04W",report["missingViewTypes"])

    def test_far_bounds_use_native_xy_expansion(self):
        item=dict(position=[10,20,30],localMin=[-1,-2,-3],localMax=[1,2,3])
        self.assertEqual(w1_game.doodad_bounds(item,(1,2,3),0.5), [[9,18,25.5],[11,22,34.5]])
        item.update(localMin=[0,0,0],localMax=[2,0,4])
        self.assertEqual(w1_game.doodad_bounds(item,(1,1,1),1), [[10,20,30],[12,20,34]])

    def test_w1e_measures_cpu_and_keeps_host_rejections(self):
        with tempfile.TemporaryDirectory() as tmp:
            run=Path(tmp)
            logs=run/"warvk-logs"
            logs.mkdir()
            (logs/"host.log").write_text("W1 x86 caster classification: gamePid=7 frontRefusedNotRequired=3\n")
            (logs/"host.log.2").write_text('D3D9 shadow-host: {"receiverDraws":40,"replayRejected":2}\n')
            receipt=dict(summary={"steadyLowUsable":100*1024*1024})
            with self.assertRaisesRegex(RuntimeError,"no W1 world-frame CPU"):
                w1e_review.summarize(run,receipt,True)
            (logs/"w1-frame-cpu.csv").write_text("11,10000,1000,8000\n12,20000,4000,11000\n")
            result=w1e_review.summarize(run,receipt,True)
            self.assertEqual(result["frontRefusedNotRequired"],3)
            self.assertEqual(result["host"][0]["replayRejected"],2)
            self.assertEqual(result["threadCpuMs"],{"p50":1.0,"p99":2.0})
            self.assertEqual(result["presentWallMs"],{"p50":8.0,"p99":11.0})
            self.assertEqual(result["steadyLowUsableMiB"],100.0)

    def test_frame_evidence_uses_the_settled_camera_once(self):
        camera = dict(type="cameraState",targetX=-3466,targetY=1297.3,targetZ=1949.6,nearZ=4,
                      angleOfAttack=335,targetDistance=260,rotation=90,fieldOfView=96.013,
                      view=[1.0]*16,projection=[2.0]*16)
        messages = [dict(type="welcome",gamePid=123),dict(camera,targetZ=1936.82),dict(camera,angleOfAttack=325),
                    camera.copy(),camera.copy(),EOFError()]
        self.assertTrue(w1_editor.first_threshold_camera(dict(camera,angleOfAttack=325),325))
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            camera_log = folder/"camera.jsonl"
            request = folder/"Temp/evidence_request.txt"
            with patch.object(w1_editor,"receive",side_effect=messages), patch.object(w1_editor,"send"):
                w1_editor.survey(None,camera_log,request)
            rows = [json.loads(l) for l in camera_log.read_text().splitlines()]
            self.assertEqual([r.get("requestedFrameEvidence",False) for r in rows],[False,False,False,True,False])
            self.assertTrue(request.is_file())
            packet = dict(gamePid=123,frames=[dict(hostFrame=888,worldFrame=1,
                          records=dict(camera=1,view=camera["view"],projection=camera["projection"]),
                          shadow=dict(completeMap=0,replayRejected=1,replayLastReason=2))])
            def write():
                (folder/"evidence.json").write_text(json.dumps(packet))
            write()
            selected, = w1_game.first_camera_evidence(folder,camera_log)
            self.assertEqual((selected["hostFrame"],selected["complete"],selected["reason"]),(888,0,2))
            packet["gamePid"] += 1
            write()
            with self.assertRaisesRegex(RuntimeError,"no frame evidence"):
                w1_game.first_camera_evidence(folder,camera_log)
            packet["gamePid"] = 123
            packet["frames"][0]["records"]["view"] = [1.5]*16
            write()
            with self.assertRaisesRegex(RuntimeError,"no frame evidence"):
                w1_game.first_camera_evidence(folder,camera_log)

    def test_real_argument_parser(self):
        sys.path.insert(0, str(w1_game.SCRATCH))
        try:
            import run_va
        finally:
            sys.path.pop(0)
        parse = argparse.ArgumentParser.parse_args

        def parse_only(parser):
            # main starts with parser construction. Never return to the launcher.
            raise Parsed(parse(parser))
        with patch.object(argparse.ArgumentParser, "parse_args", parse_only):
            for arm in ("echo", *w1_game.SURVEYS):
                plan = w1_game.launch_plan(arm, "0123456789ab")
                with patch.dict(run_va.MAPS, {plan["key"]: object()}, clear=True), patch.object(sys, "argv", plan["argv"]):
                    with self.assertRaises(Parsed) as ok:
                        run_va.main()
                    parsed = ok.exception.args[0]
                    self.assertEqual(parsed.map, plan["key"])
                    self.assertEqual(parsed.tag, "-w1-0123456789ab")
                    self.assertEqual(Path(plan["runnerReceipt"]).parent.name,
                                     f"va-{parsed.arm}-{parsed.map}-{parsed.exe}-r{parsed.round}{parsed.tag}")
                    bad = plan["argv"][:-1] + ["--tag", parsed.tag]
                    with patch.object(sys, "argv", bad), contextlib.redirect_stderr(io.StringIO()) as stderr:
                        with self.assertRaises(SystemExit):
                            run_va.main()
                    self.assertIn("argument --tag: expected one argument", stderr.getvalue())

    def test_server_receipt_on_child_failure(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(w1_game, "OUTPUT", Path(tmp)):
            args = ["w1_game", "line", "--dry-run", "--run-id", "0123456789ab"]
            plan = w1_game.launch_plan("line", args[-1])
            with patch.object(sys, "argv", args), patch.object(w1_game, "run_arm", side_effect=SystemExit(2)):
                with self.assertRaises(SystemExit):
                    w1_game.main()
            receipt = json.loads(Path(plan["serverReceipt"]).read_text())
            self.assertEqual((receipt["status"], receipt["reason"]), ("failed", "SystemExit: 2"))
            self.assertEqual(receipt["runnerReceipt"], plan["runnerReceipt"])

    def test_sector_gates(self):
        sky = dict(bounds=[-1000]*3+[1000]*3, planes=[(0,0,-1,100)])
        self.assertEqual(w1_game.sector_gate((0,0,0,99), sky), "plane0")
        self.assertEqual(w1_game.sector_gate((0,0,0,101), sky), "pass")
        self.assertEqual(w1_game.sector_gate((1128,0,0,101), sky), "xy")
        w1_camera_audit.test_candidate_reader()

    def test_native_format_follows_material_layer(self):
        words = {0x100c:1, 0x1010:0x2000, 0x1030:0x3000, 0x2000:0x4000, 0x400c:0x5000,
                 0x5108:1, 0x3004:0x6000, 0x600c:2, 0x6010:0x7000, 0x7000:2, 0x7024:3,
                 0x500c:16862, 0x5010:0, 0x50dc:63000, 0x50f0:1, 0x50c8:1, 0x50cc:0x8500, 0x4010:0}
        class Reader:
            u32 = staticmethod(words.get)
            @staticmethod
            def read(ptr,size):
                assert (ptr,size)==(0x8500,8)
                return struct.pack("<II",4,63000)
        formats = [(0x12,24),(0x52,28),(0x112,32),(0x152,36)]
        row, = w1_game.prepared_meshes(Reader(),0x1000,formats)
        self.assertEqual((row["vertices"],[x["stride"] for x in row["layers"]]),(16862,[32,36]))
        self.assertEqual((row["indices"],row["primitives"],row["matrixGroups"]),
                         (63000,[dict(topology=4,indices=63000)],1))
        words[0x7024] = 99
        self.assertIsNone(w1_game.prepared_meshes(Reader(),0x1000,formats))

    def test_receipt_checks_actual_ring_mode_and_map_multiplicity(self):
        expected = {s:1 for s in ("L04V","L04W","L04Y","L050","L059","L0WT")}
        expected["L059"] = 2
        snapshot = dict(ready=True,typeCounts=expected.copy(),region={"serial":1},gridStatus="ok",
                        matches=[dict(type=s,preparedMeshes=[{}]) for s in expected])
        samples = [dict(doodads=snapshot,allocationSites=[98304,98304])]
        def check(mode):
            return w1_game.check_census(samples,dict(typeCounts=expected),"g2-pitch",mode)["complete"]
        self.assertTrue(check("on"))
        self.assertFalse(check("off"))
        samples[0]["allocationSites"][0] = 49152
        self.assertFalse(check("on"))
        snapshot["typeCounts"]["L059"] -= 1
        self.assertFalse(check(None))
        snapshot["typeCounts"]["L059"] += 1
        snapshot["gridStatus"] = "unreadable cell members"
        self.assertFalse(check(None))

    def test_queue_joins_by_actual_part_address(self):
        class Reader:
            def u32(self,ptr):
                return {0xbc6bac:2,0xbc6bb0:0x4000}[ptr]
            def read(self,ptr,size):
                assert (ptr,size)==(0x4000,40)
                return struct.pack("<10I",0x5000,0,3,2,1,0x6000,0,4,2,1)
        parts = [dict(partAddress="0x5000"),dict(partAddress="0x7000")]
        w1_game.queued_parts(Reader(),0,parts)
        self.assertEqual([p["opaqueQueueLayers"] for p in parts],[[3],[]])

    def test_native_upload_joins_by_count_and_stream(self):
        class Reader:
            def read(self,ptr,size):
                assert (ptr,size)==(0xbc5ea0,8)
                return struct.pack("<II",16862,0x123400)
        rows = [dict(vertices=n, positionStream=p) for n,p in
                ((16862,0x123400),(16862,0x123408),(7254,0x123400))]
        w1_game.match_vertex_upload(Reader(),0,rows)
        self.assertEqual([bool(r.get("observedDynamicUpload")) for r in rows],[True,False,False])

    def test_raw_census_includes_records_outside_preview_and_submit_list(self):
        game = 0x10000000
        words = {game+0xbee15c:0x1000,0x1000:game+0xa59c7c,0x1010:20,0x1014:0x8000,
                 0x1040:0,0x1044:0,0x109c:0,0x10a4:1}
        payload = bytearray(20*392)
        for i in range(20):
            struct.pack_into("<I4s",payload,i*392,i,b"ABcd" if i<17 else b"L04V")
            struct.pack_into("<I",payload,i*392+344,1100+i)
        class Reader:
            u32 = staticmethod(words.get)
            def read(self,address,size):
                if address == 0x8000 and size == len(payload):
                    return payload
        c = w1_game.doodad_candidates(Reader(),game)
        self.assertEqual(c["typeCounts"],{"ABcd":17,"L04V":3})
        self.assertEqual(len(c["firstTypes"]),16)
        self.assertEqual(c["firstTypes"][-1]["creation"],1115)
        self.assertEqual(c["firstTypes"][-1]["address"],hex(0x8000+15*392+4))
        self.assertEqual([r["index"] for r in c["matches"]],[17,18,19])
        self.assertEqual(c["firstTypes"][0]["littleEndian"],"0x64634241")
        self.assertEqual(c["firstTypes"][0]["bigEndian"],"0x41426364")

    def test_threshold_geometry(self):
        original = (DATA/"Sonne/S/s_whole.mdx").read_bytes()
        ref = None
        for target in COUNTS:
            encoded, meta = variant(original,target)
            g, = [b for tag,b in chunks(encoded) if tag == b"GEOS"]
            positions, off = array(g,4,b"VRTX","<f4",3)
            normals, off = array(g,off,b"NRMS","<f4",3)
            uv, _ = array(g,g.index(b"UVAS",off)+8,b"UVBS","<f4",2)
            indices, _ = array(g,g.index(b"PVTX",off),b"PVTX","<u2",1)
            records = np.concatenate((positions,normals,uv),axis=1)
            self.assertEqual(len(np.unique(records,axis=0)),target)
            np.testing.assert_array_equal(np.unique(indices),np.arange(target))
            self.assertEqual(len(indices),24000)
            self.assertLess(meta["maxUvDelta"],1.3e-7)
            geometry = records[indices.ravel(),:6]
            if ref is None:
                ref = geometry
            np.testing.assert_array_equal(geometry,ref)


if __name__ == "__main__":
    unittest.main(verbosity=2)
