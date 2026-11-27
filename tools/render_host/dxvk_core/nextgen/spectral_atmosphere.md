# Spectral atmosphere for cinematic looks

Set `atmosphere.model` to `"spectral"` in a cinematic config or timeline look. The default is `"stock"`. These parameters are decoded in the production host for both game capture and the no-game fixture. A minimal summit look is

```json
{
  "atmosphere": {
    "model": "spectral",
    "baseAltitudeKm": 1.2,
    "worldToKmScale": 0.0012,
    "visibilityKm": 73.045966,
    "ozoneDU": 300,
    "groundAlbedo": 0.8,
    "stratosphericAOD": 0.005,
    "exposureEV100": 10,
    "measure": true
  }
}
```

## Medium

| Parameter | Default | Meaning |
|---|---:|---|
| `molecularDensity`, `rayleighHeightKm` | 1, 8 | Molecular density relative to sea level and its exponential scale height |
| `ozoneDU`, `ozonePeakKm`, `ozoneHalfWidthKm` | 300, 25, 15 | Integrated ozone column, peak altitude, and half width of the triangular Bruneton profile |
| `visibilityKm`, `aerosolHeightKm`, `angstromExponent` | 82.13, 2, 1.3 | Meteorological optical range at 550 nm, exponential scale height and wavelength exponent |
| `aerosolAlbedo`, `aerosolG` | 0.95, 0.75 | Single-scattering albedo and Cornette–Shanks phase asymmetry |
| `backgroundAerosolPerKm` | 0 | Secondary 550 nm sea-level extinction for a mixed aerosol atmosphere, with 2 km scale height and exponent 1.3 |
| `stratosphericAOD`, `stratosphericHeightKm`, `stratosphericWidthKm` | 0.005, 20, 4 | Vertical optical depth at 550 nm, Gaussian centre and standard deviation |
| `stratosphericAngstrom`, `stratosphericAlbedo`, `stratosphericG` | 1.2, 1, 0.7 | Sulfate wavelength exponent, single-scattering albedo and phase asymmetry |
| `groundAltitudeKm`, `groundAlbedo` | 0, 0.8 | Altitude and neutral Lambertian reflectance of the global opaque boundary |
| `nightFloorCdM2`, `exposureEV100` | 0, 10 | Additional neutral dome luminance and optical exposure before the colour bridge |
| `spectralSamples`, `measure` | 21, false | 21 or 41 wavelength quadrature points and per-captured-frame photometry |

Observer altitude in km is `baseAltitudeKm + (world.z - seaLevelZ) * worldToKmScale`. The spectral solver uses a 6,371 km planet with a 100 km atmosphere. Keep a low global boundary when a nearby cloud bank should determine first light through the cloud march. Raising `groundAltitudeKm` places an opaque sphere at that height in every direction. The sea-level aerosol coefficient is `max(0, 3.912023/visibilityKm − 0.013557*molecularDensity − backgroundAerosolPerKm)`. Extinction above the molecular visibility limit is set by molecules and any explicit background aerosol.

Each path integrates component densities in km. Direct transmittance at wavelength λ is `exp(−Σ σᵢ(λ) Cᵢ)` on a clear path and zero in the planet's shadow. Rayleigh varies as λ⁻⁴. Each DU is 2.687×10²⁰ molecules/m². Dividing the ozone peak coefficient by the profile's half width preserves the column. The spectral solar irradiance in W/m²/nm and ozone cross sections in m² are tabulated from Bruneton's 2017 data. The Hillaire isotropic multiple-scattering closure includes directly illuminated Lambertian ground. There is no atmospheric refraction.

## Radiance, exposure and metering

The clear dome is integrated in W/m²/sr/nm, converted with Wyman's CIE 1931 fits, the wavelength interval and 683 lm/W. Its XYZ Y is cd/m². In fixed mode the grade multiplies photometric linear RGB by `1/(1.2 × 2^exposureEV100)`. A one-stop increase halves the signal. Leave `grade.exposure` at zero when authoring an optical EV track. Keep the existing response and framing as desired. The film host carries scene colour in FP16 up to the cinematic grade. Optical exposure is applied there once.

