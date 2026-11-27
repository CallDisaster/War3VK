"""Convert the local SVS, BSC5 and LAMBDA data to a linear photometric atlas.

Run with python -I. A texel contains linear sRGB luminance-equivalent cd/m2
and H-alpha in Rayleigh. Bright sources remain individual catalogue records.
"""
import argparse
import json
import math
import os
import struct
import tempfile
from contextlib import contextmanager
from pathlib import Path

os.environ["OPENCV_IO_ENABLE_OPENEXR"]="1"
import cv2
import numpy as np
from PIL import Image
from scipy.spatial import cKDTree

DATA=Path("D:/Video/GurreLieder_Cinema/sky_data")
NASA=DATA/"nasa_svs4851_deep_star_maps_2020"
OUT=DATA/"converted"
ZERO_LUX=2.54e-6  # photopic illuminance of a zero visual magnitude star
Y_BGR=np.array([.0722,.7152,.2126])
EQ_TO_GAL=np.array([[-.0548755604,-.8734370902,-.4838350155],
                    [.4941094279,-.4448296300,.7469822445],
                    [-.8676661490,-.1980763734,.4559837762]])

def catalogue():
    data=(DATA/"yale_bsc5_harvard_tdc/BSC5").read_bytes()
    if struct.unpack_from("<7i",data)!=(0,1,-9110,1,1,1,32) or len(data)!=28+9110*32:
        raise ValueError("unexpected Harvard BSC5 edition")
    dtype=np.dtype([("hr","<f4"),("ra","<f8"),("dec","<f8"),("spectrum","S2"),
                    ("vmag","<i2"),("dra","<f4"),("ddec","<f4")])
    cat=np.frombuffer(data,offset=28,dtype=dtype)
    return cat[(cat["ra"]!=0)|(cat["dec"]!=0)]

def xyz(ra,dec):
    return np.stack((np.cos(ra)*np.cos(dec),np.sin(ra)*np.cos(dec),np.sin(dec)),axis=-1)

def spectral_bv(code):
    # Dwarf intrinsic B-V anchors at decimal subclasses 0 and 10. Only two
    # spectral characters survive in the Harvard binary. Giants are approximate.
    b={ "O":(-.33,-.30),"B":(-.30,0.),"A":(0.,.30),"F":(.30,.58),
        "G":(.58,.81),"K":(.81,1.40),"M":(1.40,1.90),"N":(1.8,2.1),"C":(1.8,2.1),"S":(1.5,1.9)}
    s=code.decode("ascii","replace")
    a,z=b.get(s[:1],(.65,.65))
    return a+(z-a)*(int(s[1])*.1 if len(s)>1 and s[1].isdigit() else .5)

def blackbody(bv):
    # Ballesteros 2012 temperature, Planck spectrum, Wyman et al. 2013 XYZ fits.
    t=4600*(1/(.92*bv+1.7)+1/(.92*bv+.62))
    w=np.arange(380.,781.,5.)
    def g(c,a,b):return np.exp(-.5*((w-c)*np.where(w<c,a,b))**2)
    cmf=np.array([1.056*g(599.8,.0264,.0323)+.362*g(442,.0624,.0374)-.065*g(501.1,.049,.0382),
        .821*g(568.8,.0213,.0247)+.286*g(530.9,.0613,.0322),
        1.217*g(437,.0845,.0278)+.681*g(459,.0385,.0725)])
    tri=(w**-5/np.expm1(14387769./(w*t)))@cmf.T
    rgb=np.maximum([[3.2406,-1.5372,-.4986],[-.9689,1.8758,.0415],[.0557,-.204,1.057]]@tri,0)
    return rgb/(rgb@Y_BGR[::-1])

def native_xy(c,w,h):
    return ((.5-c["ra"]/(2*np.pi))%1)*w-.5,(.5-c["dec"]/np.pi)*h-.5

