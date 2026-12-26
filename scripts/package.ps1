# Run .\scripts\package.ps1, or pass -FromBuild <tested CMake build directory>.
[CmdletBinding()]
param([string]$FromBuild)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$FromBuild) {
    & "$PSScriptRoot\build.ps1"
    $FromBuild = Join-Path $root 'build\win32'
}
$cache = Get-Content -LiteralPath (Join-Path $FromBuild 'CMakeCache.txt')
function Read-CacheSetting([string]$Key) {
    $line = $cache | Where-Object { $_ -like ($Key + ':*=*') } | Select-Object -First 1
    if (!$line) { throw "Missing CMake setting $Key" }
    return $line.Split('=', 2)[1]
}
if ((Read-CacheSetting 'CMAKE_GENERATOR_PLATFORM') -ne 'Win32' -or
    [IO.Path]::GetFullPath((Read-CacheSetting 'CMAKE_HOME_DIRECTORY')) -ne $root) {
    throw 'Expected a Win32 build from this checkout.'
}
$release = Join-Path $FromBuild 'Release'
$vs = Read-CacheSetting 'CMAKE_GENERATOR_INSTANCE'
$dumpbin = Join-Path (Split-Path -Parent (Read-CacheSetting 'CMAKE_LINKER')) 'dumpbin.exe'
$versionFile = "$vs\VC\Auxiliary\Build\Microsoft.VCRedistVersion.default.txt"
$redistVersion = (Get-Content -Raw -LiteralPath $versionFile).Trim()
$redist = Get-ChildItem -LiteralPath "$vs\VC\Redist\MSVC\$redistVersion\x86" -Directory -Filter 'Microsoft.VC*.CRT'
if (@($redist).Count -ne 1) { throw 'Cannot identify the official x86 VC Redist CRT directory.' }

# Follow imports from the game only. Never resolve a runtime from PATH or the OS.
$engine = Join-Path $root 'third_party\cocos2d-x\external\win32-specific'
$engineDlls = @{ 'glew32.dll' = 'gles'; 'zlib1.dll' = 'zlib' }
$systemDlls = @('kernel32.dll','user32.dll','gdi32.dll','shell32.dll','advapi32.dll',
    'winmm.dll','version.dll','opengl32.dll','ws2_32.dll','msvcrt.dll','ucrtbase.dll')
$files = [ordered]@{ 'CoopDeckbuilder.exe' = (Join-Path $release 'CoopDeckbuilder.exe') }
$queue = New-Object 'System.Collections.Generic.Queue[string]'
$queue.Enqueue('CoopDeckbuilder.exe')
while ($queue.Count) {
    $image = $queue.Dequeue()
    $report = & $dumpbin /nologo /headers /dependents $files[$image]
    if ($LASTEXITCODE -or !($report -match '^\s*14C\s.*\(x86\)')) { throw "Expected an x86 PE: $image" }
    foreach ($line in $report) {
        if ($line -notmatch '^\s*([a-z0-9_.-]+\.dll)\s*$') { continue }
        $dll = $Matches[1].ToLowerInvariant()
        if ($dll -in $systemDlls -or $dll -like 'api-ms-win-*.dll') { continue }
        if ($files.Contains($dll)) { continue }
        if ($engineDlls.ContainsKey($dll)) {
            $path = Join-Path $release $dll
            $original = Join-Path $engine ($engineDlls[$dll] + "\prebuilt\$dll")
            if ((Get-FileHash -LiteralPath $path).Hash -ne (Get-FileHash -LiteralPath $original).Hash) {
                throw "DLL differs from Cocos distribution: $dll"
            }
        } elseif ($dll -match '^(msvcp140|vcruntime140|concrt140)(_[a-z0-9_]+)?\.dll$') {
            $path = Join-Path $redist.FullName $dll
            if ((Get-AuthenticodeSignature -LiteralPath $path).Status -ne 'Valid') {
                throw "Invalid redistributable signature: $dll"
            }
        } else {
            throw "Review unresolved import $dll from $image before packaging."
        }
        $files[$dll] = $path
        $queue.Enqueue($dll)
    }
}
foreach ($required in 'glew32.dll','zlib1.dll','msvcp140.dll','vcruntime140.dll') {
    if (!$files.Contains($required)) { throw "Unexpected dependency list: missing $required" }
}

$version = git -C $root rev-parse --short=7 HEAD
if ($LASTEXITCODE) { throw 'Cannot read Git revision.' }
$assets = git -C $root -c core.quotepath=false ls-files -- 'assets/train/*.png' 'assets/train/CREDITS.md'
if ($LASTEXITCODE -or !$assets -or 'assets/train/CREDITS.md' -notin $assets) { throw 'Missing game assets.' }
foreach ($asset in $assets) {
    $name = $asset -replace '^assets/', 'Resources/'
    $deployed = Join-Path $release $name
    if ((Get-FileHash -LiteralPath $deployed).Hash -ne (Get-FileHash -LiteralPath (Join-Path $root $asset)).Hash) {
        throw "Stale deployed asset: $asset"
    }
    $files[$name] = $deployed
}
$files['PLAY.txt'] = Join-Path $root 'docs\PLAY.txt'
$files['THIRD_PARTY_NOTICES.txt'] = Join-Path $root 'docs\THIRD_PARTY_NOTICES.txt'

# Write only manifest entries to a fresh ZIP, then publish the completed file locally.
Add-Type -AssemblyName System.IO.Compression.FileSystem
$folder = "LastTrain-Win32-$version"
$out = Join-Path $root 'build\package-review'
[IO.Directory]::CreateDirectory($out) | Out-Null
$zip = Join-Path $out "$folder.zip"
if (Test-Path -LiteralPath $zip) { $zip = Join-Path $out "$folder-$(Get-Date -Format yyyyMMdd-HHmmss).zip" }
$temp = Join-Path $out ([guid]::NewGuid().ToString('N') + '.tmp')
try {
    $archive = [IO.Compression.ZipFile]::Open($temp, 'Create')
    try {
        foreach ($item in $files.GetEnumerator()) {
            [IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $archive, $item.Value, "$folder/$($item.Key)", 'Optimal') | Out-Null
        }
    } finally { $archive.Dispose() }
    [IO.File]::Move($temp, $zip)
} finally {
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
}
Write-Host "Packaged $($files.Count) files: $zip"
Write-Host "SHA256 $((Get-FileHash -LiteralPath $zip).Hash)"
