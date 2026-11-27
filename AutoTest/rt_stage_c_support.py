"""Shared post-receipt housekeeping and Vulkan layer status for the measurement runners."""
import json
from pathlib import Path
import shutil
import stat


def discard_frame_dumps(run, keep=False):
    probe = Path(run) / "probe"
    frames = probe / "frames"
    if keep or not (probe / "receipt.json").is_file() or not frames.exists():
        return
    json.loads((probe / "receipt.json").read_text("utf8"))
    def redirected(path):
        return path.is_symlink() or bool(getattr(path.lstat(),"st_file_attributes",0) & stat.FILE_ATTRIBUTE_REPARSE_POINT)
    if (probe.resolve().parent != Path(run).resolve() or redirected(probe)
            or frames.resolve().parent != probe.resolve() or redirected(frames)):
        raise ValueError("unexpected probe frames path")
    shutil.rmtree(frames)