def calibrate(im,c):
    h,w=im.shape[:2]
    x,y=native_xy(c,w,h)
    nearest=cKDTree(xyz(c["ra"],c["dec"])).query(xyz(c["ra"],c["dec"]),k=2)[0][:,1]
    data=[]
    for i in np.where((nearest>.006)&(abs(c["dec"])<1.05)&(c["vmag"]>=200)&(c["vmag"]<630))[0]:
        u,v=round(x[i]),round(y[i])
        patch=im[v-7:v+8,(np.arange(u-7,u+8)%w)]
        lum=patch@Y_BGR
        bg=np.median(np.concatenate([lum[0],lum[-1],lum[:,0],lum[:,-1]]))
        core=lum[3:12,3:12]-bg
        ky,kx=np.unravel_index(core.argmax(),core.shape)
        if patch.max()>=.995 or math.hypot(ky-4,kx-4)>2.5 or core.sum()<=0:continue
        omega=(2*np.pi/w)*(np.pi/h)*np.cos(c["dec"][i])
        data.append([int(c["hr"][i]),c["vmag"][i]*.01,float(core.sum()*omega),float(c["dec"][i])])
    a=np.asarray(data)
    if len(a)<150:raise ValueError(f"catalogue and map do not register: {len(a)} unclipped apertures")
    residual=np.log10(a[:,2])+.4*a[:,1]
    mid=np.median(residual);mad=np.median(abs(residual-mid))
    keep=abs(residual-mid)<3.5*max(mad,.025)
    a=a[keep]
    slope,intercept=np.polyfit(a[:,1],np.log10(a[:,2]),1)
    return ZERO_LUX/10**np.median(residual[keep]),dict(apertures=len(a),slope=slope,
        scatterDex=float(np.std(np.log10(a[:,2])-slope*a[:,1]-intercept)),rows=a.tolist())

def erase(im,c):
    # Native map pixel centres are stretched in RA near the poles. Subtract
    # the local background only within the footprint of the catalogue image.
    h,w=im.shape[:2];x,y=native_xy(c,w,h)
    for i,(u,v) in enumerate(zip(np.rint(x).astype(int),np.rint(y).astype(int))):
        ry=5;rx=min(160,math.ceil(ry/max(.02,np.cos(c["dec"][i]))))
        yy=np.arange(max(0,v-ry-1),min(h,v+ry+2))
        xx=np.arange(u-rx-1,u+rx+2)
        patch=im[yy[:,None],xx%w]
        r=((xx-u)/rx)**2+((yy[:,None]-v)/ry)**2
        bg=np.median(patch[r>=1],axis=0)
        mask=r<=1
        patch[mask]=bg
        im[yy[:,None],xx%w]=patch

