"""Independent spherical-triangle projection and aperture photometry of actual pre-grade captures."""
import argparse
import os
from pathlib import Path

import numpy as np
from scipy.spatial import cKDTree
from rt_stage_x_convert import catalogue, ZERO_LUX, spectral_bv, blackbody
from rt_stage_x_views import ART,config,render,e,write,label

# HR numbers, from the identified catalogue positions. Sky separation is measured
# on the sphere, so azimuth wrapping and a near-zenith star have no special case.
NAMES={7001:"Vega",7557:"Altair",7924:"Deneb",6134:"Antares",6527:"Shaula",6705:"Eltanin",
       5984:"Acrab",7121:"Nunki",7176:"Deneb el Okab (Epsilon Aquilae)",6879:"Kaus Australis",
       7796:"Sadr",5340:"Arcturus",5793:"Alphecca",5563:"Kochab",4905:"Alioth",424:"Polaris",
       4301:"Dubhe",4534:"Denebola",5056:"Spica"}

def horizon(ra,dec,year=2026.,lst=17.59,lat=29.6):
    # Meeus, Astronomical Algorithms, chapter 21: forward spherical precession,
    # independent of the renderer's inverse rotation matrices.
    t=(year-2000)/100
    a,b,c=np.radians(np.array([2306.2181*t+.30188*t*t+.017998*t**3,
        2306.2181*t+1.09468*t*t+.018203*t**3,2004.3109*t-.42665*t*t-.041833*t**3])/3600)
    sa=np.cos(dec)*np.sin(ra+a)
    ca=np.cos(c)*np.cos(dec)*np.cos(ra+a)-np.sin(c)*np.sin(dec)
    z=np.sin(c)*np.cos(dec)*np.cos(ra+a)+np.cos(c)*np.sin(dec)
    ha=np.radians(15*lst)-np.arctan2(sa,ca)-b
    cd=np.sqrt(np.maximum(0,1-z*z));phi=np.radians(lat)
    return np.column_stack([-cd*np.sin(ha),z*np.cos(phi)-cd*np.cos(ha)*np.sin(phi),
                            z*np.sin(phi)+cd*np.cos(ha)*np.cos(phi)])

def project(stars,bearing,elevation,fov,w,h):
    a,b=np.radians([bearing,elevation])
    forward=np.array([np.sin(a)*np.cos(b),np.cos(a)*np.cos(b),np.sin(b)])
    right=np.array([np.cos(a),-np.sin(a),0]);up=np.cross(right,forward)
    focal=h/(2*np.tan(np.radians(fov*.5)));dist=stars@forward
    uv=np.stack([w*.5+focal*(stars@right)/dist,h*.5-focal*(stars@up)/dist],axis=-1)
    return uv,dist,(forward,right,up,focal)

