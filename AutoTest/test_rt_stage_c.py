"""CPU tests for Stage C evidence and the three measurement-tool repairs."""
import argparse
import contextlib
import copy
import io
import re
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from rt_stage_a_summary import GROUPS, geometry
import rt_stage_c_matrix as matrix
from rt_stage_c_results import check_reference
from rt_stage_c_support import discard_frame_dumps

BUILD=Path(sys.argv.pop()) if len(sys.argv)==2 else Path(__file__).resolve().parents[1]/"build64_render_host_rt_20261123_a"


class StageC(unittest.TestCase):
    def test_reference_rejects_bad_evidence(self):
        ref=dict(samples=42,visible=20,primary_mask_hits=3,alpha_checks=4,depth_or_coverage_errors=0,
                 opaque_errors=0,cutout_errors=0,uv_errors=0,max_depth_error=1e-6,max_origin_delta=.001,
                 max_alpha_error=.001,rejected_sample_candidates=1)
        row=dict(reference=ref,potential_alpha_hole_placements=1,blocked_cutout=3,blocked_opaque=0)
        check_reference(row,True)
        for key,bad in (("cutout_errors",1),("opaque_errors",1),("uv_errors",1),("max_depth_error",.01),
                        ("max_origin_delta",.1),("max_alpha_error",.04),("rejected_sample_candidates",0)):
            mutated=copy.deepcopy(row)
            mutated["reference"][key]=bad
            with self.subTest(key=key),self.assertRaises(ValueError):check_reference(mutated,True)

    def test_windows_and_materials(self):
        row=dict.fromkeys("geometry_refs bones_refs declared received refused omitted poses skinned copied_bytes".split(),0)
        row.update(map=1,device=1,game_frame=1,has_shadow_frame=False,annotated_material_draws=4,
                   replay_material_disagreements=3,material_states=[[1,1,3,36,0]]*4)
        for group,names in GROUPS.items():row[group]=[[0]*5 for n in names]
        row["materials"]=[[1,1,3,36,0],[1,1,3,36,0],[2,2,6,72,0]]
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"trace"
            for extent in ((1902,963),(2401,1351)):
                sizes=[(800,600),extent,extent,extent]
                p.write_text("\n".join(json.dumps(dict(row,frame=i,width=w,height=h)) for i,(w,h) in enumerate(sizes)))
                result=geometry(p,window=2)
                self.assertEqual(result["client_extents"],{f"{extent[0]}x{extent[1]}":2})
                self.assertEqual(result["material_states"]["alpha_only"]["draws"],2)
                self.assertEqual(result["material_states"]["alpha_and_blend"]["draws"],2)

    def test_cleanup(self):
        with tempfile.TemporaryDirectory() as tmp:
            run=Path(tmp)
            probe=run/"probe";frames=probe/"frames";frames.mkdir(parents=True)
            other=probe/"trace";other.touch()
            discard_frame_dumps(run)
            self.assertTrue(frames.is_dir())
            receipt=probe/"receipt.json";receipt.write_text("{")
            with self.assertRaises(ValueError):discard_frame_dumps(run)
            receipt.write_text("{}")
            discard_frame_dumps(run,True);self.assertTrue(frames.is_dir())
            discard_frame_dumps(run);self.assertFalse(frames.exists())
            self.assertTrue(other.is_file() and receipt.is_file())

    def test_layer_matrix_continues(self):
        with tempfile.TemporaryDirectory() as tmp,contextlib.redirect_stdout(io.StringIO()):
            root=Path(tmp)
            def run(args,*_):
                folder=root/args.name;folder.mkdir()
                (folder/"result.json").write_text("{}")
                if getattr(args,"validation",False):raise ValueError("validation layer did not load")
                if args.name=="bad-create":raise ValueError("wrong fallback")
            with patch.object(matrix.stage_b,"run_case",run),patch.object(matrix.stage_b,"ART"),patch.object(matrix.api,"ART"):
                self.assertEqual(matrix.run_matrix("restricted",{},lambda:None,0,root),2)
                self.assertEqual(matrix.run_matrix("bad",{},lambda:None,0,root),1)
            states=json.loads((root/"restricted-matrix.json").read_text())["cases"]
            self.assertIn("not validated here",states["on"])
            self.assertIn("idle",states)

    def test_compiled_boundary(self):
        obj="tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe.p/rt_core_indexed_scene.cpp.obj"
        deps=subprocess.check_output(["ninja","-C",str(BUILD),"-t","deps",obj],text=True)
        self.assertIn("(VALID)",deps)
        forbidden=r"(?i)/(?:d3d9[^/]*|war3|nextgen)/|(?:_wire|/wire)\.h"
        self.assertNotRegex(deps.replace(chr(92),"/"),forbidden)

    def test_cinema_off_entry_points(self):
        root=Path(__file__).resolve().parents[1]/"tools/render_host/dxvk_core"
        gates=[
            ("rt/scene_fixture.cpp",r"if\(experiment\) backend->startSceneExperiment\("),
            ("nextgen/nextgen_runtime.cpp",r"if\(gltf.experiment\) gltf.experiment->copyDepth\("),
            ("nextgen/gltf_scene_pass.cpp",r"if\(cameraCull\) b.bounds=DrawBounds::from\("),
            ("nextgen/gltf_scene_pass.cpp",r"if\(experiment && experiment->traces\(\)\)\{[^}]*experiment->primitive\("),
            ("nextgen/gltf_scene_pass.cpp",r"if\(experiment && experiment->traces\(\)\) for\([^\n]*experiment->instance\("),
            ("nextgen/gltf_scene_pass.cpp",r"if\(cameraCull\)\{\s*std::vector<Instance> visible"),
        ]
        for file,pattern in gates:
            source=(root/file).read_text()
            with self.subTest(file=file,pattern=pattern):
                self.assertRegex(source,pattern)
                original=re.search(pattern,source).group(0)
                bypass=original[original.find(")")+1:]
                self.assertNotRegex(source.replace(original,bypass),pattern)

    def test_missing_annotation_fails(self):
        result=subprocess.run([BUILD/"tools/render_host/dxvk_core/warvk-rt-material-test.exe","--drop-alpha"],
                              capture_output=True,text=True)
        self.assertNotEqual(result.returncode,0)
        self.assertIn("caster material reconciliation",result.stderr)


if __name__=="__main__":
    unittest.main()
