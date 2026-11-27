已冻结 E2 最终宿主和独立的调色宿主，两份 SHA-256 见下表。重建无工作，12 项测试通过。
成片默认用四个等权主可见性样本。只重建漫射光照，叶脉、草茎和石岸的细节都保留下来。
按您修订后的 2× 参照，白天清晰度为 100.7%，夜岸为 90.2%。夜岸仍有过量闪点和闪烁。
夜岸每视图中位 1.65 秒，白天 1.95 秒。白天有 23/47 个稳态视图超过 2 秒。
1900 帧火光相对误差从 53.7% 降到 0.88%，2700 帧第一束阳光从 82.0% 降到 1.02%。
云故障在第二对运行中复现。四帧的六张输入图和 CPU 端常量逐项相同，云光与距离两张输出都不同。

## Builds and pictures

| Copy | SHA-256 |
|---|---|
| [Final E2 host](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e2/host/warvk-d3d9-host-dev.exe) | `a44584d4b9c4590d7d6462ac87ebe7187225877b8b14d70e628804604cb37032` |
| [Gels-only grading host](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e2/host-gels/warvk-d3d9-host-dev.exe) | `f944f928f7a23b90ed5e64e0959702bea9682863ef241b069796215202d54231` |

I merged the gels into the current material and frame blocks by hand. The separate sky-specular gain is preserved. Both RGB vectors default to unity, including in a value-initialized compute frame. The set's direct sun and the sun at a bounce hit receive `lighting.keyTint`. Sky diffuse receives `lighting.fillTint` after its scale. The reference probe, D2 control, albedo diagnostic, fire and sky specular retain their original inputs. The vectors accept finite cubic overshoot. Before starting reconstruction, I built, passed the eleven existing tests and compared 3480 A after eight warm-ups against frozen E. Every pixel matched. The grading executable has retained that checksum. [Gel parity](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e2/gel-parity/parity.json)

The 150% crops show 1502 A at the shore and 3480 A among the near plants. The old filter spreads the firelit rock edge and erases veins on the large leaf. Both remain legible in E2. Fine bright flecks are still visible around the fire. [Owner preview, 772,662-byte JPEG](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e2/owner-preview.jpg)

## Reconstruction and motion

The compute pass filters incident sky diffuse and bounce over a 7×7 neighbourhood, gated by geometric normal and depth along the view ray. It reapplies the receiver's diffuse colour. Direct sun and fire retain their own shadow edges. Specular, emission and transmitting two-sided leaves bypass spatial filtering. At a mixed material footprint the demodulation uses resolved diffuse radiance divided by resolved diffuse colour. Subtracting separately rounded FP16 terms in an earlier version produced 96 negative bounce pixels at 1900. The final resolve adds the reconstructed diffuse terms to the other lighting. The minimum was zero at both check frames.

The set has a twice-width, twice-height material raster. The stock colour, post passes and protected pixels stay at native size. Four real primary samples per owned pixel use the full lighting sequence and resolve in scene-linear light before the shoulder and 8-bit bridge. A centre-owned silhouette with no covered subpixel falls back to the native centre. Where only some subpixels are owned, the resolve averages those owned samples. This leaves a native ownership boundary against the sky and matte.

Compared with rendering the whole frame at twice the size, the owned-pixel route preserves compositing and the protected matte at their production resolution. On the shore, the simpler whole-frame render was faster. In daylight it took 2.193 s per view against 1.949 s for the owned-pixel resolve.

The defaults are `lighting.coverageSamples=4`, `lighting.coverageEdgesOnly=false` and `lighting.coverageCenterWeight=0`. A workgroup shades the four samples in parallel. Its finished PNG matched the serial diagnostic path exactly at 1900 and 2700. Both routes passed synchronisation validation. The centre-weight look key remains available. The measured 80%-centre experiment also used edge classification and partitioned sky directions across subpixels.

