# Android Build Guide (`android-arm64` + Gradle APK)

**Verification Status**:
- **Native ARM64 Cross-Compilation & APK Packaging**: **VERIFIED** on Windows host (`blockforge-debug.apk` built `2026-12-08`, plus earlier APKs for the other 4 games; Gradle `8.12`, `compileSdk 35`, `minSdk 28`).
- **On-Device Execution (Hardware / Emulator)**: **UNVERIFIED** (no physical Android device or emulator was attached in this host environment).

---

## 1. Prerequisites

1. **Java JDK 17+** (`JAVA_HOME` configured for Gradle `8.12` / Android Gradle Plugin `8.9.1`).
2. **Android SDK & NDK**:
   - `compileSdk 35`, `minSdk 28`, `targetSdk 35`, ABI `arm64-v8a`.
   - Set `ANDROID_NDK_HOME`:
     - Local Windows configuration used: `NDK 28.2.13676358` (`%LOCALAPPDATA%\Android\Sdk\ndk\28.2.13676358`, matching `android/*/build.gradle`).
     - GitHub CI (`.github/workflows/ci-android.yml`) uses `ndk;26.3.11579264`.
3. **CMake `>= 3.25`, Ninja, vcpkg**:
   - Set `VCPKG_ROOT` to your `vcpkg` installation.
   - Note: `android-arm64` preset sets `VCPKG_MANIFEST_NO_DEFAULT_FEATURES=ON` and turns OFF `FORGE_BUILD_EDITOR`, `FORGE_BUILD_SCRIPTING`, `FORGE_BUILD_PHYSICS3D`, `FORGE_BUILD_EXAMPLES`, and `FORGE_BUILD_TESTS` so only core engine libraries and the 5 games cross-compile for `arm64-android`.
4. **Disk Space**: ~**1.0 GB** for `build/android-arm64` (including `arm64-android` vcpkg artifacts) plus Gradle cache and APKs (~`6.4–11.5 MB` per APK).

---

## 2. Step-by-Step Build & APK Packaging Commands

### Windows PowerShell (Native ARM64 Cross-Compile **VERIFIED**)

```powershell
# 1. Point to vcpkg & Android NDK
$env:VCPKG_ROOT = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg"
$env:ANDROID_NDK_HOME = "$env:LOCALAPPDATA\Android\Sdk\ndk\28.2.13676358"

# 2. Cross-compile all runtime libs and 5 game .so shared libraries
cmake --preset android-arm64
cmake --build --preset android-arm64

# 3. Stage shared libs + assets and package all 5 debug APKs via Gradle wrapper
cd android
.\gradlew.bat :blockforge:assembleDebug :peak_climber:assembleDebug :metro_dash:assembleDebug :hollowveil:assembleDebug :apex_drop:assembleDebug
cd ..
```

Generated APKs appear at `android/<game>/build/outputs/apk/debug/<game>-debug.apk`:
- `android/blockforge/build/outputs/apk/debug/blockforge-debug.apk` (`11,487,241` bytes)
- `android/peak_climber/build/outputs/apk/debug/peak_climber-debug.apk`
- `android/metro_dash/build/outputs/apk/debug/metro_dash-debug.apk`
- `android/hollowveil/build/outputs/apk/debug/hollowveil-debug.apk`
- `android/apex_drop/build/outputs/apk/debug/apex_drop-debug.apk`

### Installing via ADB (**UNVERIFIED** on device)

```powershell
adb install -r android\blockforge\build\outputs\apk\debug\blockforge-debug.apk
```

*(Target device must support **Vulkan 1.1+ / 1.2** on Android API 28+, because `BackendType::OpenGLES3` fallback is currently `MISSING`.)*

---

## 3. Common Troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| `ANDROID_NDK_HOME` / `android.toolchain.cmake` not found | `ANDROID_NDK_HOME` unset or points to deleted NDK version | Set `$env:ANDROID_NDK_HOME` cleanly (and update `ndkVersion` in `android/*/build.gradle` if using a different NDK revision like `26.3.11579264`) |
| `Missing native binary: build/android-arm64/games/<game>/lib<game>.so` | Ran Gradle before building the CMake `android-arm64` preset | Run `cmake --preset android-arm64 && cmake --build --preset android-arm64` first |
| `OpenGLES3` device fails to start app | `BackendType::OpenGLES3` is not yet implemented | Run on a Vulkan-capable Android API 28+ GPU/driver |
| `JavaVersion` / AGP error during Gradle sync | Host JDK older than Java 17 | Install JDK 17+ and set `JAVA_HOME` |
| `libc++_shared.so` copy failure in `syncNativeAndAssets` | `ANDROID_NDK_HOME` differs from Gradle SDK's default NDK dir | Ensure `ANDROID_NDK_HOME` matches an installed NDK containing `toolchains/llvm/prebuilt/.../libc++_shared.so` |