The beam texture stores transmitted solar irradiance converted to linear RGB and divided by 120,000. Its alpha channel carries the opaque boundary altitude in km. The sky, water, cloud samples, raster materials and ray-traced disc compute the geometric limb at the receiver height using that boundary. All direct consumers undo the fixed divisor and apply optical exposure. The disc divides irradiance by its authored solid angle. Its sky-view contribution is kept separate from diffuse sky radiance. Stars and the moon use the existing night assets. `sun.warmthTint` and `sun.intensity` belong to the stock atmosphere. Explicit `lighting.keyTint` and `lighting.fillTint` remain available on RT-owned surfaces. The 21/41 quadrature selector switches at its timeline key. The physical inputs, including ozone column and aerosol depth, can interpolate continuously.

`atmosphere.measure=true` writes `spectral.jsonl` beside each capture. `horizontal_lux` is clear-atmosphere cosine-weighted irradiance from the dome plus the horizontal solar beam. The record includes both components, observer altitude, and the azimuth-averaged top row's zenith xyY. `frame_log_mean_cd_m2` samples a 320×180 camera grid before grade. Clear-depth pixels use the unclipped dome, disc and cloud light. Surfaces use the composed colour at the existing 8-bit bridge. `pregrade_log_mean_cd_m2` separately meters every pixel of the actual pre-grade BGRA8 image. Both invert optical exposure and use a 0.0001 cd/m² log floor. Inspect the black and clipped fractions, especially on a very dark frame. Fires, stars and emissive textures retain their authored renderer units. For a half-adaptation exposure track anchored at frame 0, use `EV(t) = EV₀ + 0.5 log₂(Llog(t)/Llog(0))` with all metering frames at the same EV. An opt-in `WARVK_SPECTRAL_EXPORT_XYZ=1` also writes the unexposed 256×160 dome as little-endian RGBA32F on every metered capture. The first pixel's alpha contains the horizontal direct solar illuminance.

Cloud density and the lower and upper deck shapes come from the film cloud pass. Its spectral variant uses direct solar irradiance sampled at the cloud position, droplet phase, density shadows and a sky mean for diffuse incident light. The reflected panorama uses the same variant at the fixed lighting reference. Finite view-ray transmittance and in-scatter are separate 3D tables for surfaces and cloud samples. These tables can also serve the later summit-mist stage.

## Cinematic exposure and summit mist

When `atmosphere.model` is `spectral`, `atmosphere.exposureMode` defaults to `illuminance`. An explicitly authored `exposureEV100` selects fixed exposure unless an explicit mode overrides it. The illuminance mode integrates the cosine-weighted upper clear dome at the observer, including the direct horizontal beam. The meter excludes cloud cover, camera framing and land. In lux,

    EV100 = anchorEV100 + adaptationFraction * log2(max(0.000001, E_h) / referenceIlluminanceLux)

The defaults are 9.977, 0.5 and 1006.5 lux respectively. A fraction of zero locks exposure. One follows the full illuminance change. At zero degrees the summit east frame has a pre-tone-curve log mean near 0.18. The grade's independently authored exposure trim remains in stops. The meter uses the model observer altitude in each view.

The pre-grade linear surface stores 32768 cd/m2 per unit of photometric Y. Earlier mixed raster and lighting passes store extended sRGB in FP16 with scene white at 1228.8 cd/m2. Both are scene-referred. Bloom redistributes the authored fraction using two circular kernels before exposure. The grade writes the display target. The meter records physical luminance, float saturation, nonfinite pixels, integrated lux, EV and exposed log mean in `spectral.jsonl`.

Enable `summitMist.enabled` and set `volumes` to at most eight stationary local volumes. Give each a world-space `position`, positive `halfSize`, XYZ `rotationDegrees`, `shape` (ellipsoid, sphere or box), `density`, and `edgeFeather` as the fraction of its radius. Sphere uses the first radius. Peak extinction per world unit is `densityScale * 0.0006 * density / (1 + 0.5 * density)`; densities add in overlaps. Timeline keys interpolate the global `densityScale`, `phaseG` (default 0.72), `sunShare` (1), and `farWorld` (1800). A keyed replacement volume list takes effect on its key. The medium has no noise or drift.