The shore covers all 96 frames from 1502 through 1597 A at sky scale 20 with the film's hearth. The day window covers all 48 frames from 3480 through 3527 A at scale 6. The following measurements use your revised comparison against the whole-frame 2× render. MAE and Δ change are luma levels. Spikes are the median on every eighth frame as in `flicker.py`. Flicker is the mean count of pixels that depart from both adjacent frames by more than 30 levels in the same direction. Gradient is relative to the reference. The individual window receipts retain per-frame MAE and all-frame spike counts. Wall timings are medians of separate runs. The two Stage E shore timings each have three steady samples. [Measurements](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e2/measurements.json)

**Shore, 1502–1597 A**

| Treatment | MAE | Δ change | Spikes | Flicker | Gradient | Wall s/view |
|---|---:|---:|---:|---:|---:|---:|
| Point sample | 4.49 | +0.92 | 19,140.5 | 24,223 | 119.6% | 0.378 |
| Old colour filter | 4.64 | -2.63 | 3,688.5 | 5,846 | 51.0% | 0.378 |
| Diffuse only, depth gate | 4.38 | +0.56 | 18,848 | 23,379 | 112.6% | 0.404 |
| Add geometric normal gate | 4.35 | +0.65 | 18,915 | 23,638 | 114.1% | 0.404 |
| Whole frame 2× | 0.00 | +0.00 | 4,155.5 | 9,442 | 100.0% | 1.261 |
| Four equal samples, initial serial build | 4.00 | -0.64 | 6,053.5 | 11,115 | 90.3% | 1.395 |
| Final E2 | 4.01 | -0.64 | 6,045 | 11,109 | 90.2% | 1.654 |

**Near grass, 3480–3527 A**

| Treatment | MAE | Δ change | Spikes | Flicker | Gradient | Wall s/view |
|---|---:|---:|---:|---:|---:|---:|
| Point sample | 4.51 | +0.94 | 8,528 | 22,336 | 115.7% | 0.723 |
| Old colour filter | 6.12 | -2.90 | 3,754.5 | 8,448 | 62.5% | 0.709 |
| Diffuse only, depth gate | 4.53 | +0.71 | 8,518 | 22,222 | 112.7% | 0.721 |
| Add geometric normal gate | 4.53 | +0.72 | 8,524.5 | 22,282 | 112.8% | 0.876 |
| Whole frame 2× | 0.00 | +0.00 | 2,739.5 | 16,749 | 100.0% | 2.193 |
| Four equal samples, initial serial build | 3.61 | -0.05 | 3,125.5 | 17,442 | 100.7% | 2.371 |
| Final E2 | 3.61 | -0.05 | 3,124.5 | 17,442 | 100.7% | 1.949 |

On the shore, coverage accounts for most of the improvement. Adding the normal gate alone changed the flicker count from 23,379 to 23,638. In the final resolve, four samples brought it to 11,109 against 9,442 in the reference, a factor of 1.18. Spikes were 1.45× the reference. By the original all-frame shore measure E2 scored 5,990 spikes, 5.49 levels of change and 5.05% jumps. E2 retains 90.2% of the reference gradient, below your 95–105% band. In daylight it retains 100.7%, with 1.04× the reference flicker and 1.14× the spikes. I kept the equal-weight picture you selected.

I also rendered the first eight frames of each window four times at 2× resolution with different off-axis sample positions. The zero-jitter control matched the regular camera exactly. The table compares against the resulting 16-primary reference after linear-light averaging. On the shore, E2 tracks the reference mean change to 0.02 levels and still has 1.81× its flicker and 3.73× its spikes. Those counts show the remaining coverage error even where the average change agrees. [Shore per-frame results](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e2/night-16.json) · [Day per-frame results](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e2/day-16.json)

