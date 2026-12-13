[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Sdk,[int]$Jobs=4)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$work = Join-Path $root 'out/android-deps/turnip'
$stage = Join-Path $work 'stage'
$archive = Join-Path $work 'turnip-20261212.zip'
$driverDir = Join-Path $work 'driver'
$loaderSrc = Join-Path $work 'libadrenotools'
$loaderBuild = Join-Path $work 'loader-build'
$commit = '8fae8ce254dfc1344527e05301e43f37dea2df80'
$cmake = Join-Path $Sdk 'cmake/3.31.6/bin/cmake.exe'
$ninja = Join-Path $Sdk 'cmake/3.31.6/bin/ninja.exe'
$ndk = Join-Path $Sdk 'ndk/28.2.13676358'
function Run([string]$Exe,[string[]]$Arguments) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Exe failed ($LASTEXITCODE)" }
}
New-Item -ItemType Directory -Force $work,$stage | Out-Null
if (!(Test-Path $archive)) {
    Invoke-WebRequest -UseBasicParsing -Uri 'https://github.com/The412Banner/Banners-Turnip/releases/download/v27.0.0-20261212/Turnip-v27.0.0-20261212.zip' -OutFile "$archive.download"
    if ((Get-FileHash "$archive.download").Hash -ne '675CF8E3EBAC0110CD891F43A9C3FA888409EA94FBA4C15BF027D74DB32B30E0') { throw 'Turnip download checksum mismatch' }
    Move-Item "$archive.download" $archive
}
if ((Get-FileHash $archive).Hash -ne '675CF8E3EBAC0110CD891F43A9C3FA888409EA94FBA4C15BF027D74DB32B30E0') { throw 'Turnip archive checksum mismatch' }
Expand-Archive -LiteralPath $archive -DestinationPath $driverDir -Force
$driver = @(Get-ChildItem $driverDir -Recurse -File -Filter libvulkan_freedreno.so)
if ($driver.Count -ne 1 -or (Get-FileHash $driver[0].FullName).Hash -ne '6FE25E851936766BF6A83C92E04A7BC6FF8CC7A99D1AB00D8E3CAA187CE4C21F') { throw 'Wrong Turnip driver' }
Copy-Item $driver[0].FullName (Join-Path $stage 'libshadow_turnip.so') -Force
if (!(Test-Path (Join-Path $loaderSrc '.git'))) {
    Run 'git.exe' @('clone','--no-checkout','https://github.com/bylaws/libadrenotools.git',$loaderSrc)
    Run 'git.exe' @('-C',$loaderSrc,'checkout','--detach',$commit)
}
if ((& git -C $loaderSrc rev-parse HEAD | Out-String).Trim() -ne $commit) { throw 'Unexpected libadrenotools revision' }
Run 'git.exe' @('-C',$loaderSrc,'submodule','update','--init','--recursive')
Run $cmake @('-S',$loaderSrc,'-B',$loaderBuild,'-G','Ninja',"-DCMAKE_MAKE_PROGRAM=$ninja","-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake",'-DANDROID_ABI=arm64-v8a','-DANDROID_PLATFORM=android-28','-DANDROID_STL=c++_shared','-DCMAKE_BUILD_TYPE=Release','-DCMAKE_CXX_STANDARD=20','-DBUILD_SHARED_LIBS=ON','-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384')
Run $cmake @('--build',$loaderBuild,'--parallel',"$Jobs")
foreach ($name in @('libadrenotools.so','libhook_impl.so','libmain_hook.so','libfile_redirect_hook.so','libgsl_alloc_hook.so')) {
    $found = @(Get-ChildItem $loaderBuild -Recurse -File -Filter $name)
    if ($found.Count -ne 1) { throw "Missing or ambiguous driver library: $name" }
    Copy-Item $found[0].FullName (Join-Path $stage $name) -Force
}
Copy-Item (Join-Path $loaderSrc 'LICENSE') (Join-Path $stage 'libadrenotools-LICENSE.txt') -Force
# Preserve driver-distributed notices for local packaging, if supplied.
$notices = Join-Path $stage 'driver-notices'
New-Item -ItemType Directory -Force $notices | Out-Null
foreach ($notice in Get-ChildItem $driverDir -Recurse -File | Where-Object { $_.Name -match '^(LICENSE|COPYING|NOTICE)' }) {
    $rel = $notice.FullName.Substring($driverDir.Length + 1)
    $target = Join-Path $notices $rel
    New-Item -ItemType Directory -Force (Split-Path $target -Parent) | Out-Null
    Copy-Item $notice.FullName $target -Force
}
