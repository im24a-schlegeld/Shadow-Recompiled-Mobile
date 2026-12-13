[CmdletBinding()]
param(
    [string]$Sdk = $env:ANDROID_HOME,
    [string]$HostCompilerDirectory,
    [string]$AndroidDxc,
    [string]$DxcLicenseDirectory,
    [ValidateRange(1, 16)] [int]$Jobs = 4
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
if (-not $Sdk) { $Sdk = Join-Path $env:LOCALAPPDATA 'Android/Sdk' }
if (-not $AndroidDxc) {
    & (Join-Path $PSScriptRoot 'Get-AndroidDxc.ps1')
    $AndroidDxc = Join-Path $root 'out/android-deps/dxc-android/lib/libdxcompiler.so'
    $DxcLicenseDirectory = Join-Path $root 'out/android-deps/dxc-android/licenses'
} elseif (-not $DxcLicenseDirectory) {
    throw 'Supply -DxcLicenseDirectory with the license notices for the custom Android DXC.'
}
if (-not $HostCompilerDirectory -and -not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $windhawk = Join-Path $env:ProgramFiles 'Windhawk/Compiler/bin'
    if (Test-Path -LiteralPath (Join-Path $windhawk 'clang++.exe')) {
        $HostCompilerDirectory = $windhawk
    }
}
if (-not $env:JAVA_HOME) { throw 'Set JAVA_HOME to JDK 17 or newer.' }

$cmake = Join-Path $Sdk 'cmake/3.31.6/bin/cmake.exe'
$ninja = Join-Path $Sdk 'cmake/3.31.6/bin/ninja.exe'
$ndk = Join-Path $Sdk 'ndk/28.2.13676358'
$buildTools = Join-Path $Sdk 'build-tools/36.0.0'
$androidJar = Join-Path $Sdk 'platforms/android-36/android.jar'
$java = Join-Path $env:JAVA_HOME 'bin'
$hostBuild = Join-Path $root 'out/android-host'
$nativeBuild = Join-Path $root 'out/android-app'
$package = Join-Path $root 'out/android-apk'
$dist = Join-Path $root 'dist'
$turnip = Join-Path $root 'out/android-deps/turnip/stage'
$driverNames = @('libshadow_turnip.so','libadrenotools.so','libhook_impl.so','libmain_hook.so','libfile_redirect_hook.so','libgsl_alloc_hook.so')
foreach ($name in $driverNames) { if (!(Test-Path (Join-Path $turnip $name))) { throw "Missing Turnip dependency: $name. Run the mobile build wrapper." } }
$ndkHost = Join-Path $ndk 'toolchains/llvm/prebuilt/windows-x86_64'
$abi = 'arm64-v8a'

function Invoke-Tool([string]$Tool, [string[]]$Arguments) {
    & $Tool @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$(Split-Path $Tool -Leaf) failed with exit code $LASTEXITCODE." }
}

function Invoke-Build([string]$LogName, [string[]]$Arguments) {
    $log = Join-Path $package $LogName
    $previousPreference = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        & $cmake @Arguments *> $log
        $cmakeExit = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $previousPreference
    }
    if ($cmakeExit -ne 0) {
        Get-Content $log -Tail 60
        throw "CMake failed: $cmakeExit"
    }
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath $log -Tail 35 | Write-Host
        throw "Build failed. Full log: $log"
    }
}

foreach ($file in @($cmake, $ninja, $androidJar, $AndroidDxc,
        (Join-Path $root 'out/android-core/build/ShadowRecompLib/libShadowRecompLib.a'),
        (Join-Path $root 'out/android-renderer/build/plume/libplume.a'))) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing build input: $file" }
}

$nativeStage = Join-Path $package "lib/$abi"
$javaClasses = Join-Path $package 'classes'
$dexStage = Join-Path $package 'dex'
$iconFolder = Join-Path $package 'res/drawable'
$licenseFolder = Join-Path $package 'assets/licenses'
$dxcLicenses = Join-Path $licenseFolder 'dxc'
foreach ($folder in @($javaClasses,$dexStage)) { if (Test-Path -LiteralPath $folder) { Remove-Item -LiteralPath $folder -Recurse -Force } }
foreach ($folder in @($package, $nativeStage, $javaClasses, $dexStage, $iconFolder, $dist, $dxcLicenses)) {
    New-Item -ItemType Directory -Force -Path $folder | Out-Null
}

