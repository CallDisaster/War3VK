"""A bright flash and a dark flash must both count, exactly at the middle frame."""
from pathlib import Path
import tempfile
import numpy as np
from PIL import Image
from rt_stage_e2_metrics import measure


def main():
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp);files=[]
        base=np.full((963,1902),64,dtype="u1")
        ref=root/"reference.png";Image.fromarray(base).save(ref)
        for i in range(3):
            frame=base.copy()
            if i==1:
                frame[500,700]=164;frame[600,800]=14
                frame[400,900]=240  # sky/upper image lies outside the measurement
            path=root/f"f{i}.png";Image.fromarray(frame).save(path);files.append(path)
        measured=measure(files,[ref]*3)
        mid=measured["frames"][1]
        assert mid["flicker"]==2,mid
        assert mid["spikes"]==1,mid
        assert abs(mid["mae"]-150/(1902*439))<1e-10,mid
        assert "flicker" not in measured["frames"][0] and "flicker" not in measured["frames"][2]
        assert measure([ref]*3,[ref]*3)["mean"]["change"]==0
    print("two signed impulses, ROI, endpoints and reference identity passed")


if __name__=="__main__":main()
