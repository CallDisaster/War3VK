param([Parameter(Mandatory=$true)][ValidateSet('sky1','g4n4far')][string]$Name)
$ErrorActionPreference='Stop'
$root='D:\Video\GurreLieder_Cinema\astra_sky\sky2\maps'
[void][IO.Directory]::CreateDirectory($root)
$src=Join-Path $PSScriptRoot "artifacts\v122_visual_api_20260914\warvk-sonne-20261126\sonne_$Name.w3x"
$target=Join-Path $root "sonne_$Name.w3x"
$work=Join-Path $root ([guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($work)
$original=Join-Path $work 'original.j'
. (Join-Path $PSScriptRoot 'v122_mpq_script_copy.ps1') -InputMap $src -ExtractedScript $original
$member=$entry
$text=[IO.File]::ReadAllText($original)
$pattern='(?m)^(?<indent> +)call WarVKS3Cam\([^\r\n]*"(?<label>[^"]+)"\)'
$culture=[Globalization.CultureInfo]::InvariantCulture
$edits=New-Object 'System.Collections.Generic.List[string]'
$replacement=[regex]::Replace($text,$pattern,{
    param($m)
    $label=$m.Groups['label'].Value
    if ($label -match 'F1600g|66\.7s$') {$e=-11.5}
    elseif ($label -match 'F2460g|102\.5s$') {$e=-2.0}
    elseif ($label -match 'F7440g|310s$') {$e=1.3}
    else {return $m.Value}
    $edits.Add($label)
    $r=$e*[Math]::PI/180
    $x=(-[Math]::Cos($r)).ToString('F8',$culture)
    $z=(-[Math]::Sin($r)).ToString('F8',$culture)
    $cmd=@('lightingCycle.setCelestialMotionEnabled;b:0','lightingCycle.setTimeColorGradingEnabled;b:0',
           "sun.setDirection;r:$x;r:0;r:$z",'sun.setColorIntensity;r:1;r:1;r:1;r:1')
    return (($cmd | ForEach-Object { '    call Preloader("warvk:v1;'+$_+'")' }) -join "`r`n") + "`r`n"+$m.Value
})
$expected=if ($Name -eq 'sky1') {6} else {3}
if ($edits.Count -ne $expected) {throw "Expected $expected sun cues, got $($edits.Count)"}
$script=Join-Path $work 'shot-sun.j'
[IO.File]::WriteAllText($script,$replacement,(New-Object Text.UTF8Encoding($false)))
$compiler='E:\Work\War3\YDWE1.32.13 - MemoryHack\compiler'
& "$compiler\pjass\pjass-latest.exe" "$compiler\jass\24\common.j" "$compiler\jass\24\blizzard.j" $script
if ($LASTEXITCODE) { throw 'pjass rejected shot cues' }
$draft=Join-Path $work 'draft.w3x'
[IO.File]::Copy($src,$draft)
$mpq=[IntPtr]::Zero
try {
    if (![V122Storm]::SFileOpenArchive($draft,0,0,[ref]$mpq)) {throw 'open failed'}
    if (![V122Storm]::SFileAddFileEx($mpq,$script,$member,[uint32]2147484160,2,2)) {throw 'replace failed'}
} finally {if ($mpq -ne [IntPtr]::Zero){[void][V122Storm]::SFileCloseArchive($mpq)}}
$readback=Join-Path $work 'readback.j'
& "$PSHOME\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\v122_mpq_script_copy.ps1" -InputMap $draft -ExtractedScript $readback
if ($LASTEXITCODE -or (Get-FileHash $readback).Hash -ne (Get-FileHash $script).Hash) {throw 'script readback mismatch'}
if ([IO.File]::Exists($target)) {
    if ((Get-FileHash $target).Hash -ne (Get-FileHash $draft).Hash) {throw "existing map differs: $target"}
    [IO.File]::Delete($draft)
} else { [IO.File]::Move($draft,$target) }
Get-FileHash -Algorithm SHA256 $target
