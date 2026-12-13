# Shadow Recompiled Mobile

An unofficial, experimental Android ARM64 port of [Shadow Recompiled](https://github.com/FoxWorkshop/ShadowRecomp), the native static recompilation of the original Xbox version of Shadow the Hedgehog (2005).

This is a source-only project. **You must supply an Xbox ISO/XISO dumped from your own legally acquired copy of the game.** No original game files, generated game code, APKs or signing keys are distributed here. This is not an official FoxWorkshop or SEGA release.

## Features

- Native ARM64 Android build, using SDL3 and Vulkan.
- Rootless Mesa Turnip integration for compatible Qualcomm Adreno GPUs; the build packages the loader and the pinned driver locally.
- Landscape touch controls inspired by the original Xbox controller; higher ABXY cluster, dynamic movement joystick, hidden LT/RT accessible through the top-right extra-controls shortcut.
- Swipe the right half to rotate the camera. Drag and hold for roughly 180 ms to continue turning; release to stop refreshing the camera input.
- Pause-menu back button: B; other legacy menu modes use Y.
- Offline gameplay after the locally extracted game data is supplied to the app.

## Requirements

- Windows 10/11 x64 build computer; 16 GB RAM recommended, with at least 30 GB of free disk space as a planning allowance.
- Git, Python 3.12, JDK 17, a Visual Studio x64 C++ build environment, and Android SDK command-line tools.
- Android SDK Platform 36, Build Tools 36.0.0, CMake 3.31.6, NDK 28.2.13676358.
- Target Android 9 (API 28) or newer, ARM64, compatible Adreno Vulkan GPU. Development testing was on a Galaxy S23 (Adreno 740). Other devices, and the complete fresh build procedure below, have not yet been validated.
- Original Xbox disc image matching the supported `default.xbe` SHA-256 below. GameCube, PS2, other Xbox executable revisions and non-Adreno GPUs are not supported by this build path.

## Build the APK (Windows PowerShell)

Run each block in PowerShell, completing any installers or licence prompts. The scripts do not require a connected Android device.

### 1. Install host tools

```powershell
winget install --exact --id Git.Git
winget install --exact --id Python.Python.3.12
winget install --exact --id Microsoft.OpenJDK.17
winget install --exact --id Google.AndroidStudio
winget install --exact --id Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

If Visual Studio with the Desktop development with C++ workload is already installed, skip the last command. In Android Studio's SDK Manager, install **Android SDK Command-line Tools (latest)** under SDK Tools, using the normal SDK location. Close and reopen PowerShell after installations.

### 2. Set up Java, Python and the SDK

```powershell
$env:JAVA_HOME = (Get-ChildItem "$env:ProgramFiles\Microsoft" -Directory -Filter "jdk-17*" | Sort-Object Name -Descending | Select-Object -First 1).FullName
$env:ANDROID_HOME = "$env:LOCALAPPDATA\Android\Sdk"
$env:ANDROID_SDK_ROOT = $env:ANDROID_HOME
$env:Path = "$env:JAVA_HOME\bin;$env:Path"
$manager = "$env:ANDROID_HOME\cmdline-tools\latest\bin\sdkmanager.bat"
& $manager --licenses
& $manager "platform-tools" "platforms;android-36" "build-tools;36.0.0" "ndk;28.2.13676358" "cmake;3.31.6"
python -m pip install xxhash==3.5.0
```

If your JDK or SDK is in a different location, set those two environment variables to the actual locations. Accept Android SDK licences when prompted.

### 3. Enter the x64 developer shell

```powershell
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
Get-Command cl.exe, git.exe, python.exe, javac.exe
```

Alternatively, open the installed **Developer PowerShell for VS** (x64), then repeat the environment assignments in step 2.

### 4. Clone the project

```powershell
git clone https://github.com/im24a-schlegeld/Shadow-Recompiled-Mobile.git
Set-Location .\Shadow-Recompiled-Mobile
```

The build wrapper checks out FoxWorkshop/ShadowRecomp at commit `f9054fdda1be71f983050d337e64216f861cb01f`, initializes its pinned submodules, and applies the Android source overlay into the ignored `work/ShadowRecomp` directory. It does not modify an existing desktop game installation.

### 5. Build from your own ISO

Replace the example ISO path with the real file path on your PC.

```powershell
$iso = "C:\Games\Shadow the Hedgehog.iso"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\Build-Mobile.ps1 -Iso $iso -Jobs 4
```

This reads the XDVDFS volume, verifies the original Xbox executable and required files against the pinned upstream game manifest, extracts the required files locally, builds the ARM64 recompilation and Vulkan renderer, builds the Turnip loader, compiles the Android app and signs the APK with a locally generated debug key. The initial build can be resource-intensive. Use `-Jobs 2` if the computer runs out of memory. Reuse the same workspace and local key for future builds.

The supported executable has SHA-256:

```text
5B16D285D60542D70F9A1E7DC1590AED4D81A4CB87F920E17A5F10B67C07B42C
```

The wrapper refuses unsupported executable revisions or required file hashes rather than bypassing integrity checks.

### 6. Verify the finished APK

```powershell
Get-Item .\dist\ShadowRecompiledMobile.apk
Get-FileHash .\dist\ShadowRecompiledMobile.apk -Algorithm SHA256
& "$env:ANDROID_HOME\build-tools\36.0.0\apksigner.bat" verify --verbose .\dist\ShadowRecompiledMobile.apk
& "$env:ANDROID_HOME\build-tools\36.0.0\zipalign.exe" -c -P 16 4 .\dist\ShadowRecompiledMobile.apk
```

**Outputs:**

| Path | Contents |
| --- | --- |
| `dist/ShadowRecompiledMobile.apk` | Locally compiled, debug-signed Android application. |
| `work/game/` | Verified, extracted game files, kept separate from the APK (approximately 2.5 GB for the tested game copy). |
| `work/ShadowRecomp/out/` | Generated recompilation, dependencies, build caches, logs and the local signing key. |

The APK alone does **not** contain all files needed to play the game; the separate game-data folder is required at runtime. This README intentionally ends at APK creation and does not cover phone deployment.

## Build notes and known limitations

- The current public source uses an overlay against a pinned upstream checkout rather than a GitHub fork containing the entire upstream tree. The upstream license and relevant attribution are retained.
- Turnip is mandatory in this experimental build path. `TU_DEBUG=noubwc` is enabled by default as in the tested phone configuration. The pinned Turnip archive and DXC reference release are fetched locally and checked against known SHA-256 hashes. The libadrenotools source is pinned to `8fae8ce254dfc1344527e05301e43f37dea2df80`.
- The original private custom loading image is deliberately omitted. The standard progress screen is used instead unless the builder supplies a compatible, rights-cleared local header.
- The camera hold and B/Y pause-menu changes are included, but the complete rebuilt APK and last pause-menu change still need real-device validation. The native camera pulse implementation is reconstructed from the earlier source snapshot used with the Java-only updates; exact binary equivalence has not been verified.
- The previous 30 FPS cooling intervention was a per-device Android setting, not a source-code change. It is not included in the APK. Use in-game frame-rate settings to lower load if necessary; automatic thermal adaptation is not implemented here.
- No guarantees of compatibility, performance, thermal behaviour or reproducibility on other hardware. The complete fresh ISO-to-APK pipeline has not yet been run on a clean Windows system.
- Do not publish `work/`, `dist/`, original game data, generated game code, private artwork or your local signing key.

## Credits and licenses

- [FoxWorkshop / Shadow Recompiled](https://github.com/FoxWorkshop/ShadowRecomp): original project and contributors; GPL-3.0, see `LICENSE`. Upstream credits apply.
- [XboxRecomp2](https://github.com/Sewer56/XboxRecomp2): static recompilation.
- [XboxDev/extract-xiso](https://github.com/XboxDev/extract-xiso) and ShadowRecomp's XISO reader: XDVDFS extraction reference.
- [Plume](https://github.com/renderbag/plume): graphics abstraction; MIT license in `licenses/Plume-MIT.txt`.
- [SDL](https://github.com/libsdl-org/SDL), [libadrenotools](https://github.com/bylaws/libadrenotools), [Mesa](https://gitlab.freedesktop.org/mesa/mesa), [Banners-Turnip](https://github.com/The412Banner/Banners-Turnip), and [DirectXShaderCompiler](https://github.com/microsoft/DirectXShaderCompiler): third-party dependencies, subject to their respective licenses. Dependencies are obtained separately by the local build scripts; no driver binaries or original game assets are distributed in this repository.

<sub><i>Not tested properly yet.</i></sub>