def fits():
    b=(DATA/"lambda_halpha_finkbeiner2003/lambda_halpha_fwhm06_0512.fits").read_bytes()
    def header(offset):
        cards={}
        for p in range(offset,len(b),80):
            row=b[p:p+80].decode("ascii")
            if row.startswith("END "):return cards,((p+80+2879)//2880)*2880
            if row[8:10]=="= ":cards[row[:8].strip()]=row[10:].split("/")[0].strip().strip("'").strip()
        raise ValueError("unterminated FITS header")
    primary,offset=header(0);table,start=header(offset)
    if primary["ORDERING"]!="NESTED" or primary["NSIDE"]!="512" or table["TFORM1"]!="E" or table["TUNIT1"]!="R":
        raise ValueError("unexpected HEALPix table")
    return np.frombuffer(b,dtype=">f4",offset=start,count=12*512**2).astype("f4")

def healpix_nested(x,y,z,n=512):
    za=np.abs(z);tt=(np.arctan2(y,x)%(2*np.pi))/(np.pi*.5)
    a=np.floor(n*(.5+tt-.75*z)).astype(int);b=np.floor(n*(.5+tt+.75*z)).astype(int)
    af,bf=a//n,b//n
    face=np.where(af==bf,af|4,np.where(af<bf,af,bf+8))
    ix=b%n;iy=n-1-a%n
    polar=za>2/3
    q=np.floor(tt).astype(int).clip(0,3);t=tt-q
    length=n*np.sqrt(np.maximum(0,3*(1-za)))
    j=np.minimum(n-1,(t*length).astype(int));k=np.minimum(n-1,((1-t)*length).astype(int))
    face=np.where(polar,q+np.where(z>0,0,8),face)
    ix=np.where(polar,np.where(z>0,n-1-k,j),ix);iy=np.where(polar,np.where(z>0,n-1-j,k),iy)
    def spread(v):
        v=(v|(v<<8))&0x00ff00ff;v=(v|(v<<4))&0x0f0f0f0f
        v=(v|(v<<2))&0x33333333
        return (v|(v<<1))&0x55555555
    return face*n*n+spread(ix)+2*spread(iy)

@contextmanager
def publish(path):
    # Never expose a truncated sidecar to another host loading the same atlas.
    fd=tempfile.NamedTemporaryFile(mode="wb",dir=path.parent,prefix=path.name+".",suffix=".partial",delete=False)
    temp=Path(fd.name)
    try:
        with fd:yield fd
        temp.replace(path)
    finally:
        temp.unlink(missing_ok=True)

def convert(w):
    if w not in (4096,8192,16384):raise ValueError("atlas width")
    OUT.mkdir(exist_ok=True)
    cv2.setNumThreads(2)
    c=catalogue()
    im=cv2.imread(str(NASA/"hiptyc_2020_16k.exr"),cv2.IMREAD_UNCHANGED)
    factor,stats=calibrate(im,c)
    print("aperture calibration",factor,stats["apertures"],stats["slope"],stats["scatterDex"],flush=True)
    erase(im,c)
    h=w//2
    faint=cv2.resize(im,(w,h),interpolation=cv2.INTER_AREA) if w<im.shape[1] else im
    del im
    mw=cv2.imread(str(NASA/"milkyway_2020_16k.exr"),cv2.IMREAD_UNCHANGED)
    if w<mw.shape[1]:mw=cv2.resize(mw,(w,h),interpolation=cv2.INTER_AREA)
    lines=fits()
    prefix=OUT/f"sonne-{w}"
    dest=prefix.with_suffix(".atlas")
    with publish(dest) as fd:
        fd.write(struct.pack("<8sII",b"WVKSKY01",w,h))
        ra=(.5-(np.arange(w)+.5)/w)*2*np.pi
        for start in range(0,h,32):
            dec=(.5-(np.arange(start,min(h,start+32))[:,None]+.5)/h)*np.pi
            eq=xyz(*np.broadcast_arrays(ra,dec));gal=eq@EQ_TO_GAL.T
            rgba=np.empty((*eq.shape[:2],4),dtype="<f2")
            rgba[:,:,:3]=np.maximum(0,(mw[start:start+len(eq)]+faint[start:start+len(eq)])[:,:,::-1])*factor
            rgba[:,:,3]=np.clip(lines[healpix_nested(*gal.transpose(2,0,1))],0,65504)
            fd.write(rgba.tobytes())
    colours={s:blackbody(spectral_bv(s)) for s in np.unique(c["spectrum"])}
    with publish(prefix.with_suffix(".stars")) as fd:
        fd.write(struct.pack("<8sI",b"WVKSTR01",len(c)))
        for star in c:
            rgb=colours[star["spectrum"]]*ZERO_LUX*10**(-.004*star["vmag"])
            fd.write(struct.pack("<I7f",int(star["hr"]),star["ra"],star["dec"],star["dra"],star["ddec"],*rgb))
    fig=Image.open(NASA/"constellation_figures_4k.tif").convert("L")
    with publish(prefix.with_suffix(".figures")) as fd:
        fd.write(struct.pack("<8sII",b"WVKFIG01",*fig.size)+fig.tobytes())
    with publish(prefix.with_suffix(".json")) as fd:
        fd.write(json.dumps(dict(width=w,hrStars=len(c),mapCdM2PerUnit=factor,**stats),indent=1).encode("ascii"))
    print(dest,dest.stat().st_size,flush=True)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--width",type=int,default=8192)
    convert(p.parse_args().width)

