"""Independent solid-angle/reference checks against actual cloud-light and optical textures."""
import json
import numpy as np
from pathlib import Path


def tex(image, u, v):
    h,w=image.shape[:2]
    x=np.clip(u*w-.5,0,w-1)
    y=np.clip(v*h-.5,0,h-1)
    ix=x.astype(int);iy=y.astype(int)
    fx=(x-ix)[:,None];fy=(y-iy)[:,None]
    a=(1-fx)*image[iy,ix]+fx*image[iy,np.minimum(ix+1,w-1)]
    b=(1-fx)*image[np.minimum(iy+1,h-1),ix]+fx*image[np.minimum(iy+1,h-1),np.minimum(ix+1,w-1)]
    return (1-fy)*a+fy*b


def compare_disc(folder):
    packed=np.fromfile(folder/"cloud_frame.bin","<f4")
    vp=packed[:16].reshape(4,4)
    uniforms=packed[48:].reshape(-1,4)
    eye=uniforms[0,:3].astype(float);sun=uniforms[3].astype(float)
    config=json.loads((folder/"config.json").read_text())
    ref=np.array(config["sun"]["lightReferenceWorld"])
    if np.linalg.norm(eye-ref)>.01:raise ValueError("film camera differs from fixed probe in reference case")
    atlas=np.fromfile(folder/"disc.rgba16f","<f2").reshape(32,32,4).astype(float)
    optical=np.fromfile(folder/"transmittance.rgba16f","<f2").reshape(64,256,4).astype(float)
    sky=np.fromfile(folder/"cloud_light.rgba16f","<f2").reshape(963,1902,4)
    altitude=uniforms[8]
    height=max(0,altitude[0]+(ref[2]-altitude[1])*altitude[2])
    horizon=-np.sqrt(height*(12720+height))/(6360+height)
    east=np.cross([0,0,1],sun[:3]);east/=np.linalg.norm(east)
    up=np.cross(sun[:3],east)
    grid=(np.arange(384)+.5)/192-1
    x,y=np.meshgrid(grid,grid)
    keep=x*x+y*y<=1
    x,y=x[keep],y[keep]
    dirs=sun[:3]+np.tan(sun[3])*(x[:,None]*east+y[:,None]*up)
    dirs/=np.linalg.norm(dirs,axis=1)[:,None]
    # The stock pass reconstructs D3D9 pixel centres with a half-pixel offset.
    world=eye+dirs*20000
    clip=np.column_stack((world,np.ones(len(world))))@vp
    uv=clip[:,:2]/clip[:,3,None]*[.5,-.5]+.5+[.5/1902,.5/963]
    if not np.all((uv>0)&(uv<1)):raise ValueError("reference disc leaves camera frustum")
    alpha=tex(atlas,.5+.5*x,.5-.5*y)[:,3]
    camera=tex(sky,*uv.T)[:,3]
    transmissive=dirs[:,2]>=horizon
    atmospheric=tex(optical,.5+.5*dirs[:,2],np.full(len(x),np.sqrt(np.clip(height,.05,100)/100)))[:,:3]
    tint=uniforms[4,:3]*uniforms[4,3]
    visible=np.mean(transmissive*alpha)
    rgb=np.mean((transmissive*alpha)[:,None]*atmospheric*tint,axis=0)
    gpu=json.loads((folder/"capture/rt_film_timing.jsonl").read_text())
    result=dict(camera_visible=float(np.mean(camera*transmissive)),probe_visible=float(visible),
                shader_visible=gpu["sun_disc_visible_fraction"],brute_rgb=list(rgb),shader_rgb=gpu["sun_reference_radiance_rgb"],
                mean_abs_cloud_transmittance_difference=float(np.abs(camera-alpha).mean()),samples=len(x))
    (folder/"reference.json").write_text(json.dumps(result,indent=2))
    if abs(visible-result["shader_visible"])>.012 or np.max(np.abs(rgb-np.array(result["shader_rgb"])))>.012:
        raise ValueError("direct shader disagrees with dense quadrature")
    if abs(visible-result["camera_visible"])>.035:raise ValueError("probe disagrees with visible film disc")
    print(json.dumps(result))


if __name__=="__main__":
    import sys
    compare_disc(Path(sys.argv[1]))
