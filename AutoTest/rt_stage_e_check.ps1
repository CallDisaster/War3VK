param(
  [Parameter(Mandatory)][ValidateSet('build','tests','off','live','direct','pictures','terms','repeat','windows','budget','results')] [string]$Step,
  [ValidatePattern('^[a-zA-Z0-9_-]*$')][string]$Prefix='owner-e1-',
  [string]$Lock='D:\tmp\AppData\Administrator\Local\Temp\claude\a66d1abe2490ff62\0261171f-6707-49c0-8309-6ba7b932d19e\scratchpad\locks\lock.py'
)
$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
$art='AutoTest/artifacts/rt_stage_e'
$bin='build64_render_host_rt_20261123_a/tools/render_host/dxvk_core'
$exe="$art/host/warvk-d3d9-host-dev.exe"
$env:PYTHONDONTWRITEBYTECODE='1'
function RunE {
  & python -B AutoTest/rt_stage_e.py --lock $Lock @args
  if ($LASTEXITCODE -eq 2 -and ($args -contains '--validation' -or $args[0] -eq 'matrix')) {
    Write-Warning "Functional checks passed. Validation unavailable here. See this case's log."
  } elseif ($LASTEXITCODE -ne 0) { throw "Stage E command failed ($LASTEXITCODE): $args" }
}
switch ($Step) {
  build {
    RunE build
    Get-Content "$art/build.log" -Tail 2
    $source=(Get-FileHash "$bin/warvk-d3d9-host-dev.exe").Hash
    $frozen=(Get-FileHash $exe).Hash
    if ($source -ne $frozen) {throw "Build differs from frozen host"}
    $frozen
  }
  tests {
    RunE tests
    python -B AutoTest/rt_stage_a_assets.py --decoded "$bin/warvk-rt-asset-census.exe" --json "$art/${Prefix}census.json"
    if ($LASTEXITCODE) {throw 'census failed'}
    RunE matrix "${Prefix}device"
    RunE stage-c "${Prefix}scene" --validation
    RunE d2-controls "${Prefix}d2-controls" --validation
    RunE disc-check "${Prefix}disc" --validation
    RunE stage-d-controls "${Prefix}d-controls"
  }
  off {
    RunE off-parity "${Prefix}off" --host $exe
    RunE off-parity "${Prefix}off-B" --view B --host $exe
  }
  live {
    $cfg='AutoTest/artifacts/rt_stage_a/cv1-short/f2700-t2-M/config_000.json'
    $f16='build64_render_host_f16_20261119_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe'
    RunE live "${Prefix}live-f16" --config $cfg --off --host $f16
    RunE live "${Prefix}live-off" --config $cfg --off --host $exe
    python -B -c "import sys;from pathlib import Path;sys.path.insert(0,'AutoTest');from rt_stage_e import ART,compare_png;p=sys.argv[1];a=sorted((ART/(p+'live-f16')/'capture').glob('frame_*.png'));b=sorted((ART/(p+'live-off')/'capture').glob('frame_*.png'));assert a and len(a)==len(b);d=[compare_png(x,y) for x,y in zip(a,b)];print(d);sys.exit(int(any(x['different'] for x in d)))" $Prefix
    if ($LASTEXITCODE) {throw 'live off parity failed'}
  }
  direct {
    RunE transfer "${Prefix}migration" --validation --host $exe
    RunE shot "${Prefix}warm-3480" --view A --frame 3480 --warmup 8 --raw --validation --host $exe
    RunE shot "${Prefix}gain" --view A --frame 1900 --set lighting.skyScale=8 --set lighting.skySpecularScale=0.5 --raw --validation --host $exe
    RunE dark-control "${Prefix}dark" --validation --host $exe
  }
  pictures {
    RunE pictures "${Prefix}film" --view A --validation --host $exe
    RunE reference "${Prefix}dense" --view A --host $exe
    RunE compare "${Prefix}dense" --production "${Prefix}film"
    RunE direct-comparison "${Prefix}physical" --production "${Prefix}film" --view A
    RunE analyze "${Prefix}film"
    RunE stage-d-preview "${Prefix}owner" --view A --production "${Prefix}film"
  }
  terms {
    # The six PNGs and FP16 values for every frame already came from 'pictures'.
    foreach ($f in 1900,2700) {RunE shot "${Prefix}spec$f" --frame $f --view A --term d2Specular --raw --host $exe}
    RunE shot "${Prefix}reflected" --frame 2700 --view B --raw --validation --host $exe
    RunE shot "${Prefix}matte" --frame 2700 --view M --raw --host $exe
  }
  repeat {
    RunE repeat "${Prefix}identity" --frame 2700 --view A --host $exe
    RunE sky-repeat "${Prefix}sky-late" --host $exe
  }
  windows {
    RunE window "${Prefix}shore-a" --view A --frame 1502 --count 48 --warmup 8 --host $exe
    RunE window "${Prefix}shore-b" --view A --frame 1550 --count 48 --warmup 8 --host $exe
    RunE window "${Prefix}unfiltered-a" --view A --frame 1502 --count 48 --warmup 8 --set lighting.reconstruction=0 --host $exe
    RunE window "${Prefix}unfiltered-b" --view A --frame 1550 --count 48 --warmup 8 --set lighting.reconstruction=0 --host $exe
    RunE window "${Prefix}fixed" --view A --frame 2700 --count 48 --fixed --host $exe
    RunE window "${Prefix}moving" --view A --frame 3600 --count 48 --warmup 8 --host $exe
  }
  budget {
    RunE budget "${Prefix}budget" --host $exe
    RunE warm-budget "${Prefix}final-budget" --host $exe
    RunE shot "${Prefix}budget-A3480" --frame 3480 --view A --count 3 --warmup 8 --host $exe
  }
  results {
    python -B AutoTest/rt_stage_e_results.py --prefix $Prefix
    if ($LASTEXITCODE) {throw 'measurement summary failed'}
  }
}
