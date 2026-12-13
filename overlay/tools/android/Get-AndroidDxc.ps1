[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$dependency = Join-Path $root 'out/android-deps'
$directory = Join-Path $dependency 'dxc-android'
$binaryDirectory = Join-Path $directory 'lib'
$licenseDirectory = Join-Path $directory 'licenses'
$archive = Join-Path $dependency 'dxc-reference.apk'
$binary = Join-Path $binaryDirectory 'libdxcompiler.so'

# Android DXC from the LostOdysseyRecomp public release. Its source is DXC
# commit 416fab6b5c4ba956a320d9131102304da995edfc, also used by the host DXC.
$url = 'https://github.com/freefrank/LostOdysseyRecomp/releases/download/v1.2.0/LostOdysseyRecomp-android-arm64-v1.2.0.apk'
$archiveHash = '7c9f6a1ea366c94947e83cbe1f9461a790647ba8d14e875fb691de77b9cfcbfc'
$binaryHash = 'f27d9850a3b43c26eac55a33119fdd519daac7b67c3f80515dd79cb1d08a51d7'
$notices = @('LICENSE-LLVM.txt', 'LICENSE-MIT.txt', 'LICENSE-MS.txt')

if ((Test-Path -LiteralPath $binary) -and (Get-FileHash -LiteralPath $binary).Hash -eq $binaryHash) {
    $missingNotice = $notices | Where-Object { -not (Test-Path -LiteralPath (Join-Path $licenseDirectory $_)) }
    if (-not $missingNotice) { return }
}

New-Item -ItemType Directory -Force -Path $binaryDirectory, $licenseDirectory | Out-Null
if (-not (Test-Path -LiteralPath $archive) -or (Get-FileHash -LiteralPath $archive).Hash -ne $archiveHash) {
    $download = "$archive.download"
    Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $download
    if ((Get-FileHash -LiteralPath $download).Hash -ne $archiveHash) {
        throw 'The reference release APK did not match its published SHA-256 hash.'
    }
    Move-Item -LiteralPath $download -Destination $archive -Force
}

Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [IO.Compression.ZipFile]::OpenRead($archive)
try {
    $entry = $zip.GetEntry('lib/arm64-v8a/libdxcompiler.so')
    [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $binary, $true)
    if ((Get-FileHash -LiteralPath $binary).Hash -ne $binaryHash) {
        throw 'The extracted Android DXC did not match its pinned SHA-256 hash.'
    }
    foreach ($name in $notices) {
        $entry = $zip.GetEntry("assets/licenses/dxc/$name")
        [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, (Join-Path $licenseDirectory $name), $true)
    }
} finally {
    $zip.Dispose()
}