| Leading eight frames | MAE | Δ change | Spikes | Flicker | Gradient |
|---|---:|---:|---:|---:|---:|
| Night point | 4.68 | +1.42 | 19,183 | 28,366 | 140.7% |
| Night old filter | 4.61 | -2.29 | 3,685 | 7,011 | 60.1% |
| Night 2× | 3.24 | +0.67 | 4,283 | 14,448 | 117.8% |
| Night E2 | 3.17 | -0.02 | 6,045 | 15,966 | 106.4% |
| Night reference | 0.00 | +0.00 | 1,622 | 8,814 | 100.0% |
| Day point | 3.64 | +1.24 | 7,670 | 20,991 | 121.6% |
| Day old filter | 5.66 | -2.63 | 3,191 | 7,646 | 64.5% |
| Day 2× | 2.99 | +0.34 | 2,493 | 15,848 | 105.6% |
| Day E2 | 1.73 | +0.28 | 2,777 | 16,439 | 106.4% |
| Day reference | 0.00 | +0.00 | 1,735 | 14,266 | 100.0% |

## Cost and the hearth

At 96 lighting samples the final shore/day medians were **1.654/1.949 s wall** and **1.574/1.795 s GPU**. Direct transport took 1.381/1.520 s GPU. Process CPU, summed across threads, was 2.203/2.906 s. Wall p95 was 1.747/2.255 s. The maxima were 1.773/2.261 s. Zero of 94 steady shore views and 23 of 47 steady day views exceeded 2 s. Timing excludes the first capture of each launch. Peak accounted device memory was 4,237,990,352 bytes, about 476 MiB above the native Stage E lit control. At 80 samples the daylight median was 1.960 s and p95 was 2.086 s. Eleven of 47 views exceeded 2 s. Transport fell to 1.434 s GPU. I kept 96 samples as the default.

| Direct term | E colour filter | E point sample | Four samples before emitter refinement | Final E2 |
|---|---:|---:|---:|---:|
| Fire at 1900 | 53.72% | 43.90% | 32.91% | **0.88%** |
| Sun at 2700 | 82.04% | 1.42% | 1.02% | **1.02%** |
| Fire at 2700 | 56.52% | 53.77% | 38.74% | **0.64%** |

Each percentage is linear RGB MAE divided by the corresponding 2,048-sample reference mean, with matching primary coverage. The old colour filter explains most of the first-sun error. At night, 100 pixels carried 93.9% of the unfiltered fire error. The pixels covered by the protected tarn in M carried 97.3% of that error in A. Within one fire radius the point-sampled error was 1.2%. At 150–450 world units it was 70.3%. E2 increases disc quadrature to 2,048 samples where a narrow GGX reflection overlaps the emitter. On the same point samples the latter bin fell to about 0.2%. The attenuation law and material roughness stayed the same.

## Cloud experiment

I stopped on the first divergent pair after 27 min 34 s including lock waits. All 48 frame pairs in `r07` matched. On `r08`, captures **40, 42, 43 and 48** differed on **540, 587, 747 and 1,421** pixels, with maximum channel changes of **18, 14, 18 and 19**. On each frame the six sampled-image hashes and CPU-side dispatch uniform bytes matched. **Both cloud light and cloud distance differed.** The six inputs were scene depth, sky view, transmittance, base noise, detail noise and weather. The depth hash came from the actual sampled D32 view, decoded after the final colour copy. The march outputs are the first measured difference. Late image hashes cannot establish what was visible to every invocation during dispatch, so the underlying cause remains open. Both manifests and the eight differing PNGs are retained. [Cloud receipt](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e2/cloud-sweep/result.json)

## Checks and reproduction

The final rebuild reported `no work to do`. All twelve Meson targets passed. The production decoder agreed with the asset census on every field. A deliberately wrong flicker count failed the new test. Validation loaded on the production and diagnostic stills and on the M and B checks. At 1900 M, all 1,113,552 unowned pixels, including 306,743 tarn pixels, matched the Stage E render with the same warm-up count. All eight off-path A/M fixture pictures at 1900, 2700, 3053 and 3480 matched frozen E pixel for pixel after eight warm-ups. [Eight-view parity](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e2/release-off/parity.json)

