# Moonfall Curse Android test status

Historical record. See [current release and device test results](../../docs/DEVELOPMENT_STATUS.md) for 0.5.2.

Updated November 21, 2026. This record covers the installer, Android renderer,
touch controls, and experimental Adreno compatibility path.

## Forge installation and Xclipse 540

The Samsung SM-A566E report ended in `SIGABRT` on `forge-install` while the
Samsung Vulkan driver was allocating memory. It also recorded exits under
memory pressure. The Forge can create Vulkan pipelines in the installer process
before the game starts, making optional prewarming a plausible contributor.
The report alone does not establish the cause of the mapping failure.

Prewarming now defaults to off and preserves saved choices. Diagnostics record
whether it was requested, the last observed Forge stage, and a native heap
sample. The public alpha was built and audited, including verification of both
the Android signature and the Forge package signature. A clean install and
first frame on Xclipse 540 still need device validation. The mitigation applies
to every GPU.

## Menus, presentation and touch

- Android uses the graphics presentation queue by default, recognizes SDL2
  when selecting it, avoids redundant swapchain rebuilds, and preserves copy
  surfaces and the original renderer error during cleanup. Optional VRS
  defaults to off. Frame pacing at 30 Hz recovers after a missed deadline.
- The native pause pages and host in-game menu fill spare borders with a
  lightly blurred, dimmed, olive-gold copy of the game image. The center keeps
  its presentation bounds. The shader was validated for both Vulkan scanout
  paths. The test APK was installed on the Edge 60 and the installer opened.
  Menu appearance and gameplay still need a device check.
- The Edge 60 log recorded 14 writes of a roughly 190–205 MB Vulkan pipeline
  cache while pipelines were being created in gameplay. Android now waits at
  least 60 seconds between snapshots instead of 20, and logs snapshot and
  write times. This reduces cache activity. The cause of individual first-use
  stalls remains open.
- Touch changes include the revised default layout, automatic Zora art,
  customizable shortcuts, inactivity and controller hiding, and menu-only
  controls while the host menu is open. The viewport-relative layout uses the
  short edge for sizes and remaps saved positions when the view resizes. The
  Android and controls unit suites passed, including a resize regression test.
  That last layout change has yet to be installed on the Edge 60.

## Next priority: first-use stutter and short freezes

Resume this work in a later session. Compare the first encounter with a scene,
effect, or inventory action against repeated attempts in the same session and
after restarting. Use the timings to distinguish shader compilation, Vulkan
pipeline creation, cache persistence, and other frame work before changing
the preparation policy. The goal is to reduce stalls during play without
bringing back the installer's high-memory prewarming by default.

The SPIR-V cache now serializes concurrent cold requests for the same shader
within a cache instance. Once the first request publishes the entry, the next
request can reuse it. Different shaders resolve independently, even when their
paths would have shared the old striped lock. Android also lowers the
priority of the background pipeline-cache writer. These changes avoid duplicate
work and reduce contention, and their effect on gameplay still needs a device
measurement.

A saved Mali-G615 capture shows hitches of 938.3 ms and 1047.4 ms at
presentations 8732 and 8751. Each follows four slow fragment compilations and
four Vulkan pipeline creations. The logged intervals for that work sum to
914.8 ms and 1024.7 ms respectively. Compare an immediate repeat and a restart
with the same shader pack and cache to test how much of each hitch belongs to
first-use work.

For a focused comparison on a developer build, use the existing
`TriAevum.android.host.json` developer environment to set
`TRIAEVUM_SLOW_STEP_MS=12` and `TRIAEVUM_NRI_PIPELINE_TRACE=1`. Repeat the same
menu action or route on first use, immediately afterward, and after a normal
restart with the cache intact. Compare `TRIAEVUM_SLOW_STEP scope=pica_preparation`
(`inline_shader_program`, `shader_program`, and `device_pipeline`), NRI pipeline creation times, and
the cache snapshot and write timings in `native-stderr.log`. The Edge 60 had
no Moonfall Curse installation when this pass began, so there is no fresh
on-device comparison yet.

## Edge 60 gameplay cache follow-up

A gameplay capture recorded periodic NRI pipeline cache snapshots of roughly
177 MB. Snapshot calls took 123–150 ms, followed by 433–502 ms of background
storage work. Android now skips the periodic copy when the driver reports more
than 128 MiB and logs `result=deferred`. It still loads the existing cache and
stores large caches at clean shutdown. Pipelines created after the last
periodic save can be lost if Android kills the process before shutdown.

The render stream also updates the menu backdrop only when its visibility
changes. Compare the same warmed scene in Authentic to measure frame pacing.
The cache change reduces periodic work; sustained FPS and first-use shader
stalls still need separate measurements.

## SPIR-V reuse across APK updates

The Android runtime links shaderc statically. Its persistent SPIR-V cache now
uses a fingerprint of the compiler archive and its dependencies, along with
the existing source, stage and compiler options. Previously the fingerprint
included the game library itself, so unrelated changes could make the next
run recompile shaders it had already encountered. The first upgrade to the
new key fills the cache once. The Vulkan pipeline cache retains its separate
driver identity checks. Cold misses can still stall the first encounter with
an item or area.