$hostArgs = @('-S', (Join-Path $PSScriptRoot 'host'), '-B', $hostBuild, '-G', 'Ninja',
    "-DCMAKE_MAKE_PROGRAM=$ninja", '-DCMAKE_BUILD_TYPE=Release')
if ($HostCompilerDirectory) {
    $hostArgs += "-DCMAKE_C_COMPILER=$(Join-Path $HostCompilerDirectory 'clang-20.exe')"
    $hostArgs += "-DCMAKE_CXX_COMPILER=$(Join-Path $HostCompilerDirectory 'clang++.exe')"
    $hostArgs += "-DCMAKE_AR=$(Join-Path $ndkHost 'bin/llvm-ar.exe')"
    $hostArgs += "-DCMAKE_RANLIB=$(Join-Path $ndkHost 'bin/llvm-ranlib.exe')"
    $hostArgs += '-DCMAKE_EXE_LINKER_FLAGS=-static'
}
Invoke-Build 'host-configure.log' $hostArgs
Invoke-Build 'host-build.log' @('--build', $hostBuild, '--target', 'file_to_c', '--parallel', "$Jobs")

$hostFileToC = Join-Path $hostBuild 'file_to_c/file_to_c.exe'
Invoke-Build 'native-configure.log' @('-S', $root, '-B', $nativeBuild, '-G', 'Ninja',
    "-DCMAKE_MAKE_PROGRAM=$ninja", "-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake",
    "-DANDROID_ABI=$abi", '-DANDROID_PLATFORM=android-28', '-DANDROID_STL=c++_shared',
    '-DCMAKE_BUILD_TYPE=Release', "-DSHADOW_HOST_FILE_TO_C=$hostFileToC", "-DSHADOW_ANDROID_DXC=$AndroidDxc")
Invoke-Build 'native-build.log' @('--build', $nativeBuild, '--target', 'ShadowRecomp', '--parallel', "$Jobs")

$libraries = @{
    'libShadowRecomp.so' = Join-Path $nativeBuild 'ShadowRecomp/libShadowRecomp.so'
    'libSDL3.so' = Join-Path $nativeBuild 'thirdparty/SDL/libSDL3.so'
    'libdxcompiler.so' = $AndroidDxc
    'libc++_shared.so' = Join-Path $ndkHost 'sysroot/usr/lib/aarch64-linux-android/libc++_shared.so'
}
foreach ($library in $libraries.Keys) {
    $staged = Join-Path $nativeStage $library
    Copy-Item -LiteralPath $libraries[$library] -Destination $staged -Force
    Invoke-Tool (Join-Path $ndkHost 'bin/llvm-strip.exe') @('--strip-unneeded', $staged)
    $segments = & (Join-Path $ndkHost 'bin/llvm-readelf.exe') -lW $staged
    if ($LASTEXITCODE -ne 0 -or @($segments | Where-Object {
        $_ -match '^\s*LOAD\s' -and $_ -notmatch '\s0x[4-9a-f][0-9a-f]{3,}$' -and
        $_ -notmatch '\s0x[1-9][0-9a-f]{4,}$'
    }).Count) { throw "$library has a load segment with insufficient alignment for 16 KB pages." }
}

