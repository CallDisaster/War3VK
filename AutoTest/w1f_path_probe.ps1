# Exercise the two Storm imports used for a 1.27a map path without loading Game.dll.
$ErrorActionPreference = 'Stop'
if ([IntPtr]::Size -ne 4) { throw 'Run in SysWOW64 Windows PowerShell' }
$root = 'D:\Video\GurreLieder_Cinema\astra_w1'
$dll = 'E:\Work\War3_AutoTestSandbox\Storm.dll'
function Get-Digest([string]$path) {
    $sha = [Security.Cryptography.SHA256]::Create()
    $stream = [IO.File]::OpenRead($path)
    try { return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','').ToLowerInvariant() }
    finally { $stream.Dispose(); $sha.Dispose() }
}
if ((Get-Digest $dll) -ne 'f8f519cfaa6275a5172a014f0abed2212284390a33f1194677155a7d408e63eb') {
    throw 'Unexpected sandbox Storm.dll'
}
Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class W1fStorm {
    const string Dll = @"E:\Work\War3_AutoTestSandbox\Storm.dll";
    [DllImport(Dll, EntryPoint="#501", CharSet=CharSet.Ansi)]
    public static extern uint Copy(StringBuilder dest,string src,uint capacity);
    [DllImport(Dll, EntryPoint="#266", CharSet=CharSet.Ansi, SetLastError=true)]
    static extern bool Open(string path,uint priority,uint flags,out IntPtr archive);
    [DllImport(Dll, EntryPoint="#252")] static extern bool Close(IntPtr archive);
    public static bool OpensArchive(string path) {
        IntPtr archive;
        if (!Open(path,0,0,out archive)) return false;
        return archive!=IntPtr.Zero && Close(archive);
    }
}
'@
$fixture = Join-Path $root 'w1f\loadfile'
$rows = foreach ($name in 'w1-sonne-g2-pitch.w3x','w1-sonne-threshold.w3x','w1-sonne-thresholdx.w3x',
            'w1-sonne-g2-pitch-far.w3x','w1-sonne-threshold4-clear.w3x','w1pf.w3x','w1tc.w3x') {
    $src = Join-Path "$root\maps" $name
    if ($name -eq 'w1-sonne-thresholdx.w3x') { $src = Join-Path "$root\maps" 'w1-sonne-threshold.w3x' }
    $hash = Get-Digest $src
    $relative = "Maps\AutoTest\" + $hash.Substring(0,16) + "\$name"
    $link = Join-Path $fixture $relative
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($link)) | Out-Null
    if (![IO.File]::Exists($link)) { New-Item -ItemType HardLink -Path $link -Target $src | Out-Null }
    if ((Get-Digest $link) -ne $hash) { throw "Unexpected fixture content $link" }
    $dest = New-Object Text.StringBuilder 54
    [void][W1fStorm]::Copy($dest,$relative,54)
    $retained = $dest.ToString()
    $direct = [W1fStorm]::OpensArchive($link)
    $throughField = [W1fStorm]::OpensArchive((Join-Path $fixture $retained))
    if (!$direct -or $throughField -ne ($relative.Length -lt 54) -or
        $retained -cne $relative.Substring(0,[Math]::Min(53,$relative.Length))) {
        throw "Unexpected result for $name (direct=$direct throughField=$throughField retained='$retained')"
    }
    [pscustomobject]@{map=$name;sha256=$hash;bytes=$relative.Length;retained=$retained;
                      directOpen=$direct;openThroughNativeField=$throughField}
}
$rows | ConvertTo-Json
