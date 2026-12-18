#include "oot3d_native_presentation_pacer.h"
#include "android_wake_margin.h"
#include <chrono>
#include <thread>

int main() {
    using namespace Oot3dNativeGame;
    using namespace std::chrono_literals;
    AndroidWakeMargin margin;
    for (unsigned i = 0; i < 16; ++i) {
        if (margin.Budget(true) != 500us) return 12;
        margin.Record(40us);
    }
    if (margin.Budget(true) != 100us || margin.Budget(false) != 500us) return 13;
    margin.Record(220us);
    if (margin.Budget(true) != 270us) return 14;
    margin.Record(4ms);
    if (margin.Budget(true) != 500us) return 15;
    for (unsigned i = 0; i < 29; ++i) margin.Record(75us);
    if (margin.Budget(true) != 500us) return 16;
    margin.Record(75us);
    if (margin.Budget(true) != 125us) return 17;
    margin = {};
    if (margin.Budget(true) != 500us) return 18;
    for (unsigned rate : {30U, 60U, 90U}) {
        const auto period = std::chrono::nanoseconds(1'000'000'000 / rate);
        if (ResolveNativePacerDeadlineAction(-1ns, period) != NativePacerDeadlineAction::Wait) return 1;
        if (ResolveNativePacerDeadlineAction(period * 2, period) != NativePacerDeadlineAction::CarryDebt) return 2;
        if (ResolveNativePacerDeadlineAction(period * 2 + 1ns, period) != NativePacerDeadlineAction::Resync) return 3;
        if (ResolveNativePacerDeadlineAction(200ms, period) != NativePacerDeadlineAction::Resync) return 4;
    }
    // Exercise the real caller: the old 250 ms override passed the pure-policy
    // tests but retained this entire stall as presentation catch-up debt.
    NativeRealtimeRefreshPacer pacer(true, 90);
    const bool schedulingAvailable = pacer.MultimediaSchedulingActive();
    pacer.WaitForNextRefresh();
    std::this_thread::sleep_for(60ms);
    const double elapsedBefore = pacer.ElapsedSeconds();
    pacer.WaitForNextRefresh();
    if (pacer.Stats().DeadlineResyncs != 1 || pacer.Stats().CarriedDeadlineDebt != 0) return 5;
    if (pacer.ElapsedSeconds() < elapsedBefore) return 6;
    pacer.Configure(false, 90);
    pacer.WaitForNextRefresh();
    if (pacer.Stats().DeadlineResyncs != 1) return 7;
    if (pacer.MultimediaSchedulingActive()) return 8;
    pacer.Configure(true, 90);
    if (schedulingAvailable && !pacer.MultimediaSchedulingActive()) return 9;
    NativeRealtimeRefreshPacer unpaced(false, 90);
    if (unpaced.MultimediaSchedulingActive()) return 10;
#if defined(__ANDROID__)
    // A late presentation at 30 Hz must not pull the next one closer just
    // to catch up with the old deadline.
    NativeRealtimeRefreshPacer androidPacer(true, 30);
    androidPacer.WaitForNextRefresh();
    std::this_thread::sleep_for(45ms);
    androidPacer.WaitForNextRefresh();
    const auto afterLateFrame = std::chrono::steady_clock::now();
    androidPacer.WaitForNextRefresh();
    if (std::chrono::steady_clock::now() - afterLateFrame < 31ms) return 11;
    // A partial window at the old rate must never appear in the next one.
    auto timestamp = std::chrono::steady_clock::now();
    for (int i = 0; i < 117; ++i) androidPacer.ObservePresentation(timestamp += 33ms);
    androidPacer.Configure(true, 60);
    for (int i = 0; i < 121; ++i) androidPacer.ObservePresentation(timestamp += 16667us);
#endif
    return 0;
}
