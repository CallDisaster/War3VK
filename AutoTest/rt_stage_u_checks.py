"""Read the captured D32 and the cloud operator's optical outputs after the PNG fence."""
import numpy as np

def examine(run,case,expect_sea=True):
    w,h=1902,963
    constants=np.fromfile(run/"frame_uniforms.bin","<f4")[-140:]
    # Three row-major matrices and 23 vec4s in the production frame block.
    inv=constants[16:32].reshape(4,4).astype("f8")
    eye=constants[48:51]
    vp=constants[52:56]
    depth_range=constants[56:60]
    z=np.fromfile(run/"raster-depth.r32","<f4").reshape(h,w)
    transfer=np.fromfile(run/"cloud-light.rgba16f","<f2").reshape(h,w,4)[:,:,3].astype("f4")
    distance=np.fromfile(run/"cloud-distance.r32","<f4").reshape(h,w)*.025
    yy,xx=np.indices(z.shape,dtype="f8")
    ndcx=(xx-vp[0])/vp[2]*2-1
    ndcy=1-(yy-vp[1])/vp[3]*2
    def point(depth):
        ndc=np.stack((ndcx,ndcy,depth,np.ones_like(depth)),axis=-1)
        world=ndc@inv
        return world[:,:,:3]/world[:,:,3:]
    pos=point((z-depth_range[0])*depth_range[1])
    rayvec=point(np.full_like(z,.75))-point(np.full_like(z,.25))
    if depth_range[3]<0:rayvec*=-1
    ray=rayvec/np.linalg.norm(rayvec,axis=2)[:,:,None]
    radial=np.linalg.norm(pos[:,:,:2]-eye[:2],axis=2)*.025
    real=z!=depth_range[2]
    submerged=real & (pos[:,:,2]<-3940) & (radial>900) & (radial<4200)
    result={"finite_transfer":bool(np.isfinite(transfer).all()),"submerged_pixels":int(submerged.sum())}
    if submerged.any():
        tr=transfer[submerged]
        result.update(submerged_max_transfer=float(tr.max()),submerged_p99_transfer=float(np.percentile(tr,99)),
                      submerged_pixels_over_one_percent=int((tr>.01).sum()))
    opaque=transfer<.01
    # The shader writes a distance moment below Tr=.995. The separate R16
    # alpha store can round across that threshold. Require one half-float
    # step of clearance before using a moment; clear rays hold maxT instead.
    hit=transfer<.9945
    tangent=case in ("tangent","tangent-body")
    result["distance_pixels_km"]={f"{lo}-{hi}":int((hit & (distance>=lo*1000) & (distance<hi*1000)).sum())
                                  for lo,hi in [(0,1),(1,2),(2,5),(5,15),(15,40)]}
    if expect_sea and not tangent:
        if submerged.sum()<1000 or not np.all(opaque[submerged]):
            raise AssertionError(f"{case}: the sea transmits a buried range base: {result}")
    across=np.degrees(np.arcsin(np.clip(ray[:,:,2],-1,1)))
    if tangent:
        result["elevation_bins"]=[]
        for el in [-.9,-.6,-.4,-.36,-.34,-.32,-.30,-.28,-.26,-.24,-.20,0]:
            mask=abs(across-el)<.003
            if not mask.any(): continue
            cloudy=mask&(transfer<.995)
            result["elevation_bins"].append(dict(elevation_deg=el,pixels=int(mask.sum()),
                mean_transfer=float(transfer[mask].mean()),median_distance_km=(
                    float(np.median(distance[cloudy]))*.001 if cloudy.any() else None)))
        result["farthest_cloud_km"]=float(distance[hit].max())*.001 if hit.any() else 0.
        # Centre meridian, with neighbouring columns averaged, at the 2-degree
        # diagnostic field of view. The file retains the finite-pixel transfer.
        mid=slice(w//2-12,w//2+13)
        angle=across[:,mid].mean(axis=1)
        tr=transfer[:,mid].mean(axis=1)
        order=np.argsort(angle)
        np.savetxt(run/"horizon-profile.txt",np.column_stack((angle[order],tr[order])),
                   fmt="%.8f",header="ray_elevation_deg remaining_transmittance")
        transition=(tr>.10)&(tr<.90)
        result["partial_rows_10_90"]=int(transition.sum())
        if np.any(transition):
            result["partial_width_deg"]=float(np.ptp(angle[transition]))
        increasing=np.maximum.accumulate(tr[order])
        result["threshold_elevations_deg"]={str(level):float(np.interp(level,increasing,angle[order]))
                                           for level in (.1,.5,.9)}
        thresholds=result["threshold_elevations_deg"]
        result["width_10_90_deg"]=thresholds["0.9"]-thresholds["0.1"]
        if expect_sea:
            bins={r["elevation_deg"]:r["mean_transfer"] for r in result["elevation_bins"]}
            if bins[-.4]>.02 or bins[-.24]-bins[-.4]<.10 or bins[0]<.85:
                raise AssertionError(f"curved horizon transmittance: {result}")
            # Dense cloud is bounded by the curved top. Dilute droplets above
            # it move the optical centroid towards the observer. Only the
            # body-only control can constrain that range by the dense limb.
            if case=="tangent-body" and (bins[-.28]<.99 or not 28<result["farthest_cloud_km"]<46):
                raise AssertionError(f"dense cloud tangent: {result}")
    tile=run/"billows.rgba16f"
    if tile.exists():
        atlas=np.fromfile(tile,"<f2").reshape(1024,1024,4).astype("f4")
        edge=max(np.max(np.abs(atlas[i]-atlas[j])) for i,j in [(0,-2),(1,-1)])
        edge=max(edge,max(np.max(np.abs(atlas[:,i]-atlas[:,j])) for i,j in [(0,-2),(1,-1)]))
        result["atlas_guard_max_error"]=float(edge)
        if edge>.003:raise AssertionError(f"nonperiodic billow atlas: {edge}")
    if not result["finite_transfer"]:raise ValueError("nonfinite optical transfer")
    return result
