"""Offline Stage A regressions, including negative controls on the actual analysis functions."""
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import unittest

from PIL import Image
import numpy as np
import rt_stage_a_blocker as blocker
import rt_stage_a_locations as locations
import rt_stage_a_summary as report

ROOT=Path(__file__).resolve().parents[1]
HOST=ROOT/"tools/render_host/dxvk_core"
CENSUS=None
if "--census" in sys.argv:
    index=sys.argv.index("--census")
    CENSUS=Path(sys.argv[index+1]).resolve()
    del sys.argv[index:index+2]


def put(path,data):
    path.write_text(json.dumps(data),encoding="utf8")


def check_off_source(source):
    # Work on copies in the mutation test. No mutation of the shared checkout.
    def need(condition,why):
        if not condition:
            raise ValueError(why)
    cpp=source["d3d9_backend.cpp"]
    raster=cpp.split("void D3D9Backend::recordDraw(",1)[1].split("void D3D9Backend::draw(",1)[0]
    need("m_geometry" not in raster and "witness" not in raster,"observer in stock draw loop")
    need(len(re.findall(r"if \(m_geometry && m_geometry->inWorld\(\)\)\s+for [^\n]+observeDraw",cpp))==2,
         "unconditional batch observation")
    need(re.search(r"if \(m_geometry && !slot.dynamic && !slot.index16\)\s+m_geometry->locations.vertices.upload",cpp),
         "unconditional static location mirror")
    geo=source["rt/geometry_observer.cpp"]
    need(geo.index("if (!path || !*path) return {};")<geo.index("make_unique<GeometryObserver>"),"OFF constructs geometry sink")
    runtime=source["nextgen/nextgen_runtime.cpp"]
    need(re.search(r'if \(value \? [^\n]+stageATimers[^\n]+\n\s*timerOwner = std::make_unique<rt::FilmTimers>',runtime),
         "unconditional timer construction")
    mesh=source["nextgen/gltf_scene_pass.cpp"]
    need("else recordOpaque<false>" in mesh,"missing plain glTF dispatch")
    loop=mesh.split("for(auto i:order)",1)[1].split("void GltfScenePass::renderShadowCasters")[0]
    for line in loop.splitlines():
        if "timers->" in line:
            need("if constexpr (Measured)" in line,"timer in plain glTF loop")
    need("VK_QUERY_RESULT_WAIT_BIT" not in source["rt/film_timers.cpp"],"blocking timestamp read")


