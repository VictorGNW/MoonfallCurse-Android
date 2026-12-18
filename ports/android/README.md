# Android platform and developer builds

For Moonfall Curse, start with [the mc build guide](MM3D.md). It covers compatible cartridge revisions, signing, installation and the standalone Vulkan probe. The [publisher checklist](../../docs/TRIAEVUM_ANDROID_RELEASE.md) covers release audits. Keep the published certificate and verify the separate Forge signature before updating.

| Target | Purpose |
|---|---|
| `mc` | Moonfall Curse, ARM64, package `org.triaevum.moonfallcurse` |
| `dev` | Platform diagnostics, package `org.triaevum.android` |
| `eot` | Echoes of Time, separate title and assets |

The [intro results](INTRO.md) describe earlier developer builds. Treat the Adreno 830 measurements as historical samples. See [shader preparation](SHADER_PREPARATION.md) for device and cache checks. For the production path, follow the publisher recipe before using the low-level staging examples below.

## Release APKs (Echoes of Time, Moonfall Curse)

The developer APK above (`dev` flavor, `org.triaevum.android`) stays a developer build. The release APKs are the
`eot` and `mc` flavors, one title each, built only by the publisher with
`tools/android/android_release.py --title <oot3d|mm3d>` (it prints the exact commands; `--run` executes them).
Signing comes only from the `TRIAEVUM_ANDROID_*` environment variables, and the Forge package is signed with the
release key. Moonfall Curse updates use the same distribution certificate as the first public APK. The staged libraries must pass `tools/android/android_elf_checks.py` (16 KiB pages, one NDK, libc++
closure), and every APK must pass `tools/triaevum_release/android_release_policy.py audit`. Neither APK includes game
assets. Flow, signing, audit and qualification: [docs/TRIAEVUM_ANDROID_RELEASE.md](../../docs/TRIAEVUM_ANDROID_RELEASE.md).

## Boundaries

- Retain the existing Vulkan/NRI renderer, native PICA rendering, gameplay and
  shared service interfaces. No Android-specific renderer or new decompilation.
- In the Android integration snapshot (`43bf8fe`), the shared application manifest declares the game category for every APK
  variant. Android and the device manufacturer control Game Mode availability.
- In that snapshot, new installations use Enhanced for Mobile with 80% internal render scale,
  2x visual interpolation, SMAA 1x, 16x anisotropic filtering, 1.10x scene FOV
  and extended draw distance. The preset uses 80% of the desktop grass budget
  and disables screen-space water reflections. SMAA requires renderer support.
  Authentic and Enhanced for Mobile are the two Android presets in F1 and the
  in-game menu. Android turns off active upscaling in older configurations.
  Authentic uses 50% internal render scale. Both scale from the fullscreen
  surface supplied by Android. Reapply a preset to load its defaults. Free aspect remains Android's
  display default.
  `NativePresentationPolicy` is no longer forced on Android; F2 toggles the
  native mask on every platform.
- Platform lifecycle, surfaces, input devices, storage and audio-device binding
  belong to the Android host, outside title logic and canonical PICA semantics.
- The publisher cross-compiles the existing manifest-verified translated C++
  title for `arm64-v8a`. No x86 module is reused. Players do not install a compiler.
- ROM import must use Android's document picker and a native import service.
  Document URIs are not filesystem paths. The desktop Forge UI is not ported.
- Public release catalogs do not advertise Android yet. An ARM64 library that
  links is not proof of renderer presentation or playable boot.

## Forge on the device

`InstallerActivity` (Kotlin, process `:forge`) runs the Rust Forge
(`libtriaevum_forge.so`, `tools/triaevum_forge/crates/forge-android`) on the ROM the
user picks; the job contract is the desktop one plus an `android` object. The
APK carries a Forge package as assets (`forge-package/`: catalog, recipes,
resources, precomputed tables, shader corpus). It is copied once per installed
APK to internal storage. Its catalog targets `aarch64-linux-android` and names
the APK's own libraries under `lib/arm64-v8a/`. Forge verifies them in the
application's native library folder, never copies them, and calls the runtime
library's exported `triaevum_forge_tool` for the work desktop helpers do. That
covers the product query, the title check, languages, interior sun, the pass
compiler and the device pipelines, so the shader compiler is the gameplay build's own.
Forge writes `TriAevum.android.launch.json` and `TriAevum.android.title.json`
where the game activity reads them.

The publisher builds the package from a desktop release and the staged libraries:

```sh
python3 tools/android/stage_native_app.py --runtime-build <runtime-build> \
  --title-module <libtriaevum_title_aot.so> --forge-library <libtriaevum_forge.so> \
  --ndk <ndk> --output <stage>
python3 tools/triaevum_release/android_forge_package.py --reference-package <desktop release> \
  --native-stage <stage> --source-commit <title source commit> --output <forge assets>
gradle -p ports/android :app:assembleDebug -PtriaevumSdlSource=<sdl2-src> \
  -PtriaevumNativeStage=<stage> -PtriaevumForgePackage=<forge assets>
```

