#include "fast/backends/startup_checkpoints.h"
#include "oot3d_native_preparation_screen.h"
#include "oot3d_native_window_responsiveness.h"
#include <string_view>

#include <cstdlib>
#include <iostream>

namespace {

void Require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "oot3d_native_preparation_screen_tests: " << message << '\n';
        std::exit(1);
    }
}

} // namespace

int main() {
    using Oot3dNativeGame::NativePreparationScreen;
    using Clock = NativePreparationScreen::Clock;
    using std::chrono::milliseconds;
    const auto start = Clock::time_point{} + std::chrono::hours(1);

    Fast::Renderer3ds::PicaPreparationStatus status;
    status.Parts = 39U;
    status.PreparedParts = 12U;
    status.ProgramsReady = false;
    NativePreparationScreen screen(start);
    Require(screen.HoldsGuest(status, start + milliseconds(500)), "guest ran before its programs");
    Require(screen.CoversFrame() && !screen.Done(), "screen not shown while programs prepare");
    status.PreparedParts = 39U;
    status.ProgramsReady = true;
    status.UpscalerReady = false;
    Require(screen.HoldsGuest(status, start + milliseconds(900)), "guest ran before its upscaler");
    status.UpscalerReady = true;
    Require(!screen.HoldsGuest(status, start + milliseconds(1500)), "guest held after preparation");
    Require(screen.CurrentPhase() == NativePreparationScreen::Phase::FirstFrames &&
                screen.StartupSeconds() == 1.5 && screen.WaitSeconds() == 1.0 &&
                screen.Parts() == 39U,
            "programs phase not recorded");
    Require(!screen.HoldsGuest(status, start + milliseconds(1600)), "guest held twice");

    // A slow frame (first-use work) restarts the count of steady frames.
    auto now = start + milliseconds(1500);
    for (uint32_t frame = 0; frame < NativePreparationScreen::kSteadyFrames - 1U; ++frame)
        screen.ObserveFrame(16.0, now += milliseconds(16));
    Require(screen.CoversFrame(), "first frames ended early");
    screen.ObserveFrame(1200.0, now += milliseconds(1200));
    Require(screen.SteadyFrames() == 0U && screen.CoversFrame(), "slow frame did not restart the count");
    for (uint32_t frame = 0; frame < NativePreparationScreen::kSteadyFrames; ++frame)
        screen.ObserveFrame(16.0, now += milliseconds(16));
    Require(screen.Done() && !screen.CoversFrame(), "steady frames did not end the screen");
    Require(screen.FirstFrames() == 2U * NativePreparationScreen::kSteadyFrames, "first frames miscounted");

    // The first frames never hold the screen past their limit.
    NativePreparationScreen slow(start);
    Require(!slow.HoldsGuest(status, start), "ready preparation held the guest");
    now = start;
    for (uint32_t frame = 0; frame < 25U && !slow.Done(); ++frame)
        slow.ObserveFrame(2000.0, now += milliseconds(2000));
    Require(slow.Done() && slow.FirstFramesSeconds() >= NativePreparationScreen::kFirstFramesLimitSeconds,
            "slow first frames held the screen past the limit");

    // A queued preparation overlay, even one covering a PICA image, cannot
    // validate a driver. Delayed presents keep their original classification.
    Fast::StartupPresentation panvk;
    constexpr auto faux =
        "panvk_faux123 v2.0.0 (Mesa 26.3.0-devel (git-30dedff8e1))";
    panvk.Configure(false, faux);
    Require(!panvk.GuardStartup(), "incorrect driver ID accepted");
    panvk.Configure(true, "panvk_faux123 v2.0.01");
    Require(!panvk.GuardStartup(), "other driver version affected");
    panvk.Configure(true, faux);
    NativePreparationScreen mobile(start);
    Require(!mobile.HoldsGuest(status, start), "ready programs held the guest");
    panvk.Presented(panvk.Classify(false));
    mobile.ObserveFrame(350, start + milliseconds(350), panvk.ReadyToReveal());
    Require(!mobile.Done() && panvk.GuardStartup(),
            "overlay accepted as a game frame");
    const auto covered = panvk.Classify(true);
    panvk.Presented(covered);
    mobile.ObserveFrame(350, start + milliseconds(700), panvk.ReadyToReveal());
    Require(mobile.Done() && panvk.GuardStartup(),
            "first PICA scanout should only reveal the game");
    panvk.FinishPreparation();
    panvk.Presented(covered);
    panvk.Presented(panvk.Classify(false));
    Require(panvk.GuardStartup(),
            "late overlay or non-PICA frame cleared the trial");
    static int reports = 0;
    Fast::SetStartupCheckpointSink([](const char *event) noexcept {
      if (std::string_view(event) == "first_game_frame_presented")
        ++reports;
    });
    panvk.Presented(panvk.Classify(true));
    panvk.Presented(panvk.Classify(true));
    Fast::SetStartupCheckpointSink(nullptr);
    Require(!panvk.GuardStartup() && reports == 1,
            "first visible game frame should complete startup once");

    // The window's responsiveness: the longest gap between two pumps.
    Oot3dNativeGame::NativeWindowResponsiveness responsiveness(start);
    responsiveness.Pumped(start + milliseconds(40));
    responsiveness.Pumped(start + milliseconds(2040));
    responsiveness.Pumped(start + milliseconds(2090));
    Require(responsiveness.Pumps() == 3U && responsiveness.LongestGapSeconds() == 2.0,
            "longest unpumped gap miscounted");

    // The preparation screen's wait between frames pumps every slice.
    int pumps = 0;
    const auto sleepStart = std::chrono::steady_clock::now();
    Oot3dNativeGame::PumpedSleepUntil(sleepStart + milliseconds(60), milliseconds(10), [&] { ++pumps; });
    Require(std::chrono::steady_clock::now() - sleepStart >= milliseconds(60) && pumps >= 3 && pumps <= 7,
            "pumped sleep did not pump every slice");
    pumps = 0;
    Oot3dNativeGame::PumpedSleepUntil(sleepStart, milliseconds(10), [&] { ++pumps; });
    Require(pumps == 0, "a past deadline slept");

    // The heartbeat line every five seconds of waiting.
    Oot3dNativeGame::NativePreparationHeartbeat heartbeat(start);
    Require(!heartbeat.Due(start + milliseconds(4999)), "heartbeat early");
    Require(heartbeat.Due(start + milliseconds(5000)), "heartbeat missing");
    Require(!heartbeat.Due(start + milliseconds(6000)) && heartbeat.Due(start + milliseconds(10000)),
            "heartbeat not rate limited");

    std::cout << "oot3d_native_preparation_screen_tests: ok\n";
    return 0;
}