The camera grid integrates 64 distance intervals with quadratic spacing and resolves up to the first opaque surface. The directional source uses Henyey-Greenstein and the local atmospheric solar beam. Only a current-frame aligned cascade authorizes directional light. `unshadowedControl` bypasses the maps for the comparison plate. For the ending set `sun.shadowElevationDeg` equal to the visible sun elevation or omit the override. The existing game volume remains a separate authored effect.

For the numerical audit use `atmosphere.scatteringDiagnostic` set to `single` with zero ground albedo, or use `directionalFirstEvent` to evaluate the angular phase at the first event of the multiple-scatter approximation. The default is `full`. For the cloud control use `clouds.spectralDiagnostic` values `previous`, `diffuseOnly`, or `previousDiffuseOnly`. Full lighting integrates the upper and lower hemispheric mean separately and attenuates incident diffuse light through the sampled cloud density.
## Cloud sea in metres

Set `atmosphere.model` to `spectral`, `clouds.enabled` to true and `clouds.realScaleSea` to true. The last key defaults to false. Its camera, solar-disc probe and lighting panorama all trace the same spherical layer. The angle of the limb follows the observer's height above the layer. A sky ray can travel beyond the camera's mesh far plane. A terrain ray terminates at its actual D32 depth.

| Look key under `clouds` | Unit and default | Meaning on this path |
|---|---|---|
| `baseZ`, `topZ` | World Z, 140 and 520 | Bottom and upper envelope, relative to the atmosphere's datum. Use −3940 and −1540 on the Stage D summit. |
| `billowSizeM` | 115 m | Characteristic horizontal size of a cluster. Smaller lobes and broader banks share one world-anchored field. |
| `billowReliefM` | 46 m | Available vertical relief below the upper envelope, limited to the thickness. |
| `seaExtinctionPerM` | 0.22 m⁻¹ | Peak extinction at unit density. Local humidity, the upper skin, and the authored `density` set the optical depth along each ray. |
| `coverage`, `density` | 0.6 and 1 | Humidity threshold and extinction multiplier. The summit uses coverage 0.84. Zero for either clears the lower sea. |
| `windSpeedXY` | World units/s, [3, 1] | Translates the density field in the scene's tangent plane. |
| `cirrusCoverage`, `cirrusAltitudeZ`, `cirrusIntensity` | 0, world Z 1800, 0.25 | Cover, bottom altitude and column-density multiplier for an optional separate upper bank. Coverage zero clears that bank. |
| `seaFringeHeightM`, `seaFringeExtinctionPerKm` | 12 m and 0.075 km⁻¹ | Scale height and peak extinction of dilute droplets above the local tops. A grazing ray accumulates this small extinction over kilometres. Set extinction to zero to photograph the dense deck alone. |
| `upperBankDepthM`, `upperBankRadiusKm` | 180 m and 24 km | Upper bank thickness and horizontal extent. Its outer 30% feathers around the fixed `valleyCenterXY`. Only the upper bank has a geographical cutoff. |

For 40 world units per metre set `atmosphere.worldToKmScale` to **0.000025**. Preserve the coefficient exactly when serialising the look. The summit's spectral datum is `atmosphere.baseAltitudeKm=3.5325` at world Z zero. A camera at Z 1900 is then 86 m above the cloud envelope. The lower sea has no distance-fade key. The older `noiseScale`, valley masks and terrain soft fade belong to the original marcher.

The operator integrates Beer–Lambert extinction through a curved layer with a spatially varying top. It computes the light source at the opacity-weighted mean distance. The spectral sky supplies directional irradiance for that source, and the solar table supplies the beam with the local Earth's-shadow test. The direct term includes an eight-interval density march toward the sun. The dilute fringe has its own opacity-weighted distance, sky and HG source, and tests both the local cloud limb and the planet limb for the solar beam. Its density decreases exponentially above the billows. Aerial transfer comes from the spectral atmosphere. This is a bounded approximation for stratiform clouds with rounded tops. It does not model detached towers or full multiple scattering between cloud banks.