def analyse(folder,background,bearing,el,fov):
    c=catalogue();world=horizon(c["ra"]+26*c["dra"],c["dec"]+26*c["ddec"])
    w,h=1400,760
    uv,depth,basis=project(world,bearing,el,fov,w,h)
    local=cKDTree(world).query(world,k=2)[0][:,1]
    cap=folder/"capture"
    image=np.fromfile(cap/"catalog-scene.rgba32f",dtype="<f4").reshape(h,w,4)[:,:,:3]*32768.
    image-=np.fromfile(background/"capture/catalog-scene.rgba32f",dtype="<f4").reshape(h,w,4)[:,:,:3]*32768.
    beam=np.fromfile(cap/"catalog-beam.rgba16f",dtype="<f2").reshape(128,2048,4).astype(float)
    hp=np.sqrt(3.585/100)*128-.5
    rows=[];rgb_weights=np.array([.2126,.7152,.0722])
    for i,((x,y),z) in enumerate(zip(uv,depth)):
        if z<=0 or not(10<x<w-10 and 10<y<h-10) or world[i,2]<.17 :continue
        isolated=bool(local[i]>=.008)
        if not isolated and int(c[i]["hr"]) not in NAMES:continue
        ix,iy=round(x),round(y);sl=image[iy-5:iy+6,ix-5:ix+6]
        back=np.median(np.concatenate([sl[0],sl[-1],sl[:,0],sl[:,-1]]),axis=0)
        lum=(sl-back)@rgb_weights
        yy,xx=np.mgrid[iy-5:iy+6,ix-5:ix+6]
        core=(xx-x)**2+(yy-y)**2<3.2**2
        bright=np.maximum(lum,0)*core
        if bright.sum()<=0:continue
        cx=(xx*bright).sum()/bright.sum();cy=(yy*bright).sum()/bright.sum()
        forward,right,up,focal=basis
        d=forward+right*((cx-w*.5)/focal)-up*((cy-h*.5)/focal);d/=np.linalg.norm(d)
        err=np.degrees(np.arctan2(np.linalg.norm(np.cross(d,world[i])),d@world[i]))
        bp=(.5+.5*world[i,2])*2048-.5
        def linear(row):
            j=int(bp);return beam[row,j,:3]*(j+1-bp)+beam[row,j+1,:3]*(bp-j)
        j=int(hp);tr=linear(j)*(j+1-hp)+linear(j+1)*(hp-j)
        rgb=blackbody(spectral_bv(c[i]["spectrum"]))
        observed=lum[core].sum()*z**3/focal**2/(tr@(rgb*rgb_weights))
        if observed<=0:continue
        hr=int(c[i]["hr"]);v=.01*c[i]["vmag"]
        rows.append(dict(hr=hr,isolated=isolated,name=NAMES.get(hr,""),V=v,fluxLux=observed,offsetDeg=err,
                         azimuthDeg=np.degrees(np.arctan2(d[0],d[1]))%360,altitudeDeg=np.degrees(np.arcsin(d[2])),
                         predictedAzDeg=np.degrees(np.arctan2(world[i,0],world[i,1]))%360,
                         predictedAltDeg=np.degrees(np.arcsin(world[i,2])),pixel=[cx,cy]))
    return rows

def run(name,host):
    folder=ART/label(name);folder.mkdir()
    records=[]
    os.environ["WARVK_CATALOG_PHOTOMETRY"]="1"
    for title,az,el in [("east",85,46),("south",188,38),("west",275,48),("north",0,52)]:
        p=folder/title;p.mkdir()
        config(p,az,el,70,[-18],scene=False,clouds=False,meter=True,warmup=1,stars=dict(localSiderealTimeHours=17.59,saturation=1,contrast=1,hAlphaScale=1))
        render(p,host,extent=(1400,760))
        dark=folder/(title+"-background");dark.mkdir()
        config(dark,az,el,70,[-18],scene=False,clouds=False,meter=True,warmup=1,
               stars=dict(localSiderealTimeHours=17.59,saturation=1,contrast=1,hAlphaScale=1,pointSources=False))
        render(dark,host,extent=(1400,760))
        records+=analyse(p,dark,az,el,70)
    write(folder/"apertures.json",records)
    named={r["name"]:r for r in records if r["name"]}
    isolated=[r for r in records if r["isolated"]]
    mags=np.array([r["V"] for r in isolated]);flux=np.log10([r["fluxLux"] for r in isolated])
    fit=np.polyfit(mags,flux,1)
    stats=dict(named=named,apertures=len(mags),slope=fit[0],scatterDex=np.std(flux-np.polyval(fit,mags)),
               medianRatio=np.median(10**flux/(ZERO_LUX*10**(-.4*mags))))
    write(folder/"result.json",stats)
    print(len(named),"named stars. Maximum separation",max(r["offsetDeg"] for r in named.values()),"slope",fit[0],flush=True)
    if len(named)<10 or max(r["offsetDeg"] for r in named.values())>.05 or abs(fit[0]+.4)>.005:raise ValueError("photographic acceptance failed")
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("name");p.add_argument("--host",type=Path,default=e.HOST)
    args=p.parse_args();run(args.name,args.host.resolve())

