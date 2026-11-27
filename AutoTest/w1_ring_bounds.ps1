param([Parameter(Mandatory=$true)][string]$Stage)
$ErrorActionPreference = 'Stop'
# Use the checked-in 32-bit StormLib bindings and a read-only extraction of the
# line camera script. All new writes stay in w1_maps.py's fresh staging folder.
$stageRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot 'artifacts/v122_visual_api_20260914'))
$work = (Get-Item -LiteralPath $Stage)
if ($work.Parent.FullName -ne $stageRoot -or $work.Name -notmatch '^w1-[a-zA-Z0-9_-]+$') {
    throw 'expected fresh W1 map staging folder'
}
$line = 'D:\Video\GurreLieder_Cinema\astra_w1\maps\w1-sonne-line.w3x'
. (Join-Path $PSScriptRoot 'v122_mpq_script_copy.ps1') -InputMap $line -ExtractedScript (Join-Path $Stage 'line.j')
function Read-Model([IntPtr]$mpq, [string]$name) {
    $member = [IntPtr]::Zero
    if (-not [V122Storm]::SFileOpenFileEx($mpq,$name,0,[ref]$member)) { throw "missing $name" }
    try {
        [uint32]$high = 0
        [uint32]$size = [V122Storm]::SFileGetFileSize($member,[ref]$high)
        if ($high -ne 0 -or $size -gt 4194304) { throw 'unexpected model size' }
        $content = New-Object byte[] $size
        [uint32]$n = 0
        if (-not [V122Storm]::SFileReadFile($member,$content,$size,[ref]$n,[IntPtr]::Zero) -or $n -ne $size) {
            throw 'incomplete model read'
        }
        return ,$content
    } finally { [void][V122Storm]::SFileCloseFile($member) }
}
$output = Join-Path $Stage 'w1-sonne-line-wide.w3x'
[IO.File]::Copy($line,$output,$false)
$mpq = [IntPtr]::Zero
$models = @('far_04','far_06')
$checks = @()
try {
    if (-not [V122Storm]::SFileOpenArchive($output,0,0,[ref]$mpq)) { throw 'copy open failed' }
    foreach ($model in $models) {
        $name = "Sonne\Models\$model.mdx"
        $data = Read-Model $mpq $name
        $srcHash = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($data)).Replace('-','')
        if ([Text.Encoding]::ASCII.GetString($data,0,4) -ne 'MDLX') { throw 'bad MDX header' }
        $found = 0
        for ($p=4; $p+8 -le $data.Length;) {
            $len = [BitConverter]::ToUInt32($data,$p+4)
            if ($p+8+$len -gt $data.Length) { throw 'bad chunk size' }
            if ([Text.Encoding]::ASCII.GetString($data,$p,4) -eq 'MODL') {
                if ($len -lt 372) { throw 'invalid MODL extent' }
                $i = $p+8+340
                $ext = @(0..6 | ForEach-Object { [BitConverter]::ToSingle($data,$i+4*$_) })
                # Enclose the mesh and the whole mapped terrain in local XY.
                # Both named pieces use unit scale and the same on-map XY pivot.
                $r = 16384.0
                foreach ($axis in @(1,2,4,5)) { $r = [Math]::Max($r,[Math]::Abs($ext[$axis])) }
                $r = 512.0*[Math]::Ceiling($r/512.0)
                $z = [Math]::Max([Math]::Abs($ext[3]),[Math]::Abs($ext[6]))
                $new = @([Math]::Sqrt(2*$r*$r+$z*$z),(-$r),(-$r),$ext[3],$r,$r,$ext[6])
                for ($j=0; $j -lt 7; $j++) {
                    [BitConverter]::GetBytes([single]$new[$j]).CopyTo($data,$i+4*$j)
                }
                $found++
            }
            $p += 8+$len
        }
        if ($found -ne 1 -or $p -ne $data.Length) { throw 'incomplete MDX walk' }
        $path = Join-Path $Stage "$model.mdx"
        [IO.File]::WriteAllBytes($path,$data)
        if (-not [V122Storm]::SFileAddFileEx($mpq,$path,$name,[uint32]2147484160,2,2)) { throw 'extent replacement failed' }
        $newHash = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($data)).Replace('-','')
        $checks += [ordered]@{model=$model; originalSha256=$srcHash; localHalfWidth=$r; newSha256=$newHash}
    }
} finally { if ($mpq -ne [IntPtr]::Zero) { [void][V122Storm]::SFileCloseArchive($mpq) } }
$mpq = [IntPtr]::Zero
try {
    if (-not [V122Storm]::SFileOpenArchive($output,0,0x100,[ref]$mpq)) { throw 'readback open failed' }
    foreach ($c in $checks) {
        $readback = Read-Model $mpq ("Sonne\Models\"+$c.model+".mdx")
        if ([BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($readback)).Replace('-','') -ne $c.newSha256) {
            throw 'reopened map has wrong model'
        }
    }
} finally { if ($mpq -ne [IntPtr]::Zero) { [void][V122Storm]::SFileCloseArchive($mpq) } }
$checks | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Stage 'bounds.json') -Encoding UTF8
