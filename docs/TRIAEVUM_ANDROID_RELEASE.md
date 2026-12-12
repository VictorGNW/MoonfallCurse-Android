# TriAevum Android releases (Echoes of Time, Moonfall Curse)

This is a publisher checklist. For Moonfall Curse, compare the [selected source metadata](../titles/mm3d/android.json), the APK manifest and the [release entry](https://github.com/VictorGNW/MoonfallCurse-Android/releases). A published APK or a successful build does not qualify a different revision on hardware. The `dev` application (`org.triaevum.android`) is separate.

Both products ship as separate arm64 APKs from one Gradle module (`ports/android/app`), one flavor per title:

| | Echoes of Time | Moonfall Curse |
|---|---|---|
| title | `oot3d` | `mm3d` |
| Gradle flavor | `eot` | `mc` |
| application id | `org.triaevum.echoesoftime` | `org.triaevum.moonfallcurse` |
| version source | `titles/oot3d/android.json` | `titles/mm3d/android.json` |
| launcher icon | `tools/triaevum_release/branding/masters` | `titles/mm3d/branding/masters` |

The facts are in `titles/<title>/android.json`. Gradle and the APK audit read the same file; a missing or invalid fact
fails the build. versionCode = `M*10^7 + m*10^5 + p*10^3 + stage*100 + n` (alpha 1, beta 2, rc 3, final 9).
Keep the published application ID and signing identity. Verify that the new versionCode permits an update over the installed APK.

No game assets are included in either APK. Each APK's Forge prepares the game on the device from the player's own
decrypted cartridge image, chosen through the system document picker. Check [MM3D revision support](../ports/android/MM3D.md#match-the-cartridge-to-the-build) before listing EUR or USA v1.1 in release notes.

## Publisher flow (per title, one at a time)

`tools/android/android_release.py --title <oot3d|mm3d> --ndk <ndk> --work <build dir> --translated-sources <dir>
--reference-package <desktop release> --source-commit <commit> --gradle <gradle>` prints every command below for
the title, with the title's facts applied. Moonfall Curse also requires `--a32-registry <a32_generated_overlay_r18 dir>`.
See the [MM3D Android build guide](../ports/android/MM3D.md) for the full command. `--run` executes them in order and stops at the first failure. Staging
refuses libraries that fail `tools/android/android_elf_checks.py`.

1. **Translated sources.** Use the translated title sources of the title's desktop release (the same sources, never
   regenerated: Moonfall Curse builds use the registry `a32_generated_overlay_r18`).
2. **Title module.** Configure `ports/android/native` with the NDK toolchain and build the title target:
   `-DTRIAEVUM_ANDROID_TITLE=<oot3d|mm3d> -DTRIAEVUM_TRANSLATED_TITLE_DIR=<sources> -DTRIAEVUM_ANDROID_TITLE_OPTIMIZATION=1`
   (strict floating point, `-g0`, 16 KiB pages). An unknown title, or sources whose manifest names another title,
   fail at configure time.
3. **Forge library.** Build `crates/forge-android` for `aarch64-linux-android` (release) with the title's
   `forge_features` from `titles/<title>/android.json`: none for Echoes of Time, `--features title-mm3d` for
   Moonfall Curse. Without that feature the library refuses to prepare Moonfall Curse (dekui and Project
   Restoration produce-at-install are compiled in only with it, as in the desktop MC Forge).
   Then **stage** the runtime, renderer, title module, Forge library and `libc++_shared.so` with
   `tools/android/stage_native_app.py` (stripped).
4. **Forge package.** `tools/triaevum_release/android_forge_package.py --title <title> --reference-package <desktop
   release> --native-stage <stage> --source-commit <commit> --output <dir>`. The reference must be that title's
   desktop release. Its licences and notices are copied to `notices/`. Game content (`.gar`, `.mfpj`, ROM containers)
   is refused. Add `--sign` with `TRIAEVUM_RELEASE_SIGNING_KEY` naming the release key (outside the repository and
   the package): it writes `release-signature.json` over the exact bytes of `forge-package.json` (the desktop
   signature scheme and domain). On the device `ForgeNative.verifyPackage` checks that signature under the
   publisher keys built into Forge (no developer override on Android) and then the size and SHA-256 of every
   package file; the APK audit refuses an APK without the signature.
5. **APK.** `gradle -p ports/android :app:assemble<Eot|Mc>Release -PtriaevumSdlSource=… -PtriaevumNativeStage=<stage>
   -PtriaevumForgePackage=<dir>`.
6. **Audit.** Run `aapt2 dump badging` and `apksigner verify --print-certs`, then
   `android_release_policy.py audit <apk> --title <title> --badging <file> --signer-sha256 <sha>
   --expected-signer <release cert sha>`.

## Signing

The release signing config uses `TRIAEVUM_ANDROID_KEYSTORE`, `TRIAEVUM_ANDROID_KEYSTORE_PASS`,
`TRIAEVUM_ANDROID_KEY_ALIAS` and `TRIAEVUM_ANDROID_KEY_PASS` from the environment. Without them every release task
fails before building; there is no fallback to the debug key. The keystore and passwords never enter the repository
or any work folder. `-PtriaevumUnsignedReleaseCandidate=true` builds an unsigned candidate
(`*-release-unsigned.apk`). The audit refuses that candidate unless it is told it is auditing one
(`--allow-unsigned`). The release notes publish the signing certificate's SHA-256.

For Moonfall Curse, verify the existing APK certificate against `TRIAEVUM_ANDROID_SIGNER_SHA256` and the installed distribution. Where present, the additional pin in `ports/android/signing/mm3d-apk-cert.sha256` must also agree. Use the original private key. Do not generate a replacement to resolve a mismatch. The Ed25519 Forge signature is independent. Keep the keystore, encrypted backup and credentials outside the checkout.

## APK audit (`tools/triaevum_release/android_release_policy.py`)

The audit refuses an APK that:
- lacks any of the six `lib/arm64-v8a` libraries, or carries another ABI
- has a library that is not AArch64, has a LOAD segment below 16 KiB alignment, or is unstripped
- carries game data (`.gar`, `.mfpj`, `.3ds`, `.cci`, `.cia`, `romfs/`, `exefs/`, …), debug or map files, keystores,
  or `local.properties`/`gradle.properties`
- contains a build-machine path (the release policy's markers)
- is debuggable, or whose application id, version or label differ from the title facts
- is unsigned, or signed by another certificate
- holds a Forge catalog whose runtime is not `lib/arm64-v8a/libTriAevum.so`, or that names the other title

The desktop policy (`platform_policy.py`) still rejects the Android target, so the Windows/Linux/macOS audits are
unchanged.

## Qualification checklist for each new candidate

Record the exact SHA, package, revision, device, driver and evidence for each result. Pending cells below are a blank template for a new build.

| gate | Echoes of Time | Moonfall Curse |
|---|---|---|
| install, first launch, Forge import of the owner's ROM | pending | pending |
| produce-at-install of the dekui and Project Restoration recipes | n/a | pending (host proof first) |
| boot and deterministic scene (`--max-seconds`), SHADERC 0 / misses 0 | pending | pending |
| touch overlay, gestures, controller | pending | pending |
| lifecycle: background/resume, rotation, screen off | pending | pending |
| performance at the selected defaults (record preset), thermal gate | pending | pending |
| update over the previous version with data kept | pending | pending |

## Release-note sections (drafts)

These sections go into each title's release notes at the cut. They are kept here, not in `docs/releases/`, because
the desktop packages ship their notes and the desktop line is frozen. Replace `<state>` with the qualified state.

### Echoes of Time 0.8.0-beta.2

**Android: <state>.** Echoes of Time for Android (`org.triaevum.echoesoftime`, arm64, Android 10 or later) is built
from the same translated title sources as the desktop release. It includes no game assets: its installer prepares
the game from your own decrypted cartridge image, which you choose with the system file picker. Qualified on:
<device evidence>. Signing certificate SHA-256: <release certificate>.

### Moonfall Curse `<version>`

**Android: <state>.** Moonfall Curse for Android (`org.triaevum.moonfallcurse`, arm64, Android 10 or later) is built
from the same translated title sources as the desktop release (`a32_generated_overlay_r18`). It includes no game
assets: its installer prepares the game, including the dekui layouts and the Project Restoration layout, from your
own decrypted cartridge image (list verified revisions here). Qualified on: <device evidence>. Signing certificate SHA-256: <release
certificate>.
