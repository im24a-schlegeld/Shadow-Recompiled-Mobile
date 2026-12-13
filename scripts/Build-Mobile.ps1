[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$Iso,
    [string]$Sdk = $env:ANDROID_HOME,
    [string]$HostCompilerDirectory,
    [ValidateRange(1,16)][int]$Jobs = 4
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$source = Join-Path $root 'work/ShadowRecomp'
$isoFile = (Resolve-Path -LiteralPath $Iso).Path
if (!$Sdk) { $Sdk = Join-Path $env:LOCALAPPDATA 'Android/Sdk' }
$env:ANDROID_HOME = $Sdk
$env:ANDROID_SDK_ROOT = $Sdk
if (!$env:JAVA_HOME) { throw 'Set JAVA_HOME to your JDK 17 installation.' }
$env:Path = "$(Join-Path $env:JAVA_HOME 'bin');$env:Path"
$cmake = Join-Path $Sdk 'cmake/3.31.6/bin/cmake.exe'
$ninja = Join-Path $Sdk 'cmake/3.31.6/bin/ninja.exe'
$ndk = Join-Path $Sdk 'ndk/28.2.13676358'
foreach ($p in @($cmake,$ninja,(Join-Path $ndk 'build/cmake/android.toolchain.cmake'),(Join-Path $Sdk 'build-tools/36.0.0/aapt2.exe'),(Join-Path $Sdk 'platforms/android-36/android.jar'),(Join-Path $env:JAVA_HOME 'bin/javac.exe'))) {
    if (!(Test-Path -LiteralPath $p)) { throw "Missing dependency: $p" }
}
function Run([string]$Exe,[string[]]$Arguments) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Exe failed ($LASTEXITCODE)" }
}
if (!$HostCompilerDirectory -and !(Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    throw 'Open a Visual Studio x64 Developer PowerShell, or supply -HostCompilerDirectory for the compatible Clang host toolchain.'
}
& (Join-Path $PSScriptRoot 'Prepare-Source.ps1')
$game = Join-Path $root 'work/game'
Run 'python.exe' @((Join-Path $PSScriptRoot 'extract_game.py'),$isoFile,$game,(Join-Path $source 'ShadowRecomp/install/hashes/game.cpp'))
$private = Join-Path $source 'ShadowRecompLib/private'
New-Item -ItemType Directory -Force $private | Out-Null
Copy-Item (Join-Path $game 'default.xbe') (Join-Path $private 'default.xbe') -Force
& (Join-Path $source 'tools/android/Get-Turnip.ps1') -Sdk $Sdk -Jobs $Jobs
$common = @('-G','Ninja',"-DCMAKE_MAKE_PROGRAM=$ninja","-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake",'-DANDROID_ABI=arm64-v8a','-DANDROID_PLATFORM=android-28','-DANDROID_STL=c++_shared','-DCMAKE_BUILD_TYPE=Release','-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=OFF','-DCMAKE_POSITION_INDEPENDENT_CODE=ON')
$core = Join-Path $source 'out/android-core/build'
$renderer = Join-Path $source 'out/android-renderer/build'
Run $cmake (@('-S',(Join-Path $source 'tools/android/core'),'-B',$core) + $common + @('-DSHADOW_RECOMP_XBOXRECOMP2=binary','-DSHADOW_RECOMP_XBOXRECOMP2_VERSION=0.5.1','-DCMAKE_CXX_FLAGS_RELEASE=-O1 -DNDEBUG'))
Run $cmake @('--build',$core,'--target','ShadowRecompLib','--parallel',"$Jobs")
Run $cmake (@('-S',(Join-Path $source 'tools/android/renderer'),'-B',$renderer) + $common)
Run $cmake @('--build',$renderer,'--target','plume','--parallel',"$Jobs")
$params = @{Sdk=$Sdk;Jobs=$Jobs}
if ($HostCompilerDirectory) { $params.HostCompilerDirectory=$HostCompilerDirectory }
& (Join-Path $source 'tools/android/Build-Android.ps1') @params
$apk = Join-Path $source 'dist/ShadowRecomp.apk'
if (!(Test-Path $apk)) { throw 'No APK was built.' }
$dist = Join-Path $root 'dist'
New-Item -ItemType Directory -Force $dist | Out-Null
$output = Join-Path $dist 'ShadowRecompiledMobile.apk'
Copy-Item -LiteralPath $apk -Destination $output -Force
Write-Host "APK: $output"
Get-FileHash -LiteralPath $output
Write-Host "Separate local game data: $game"