foreach ($name in $driverNames) { Copy-Item (Join-Path $turnip $name) (Join-Path $nativeStage $name) -Force }
Copy-Item (Join-Path $turnip 'libadrenotools-LICENSE.txt') (Join-Path $licenseFolder 'libadrenotools-LICENSE.txt') -Force
if (Test-Path (Join-Path $turnip 'driver-notices')) { Copy-Item (Join-Path $turnip 'driver-notices') (Join-Path $licenseFolder 'turnip') -Recurse -Force }
Copy-Item -LiteralPath (Join-Path $root 'ShadowRecompResources/images/game_icon.png') -Destination $iconFolder -Force
foreach ($notice in @('LICENSE-LLVM.txt', 'LICENSE-MIT.txt', 'LICENSE-MS.txt')) {
    Copy-Item -LiteralPath (Join-Path $DxcLicenseDirectory $notice) -Destination $dxcLicenses -Force
}
Copy-Item -LiteralPath (Join-Path $root 'LICENSE') -Destination (Join-Path $licenseFolder 'ShadowRecomp-LICENSE.txt') -Force
Copy-Item -LiteralPath (Join-Path $root 'thirdparty/SDL/LICENSE.txt') -Destination (Join-Path $licenseFolder 'SDL3-LICENSE.txt') -Force
Copy-Item -LiteralPath (Join-Path $root 'thirdparty/SDL_mixer/LICENSE.txt') -Destination (Join-Path $licenseFolder 'SDL3_mixer-LICENSE.txt') -Force
$aapt = Join-Path $buildTools 'aapt2.exe'
$resources = Join-Path $package 'resources.zip'
$unsigned = Join-Path $package 'unsigned.apk'
$aligned = Join-Path $package 'aligned.apk'
$signed = Join-Path $package 'signed.apk'
Invoke-Tool $aapt @('compile', '--dir', (Join-Path $package 'res'), '-o', $resources)
Invoke-Tool $aapt @('link', '-I', $androidJar, '--manifest', (Join-Path $PSScriptRoot 'AndroidManifest.xml'),
    '--min-sdk-version', '28', '--target-sdk-version', '35', '-o', $unsigned, $resources)

$sdlJava = Join-Path $root 'thirdparty/SDL/android-project/app/src/main/java'
$sources = @((Get-ChildItem -LiteralPath $sdlJava, (Join-Path $PSScriptRoot 'java') -Recurse -Filter '*.java').FullName)
Invoke-Tool (Join-Path $java 'javac.exe') (@('--release', '8', '-encoding', 'UTF-8', '-classpath', $androidJar, '-d', $javaClasses) + $sources)
$classes = Join-Path $package 'java.jar'
Invoke-Tool (Join-Path $java 'jar.exe') @('--create', '--file', $classes, '-C', $javaClasses, '.')
Invoke-Tool (Join-Path $buildTools 'd8.bat') @('--lib', $androidJar, '--min-api', '28', '--output', $dexStage, $classes)
Invoke-Tool (Join-Path $java 'jar.exe') @('--update', '--file', $unsigned, '--no-compress', '--no-manifest',
    '-C', $dexStage, 'classes.dex', '-C', $package, 'lib', '-C', $package, 'assets')
$repacked = Join-Path $package 'repacked.apk'
Invoke-Tool 'python.exe' @((Join-Path $PSScriptRoot 'Repack-AndroidApk.py'), $unsigned, $repacked)
Invoke-Tool (Join-Path $buildTools 'zipalign.exe') @('-f', '-P', '16', '4', $repacked, $aligned)

$key = Join-Path $package 'local-debug.keystore'
if (-not (Test-Path -LiteralPath $key)) {
    Invoke-Tool (Join-Path $java 'keytool.exe') @('-genkeypair', '-keystore', $key,
        '-storepass', 'android', '-keypass', 'android', '-alias', 'androiddebugkey',
        '-keyalg', 'RSA', '-keysize', '2048', '-validity', '10000', '-dname', 'CN=Android Debug')
}
$apksigner = Join-Path $buildTools 'apksigner.bat'
Invoke-Tool $apksigner @('sign', '--ks', $key, '--ks-pass', 'pass:android',
    '--ks-key-alias', 'androiddebugkey', '--out', $signed, $aligned)
Invoke-Tool $apksigner @('verify', '--verbose', $signed)
Invoke-Tool (Join-Path $buildTools 'zipalign.exe') @('-c', '-P', '16', '4', $signed)
$apk = Join-Path $dist 'ShadowRecomp.apk'
Copy-Item -LiteralPath $signed -Destination $apk -Force
Write-Output $apk
