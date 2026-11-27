# 32-bit StormLib, read-only. Keep the Blizzard reference outside the hand-off.
$ErrorActionPreference = 'Stop'
if ([IntPtr]::Size -ne 4) { throw 'Use SysWOW64 Windows PowerShell' }
$out = 'D:\Video\GurreLieder_Cinema\astra_sky\work\stock'
[IO.Directory]::CreateDirectory($out) | Out-Null
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class SkyStock {
 const string Lib=@"E:\Work\War3\YDWE1.32.13 - MemoryHack\bin\StormLib.dll";
 [DllImport(Lib, CharSet=CharSet.Unicode)][return:MarshalAs(UnmanagedType.I1)] public static extern bool SFileOpenArchive(string p,uint priority,uint flags,out IntPtr archive);
 [DllImport(Lib, CharSet=CharSet.Ansi)][return:MarshalAs(UnmanagedType.I1)] public static extern bool SFileOpenFileEx(IntPtr ar,string p,uint scope,out IntPtr file);
 [DllImport(Lib)] public static extern uint SFileGetFileSize(IntPtr f,IntPtr high);
 [DllImport(Lib)][return:MarshalAs(UnmanagedType.I1)] public static extern bool SFileReadFile(IntPtr f,byte[] b,uint n,out uint got,IntPtr overlap);
 [DllImport(Lib)] public static extern void SFileCloseFile(IntPtr f);
 [DllImport(Lib)] public static extern void SFileCloseArchive(IntPtr f);
}
'@
function Extract([string]$path) {
    foreach ($mpq in 'War3Patch.mpq','War3xLocal.mpq','War3x.mpq','war3.mpq') {
        $archive=[IntPtr]::Zero
        $file=[IntPtr]::Zero
        try {
            if (![SkyStock]::SFileOpenArchive("E:\Work\War3_AutoTestSandbox\$mpq",0,256,[ref]$archive)) { throw $mpq }
            if (![SkyStock]::SFileOpenFileEx($archive,$path,0,[ref]$file)) { continue }
            $n=[SkyStock]::SFileGetFileSize($file,[IntPtr]::Zero)
            if ($n -gt 16777216) { throw "Unexpected $path size $n" }
            $b=New-Object byte[] $n
            [uint32]$got=0
            if (![SkyStock]::SFileReadFile($file,$b,$n,[ref]$got,[IntPtr]::Zero) -or $got -ne $n) { throw $path }
            [IO.File]::WriteAllBytes((Join-Path $out ([IO.Path]::GetFileName($path))),$b)
            Write-Host "$mpq $path $n"
            return ,$b
        } finally {
            if ($file -ne [IntPtr]::Zero) { [SkyStock]::SFileCloseFile($file) }
            if ($archive -ne [IntPtr]::Zero) { [SkyStock]::SFileCloseArchive($archive) }
        }
    }
}
$stem='Environment\Sky\LordaeronSummerSky\LordaeronSummerSky'
$mdl=Extract "$stem.mdl"
$b=Extract "$stem.mdx"
if (!$b -or [Text.Encoding]::ASCII.GetString($b,0,4) -ne 'MDLX') { throw 'missing binary model' }
for ($p=4;$p -lt $b.Length;) {
    $tag=[Text.Encoding]::ASCII.GetString($b,$p,4)
    $len=[BitConverter]::ToUInt32($b,$p+4)
    if ($len -gt $b.Length-$p-8) { throw $tag }
    if ($tag -eq 'TEXS') {
        for ($i=$p+8;$i -lt $p+8+$len;$i+=268) {
            $name=[Text.Encoding]::ASCII.GetString($b,$i+4,260).Split([char]0)[0]
            if ($name -and !(Extract $name)) { throw "missing $name" }
        }
    }
    $p+=8+$len
}
