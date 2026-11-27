# Catalogue sky for cinematic captures

The default star model is `procedural`. To render a catalogue sky, select the spectral atmosphere and point the host at a converted atlas. The camera uses the geographic orientation by default. For a capture made before Stage X, set `camera.legacyMirror` to true to recover its original left and right.

```json
{
  "atmosphere": {"model":"spectral", "exposureMode":"illuminance"},
  "stars": {
    "model":"catalog", "atlas":"night/sonne-8192.atlas",
    "latitudeDeg":29.6, "localSiderealTimeHours":17.20,
    "northAzimuthDeg":82.956, "epochYear":2026.25,
    "photographicExposure":true, "nightEV100":-3.7,
    "nightAdaptationFraction":0.95, "nightAdditionalLux":0.003482
  }
}
```

`stars.atlas` resolves relative to the main configuration. An absolute path is also supported. When the field is absent, the catalogue model reads `WARVK_STAR_ATLAS` from the host process. Keep the sibling `.figures` and `.stars` files from the same conversion. A missing or malformed asset is a capture error. The procedural path requires no astronomy files.

## Authoring the observation

| Key in `stars` | Default | Meaning |
|---|---:|---|
| `latitudeDeg` | 29.6 | Geodetic latitude, north positive. |
| `localSiderealTimeHours` | 17.6 | Local mean sidereal time, in hours. A star on the meridian has RA of date equal to LST. Timeline interpolation takes the shortest 24-hour arc. |
| `northAzimuthDeg` | 90 | World bearing of true north, measured from +X toward +Y. At 90°, east is +X. |
| `epochYear` | 2000 | Julian year. Each bright source moves by its catalogue proper motion. The celestial sphere precesses to the mean equator and equinox of date (IAU 1976). |
| `intensity`, `hAlphaScale` | 1, 1 | Gain for the extraterrestrial layers, and additional gain for the H-alpha line alone. |
| `pointSources`, `constellationFigures` | true, false | Enable individual BSC5 points, or overlay the supplied figure map for identification. |
| `psfSigmaPx` | 0.32 | Gaussian standard deviation in raster pixels, integrated over the pixel footprint. Film bloom remains available in the grade. |
| `greenRayleigh`, `redRayleigh`, `sodiumRayleigh` | 200, 45, 45 | Intrinsic zenith line intensities in R at 557.7, 630.0 and 589 nm. |
| `airglowAltitudeKm`, `continuumCdM2` | 95, 0.000035 | Green/sodium/neutral-continuum shell height and zenith continuum luminance. The oxygen red line uses a 250 km shell. |
| `saturation`, `contrast` | 1, 1 | Colour saturation and luminance power about 0.00025 cd/m² on celestial radiance only. Unit settings preserve the source scale. |
| `photographicExposure`, `nightEV100` | false, −3.7 | Enable photographic metering and set EV100 of its night branch at the reference reading. |
| `nightAdaptationFraction` | 0.95 | Maximum rise in EV per doubling of metered illuminance, from 0 to 1. |
| `nightReferenceLux` | 0.000001 | Clear-atmosphere meter reading in lux at which the night branch equals `nightEV100`. |
| `nightAdditionalLux` | 0.003482 | Constant lux added to both sides of the night exposure ratio. This authoring parameter slows adaptation at the dark end. It adds no radiance. |
| `nightJoinWidthEV` | 0.12 | Half-width of the join in branch separation, in EV. Zero selects a hard minimum. |
| `zodiacalPoleS10` | 60 | Zodiacal luminance at the ecliptic pole, in equivalent tenth-magnitude solar-colour stars per square degree. Zero disables the dust column. |
| `scatteredStarlightScale` | 1 | Gain on the single molecular scattering of incident stellar light. Zero disables this contribution. |

The night branch is `N = nightEV100 + nightAdaptationFraction * log2((L + nightAdditionalLux) / (nightReferenceLux + nightAdditionalLux))`. Here L is the same atmospheric horizontal illuminance used in Stage T, with a lower bound of 0.000001 lx. D is the configured Stage T EV100. For join width w greater than zero the grade uses `min(N,D) - max(w - abs(N-D), 0)^2/(4*w)`. At and beyond `N ≥ D+w` the result is exactly Stage T. The old angle keys `nightEndDeg` and `twilightEndDeg` are deprecated and ignored. Each frame can be rendered independently.

With fixed author parameters, the night derivative with respect to log2 illuminance is `nightAdaptationFraction * L/(L+nightAdditionalLux)`. The Stage T slope is its adaptation fraction (zero for locked exposure). In the join the slope is a weighted average of those two slopes. All are between zero and one. This constrains metered exposure. Sky rotation, the distribution of light around the horizon, cloud motion and the tone curve also affect the mean of an actual camera image. Independently animated grade or exposure keys can change it further.

In the Sonne setup the corrected film clock is option A. The fixed LST 17.6 h / Sun −18° composition is a test pose. The three Stage X2 looks and the measured hand-over elevations are in `docs/agent-history/2026-11-25-rt-stage-x2-report.md`. When retaining a much brighter night exposure, check that the night EV can reach the Stage T curve at the desired illuminance. Increasing a slope beyond one would reintroduce the reversal.

