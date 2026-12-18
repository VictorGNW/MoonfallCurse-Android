#include "fast/renderer/spirv_cache.h"
#include "fast/renderer/cache_file.h"
#include <array>
#include <atomic>
#include <barrier>
#include <chrono>
#include <fstream>
#include <future>
#include <iostream>
#include <source_location>
#include <stdexcept>
#include <thread>

using namespace Fast::Renderer;
namespace {
void Check(bool value, std::source_location at = std::source_location::current()) {
    if (!value) throw std::runtime_error("SPIR-V cache assertion failed at line " + std::to_string(at.line()));
}
const std::vector<uint32_t> module{0x07230203, 0x00010300, 0, 1, 0};
auto Compile() { return module; }
auto MustNotCompile() -> std::vector<uint32_t> { throw std::runtime_error("unexpected compilation"); }
struct Directory {
    std::filesystem::path Path = std::filesystem::temp_directory_path() /
        ("triaevum-spirv-tests-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Directory() { Check(std::filesystem::create_directory(Path)); }
    ~Directory() { std::error_code ignored; std::filesystem::remove_all(Path, ignored); }
};
std::vector<uint8_t> ReadFile(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}
void Put(const std::filesystem::path& path, std::span<const uint8_t> bytes) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    Check(bool(output));
}
void CheckConcurrentResolve(const std::filesystem::path& directory, bool fail) {
    SpirvCache cache;
    cache.Configure(directory, "compiler/parallel");
    std::atomic<int> calls = 0, accepted = 0;
    std::promise<void> entered, release;
    auto ready = release.get_future().share();
    auto resolve = [&] {
        try {
            auto words = cache.Resolve("same", SpirvStage::Fragment, [&] {
                if (++calls == 1) entered.set_value();
                ready.wait();
                if (fail) throw std::runtime_error("synthetic failure");
                return module;
            });
            if (!fail && words == module) ++accepted;
        } catch (const std::runtime_error& error) {
            if (fail && std::string_view(error.what()) == "synthetic failure") ++accepted;
        }
    };
    std::thread producer(resolve);
    entered.get_future().wait();
    std::thread follower(resolve);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!cache.Stats().Coalesced && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    // The same text in a different stage must progress independently.
    auto other = cache.Resolve("same", SpirvStage::Vertex, Compile);
    release.set_value();
    producer.join();
    follower.join();
    const auto stats = cache.Stats();
    Check(other == module && calls == 1 && accepted == 2 && stats.Coalesced == 1);
    Check(stats.Requests == 3 && stats.Compilations == 2 && stats.CompilationFailures == unsigned(fail));
    Check(cache.Resolve("same", SpirvStage::Fragment, fail ? Compile : MustNotCompile) == module);
    SpirvCache restart;
    restart.Configure(directory, "compiler/parallel");
    Check(restart.Resolve("same", SpirvStage::Fragment, MustNotCompile) == module);
    Check(restart.Stats().Hits == 1 && !restart.Stats().Compilations);
}

void CheckResident(const std::filesystem::path& directory) {
    SpirvCache cache;
    // Two one-byte sources plus two synthetic SPIR-V modules.
    const size_t budget = 2 * (1 + module.size() * sizeof(uint32_t));
    cache.Configure({}, "", budget);
    cache.Resolve("a", SpirvStage::Fragment, Compile);
    cache.Resolve("a", SpirvStage::Vertex, Compile);
    Check(cache.Resolve("a", SpirvStage::Fragment, MustNotCompile) == module);
    cache.Resolve("b", SpirvStage::Vertex, Compile);
    Check(cache.Resolve("a", SpirvStage::Fragment, MustNotCompile) == module);
    cache.Resolve("a", SpirvStage::Vertex, Compile);
    Check(cache.Stats().Compilations == 4 && cache.Stats().MemoryHits == 2);
    cache.Configure(directory, "first", budget);
    cache.Resolve("a", SpirvStage::Fragment, Compile);
    Check(cache.Stats().Writes == 1 && cache.Stats().MemoryHits == 0);
    cache.Configure(directory, "first", budget);
    cache.Resolve("a", SpirvStage::Fragment, MustNotCompile);
    cache.Resolve("a", SpirvStage::Fragment, MustNotCompile);
    Check(cache.Stats().Hits == 1 && cache.Stats().MemoryHits == 1);
    cache.Configure(directory, "second", 1);
    cache.Resolve("a", SpirvStage::Fragment, Compile);
    cache.Resolve("a", SpirvStage::Fragment, MustNotCompile);
    Check(cache.Stats().Compilations == 1 && cache.Stats().Hits == 1 && cache.Stats().MemoryHits == 0);
}

void CheckInvalidated(SpirvCache& cache) {
    auto before = cache.Stats();
    Check(cache.Resolve("source", SpirvStage::Vertex, Compile) == module);
    Check(cache.Stats().Rejected == before.Rejected + 1 &&
          cache.Stats().Compilations == before.Compilations + 1);
    Check(cache.Resolve("source", SpirvStage::Vertex, MustNotCompile) == module);
}

void CheckIndependentCompilations(const std::filesystem::path& directory) {
    SpirvCache cache;
    cache.Configure(directory, "compiler");
    // Find two distinct cache files that would share the old striped lock.
    std::array<std::string, 64> buckets;
    std::string first, second;
    for (size_t i = 0; i <= buckets.size(); ++i) {
        const auto source = "fragment " + std::to_string(i);
        Check(cache.Resolve(source, SpirvStage::Fragment, Compile) == module);
        const auto path = std::filesystem::directory_iterator(directory / "spirv-v2")->path();
        Check(std::filesystem::remove(path));
        auto& previous = buckets[std::filesystem::hash_value(path) % buckets.size()];
        if (!previous.empty()) {
            first = previous;
            second = source;
            break;
        }
        previous = source;
    }
    Check(!first.empty());
    std::promise<void> started, release;
    auto releaseSignal = release.get_future();
    auto slow = std::async(std::launch::async, [&] {
        return cache.Resolve(first, SpirvStage::Fragment, [&] {
            started.set_value();
            releaseSignal.wait();
            return module;
        });
    });
    started.get_future().wait();
    auto independent = std::async(std::launch::async, [&] {
        return cache.Resolve(second, SpirvStage::Fragment, Compile);
    });
    const bool ready = independent.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
    release.set_value();
    Check(slow.get() == module && independent.get() == module && ready);
}
}
int main() {
    const auto started = std::chrono::steady_clock::now();
    try {
        Directory root;
        CheckResident(root.Path / "resident");
        CheckConcurrentResolve(root.Path / "parallel", false);
        CheckConcurrentResolve(root.Path / "retry", true);
        SpirvCache cache;
        const auto directory = root.Path / "cache";
        cache.Configure(directory, "compiler/flags-v1");
        Check(cache.Resolve("source", SpirvStage::Vertex, Compile) == module);
        Check(cache.Stats().Compilations == 1 && cache.Stats().Writes == 1);
        // Immediate publication: a second reader does not need the first's shutdown.
        SpirvCache reader;
        reader.Configure(directory, "compiler/flags-v1");
        Check(reader.Resolve("source", SpirvStage::Vertex, MustNotCompile) == module);
        Check(reader.Stats().Hits == 1 && reader.Stats().Compilations == 0);
        auto path = std::filesystem::directory_iterator(directory / "spirv-v2")->path();
        const auto original = ReadFile(path);
        for (size_t length = 0; length < original.size(); ++length) {
            Put(path, std::span(original).first(length));
            CheckInvalidated(reader);
        }
        auto corrupt = original;
        corrupt.back() ^= 1;
        Put(path, corrupt);
        CheckInvalidated(reader);
        corrupt = original;
        for (size_t i = 20; i < 24; ++i) corrupt[i] = 255; // untrusted word count
        Put(path, corrupt);
        CheckInvalidated(reader);
        std::filesystem::resize_file(path, SpirvCache::MaximumEntryBytes + 1);
        CheckInvalidated(reader);
        corrupt = original;
        corrupt.push_back(0); // trailing bytes are not accepted
        Put(path, corrupt);
        CheckInvalidated(reader);
        // Even an internally consistent payload must match the exact source.
        corrupt = original;
        corrupt[40 + std::string("compiler/flags-v1").size()] ^= 1;
        uint64_t checksum = 14695981039346656037ULL;
        for (size_t i = 40; i < corrupt.size(); ++i) checksum = (checksum ^ corrupt[i]) * 1099511628211ULL;
        for (size_t i = 0; i < 8; ++i) corrupt[32 + i] = static_cast<uint8_t>(checksum >> (8 * i));
        Put(path, corrupt);
        CheckInvalidated(reader);
        Put(path.string() + ".interrupted.tmp", std::span(original).first(10));
        Check(reader.Resolve("source", SpirvStage::Vertex, MustNotCompile) == module);
        Check(reader.Resolve("changed source", SpirvStage::Vertex, Compile) == module);
        Check(reader.Resolve("source", SpirvStage::Fragment, Compile) == module);
        reader.Configure(directory, "compiler/flags-v2");
        Check(reader.Resolve("source", SpirvStage::Vertex, Compile) == module);
        Check(reader.Stats().Hits == 0 && reader.Stats().Compilations == 1);
        reader.Configure({}, "compiler/flags-v2");
        Check(!reader.Enabled());
        reader.Resolve("source", SpirvStage::Vertex, Compile);
        reader.Resolve("source", SpirvStage::Vertex, Compile);
        Check(reader.Stats().Compilations == 2 && reader.Stats().Writes == 0);
        reader.Configure(directory, "");
        Check(!reader.Enabled());
        const auto blocked = root.Path / "not-a-directory";
        Put(blocked, std::array<uint8_t, 1>{1});
        reader.Configure(blocked, "compiler");
        Check(reader.Resolve("source", SpirvStage::Vertex, Compile) == module);
        Check(reader.Stats().WriteFailures == 1 && !reader.LastWriteError().empty());
        reader.Configure(root.Path / "failed-compilation", "compiler");
        bool failed = false;
        try { reader.Resolve("source", SpirvStage::Vertex, MustNotCompile); }
        catch (const std::runtime_error&) { failed = true; }
        Check(failed && reader.Stats().CompilationFailures == 1 && reader.Stats().Writes == 0);
        failed = false;
        try { reader.Resolve("source", SpirvStage::Vertex, [] { return std::vector<uint32_t>{0x07230203}; }); }
        catch (const std::runtime_error&) { failed = true; }
        Check(failed && reader.Stats().CompilationFailures == 2);
        // Paired PICA programs can request the same stage while it is cold.
        SpirvCache shared;
        shared.Configure(root.Path / "shared", "compiler");
        std::barrier startTogether(2);
        auto resolve = [&] {
            startTogether.arrive_and_wait();
            return shared.Resolve("shared vertex", SpirvStage::Vertex, [] {
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
                return module;
            });
        };
        std::vector<uint32_t> otherModule;
        std::jthread peer([&] { otherModule = resolve(); });
        const auto mainModule = resolve();
        peer.join();
        Check(mainModule == module && otherModule == module);
        const auto sharedStats = shared.Stats();
        Check(sharedStats.Requests == 2 && sharedStats.Compilations == 1 &&
              sharedStats.Writes == 1 && sharedStats.Hits + sharedStats.Coalesced == 1);
        CheckIndependentCompilations(root.Path / "independent");
        SpirvCache warm;
        const auto probe = root.Path / "warm";
        warm.Configure(probe, "driver");
        warm.Resolve("frag", SpirvStage::Fragment, Compile);
        warm.Resolve("vert", SpirvStage::Vertex, Compile);
        unsigned visits = 0;
        auto scan = [&] {
            warm.VisitForPrewarm([](SpirvStage stage, size_t n) { return stage == SpirvStage::Fragment && n == 4; },
                                 [&](auto, auto src, auto code) {
                                     Check(src == "frag" && code == module);
                                     ++visits;
                                     return false;
                                 });
        };
        scan();
        Check(visits == 1);
        unsigned stages = 0;
        warm.VisitForPrewarm([](auto, size_t n) { return n == 4; },
                             [&](auto stage, auto src, auto code) {
                                 Check(code == module && ((stage == SpirvStage::Vertex && src == "vert") ||
                                                          (stage == SpirvStage::Fragment && src == "frag")));
                                 stages |= static_cast<unsigned>(stage);
                                 return false;
                             });
        Check(stages == 3);
        unsigned stopped = 0;
        warm.VisitForPrewarm([](auto, auto) { return true; },
                             [&](auto, auto, auto) {
                                 ++stopped;
                                 return true;
                             });
        Check(stopped == 1);
        warm.Configure(probe, "other!");
        scan();
        warm.Configure(probe, "driver");
        for (const auto& e : std::filesystem::directory_iterator(probe / "spirv-v2")) {
            auto bytes = ReadFile(e.path());
            bytes.back() ^= 1;
            Put(e.path(), bytes);
        }
        scan();
        Check(visits == 1);

        // Shared publication with concurrent writers/readers: no partial final file.
        const auto concurrent = root.Path / "concurrent.bin";
        const std::vector<uint8_t> first(65536, 17), second(65536, 29);
        Check(WriteCacheFileAtomically(concurrent, {}, first));
        std::atomic<bool> good = true;
        std::atomic<unsigned> writes = 0, busyWrites = 0;
        auto writer = [&](const auto& bytes) {
            for (int i = 0; i < 50; ++i) {
                if (WriteCacheFileAtomically(concurrent, {}, bytes)) ++writes;
                else ++busyWrites;
            }
        };
        std::thread a([&] { writer(first); }), b([&] { writer(second); });
        unsigned busyReads = 0;
        for (int i = 0; i < 100; ++i) {
            std::ifstream input(concurrent, std::ios::binary);
            if (!input) { ++busyReads; continue; }
            const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(input), {}};
            if (bytes != first && bytes != second) good = false;
        }
        a.join(); b.join();
        // Windows readers may deny replacement. Publication must not wait or
        // remove the previous entry; a busy writer is allowed to skip its cache.
        Check(good && writes + busyWrites == 100);
        Check(WriteCacheFileAtomically(concurrent, {}, second));
        Check(ReadFile(concurrent) == second);
        std::cout << "Concurrent publication: " << writes << " writes, " << busyWrites
                  << " busy/skipped writes, " << busyReads << " busy reads\n";
        std::cout << "SPIR-V cache: reuse, invalidation, bounds, interrupted writes and concurrent publication pass\n";
        std::cout << "Test body ms: " << std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - started).count() << '\n';
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
