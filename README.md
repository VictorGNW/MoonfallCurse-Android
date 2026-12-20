<p align="center">
  <img src="docs/assets/moonfall-curse.png" width="100%" alt="Moonfall Curse Android">
</p>

<h1 align="center">The Legend of Zelda: Majora’s Mask 3D</h1>
<p align="center">A native Android port with touch controls and Vulkan rendering, built on <a href="https://github.com/coccofresco/TriAevum">TriAevum</a>.</p>
<p align="center"><strong>English</strong> ◆ <a href="README.pt-BR.md">Português</a></p>

<p align="center">
  <a href="https://github.com/VictorGNW/MoonfallCurse-Android/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/release/VictorGNW/MoonfallCurse-Android?style=flat-square&amp;labelColor=251834&amp;color=bb5814"></a>
  <a href="https://github.com/VictorGNW/MoonfallCurse-Android/releases"><img alt="Release asset downloads" src="https://img.shields.io/github/downloads/VictorGNW/MoonfallCurse-Android/total?style=flat-square&amp;labelColor=251834&amp;color=087870"></a>
  <img alt="Android 10+ ARM64" src="https://img.shields.io/badge/Android_10%2B-ARM64-7051ac?style=flat-square&amp;logo=android&amp;logoColor=61eedf&amp;labelColor=251834">
</p>

<p align="center">
  <strong><a href="https://github.com/VictorGNW/MoonfallCurse-Android/releases/download/v0.5.2/Moonfall-Curse-0.5.2-arm64.apk">↓ Download ARM64 APK · 0.5.2</a></strong> ◆
  <a href="https://github.com/VictorGNW/MoonfallCurse-Android/releases/tag/v0.5.2">Release notes &amp; SHA-256</a> ◆
  <a href="https://github.com/VictorGNW/MoonfallCurse-Android/issues/new/choose">Report a bug</a>
</p>

> [!WARNING]
> **This Android port is experimental.** Development moved quickly, and playtesting has covered only the beginning of the story. You may encounter visual glitches, crashes or bugs that block progress.
>
> Back up your saves regularly. If you run into trouble, especially later in the game, [report it on GitHub](https://github.com/VictorGNW/MoonfallCurse-Android/issues/new/choose). Tell us where you were and what you did just before it happened.

## Installation

1. **Check your device.** You need Android 10 or later on ARM64. The modern renderer requires Vulkan 1.2 or later and support for presenting frames to the display.
2. **Back up your saves.** The official 0.5.2 APK uses the same signing certificate as 0.5.1 and can update it in place. If you played on Moonfall FG, export your saves from the test app’s backup menu and import them into the official app.
3. **Open Moonfall Curse.** In Forge, select a decrypted image of your own European or US v1.1 cartridge. The APK contains no game data. Preparing shaders for the first time can take a while.

## Recommended graphics settings

**The game is demanding on the GPU.** Check the graphics menu before playing, especially after an update or a preset change. Your saved settings may differ from these recommendations.

For **Dimensity 6000 and 7000 series, Snapdragon 860 and slower chips**, start here.

| Setting | Recommended value | What it does |
|---|---|---|
| Internal resolution | **50%** | Reduces GPU load while keeping the game full screen. |
| Frame rate | **Original 30 FPS** | Turns off frame generation. |
| Anti-aliasing | **FXAA** | Smooths jagged edges. |
| SGSR v1 (Edge Direction) | **On** | Snapdragon Game Super Resolution upscales the 3D scene before the interface is drawn. |

Try **FXAA and SGSR together** at lower resolutions. If the game holds 30 FPS in busy areas, raise the internal resolution by five percentage points at a time. Go back one step if performance drops. **Interpolated 2×** adds processing work and may fall short of 60 FPS.

## GPU drivers

The official APK includes **Turnip and PanVK**. Automatic selection depends on the GPU and system page size.

| GPU | Automatic selection |
|---|---|
| Adreno 600 series | Turnip 26.3.0 |
| Mali-G57, G68 and G78 with 4 KiB pages | Experimental PanVK faux123 2.0.0 |
| All others, including Xclipse and Mali-G615 | System driver |

Builds from this revision also offer **Try bundled PanVK faux123 2.0.0 (experimental)** on Mali-G77, G610, G615 and G710 with 4 KiB pages. The system driver remains the default on those models.

In the official 0.5.2 APK on the **Motorola Edge 60** with Mali-G615, choose **GPU driver → Import PanVK ZIP** to try PanVK manually. Only import packages you trust. A manual choice overrides automatic selection. You can switch back to the system driver in the same menu. Changing drivers may trigger another round of pipeline preparation. See the [driver compatibility guide](ports/android/MM3D.md#custom-vulkan-drivers-on-android-arm64).

## Translations and HD textures

Choose **Add RomFS mod** for a translation and **Add custom textures** for an HD pack. Translation overrides take priority for replaced interface files and for CTXB textures identified in packs using modern hashes. Check [supported formats and limitations](docs/TRIAEVUM_ENHANCEMENTS.md).

## Testing and known issues

Forge completed game preparation on a Motorola Edge 60 running a test build. The [test log](docs/PROGRESSO.md) identifies the build used for each measurement. The official APK still needs testing on more devices and further into the story.

[GPU compatibility](docs/GPU_COMPATIBILITY.md) · [Known issues](docs/KNOWN_ISSUES.md) · [Test matrix](docs/TEST_MATRIX.md) · [Changelog](CHANGELOG.md)

## Report a bug

Search [existing issues](https://github.com/VictorGNW/MoonfallCurse-Android/issues) first. Add your findings to a matching report or [open a new issue](https://github.com/VictorGNW/MoonfallCurse-Android/issues/new/choose). Reports in English or Portuguese are welcome.

- **Location** — area, quest or story event, what you expected and what actually happened.
- **Steps** — how to reproduce the problem and whether it returns after restarting.
- **Device** — model, Android version, chipset or GPU and active driver.
- **Setup** — APK version, cartridge region, internal resolution, Frame Gen, translations, mods and HD textures.

If possible, attach a screenshot or a report from **Diagnostics**. Remove personal information. Never upload ROMs, saves, keys or extracted game files.

## Building and contributing

Start with the [Android build guide](ports/android/MM3D.md) and [signing instructions](docs/TRIAEVUM_ANDROID_RELEASE.md). Some inputs needed to build the complete APK are private. The [contribution guide](CONTRIBUTING.md) and much of the [technical documentation](docs/INDEX.md) are in Portuguese.

The port uses ahead-of-time ARM64 recompilation, SDL2 for windowing and input, and Vulkan through NRI. For renderer work, see the [hybrid renderer](docs/renderer/HNR.md) and [measurement guide](docs/renderer/MOBILE_VALIDATION.md).

## Credits and licensing

Moonfall Curse builds on [TriAevum](https://github.com/coccofresco/TriAevum) and uses the touch overlay from [Azahar](https://github.com/azahar-emu/azahar). The MM3D-Mobile prototype was based on [MM3D-PC](https://github.com/Volpe34/MM3D-PC). See the [third-party notices](THIRD_PARTY_NOTICES.md) and [license scope](LICENSE_SCOPE.md).

Moonfall Curse is an unofficial fan project. Majora’s Mask 3D and its assets belong to their respective owners. Keep ROMs, extracted data, keys and locally generated title files private.