## Radiance, resolution and credit

The catalogue atmosphere tabulates multiple scattering down to solar zenith cosine −1. Sky radiance and aerial perspective use the same coordinates. At a grazing planetary shadow the direct illumination of each scattering point integrates four area strips of the solar disc. A zero `atmosphere.nightFloorCdM2` leaves the solved twilight and the celestial emitters. The spectral molecular density is authored with `atmosphere.molecularDensity`.

Zodiacal light uses a smooth, optically thin heliocentric dust cloud. The calculation integrates incident solar irradiance proportional to inverse squared solar distance, dust density proportional to radius to the power −1.34, an exponential vertical profile, and a single Henyey–Greenstein phase with g = 0.25. Sixty S10(V) gives about 50 µcd/m² at the ecliptic pole. The DIRBE smooth-cloud model informs the radial exponent. The single vertical and phase laws approximate the broad visible-light gradient. Dust bands, the gegenschein and site-specific brightness can differ. [Kelsall et al. (1998)](https://doi.org/10.1086/306380) [Leinert et al. (1998)](https://doi.org/10.1051/aas:1998105)

The incident stellar source averages the calibrated faint map over the visible hemisphere and adds the above-horizon bright catalogue flux. First-order molecular in-scattering uses a phase-averaged incident field, the optical column, and the molecular share of extinction. These are additive emitted and scattered radiances before exposure. The red and sodium airglow of the photographic preset is an explicit artistic gain. This is a clear-sky model for a dark site.

The catalogue world colour, its snapshot, linear resolve and bloom chain use FP32 to preserve signals at astronomical exposure. An authored grade contrast greater than one keeps its usual slope and pivot at middle grey (0.18). Below the pivot, each positive channel follows `0.18*(x/0.18)^contrast`. This preserves faint reflections. Display quantization, negative post-saturation channels, and the toe of the authored tone curve can still produce black.

A zero-visual-magnitude source contributes 2.54 × 10⁻⁶ lx above the atmosphere. Each magnitude contributes a factor (10^{-0.4V}). The converted bright catalogue stores integrated linear RGB flux with photopic Y in lx. The producer derives an approximate intrinsic B−V from the Harvard binary's two-character spectral classification, evaluates a Planck spectrum at the Ballesteros colour temperature and integrates it with Wyman et al.'s analytic CIE fits. A star's flux is divided by the solid angle subtended by the pixel. Three effective colour transmittances from the spectral solar LUT approximate the final atmospheric attenuation. Refraction, nutation, parallax and aberration are omitted.

The map stores faint stellar radiance in linear sRGB with luminance in cd/m², plus H-alpha line intensity in Rayleigh in its fourth channel. Local BSC5 footprints are removed from the Hipparcos/Tycho map; unresolved stars within such a footprint may also be removed. A single multiplicative calibration is fit from unclipped, isolated HipTyc apertures with BSC5 magnitudes. It is approximate across the SVS magnitude range. The CPU converter writes the calibration sample and regression in the sibling JSON.

One Rayleigh is (10^{10}/(4π)) photons per square metre, second and steradian. Photon energy is (hc/λ). The line coefficients use the CIE 1931 2° colour matching functions, 683 lm/W and XYZ-to-linear-sRGB. Airglow intensities are example dark-site parameters within the variable ranges described by Leinert et al., *The 1997 reference of diffuse night sky brightness*, A&AS 127 (1998), DOI 10.1051/aas:1998105. The van Rhijn multiplier for an optically thin spherical shell is ([1-((R+h)/(R+H))^2(1-μ^2)]^{-1/2}). Here (R=6371) km, (h) is receiver height, (H) the emitting shell height and (μ) the viewing elevation sine. Planet occultation and the atmosphere's beam table act along each viewing direction. These intensities do not constitute a measurement at 三嗯措.

| Data | Credit |
|---|---|
| Deep Star Maps 2020, Milky Way and Hipparcos/Tycho components, figure overlay | NASA/Goddard Scientific Visualization Studio, Ernie Wright (SVS 4851). Hipparcos-2, Tycho-2, Gaia DR2 (ESA/Gaia/DPAC) and UCAC3. |
| BSC5 | Yale Bright Star Catalogue, 5th revised edition, Hoffleit & Warren. Binary distributed by Harvard TDC. |
| H-alpha template, 6 arcmin | Douglas P. Finkbeiner, ApJS 146, 407 (2003), distributed by NASA LAMBDA. Galactic NESTED HEALPix, Nside 512. |

The equirectangular RGBA16F base costs 256 MiB at 8192×4096, or 1024 MiB at 16384×8192. GPU mip levels add about one third. The camera evaluates catalogue point sources directly. Reflective materials and native water read a common 4096×2048 floating-point environment map at their reflection direction. Time at a native water draw comes from the saved film sample in this mode. H-beta and the dust reflection nebulae around rho Ophiuchi require separate spectral or observational constraints and are omitted.

