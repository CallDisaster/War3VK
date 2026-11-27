"""Round-trip independent HEALPix centre equations across face and ring boundaries."""
from pathlib import Path
from tempfile import TemporaryDirectory
import numpy as np
from rt_stage_x_convert import healpix_nested, blackbody, publish

def centres(n):
    # HEALPix base-face ring numbers and longitude origins (Gorski et al. 2005).
    jrll=np.repeat([2,3,4],4)
    jpll=np.array([1,3,5,7,0,2,4,6,1,3,5,7])
    ix,iy,face=(v.ravel() for v in np.indices((n,n,12)))
    ring=jrll[face]*n-ix-iy-1
    nr=np.minimum(np.minimum(ring,4*n-ring),n)
    shift=np.where(nr==n,(ring-n)%2,0)
    jp=(jpll[face]*nr+ix-iy+1+shift)//2
    phi=(jp-.5*(1+shift))*np.pi/(2*nr)
    z=np.where(ring<n,1-nr**2/(3.*n*n),np.where(ring>3*n,-1+nr**2/(3.*n*n),(2*n-ring)*2/(3.*n)))
    expected=face*n*n
    for bit in range(n.bit_length()-1):
        expected+=((ix>>bit)&1)<<(2*bit)
        expected+=((iy>>bit)&1)<<(2*bit+1)
    r=np.sqrt(1-z*z)
    np.testing.assert_array_equal(healpix_nested(r*np.cos(phi),r*np.sin(phi),z,n),expected)
for n in (1,2,8,32):
    centres(n)
for bv in (-.3,0,.65,1.85):
    np.testing.assert_allclose(blackbody(bv)@[.2126,.7152,.0722],1,atol=1e-10)
assert blackbody(1.85)[0]>blackbody(-.3)[0]


with TemporaryDirectory() as d:
    dest=Path(d)/"test.stars"
    with publish(dest) as stream:stream.write(b"complete")
    try:
        with publish(dest) as stream:
            stream.write(b"partial")
            raise OSError("interrupted conversion")
    except OSError:pass
    assert dest.read_bytes()==b"complete" and list(Path(d).iterdir())==[dest]