class StageA(unittest.TestCase):
    def test_off_path(self):
        names=["d3d9_backend.cpp","rt/geometry_observer.cpp","rt/film_timers.cpp",
               "nextgen/nextgen_runtime.cpp","nextgen/gltf_scene_pass.cpp"]
        src={n:(HOST/n).read_text("utf8") for n in names}
        check_off_source(src)
        mutations=[(names[0],"if (m_geometry && m_geometry->inWorld())","if (true)","batch observation"),
                   (names[1],"if (!path || !*path) return {};","/* removed */","return"),
                   (names[2],"VK_QUERY_RESULT_64_BIT","VK_QUERY_RESULT_WAIT_BIT","blocking"),
                   (names[3],"if (value ?","if (true || value ?",""), # use a definite unconditional construction below
                   (names[4],"if constexpr (Measured) timers->start(rt::Pass::Mask)","timers->start(rt::Pass::Mask)","plain glTF")]
        mutations.append((names[0],"if (m_geometry && !slot.dynamic && !slot.index16)",
                          "if (!slot.dynamic && !slot.index16)","static location mirror"))
        for n,old,new,reason in mutations:
            changed=dict(src)
            if n==names[3]:
                changed[n]=re.sub(r'if \(value \? [^\n]+stageATimers[^\n]+','if (true)',src[n])
            else:
                changed[n]=src[n].replace(old,new)
            self.assertNotEqual(changed[n],src[n])
            with self.subTest(source=n), self.assertRaises(ValueError):
                check_off_source(changed)

    def test_receiver_hooks_are_x64_only(self):
        def check(source):
            stack=[]
            for line in source.splitlines():
                directive=line.strip()
                if re.match(r"#\s*(if|ifdef|ifndef)\b",directive): stack.append(directive)
                elif re.match(r"#\s*(else|elif)\b",directive): stack[-1]=directive
                elif re.match(r"#\s*endif\b",directive): stack.pop()
                if re.search(r"(?:filmTimestamp|setFilmTimestamp|m_filmTimestamp)",line):
                    if not any(re.fullmatch(r"#\s*ifdef\s+_WIN64",s) for s in stack):
                        raise ValueError("unconditional receiver timing in x86")
        for name in ("d3d9_war3_shadow.h","d3d9_war3_shadow.cpp"):
            source=(ROOT/"src/d3d9"/name).read_text("utf8")
            check(source)
            with self.assertRaisesRegex(ValueError,"x86"):
                check(source+"\nfilmTimestamp(ctx,2);\n")

    def test_paired_pacing(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            first=dict(frames=1,bucketUs=250,buckets=[[3,1]],over=0,overUs=0,maxUs=1000,atSeconds=10)
            def receipt(bucket,n):
                last=dict(first,frames=n+1,buckets=[[3,1],[bucket,n]],maxUs=(bucket+1)*250,atSeconds=20)
                return dict(ok=True,observer=dict(controlPlane=dict(framePaceSettled=first,framePaceEnd=last)))
            put(p/"off",receipt(7,1000)); put(p/"on",receipt(11,1000))
            diff=report.pace(p/"off",p/"on")
            self.assertEqual(diff["delta_ms"]["p99Ms"],1)
            put(p/"on",receipt(11,99))
            with self.assertRaisesRegex(ValueError,"1000-frame"): report.pace(p/"off",p/"on")

    def test_picture_comparison(self):
        with tempfile.TemporaryDirectory() as tmp:
            a,b=Path(tmp)/"a",Path(tmp)/"b"
            for p in (a,b):
                p.mkdir()
                Image.new("RGBA",(3,3),"white").save(p/"view.png")
                put(p/"capture_manifest.json",dict(complete=True,frames=[dict(t=1,file="view.png")]))
            self.assertEqual(report.pictures(a,b)["identical_before_ui_frames"],1)
            im=Image.open(b/"view.png").convert("RGBA")
            im.putpixel((1,1),(255,255,255,254)); im.save(b/"view.png")
            with self.assertRaisesRegex(ValueError,"differs"): report.pictures(a,b)

    def test_timing_identity_and_quantiles(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp); frames=[]; rows=[]
            for i in range(1,49):
                name=f"{i}.png"; (p/name).touch()
                frames.append(dict(sourceFrame=i,t=i/24,file=name))
                passes={s:dict(cpu_ms=i,gpu_ms=None if s in report.CPU_ONLY else i/2,calls=1) for s in report.PASSES}
                rows.append(dict(frame=i,t=i/24,passes=passes,load_ms=9,declined_draws=0,
                                 view_interval_ms=5 if i>1 else None,local_committed_bytes=99))
            put(p/"capture_manifest.json",dict(complete=True,frames=frames))
            def save():
                (p/"rt_film_timing.jsonl").write_text("\n".join(map(json.dumps,rows)))
            rows[9]["passes"]["clouds"]["gpu_ms"]=None
            save(); result=report.timing(p)
            self.assertEqual(result["passes"]["frame"]["cpu_ms"],dict(n=48,median=24.5,p95=46,p99=48))
            self.assertEqual(result["missing_gpu"],1)
            for row in rows:
                row.update(placed=1, triangles=2, mask_triangles=2, legacy_accepted=1,
                           camera_hash="camera", pose_hash="pose")
            save()
            film=p/"film"; film.mkdir()
            for f in p.iterdir():
                if f.is_file(): (film/f.name).write_bytes(f.read_bytes())
            self.assertEqual(report.compare(p,film)["matched_film_views"],48)
            rows[0]["camera_hash"]="other-camera"; save()
            with self.assertRaisesRegex(ValueError,"camera_hash"): report.compare(p,film)
            rows[-1]["frame"]=1; save()
            with self.assertRaisesRegex(ValueError,"identity"): report.timing(p)

    def test_label_identity_gate(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            ref=np.array([[1,2],[0,65535]],dtype=np.uint16)
            for name in ("reference","submitted","accepted"):
                Image.fromarray(ref).save(p/f"{name}.png")
            entry=dict(frame=4,map=2,device=1,game_frame=38,reference="reference.png",submitted="submitted.png",
                       accepted="accepted.png",labels={"1":{"class":"walking_unit","cases":["hero"]},
                       "2":{"class":"tree","cases":["off_camera_blocker"],"outside":True}})
            put(p/"labels",entry)
            trace={(2,1,4):dict(width=2,height=2,game_frame=38,has_shadow_frame=1)}
            self.assertEqual(report.accumulate_labels(trace,p/"labels")["decision"],"UNDETERMINED")
            Image.fromarray(np.array([[2,1],[0,0]],dtype=np.uint16)).save(p/"accepted.png")
            self.assertEqual(report.accumulate_labels(trace,p/"labels")["decision"],"NO_GO")
            second=dict(entry,frame=5,game_frame=39)
            (p/"labels").write_text("\n".join(map(json.dumps,[entry,second])),encoding="utf8")
            trace[(2,1,5)]=dict(trace[(2,1,4)],game_frame=39)
            result=report.accumulate_labels(trace,p/"labels")
            self.assertIn("persistent_ghost",result["failures"])
            self.assertEqual(result["persistent_ghost_ids"],2)
            entry["game_frame"]=39; put(p/"labels",entry)
            with self.assertRaisesRegex(ValueError,"game frame"): report.accumulate_labels(trace,p/"labels")

    def test_spatial_records_and_map_join(self):
        record=locations.DRAW.pack(3,0,0,0,1,0,0xffffffff,0xffffffff,0,0xffffffff,
                                   0,0,0,100,200,0,124,230,5)
        header=lambda n:locations.FRAME.pack(1,2,n,1)
        wire=b"WVKLOC01"+header(1)+struct.pack("<I",1)+record+header(2)+struct.pack("<I",0x80000001)
        frames=list(locations.frames(io.BytesIO(wire)))
        self.assertEqual(frames[0][1],frames[1][1])
        with self.assertRaisesRegex(ValueError,"truncated"):
            list(locations.frames(io.BytesIO(wire[:-1])))
        draw=locations.decode(locations.DRAW.unpack(record))
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"placed.json"
            put(p,[dict(id="tree",model="tree.mdx",position=[110,212,1]),
                   dict(id="unseen",model="other.mdx",position=[0,0,0])])
            _,match=locations.read_placed(p,0)
            self.assertEqual(match(draw),["tree"])
            self.assertEqual(match(dict(draw,kind="terrain")),[])
            self.assertEqual(match(dict(draw,origin=None,bounds=None)),[])
            refs=json.loads(p.read_text()); refs.append(dict(id="overlap",model="rock.mdx",position=[110,212,1]))
            put(p,refs); _,match=locations.read_placed(p,0)
            self.assertEqual(set(match(draw)),{"tree","overlap"})

    def test_control_geometry(self):
        with tempfile.TemporaryDirectory() as tmp, redirect_stdout(io.StringIO()):
            out=Path(tmp)/"control"
            blocker.authored_card(out,(0,0,0))
            cfg=json.loads((out/"blocker.json").read_text())
            mdx=(out/"rt_blocker.mdx").read_bytes()
            at=mdx.index(b"VRTX"); self.assertEqual(struct.unpack_from("<I",mdx,at+4)[0],3)
            self.assertEqual(np.reshape(struct.unpack_from("<9f",mdx,at+8),(3,3)).tolist(),cfg["triangle"])
            # Orthographic test camera looking straight down. Shift the receiver camera 1100 units.
            proj=np.diag([.001,.001,.001,1])
            proj[3,2]=.5
            proj[2,0]=.001
            def sample(x,decision):
                view=np.eye(4); view[3,0]=-x
                return dict(view=view.flatten(),projection=proj.flatten(),viewport=(0,0,640,480),
                            witness=decision,sun=(-np.array(cfg["to_sun"])).tolist())
            control=sample(0,[1,1,0]); outside=sample(1300,[1,1,0])
            self.assertEqual(blocker.measure([control,outside],cfg)["decision"],"CONTROL_PASS")
            outside["witness"]=[0,0,1]
            self.assertEqual(blocker.measure([control,outside],cfg)["decision"],"UNDETERMINED")
            outside["witness"]=[0,0,0]
            result=blocker.measure([control,outside],cfg)
            self.assertEqual(result["decision"],"NO_GO")
            self.assertGreater(result["missing_pixels"],0)
            self.assertEqual(blocker.measure([outside],cfg)["decision"],"UNDETERMINED")

    @unittest.skipUnless(CENSUS,"use Meson warvk-rt-census-test for the production loader")
    def test_census_loader(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            for name in ("a","b"):
                Image.new("RGBA",(8,4)).save(p/f"{name}.png")
            (p/"pos.bin").write_bytes(struct.pack("<9f",0,0,0,1,0,0,0,1,0))
            def mat(mode,tex):
                return {"alphaMode":mode,"pbrMetallicRoughness":{"baseColorTexture":{"index":tex}}}
            put(p/"set.gltf",dict(asset={"version":"2.0"},buffers=[{"uri":"pos.bin","byteLength":36}],
                bufferViews=[{"buffer":0,"byteLength":36}],accessors=[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],
                materials=[mat("OPAQUE",0),mat("MASK",1),mat("BLEND",1)],textures=[{"source":0},{"source":1}],
                images=[{"uri":"a.png"},{"uri":"b.png"}],meshes=[{"primitives":[{"attributes":{"POSITION":0},"material":i} for i in range(3)]}],
                nodes=[{"mesh":0,"children":[1]},{"mesh":0},{"mesh":0}],scenes=[{"nodes":[0]},{"nodes":[2]}],scene=0))
            scene=dict(assets=[{"id":"m","path":"set.gltf","windSway":1}],instances=[{"asset":"m"},{"asset":"m","scale":[-1,1,1]}])
            def census():
                put(p/"scene.json",scene)
                data=subprocess.check_output([CENSUS,p/"scene.json"],stderr=subprocess.PIPE,text=True)
                return json.loads(data)["scenes"][0]
            r=census()
            expected=dict(source_vertices=9,source_triangles=3,placements=12,placed_vertices=36,placed_triangles=12,
                          legacy_placements=8,mask_triangles=4,wind_placements=12,image_entries=2,texture_base_bytes=256,
                          texture_mipped_bytes=300,mesh_bytes=9*64+9*4)
            self.assertEqual({k:r[k] for k in expected},expected)
            scene["assets"][0]["castShadow"]=False
            self.assertEqual(census()["legacy_triangles"],0)


if __name__=="__main__":
    unittest.main()
