param([Parameter(Mandatory=$true)][string]$Stage, [Parameter(Mandatory=$true)][string]$Source,
      [switch]$ClearLedge)
$ErrorActionPreference='Stop'
$work = Get-Item -LiteralPath $Stage
if ($work.Parent.FullName -ne 'D:\Video\GurreLieder_Cinema\astra_w1' -or $work.Name -notlike 'w1b-*') {
    throw 'Expected a new W1b map staging directory'
}
$candidate = Join-Path $work.FullName 'candidate.w3x'
[IO.File]::Copy((Resolve-Path -LiteralPath $Source).Path, $candidate, $false)
$original = Join-Path $Stage 'original.j'
. (Join-Path $PSScriptRoot 'v122_mpq_script_copy.ps1') -InputMap $candidate -ExtractedScript $original
$scriptEntry = $entry
$scriptText = [IO.File]::ReadAllText($original)
if ($ClearLedge) {
    $call = 'WarVKS3Cam(-3466.0, 1297.3, 0.0, 260.0, 335.0, 90.0, 96.013, 300000.0, "16000 vertices")'
    if ([regex]::Matches($scriptText, [regex]::Escape($call)).Count -ne 1) { throw 'Unexpected thr4 camera script' }
    $newText = $scriptText.Replace($call, $call.Replace('335.0','325.0'))
} else {
    # Match LF and CRLF. Keep all of the base map's main and author initialization.
    $main = [regex]'(?ms)^function main takes nothing returns nothing\r?\n.*?^endfunction'
    $matchesMain = $main.Matches($scriptText)
    if ($matchesMain.Count -ne 1 -or $scriptText.Contains('function WarVKS3Start ')) { throw 'Unexpected map main' }
    $m = $matchesMain[0]
    $startLine = '    call TimerStart(CreateTimer(), 2.0, false, function WarVKS3Start)'
    $mainText = $m.Value.Insert($m.Value.LastIndexOf('endfunction'), $startLine + [Environment]::NewLine)
    $newText = $scriptText.Substring(0,$m.Index) + [IO.File]::ReadAllText((Join-Path $Stage 'scene.j')) +
        [Environment]::NewLine + $mainText + $scriptText.Substring($m.Index + $m.Length)
}
$scriptFile = Join-Path $Stage 'final.j'
[IO.File]::WriteAllText($scriptFile, $newText, (New-Object Text.UTF8Encoding($false)))
$compiler = 'E:\Work\War3\YDWE1.32.13 - MemoryHack\compiler'
& "$compiler\pjass\pjass-latest.exe" "$compiler\jass\24\common.j" "$compiler\jass\24\blizzard.j" $scriptFile
if ($LASTEXITCODE) { throw "pjass failed: $LASTEXITCODE" }
$mpq = [IntPtr]::Zero
try {
    if (-not [V122Storm]::SFileOpenArchive($candidate,0,0,[ref]$mpq)) { throw 'map open failed' }
    if (-not [V122Storm]::SFileAddFileEx($mpq,$scriptFile,$scriptEntry,[uint32]2147484160,2,2)) { throw 'script replacement failed' }
} finally { if ($mpq -ne [IntPtr]::Zero) { [void][V122Storm]::SFileCloseArchive($mpq) } }

$expected = @(@{source=$scriptFile; archivePath=$scriptEntry})
$manifestPath = Join-Path $Stage 'placements.json'
if (Test-Path -LiteralPath $manifestPath) {
    foreach ($asset in (Get-Content -Raw -Encoding UTF8 -LiteralPath $manifestPath | ConvertFrom-Json).files) {
        $expected += @{source=(Join-Path $Stage $asset.source); archivePath=$asset.archivePath}
    }
}
$mpq = [IntPtr]::Zero
try {
    if (-not [V122Storm]::SFileOpenArchive($candidate,0,0x100,[ref]$mpq)) { throw 'readback open failed' }
    foreach ($item in $expected) {
        $member = [IntPtr]::Zero
        try {
            if (-not [V122Storm]::SFileOpenFileEx($mpq,$item.archivePath,0,[ref]$member)) { throw "missing $($item.archivePath)" }
            [uint32]$high = 0
            [uint32]$size = [V122Storm]::SFileGetFileSize($member,[ref]$high)
            if ($high -ne 0 -or $size -ne (Get-Item -LiteralPath $item.source).Length) { throw "size mismatch $($item.archivePath)" }
            $buf = New-Object byte[] $size
            [uint32]$got = 0
            if (-not [V122Storm]::SFileReadFile($member,$buf,$size,[ref]$got,[IntPtr]::Zero) -or $got -ne $size) { throw 'incomplete MPQ read' }
            $sha = [Security.Cryptography.SHA256]::Create()
            $sourceStream = [IO.File]::OpenRead($item.source)
            try {
                if ([BitConverter]::ToString($sha.ComputeHash($buf)) -ne [BitConverter]::ToString($sha.ComputeHash($sourceStream))) {
                    throw "content mismatch $($item.archivePath)"
                }
            } finally { $sourceStream.Dispose(); $sha.Dispose() }
        } finally { if ($member -ne [IntPtr]::Zero) { [void][V122Storm]::SFileCloseFile($member) } }
    }
} finally { if ($mpq -ne [IntPtr]::Zero) { [void][V122Storm]::SFileCloseArchive($mpq) } }
Write-Output "Reopened and verified $($expected.Count) map members."
