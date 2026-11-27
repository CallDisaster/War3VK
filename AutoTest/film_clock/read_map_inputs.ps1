# Read only the archive members used to assess the placement of the native Footman.
param([Parameter(Mandatory)][string]$Output)
$ErrorActionPreference='Stop'
if ([IntPtr]::Size -ne 4) { throw '32-bit StormLib is required' }
$allowed=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../artifacts/rt_stage_v'))
$dest=[IO.Path]::GetFullPath($Output)
if (-not $dest.StartsWith($allowed+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)) { throw 'output outside V' }
[IO.Directory]::CreateDirectory($dest) | Out-Null
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class VInput {
 const string Dll=@"E:\Work\War3\YDWE1.32.13 - MemoryHack\bin\StormLib.dll";
 [DllImport(Dll,CharSet=CharSet.Unicode,SetLastError=true)][return:MarshalAs(UnmanagedType.I1)]
 public static extern bool SFileOpenArchive(string name,uint priority,uint flags,out IntPtr h);
 [DllImport(Dll,CharSet=CharSet.Ansi,SetLastError=true)][return:MarshalAs(UnmanagedType.I1)]
 public static extern bool SFileOpenFileEx(IntPtr h,string name,uint scope,out IntPtr f);
 [DllImport(Dll,SetLastError=true)]public static extern uint SFileGetFileSize(IntPtr f,out uint high);
 [DllImport(Dll,SetLastError=true)][return:MarshalAs(UnmanagedType.I1)]
 public static extern bool SFileReadFile(IntPtr f,byte[] bytes,uint count,out uint got,IntPtr ov);
 [DllImport(Dll)][return:MarshalAs(UnmanagedType.I1)]public static extern bool SFileCloseFile(IntPtr f);
 [DllImport(Dll)][return:MarshalAs(UnmanagedType.I1)]public static extern bool SFileCloseArchive(IntPtr h);
}
'@
function Member([string]$archive,[string]$entry,[string]$name) {
    $h=[IntPtr]::Zero
    if (-not [VInput]::SFileOpenArchive($archive,0,256,[ref]$h)) { throw "archive $archive" }
    try {
        $f=[IntPtr]::Zero
        if (-not [VInput]::SFileOpenFileEx($h,$entry,0,[ref]$f)) { return }
        try {
            [uint32]$hi=0; [uint32]$got=0
            $n=[VInput]::SFileGetFileSize($f,[ref]$hi)
            if($hi -or $n -gt 10000000) { throw 'unexpected map member size' }
            $data=New-Object byte[] $n
            if (-not [VInput]::SFileReadFile($f,$data,$n,[ref]$got,[IntPtr]::Zero) -or $got -ne $n) { throw "read $entry" }
            [IO.File]::WriteAllBytes((Join-Path $dest $name),$data)
        } finally { [void][VInput]::SFileCloseFile($f) }
    } finally { [void][VInput]::SFileCloseArchive($h) }
}
$map='D:\Video\GurreLieder_Cinema\claude\unitmap\figtest2.w3x'
Member $map 'war3map.w3e' 'terrain.w3e'
Member $map 'war3map.w3u' 'overrides.w3u'
Member $map 'Units\UnitUI.slk' 'map-ui.slk'
Member $map 'units\human\Footman\Footman.mdx' 'figure.mdx'
foreach($archive in @('War3Patch','War3x','war3')){
    Member ("E:\Work\War3_AutoTestSandbox\"+$archive+'.mpq') 'Units\UnitUI.slk' ($archive+'-ui.slk')
    Member ("E:\Work\War3_AutoTestSandbox\"+$archive+'.mpq') 'Units\UnitMetaData.slk' ($archive+'-metadata.slk')
}