I ran the no-game fixture throughout. The live film comparison belongs to the owner. Production changes are confined to the x64 host and its RT variants. Artifacts occupy 1,157,317,193 bytes (1.16 GB).

Run from the DXVK root in PowerShell with a fresh prefix. The wrappers check the pause flag and acquire the shared locks. The full-frame yardstick host contains the gels and fixture extent change.

```powershell
$a = (Resolve-Path 'AutoTest/artifacts/rt_stage_e2').Path
$h = "$a/host/warvk-d3d9-host-dev.exe"
$y = "$a/yardstick-bin/warvk-d3d9-host-dev.exe"
$p = 'cv-e2'
python -B AutoTest/rt_stage_e2.py build
python -B AutoTest/rt_stage_e2.py tests
$bin = 'build64_render_host_rt_20261123_a/tools/render_host/dxvk_core'
python -B AutoTest/rt_stage_a_assets.py --decoded "$bin/warvk-rt-asset-census.exe" --json "$a/$p-assets.json"
Get-FileHash $h,"$a/host-gels/warvk-d3d9-host-dev.exe"
python -B AutoTest/rt_stage_e2.py gel-check "$p-gels"
python -B AutoTest/rt_stage_e2_verify.py off "$p-off" --host $h
python -B AutoTest/rt_stage_e2_window.py "$p-yard-night" 1502 96 --scale 2 --chunk 24 --set lighting.skyScale=20 --set lighting.reconstruction=0 --host $y
python -B AutoTest/rt_stage_e2_window.py "$p-yard-day" 3480 48 --scale 2 --chunk 16 --set lighting.skyScale=6 --set lighting.reconstruction=0 --host $y
python -B AutoTest/rt_stage_e2_release.py $p --host $h --reference-prefix "$p-yard"
python -B AutoTest/rt_stage_e2_verify.py references $p --host $h
python -B AutoTest/rt_stage_e2_window.py "$p-day-80" 3480 48 --chunk 48 --set lighting.skyScale=6 --set lighting.samples=80 --host $h
python -B AutoTest/rt_stage_e2_jitter.py "$p-16-night" 1502 8 20 --control --host $h
python -B AutoTest/rt_stage_e2_metrics.py "$p-night-score" 1502 8 "$p-16-night" old-night-0 old-night-1 "$p-yard-night" "$p-night"
python -B AutoTest/rt_stage_e2_jitter.py "$p-16-day" 3480 8 6 --host $h
python -B AutoTest/rt_stage_e2_metrics.py "$p-day-score" 3480 8 "$p-16-day" old-day-0 old-day-1 "$p-yard-day" "$p-day"
python -B AutoTest/rt_stage_e2_cloud.py "$p-cloud" --host $h
```

To repeat the filter ablation, use the saved filter build with these commands. Each writes to its own prefix.

```powershell
$filter = "$a/filter-bin/warvk-d3d9-host-dev.exe"
foreach ($shot in @(@('night',1502,96,20), @('day',3480,48,6))) {
    $s,$f,$n,$gain = $shot
    $env:WARVK_RT_FILTER_DEPTH_ONLY = '1'
    try { python -B AutoTest/rt_stage_e2_window.py "$p-depth-$s" $f $n --set "lighting.skyScale=$gain" --host $filter }
    finally { Remove-Item Env:WARVK_RT_FILTER_DEPTH_ONLY }
    python -B AutoTest/rt_stage_e2_window.py "$p-normal-$s" $f $n --set "lighting.skyScale=$gain" --host $filter
    python -B AutoTest/rt_stage_e2_metrics.py "$p-ablation-$s" $f $n "$p-yard-$s" "$p-depth-$s" "$p-normal-$s" "$p-$s"
}
```

The release command writes the two windows, the 150% comparison JPEG, per-frame reference errors, four validated serial/parallel checks, and the matte and reflected views under the prefix. The reference command writes the per-term error JSON. The cloud command retains both arms of the first observed difference and stops at twenty complete pairs or thirty minutes.