## Installation and loading follow-up

Forge uses the portable shader pack digest it already verified instead of
reading the entire pack again. On signed APK updates it can reuse the previous
private copy of an unchanged portable corpus. The new signed inventory still
verifies the staged files. An unsupported link operation or a failed integrity
check falls back to copying the corpus from the APK.

Android startup logs now time pipeline-cache reads and identify individual
startup pipeline parts that fail or take a second or more. Use these with
`first_frame_presented` to compare cold and warm starts. Measure whether
reading the driver cache or compiling startup parts accounts for the delay
before changing the number of workers or the startup shader inventory.

The GPU-specific loader and cache namespace experiments remain in their
original branch. This branch uses the system Vulkan path and the existing
driver-identity checks for saved pipelines.

## Frame pacing, input, CPU scheduling, and resume

Android 11 and later receive the port's configured presentation rate as a
surface hint. The hint is cleared while paused and reapplied to the active
surface after resume or recreation. It does not replace the native pacer.
Android 12 and later request seamless mode switches.

ADPF reports exclude the port's deliberate input and inline pacing sleeps,
render-stream drain and submission backpressure. A render-worker hint is
reported only for a frame acquired on that worker. Android startup pipeline
preparation uses at most two workers, leaving core placement to the OS.

Vulkan logs time cache reads and driver imports separately. The Android report
records surface loss and rebuild and the first device-lost operation. Surface
recovery keeps the existing swapchain lifecycle.

Device checks to run with a prepared game and matching graphics settings:

- Compare the same 30 or 60 fps target with the default surface hint and with
  `TRIAEVUM_ANDROID_FRAME_RATE_HINT=0`. Repeat after Home and a screen lock.
- For input, use `TRIAEVUM_PARALLEL_PRESENTATION=1`,
  `TRIAEVUM_INPUT_ADMISSION=auto`, and `TRIAEVUM_INPUT_LATENCY=1`.
  Compare `TRIAEVUM_RENDER_FRAMES_IN_FLIGHT=1` and `=2`, keeping the other
  settings fixed. A clean quit prints the input-to-frame-end timing summary.
  This is a software timing and does not include the panel's response.
- Compare normal ADPF with `TRIAEVUM_PERFORMANCE_HINT=0`, then separately
  compare `TRIAEVUM_STARTUP_PART_THREADS=1` and `=2` where supported.
  Keep the driver cache state equivalent. Review cache load/import, startup
  part preparation, and time to `first_frame_presented`.
- Check Home, screen lock, and return during startup preparation and gameplay.
  Verify that input is released, the menu pauses gameplay, and rendering
  resumes after the surface is ready. Collect diagnostics on any failure.

The device available for this pass had no Moonfall Curse installation, so these
gameplay and lifecycle comparisons remain pending. The first-use Perfetto
study and thermal adaptation are deferred.

## Cache, memory and Vulkan follow-up

Based on the source of v0.5.0-alpha.2 (`9e7e6e81`).

- The periodic NRI cache writer waits for new pipelines and its next write
  deadline. The scheduler is adapted from [contatg's Turnip PR][turnip].
  Android's existing 128 MiB periodic copy limit also applies to the optional
  Forge GPU prewarm. Shutdown checks the driver-reported size before allocating
  a snapshot, preserves the last compatible file if the new snapshot is too
  large, and skips snapshots after a reported Vulkan device loss.
- Forge releases its cache import buffer before starting pipeline creation.
  On Android, optional prewarm uses at most two workers by default and checks
  for low available host memory before creating the Vulkan device. A skipped
  optional preparation leaves the activated installation playable. The reported
  Xclipse 540 installation crash still needs device validation.
- A built-in fragment artifact miss is counted separately from a title AOT
  pack miss. One source identity feeds both lookups. Use the shader cache
  summary and the existing slow-step diagnostics to identify actual runtime
  compilation and its cost.
- Android rate-limits repeated `VK_SUBOPTIMAL_KHR` capability queries to four per
  second. A resize event or `VK_ERROR_OUT_OF_DATE_KHR` can still be handled on
  the next frame. Surface loss during query or recreation uses the
  existing surface recovery path. Swapchain transfer usage follows the surface
  flags, and swapchain depth uses lazy allocation where supported.
- Explicit VRS opt-in checks the enumerated fragment sizes and MSAA sample
  counts. The device path log distinguishes ARM, Qualcomm, Samsung, PanVK and
  Turnip by Vulkan driver ID.

The main branch of Ys-Andro's fork enforces 18:9 and was reviewed as a
viewport change. The contatg fork's Adreno 610 profile and custom loader
remain isolated for real-device qualification. The Legacy Vulkan 1.1 path,
SGSR v1 EdgeDir and the proposed mobile preset changes need their own
integration and hardware checks. This pass does not establish FPS, P95/P99
or power gains on Adreno, Mali or Xclipse.

[turnip]: https://github.com/contatg/MoonfallCurse-Android/commit/853155d272f8d685bf130c0a8ba934e2bc7bbbb9
