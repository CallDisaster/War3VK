"""CPU regressions for the device-create audit, off path, and compiled core dependencies."""
from collections import defaultdict
from pathlib import Path
import re
import subprocess
import sys
import unittest

from rt_stage_b import check_accounting
from rt_stage_b_audit import compare, MEMORY, PROBES

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / "tools/render_host/dxvk_core"
BUILD = Path(sys.argv.pop()) if len(sys.argv) == 2 and Path(sys.argv[1]).is_dir() else ROOT / "build64_render_host_rt_20261123_a"


def forbidden_dependencies(paths):
    return [p for p in paths if re.search(r"(?:^|/)(?:d3d9[^/]*|war3|nextgen)(?:/|$)|(?:_wire|/wire)\.h$",
                                          p.replace("\\", "/"), re.I)]


def check_switch(host, adapter):
    arm = re.search(r'if \(enabled\(L"WARVK_RT_DEVICE"\)\)(.*?)else\s+owner.device = owner.adapter->createDevice\(\);',
                    host, re.S)
    if not arm or 'rt::createRequestedDevice' not in arm[1] or host.count('rt::createRequestedDevice') != 1:
        raise ValueError("stock startup gate")
    if "return createDevice(nullptr, nullptr);" not in adapter:
        raise ValueError("stock create callback")
    if not re.search(r'#ifdef _WIN64\s+proc \? proc\(user, deviceInfo, &device\) :\s+#endif\s+'
                     r'vk->vkCreateDevice\(m_handle, &deviceInfo, nullptr, &device\);',adapter):
        raise ValueError("stock Vulkan call")
    if "VK_KHR_ACCELERATION_STRUCTURE" in adapter or "VK_KHR_RAY_QUERY" in adapter:
        raise ValueError("RT bundle in stock adapter")


class TestStageB(unittest.TestCase):
    def test_dependency_boundary(self):
        for stem in ("scene", "query", "query_resources"):
            obj = f"tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe.p/rt_core_{stem}.cpp.obj"
            deps = subprocess.check_output(["ninja","-C",str(BUILD),"-t","deps",obj],text=True)
            self.assertIn("(VALID)",deps)
            self.assertEqual(forbidden_dependencies(deps.splitlines()[1:]),[])
        self.assertEqual(len(forbidden_dependencies(["SDK/include/d3d9.h","a/war3/pose.h",
                                                    "a/nextgen/gltf.h","a/d3d9_annotation_wire.h"])),4)

    def test_off_path(self):
        host=(HOST/"d3d9_backend.cpp").read_text("utf8")
        adapter=(ROOT/"src/dxvk/dxvk_adapter.cpp").read_text("utf8")
        check_switch(host,adapter)
        for bad_host,bad_adapter in [
            (host.replace('if (enabled(L"WARVK_RT_DEVICE"))','if (true)'),adapter),
            (host,adapter.replace('return createDevice(nullptr, nullptr);','return createDevice(proc,user);')),
            (host,adapter.replace('#ifdef _WIN64\n      proc ?', '#if 1\n      proc ?')),
        ]:
            with self.assertRaises(ValueError):
                check_switch(bad_host,bad_adapter)

    def test_accounting(self):
        counts = {"vertices":2, "instances":2, "materials":2, "rays":2, "results":2, "scratch":2,
                  "blas":3, "tlas":3, "descriptor_layout":1, "descriptor_pool":1, "descriptor_set":1,
                  "pipeline_layout":1, "shader":1, "pipeline":1, "timestamps":1}
        rows = {k: dict(created=v, destroyed=v, allocation_bytes=1, driver_host_live_bytes=0)
                for k,v in counts.items()}
        receipt = dict(resources=rows, peak_device_bytes=len(rows), live_device_bytes=0,
                       cpu_ms=[1,2,3], gpu_ms=[1,2,3])
        check_accounting(receipt)
        for key, value in (("peak_device_bytes", 0), ("live_device_bytes", 64), ("gpu_ms", [1,float("nan"),2])):
            with self.assertRaises(ValueError):
                check_accounting(dict(receipt, **{key:value}))
        for changed in (dict(rows, blas=dict(rows["blas"], destroyed=2)),
                        {k:v for k,v in rows.items() if k!="shader"}):
            with self.assertRaises(ValueError):
                check_accounting(dict(receipt, resources=changed))

    def test_api_audit(self):
        stock = defaultdict(list)
        stock["vkCreateDevice"]=['ppEnabledExtensionNames[0]: const char* = "VK_KHR_swapchain"\nfeature = 1']
        for name in (*MEMORY,*PROBES): stock[name]=["unchanged"]
        compare(stock,stock)
        for name in ("vkCreateDevice", "vkAllocateMemory", "vkCreateBuffer", "vkGetPhysicalDeviceFeatures2",
                     "vkCreateComputePipelines", "vkCmdBuildAccelerationStructuresKHR"):
            changed=defaultdict(list,{k:list(v) for k,v in stock.items()})
            changed[name].append("extra")
            with self.assertRaises(ValueError):
                compare(stock,changed)
        changed=defaultdict(list,stock)
        changed["vkCreateDevice"]=[stock["vkCreateDevice"][0].replace("feature = 1","feature = 0")]
        with self.assertRaisesRegex(ValueError,"create info"):
            compare(stock,changed)


if __name__=="__main__":
    unittest.main()
