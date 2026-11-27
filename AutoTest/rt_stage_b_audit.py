"""Verify Vulkan API dump receipts from rt_stage_b.py matrix."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re

from rt_stage_b import ART, MISSING

EXTENSIONS = {"VK_KHR_acceleration_structure", "VK_KHR_ray_query", "VK_KHR_deferred_host_operations"}
MEMORY = ("vkAllocateMemory", "vkFreeMemory", "vkCreateBuffer", "vkDestroyBuffer", "vkBindBufferMemory",
          "vkBindBufferMemory2", "vkCreateImage", "vkDestroyImage", "vkBindImageMemory", "vkBindImageMemory2",
          "vkMapMemory", "vkUnmapMemory", "vkGetBufferMemoryRequirements2", "vkGetImageMemoryRequirements2")
PRIVATE = ("vkCreateShaderModule", "vkCreateComputePipelines", "vkCreatePipelineLayout", "vkCreateDescriptorPool",
           "vkCreateDescriptorSetLayout", "vkAllocateDescriptorSets", "vkCmdDispatch", "vkCreateQueryPool",
           "vkCmdWriteTimestamp", "vkCmdWriteTimestamp2")
PROBES = ("vkEnumerateDeviceExtensionProperties", "vkGetPhysicalDeviceFeatures2",
          "vkGetPhysicalDeviceQueueFamilyProperties", "vkGetPhysicalDeviceFormatProperties",
          "vkGetPhysicalDeviceProperties2")
AS_CALLS = ("vkCreateAccelerationStructureKHR", "vkCmdBuildAccelerationStructuresKHR",
            "vkGetAccelerationStructureBuildSizesKHR", "vkGetAccelerationStructureDeviceAddressKHR")


def require(ok, text):
    if not ok:
        raise ValueError(text)


def read(path):
    calls = defaultdict(list)
    for block in re.split(r"(?m)^Thread \d+, Frame \d+:\s*\n", path.read_text(errors="strict")):
        block = block.strip()
        if not block:
            continue
        name = re.match(r"^(vk\w+)\(", block)
        require(name, "unexpected API dump format")
        calls[name[1]].append(block)
    require(len(calls["vkCreateDevice"]) >= 1 and calls["vkAllocateMemory"] and calls["vkCreateBuffer"],
            "incomplete device or allocator trace")
    return calls


def compare(stock, other, *, requested=False, idle=False, discarded_device=False):
    base = stock["vkCreateDevice"]
    creates = other["vkCreateDevice"]
    require(len(base) == 1 and len(creates) == 1 + int(discarded_device), "unexpected create attempts")
    extensions = lambda b: set(re.findall(r'ppEnabledExtensionNames\[\d+\]:\s+const char\* = "([^"]+)"', b))
    require(extensions(base[0]) and not (extensions(base[0]) & EXTENSIONS), "stock extensions")
    if discarded_device:
        require(extensions(creates[0]) == extensions(base[0]) | EXTENSIONS
                and len(other["vkDestroyDevice"]) == len(creates), "optional device rollback differs")
    if not idle:
        require(creates[-1] == base[0], "stock Vulkan create info differs")
    else:
        require(extensions(creates[-1]) == extensions(base[0]) | EXTENSIONS, "enabled extension bundle differs")
        for feature in ("rayQuery", "accelerationStructure"):
            require(re.search(rf"\b{feature}:\s+VkBool32 = 1", creates[-1]), "missing enabled " + feature)
    for name in (*MEMORY, *PRIVATE):
        # Different worker scheduling may reorder independent allocations.
        require(Counter(stock[name]) == Counter(other[name]), name + " parameters/count differ")
    require(not any(other[n] for n in AS_CALLS), "unexpected AS work without a query")
    if not requested:
        for n in PROBES:
            require(len(stock[n]) == len(other[n]), n + " extra capability queries on OFF")
    return {"stock_extensions": len(extensions(base[0])), "creates": len(creates),
            "final_create_sha256": hashlib.sha256(creates[-1].encode()).hexdigest(),
            "memory_calls": {n: len(other[n]) for n in MEMORY},
            "private_call_checks": {n: len(other[n]) for n in PRIVATE}}


def audit(prefix):
    def trace(suffix):
        return read(ART / (prefix + "-" + suffix) / "api.txt")
    old = trace("reference")
    off = trace("off")
    results = {"film_off": compare(old, trace("stock")), "default": compare(old, trace("default")),
               "film_idle": compare(old, trace("idle"), requested=True, idle=True)}
    for m in MISSING:
        results[m] = compare(off, trace(m), requested=True, discarded_device=m=="dispatch")
    unmeasured = trace("unmeasured")
    require(len(unmeasured["vkCmdBuildAccelerationStructuresKHR"]) == 2, "unmeasured query did not build both AS")
    require(len(unmeasured["vkCmdDispatch"]) == len(off["vkCmdDispatch"]) + 1, "unmeasured query did not dispatch once")
    for name in ("vkCreateQueryPool", "vkGetQueryPoolResults", "vkCmdWriteTimestamp2", "vkCmdWriteTimestamp"):
        require(Counter(off[name]) == Counter(unmeasured[name]), name + " enabled for unmeasured query")
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix")
    parser.add_argument("--json", type=Path)
    args = parser.parse_args()
    result = audit(args.prefix)
    if args.json:
        args.json.write_text(json.dumps(result, indent=2))
    print(f"{len(result)} device-create and allocator comparisons passed")
