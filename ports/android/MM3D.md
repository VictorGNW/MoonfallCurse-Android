# Moonfall Curse · Android ARM64

Use the `mc` flavor for Moonfall Curse (`org.triaevum.moonfallcurse`). Check [product metadata](../../titles/mm3d/android.json) in the exact source revision. The `dev` flavor is a separate application. See the [Android platform notes](README.md) for native probes and the [publisher guide](../../docs/TRIAEVUM_ANDROID_RELEASE.md) for signing.

## Match the cartridge to the build

The main Android recipe uses the [EUR catalog](../../titles/mm3d/forge/supported_revisions.json). The Android packager augments it with the [USA v1.1 change](https://github.com/VictorGNW/MoonfallCurse-Android/pull/2), including `titles/mm3d/forge/android_usa_v11.json`, region selection and English, French and Spanish message archives. Both revisions use the same executable, title module and A32 registry. Forge checks the exheader and RomFS separately for each revision. Confirm the recipe, packager and native region handling are present together before advertising support. The historical MM3D-Mobile staging path is separate.

## Prepare the publisher build

Use a Linux x86-64 host with Android SDK Platform 35, NDK r29, JDK 17, Gradle 8.13, CMake 3.30 or newer, Ninja, Python 3, Rust/Cargo with the `aarch64-linux-android` target, and ADB.

The build needs the verified translated sources and reference package from the matching Moonfall Curse desktop release, the full source commit ID of the checkout being packaged and the generated A32 registry directory `a32_generated_overlay_r18`. Run this from the checkout root after setting the indicated paths and commit:

```bash
python3 tools/android/android_release.py --title mm3d \
  --ndk "$ANDROID_NDK_HOME" \
  --work "$MM3D_BUILD" \
  --translated-sources "$MM3D_TRANSLATED_SOURCES" \
  --a32-registry "$MM3D_A32_REGISTRY" \
  --reference-package "$MM3D_DESKTOP_PACKAGE" \
  --source-commit "$MM3D_SOURCE_COMMIT" \
  --gradle "$GRADLE"
```

Use a build directory outside the checkout. The command prints the build recipe. Append `--check` to check the local manifests, registry files, tool paths and signing settings without invoking the compiler or printing secret values. Use absolute paths. This checks file presence only. The build still has to validate file contents and signatures. Replace `--check` with `--run` to execute the recipe after setting up the signing inputs in the [Android release guide](../../docs/TRIAEVUM_ANDROID_RELEASE.md). Gradle uses `:app:assembleMcRelease` and writes its APK under `ports/android/app/build/outputs/apk/mc/release/`. Follow the release guide to audit the package before installing it. Forge verifies the signature of its install package on the phone.

## Install and verify on a phone

Enable USB debugging, connect the phone and accept the ADB prompt. For a signed APK, set `MM3D_APK` to its path:

```bash
adb devices -l
adb install -r "$MM3D_APK"
```

The installer can prepare device pipelines before play. Disabling optional warmup keeps the portable shader pack and required game data.

Verify the package, signing certificate and version code before updating. Preserve existing saves. Open **Moonfall Curse**, select your own compatible dump and let Forge finish. On a test device, verify first launch, gameplay, saving and reloading, overlay editing, controller input and background/resume. The Android release guide tracks the remaining qualification checks.

If startup fails, collect the app's diagnostics or read the native logs:

```bash
MM3D_DATA=/sdcard/Android/data/org.triaevum.moonfallcurse/files
adb shell cat "$MM3D_DATA/data/logs/native-stdout.log"
adb shell cat "$MM3D_DATA/data/logs/native-stderr.log"
```

## Standalone Vulkan diagnostic

The `triaevum_android_nri_present_probe` target builds an ARM64 NativeActivity library that draws a triangle and tests Vulkan swapchain presentation independently of a ROM. Set `NATIVE_PROBE_BUILD` to a fresh build directory outside the checkout, then configure and build the probe:

```bash
cmake -S ports/android/native -B "$NATIVE_PROBE_BUILD" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 \
  -DANDROID_STL=c++_shared -DTRIAEVUM_ANDROID_BUILD_NRI=ON \
  -DTRIAEVUM_ANDROID_BUILD_NRI_PRESENT_PROBE=ON
cmake --build "$NATIVE_PROBE_BUILD" --target triaevum_android_nri_present_probe
```

A NativeActivity test APK must bundle the library, the matching ARM64 `libc++_shared.so` and a native activity with `android.app.lib_name` set to `triaevum_android_nri_present_probe`. Check the resulting `NriPresentProbe` messages in logcat. See [Device Verification](README.md#device-verification) for the separate NRI device/queue probe.

## Private MM3D-Mobile diagnostics

`tools/android/prepare_mm3d_data.py` stages a completed legacy MM3D-PC Setup installation for offline testing with a compatible developer runtime. It copies private inputs and writes a launch profile, so run it only with an output directory outside the checkout and separate from the installation:

```bash
python3 tools/android/prepare_mm3d_data.py \
  --installation "$MM3D_LEGACY_INSTALL" --output "$MM3D_LEGACY_STAGE"
```

The legacy staging directory contains ROM-derived data. Keep it private and use the Forge workflow above for Moonfall Curse.


## Android graphics options

The official 0.5.2 APK includes Turnip and PanVK. On the Edge 60 (Mali-G615), automatic selection uses the system driver. To test PanVK on that device, import a compatible ZIP under **GPU driver**.

Optional device pipeline preparation may increase install time, storage use and temperature. Skipping it still leaves the mandatory game data and portable shader pack.

### Custom Vulkan drivers on Android ARM64

The launcher uses the system Vulkan adapter to filter **GPU driver** choices.
Only import trusted packages. The selected library runs native code inside the game.

- **Mali-G57, G68 and G78** on 4 KiB page systems default to a trial of
  [PanVK faux123 universal v2.0.0](https://github.com/faux123/panvk-faux123-driver-rg556/releases/tag/v2.0.0).
  The author tested G57. G68 and G78 are experimental here and absent from
  that release's test list. Kernel and window buffer compatibility vary.
  G52, G78AE, other Mali GPUs and 16 KiB systems default to system Vulkan.
  Explicit system and imported driver choices take precedence.
- **Mali-G77, G610, G615 and G710** on 4 KiB systems can also choose
  **Try bundled PanVK faux123 2.0.0 (experimental)** in builds from this revision.
  Automatic selection still uses the system driver.
- **Import PanVK ZIP** remains available on Mali. The bundled HAL is extracted
  to a versioned private code cache only when selected and checked against the
  upstream SHA-256 before loading. It never replaces an import or a system file.
- **Adreno** retains imported Turnip packages. **Auto** tries bundled Turnip
  26.3.0 only on Adreno 600-series GPUs. Other Adreno GPUs default to system
  Vulkan. **Import Turnip ZIP** selects an AdrenoTools-compatible package.
- **Use system driver** keeps any imports for later use.

The ZIP must contain a single ARM64 library or a `meta.json` with
`libraryName` beside the named library. The app checks `minApi` when present.
The native loader verifies the requested Mesa driver ID, Vulkan 1.2 or newer,
Android surface support and the swapchain extension. PanVK must also support
the actual PICA image usages for RGBA8 color, R32_UINT shadow atomics and
sampleable depth. A rejected probe falls
back to system Vulkan. Turnip confirms the first queued frame. PanVK requires
a successful PICA present after the preparation overlay ends. An interrupted
trial uses system Vulkan on the next launch until explicitly retried.
See the [startup diagnostics](../../docs/renderer/MOBILE_VALIDATION.md).
Check the **Complete** performance HUD for the active driver. The Mesa
version can differ from the package version. Forge keeps using system Vulkan.
System, Turnip and PanVK have separate pipeline caches and share portable SPIR-V.

At the first game launch without a driver marker and after a driver change,
the live NRI device replays compatible Forge recipes on one startup worker.
This is separate from installation. The marker tracks the actual loader
result (including fallback), imported library metadata and Vulkan cache
identity. Switching back also triggers replay. The marker becomes valid after a
successful cache write. Missing or rejected NRI cache data triggers a retry.
The most observed recipes go first. After 20 seconds of replay or under
memory or severe thermal pressure, remaining pipelines are left to normal
draw-time creation.
A driver call already in progress can take longer. The preparation screen
counts processed recipes. Diagnostics report `driver_warmup_result` with
prepared, attempted and total counts, plus the stop reason. Look for
`driver_warmup_saved` after persistence and `driver_warmup_unchanged` on reuse.
Validate system → custom → same custom → system and an interrupted launch
on hardware. Check that the first game frame follows each completed pass.

The publisher stage verifies both pinned ZIPs by SHA-256. Turnip ships as a
native library. PanVK has 4 KiB ELF alignment and ships as the original ZIP
in APK assets. No runtime download is needed. For offline staging set
`TRIAEVUM_ANDROID_TURNIP_ARCHIVE` and `TRIAEVUM_ANDROID_PANVK_ARCHIVE`
to the respective release ZIPs. Native builds configured with
`-DTRIAEVUM_ANDROID_TURNIP=OFF` omit the loader and both drivers.

The Android graphics menu offers Off, FXAA and SMAA. Old MSAA and TAA
selections become FXAA. The texture filtering toggle selects up to 16×
anisotropy and up to four mip levels when enabled. SGSR remains a separate
upscaling option.

For a device comparison, use the same graphics preset and scene with each
driver. Record time to first frame, frame times for the first and repeated
runs, and any startup or presentation errors. Include the phone, Android
version, GPU and Turnip package version.

### Enhanced for Mobile

The revised preset keeps the 2× interpolation option and extended draw
distance. It selects SMAA 1x with FXAA as a capability fallback, up to 16×
anisotropy and up to four mip levels, generating missing levels for eligible textures. The
scene uses 80% of the presentation extent, and Authentic uses 50%.
Android supplies the fullscreen surface size automatically. The Android host
config can still set a developer cap with `maximum_surface_short_edge`.

SGSR v1 Edge Direction runs inside the Vulkan offscreen scene composition
at a proven before-HUD boundary. SMAA is resolved before this composition.
The game uses bilinear scaling when the EdgeDir variant cannot be initialized
or the scene has no eligible boundary. The HUD at a promoted boundary and
Android touch controls are drawn after scene upscaling. Vulkan, driver name
and GPU performance measurements on devices are still required. Existing
configuration files keep their recorded settings. Reselect **Enhanced for
Mobile** to apply the updated values.