Gradle packages the staged libraries unchanged, so the catalog's hashes hold on
the device. The libraries cannot run on the publisher: the on-device Forge
checks the runtime/title pair before it installs. The translated and build
source archives the catalog names are published beside the APK, not inside it.

## BCn texture packs

This section describes the [integration snapshot](https://github.com/VictorGNW/MoonfallCurse-Android/commit/43bf8fe714ae502fc58c5da5f80a9919c8e89c6b). Check for the DDS loader and ASTC pipeline in the build under test.

Forge accepts 2D DDS replacements in BC1, BC2, BC3, unsigned BC4/BC5 and
BC7, with a maximum extent of 4096×4096. It preserves DDS mip levels and the
DX10 sRGB flag. If a hash has both a PNG and a DDS in the same pack, Forge's
renderer continues to prefer the PNG.

On Android's modern Vulkan 1.2+ renderer, DDS color replacements use the
ASTC 4×4 compute shader from [leegao/bcn_layer shader-v3](https://github.com/leegao/bcn_layer/releases/tag/shader-v3)
when the device supports compute, ASTC LDR sampling and transfer, FP16 and
Int8 shader arithmetic. Format support is queried for the selected Vulkan
driver, including Turnip. The existing texture-pack worker decodes BCn to
RGBA8 with [bcdec](https://github.com/iOrange/bcdec/tree/80859ed3b7afb1c527a2a99d70c61457bea72d0c),
and the Vulkan upload records the encode and copy in the current frame.
Temporary buffers are released after the frame fence. This reduces the
resident Vulkan image size for these textures. First-use pipeline compilation
and uploads still have a cost.

The installer's **Disable BCn transcoding if textures look incorrect**
checkbox applies the next time the game starts. With the checkbox selected,
with unsupported devices or with an encode setup failure, DDS replacements
use the existing RGBA8 upload. Vulkan 1.1 never attempts the ASTC pass.
Native PICA textures, PNGs, and PBR sidecars use their existing upload paths.
KTX, BC6H and signed BC4/BC5 are outside the supported DDS path. The native log
reports the capability decision and whether the compute pipeline was created.

## Linux Build

Qualified compiler for this foundation: Android NDK r29 (`29.0.14206865`),
Clang 21; CMake >= 3.30 and Ninja. API 29 is the initial build floor, not a
claim that all API-29 GPUs satisfy the renderer's capability requirements.
NDK r29 produces 16-KiB-aligned ELF binaries; check every packaged native library,
including `libc++_shared.so`, rather than assuming all dependencies are aligned.

```sh
export ANDROID_NDK_HOME="$HOME/triaevum-android-tools/android-ndk-r29"
export TRIAEVUM_BUILD_DIR="$HOME/triaevum-android-build/arm64"
export CMAKE_BUILD_PARALLEL_LEVEL=3
bash scripts/build-android-native.sh
python3 -m unittest tools.triaevum_release.tests.test_translated_title_sources
# Separate, expensive publisher operation; never part of routine host iteration.
export TRIAEVUM_TRANSLATED_TITLE_DIR="$HOME/triaevum-linux-deps/title-source"
TRIAEVUM_BUILD_TITLE=1 bash scripts/build-android-native.sh
```

The native target builds the shared module services, existing memory/VFP support,
the real plugin loader, native-presentation policy, pinned NRI Vulkan core and
their probes. With title sources supplied and `TRIAEVUM_BUILD_TITLE=1` it also builds
`libtriaevum_title_aot.so`. Full source compilation is a publisher cost, separate
from fast incremental renderer/host builds.

NRI is pinned to the same revision as desktop. A small idempotent CMake patch
admits Android, whose Vulkan loader branch already exists upstream. This build
does not enable NRI's optional desktop SDK integrations. The separate renderer
build now compiles and links the actual shared TriAevum PICA/Vulkan/NRI backend:

```sh
export TRIAEVUM_ANDROID_RENDERER_BUILD_DIR="$HOME/triaevum-android-build/renderer"
bash scripts/build-android-renderer.sh
```

This cross-build uses pinned shaderc/glslang/SPIRV-Tools sources, never Linux host
shader libraries. API-29 loader compatibility resolves `vkCreateRenderPass2`
from the selected device, preserving the existing Vulkan render-pass semantics.
The link probe exercises real renderer construction and CPU shader compilation;
it does not create an Android window or present a game frame.

The isolated [Azahar controls library](controls/README.md) imports the original
overlay and controller artwork with a narrow native-3DS input adapter. Its AAR
and adapter tests build independently of all C++ title/renderer compilation.
The SDL APK host exists; live-game overlay integration is deliberately deferred
until title-intro playback works.

## Device Verification

For direct video, screenshots and optional app-filtered logs, use the isolated
[scrcpy capture workflow](CAPTURE.md). Windows may capture over USB while Linux
continues to build; no desktop screenshot capture is involved.

Use `adb devices -l` before deployment. A USB/MTP device without an ADB entry
needs debugging enabled and the host authorized on the unlocked device.
Do not expose the ADB server on a public/network interface. Use local USB,
or a loopback-only SSH tunnel when Windows is the USB bridge.

`native_presentation_policy_tests`, the module service tests and loader probes
are ARM64 Android executables: do not run them on the Linux x86 host or count
successful cross-compilation as passing on-device tests. Deploy them with the
NDK's ARM64 `libc++_shared.so` to a private `/data/local/tmp` test directory.

`triaevum_android_nri_probe` checks adapter/device/graphics queue creation only.
It is not a framebuffer or performance test. The actual renderer wraps a device
with its own capability negotiation; the standalone NRI creation defaults are
not an authoritative mobile device-compatibility gate.

## Historical development milestones

1. Complete and validate intro presentation through the APK/SDL host; qualify
   surface recreation, pause/resume and audio lifecycle afterward.
2. Wire the imported Azahar overlay, settings editor and shared input owner.
3. Qualify the on-device Forge installation (ROM picker, package copy, shader
   and pipeline preparation) on hardware; package the precompiled ARM64 title.
4. Test real on-device startup, native framebuffer output, audio, input and
   resume. Qualify capability requirements and performance on actual hardware.

Keep the currently installed Linux Flatpak and desktop distribution untouched.
Toolchains, ROMs, game-derived data and build directories are never public source
or APK payloads. Preserve existing donor licenses and source-distribution rules.

## Evidence (2026-09-09)

Historical foundation milestones below are superseded by [INTRO.md](INTRO.md)
for the full title/APK build and active-device status.

- Linux-hosted r29 cross-build passed for the pinned NRI core/device probe,
  actual title memory/VFP support and loader, module services, input/audio/storage
  tests, policy test and empty/mock shared modules. ELF inspection identifies
  Android API 29, AArch64 and `/system/bin/linker64`; the inspected shared module
  has 16-KiB `PT_LOAD` alignment.
- Host policy test passed; shared inventory parser passed seven positive/negative
  tests. The real desktop F1/Controls/TopScreen widget smoke passed 1,761
  assertions after rebuilding the changed runtime components in Steam Runtime 4.
- Full title compilation was attempted from the existing verified 256-shard
  inventory, not regenerated or decompiled. Several shards compiled, but individual
  ARM64 optimized compilations took minutes and up to approximately 3.2 GiB RSS.
  The full-title build was stopped deliberately with completed objects retained;
  there is no linked/qualified Android game module yet. It is explicitly excluded
  from the default rapid build. Investigate compiler timings before release builds.
- Follow-up: ADB now authorizes the SM-S931B (Android 16/API 36, arm64-v8a),
  which advertises Vulkan support. Direct scrcpy capture works; see CAPTURE.md.
- On-device ARM64 probes now pass: native presentation policy, input/audio/
  filesystem services, runtime memory layout, empty-title rejection, TAM
  metadata and mock module loading. NRI creates a Vulkan 1.3 device/graphics
  queue on Adreno 830. The linked shared-renderer probe also compiles a GLSL
  vertex shader to SPIR-V on the phone and exits successfully.
- Android TAM target matching now accepts `aarch64-linux-android` and rejects
  desktop GNU/Linux modules of the same CPU architecture. Positive/negative
  metadata and loader tests pass on both Android and Linux.
- These are shell-UID probes, not APK sandbox tests. They establish neither
  surface presentation nor permission to execute a library from writable app
  storage. APK-native libraries must be packaged for the platform loader.
- The actual shared renderer cross-build completed 1,017 build steps. The
  subsequent render-pass loader correction rebuilt and linked in about seven
  seconds, without recompiling the translated title.
- The controls AAR and four adapter tests pass; three offline import/resource/
  ABI tests pass. In-game multitouch/editor/overlay composition still require
  the APK host. No APK, gameplay or mobile FPS claim is established.

References: [NDK downloads](https://developer.android.com/ndk/downloads/index.html),
[16-KiB page support](https://developer.android.com/guide/practices/page-sizes),
[platform tools](https://developer.android.com/tools/releases/platform-tools),
[renderer architecture](../../docs/OOT3D_NRI_FIDELITY_EXTENSION_ARCHITECTURE.md).


## Permanent release signing

Use the existing release keystore and verify its certificate before packaging. For Actions, see the [signing inputs](../../docs/ANDROID_ACTIONS_BUILD.md). For local builds, check the [release audit](../../docs/TRIAEVUM_ANDROID_RELEASE.md#signing). A debug or unsigned candidate cannot replace a signed installation.
