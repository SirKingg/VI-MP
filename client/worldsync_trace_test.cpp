#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <vector>

#define __try try
#define __except(x) catch (...)
#define EXCEPTION_EXECUTE_HANDLER 1
#define TRUE 1
#define FALSE 0

struct Config { bool worldSync = true; } g_cfg;
int g_myId = 1;
uint64_t fakeNow = 0;
int gameHour = 0, gameMinute = 0, gameSecond = 0, sets = 0;
bool clockPaused = false, scaleAvailable = true, clockAvailable = true;
bool failRelease = false;
int scaleCalls = 0, pauseCalls = 0, releaseCalls = 0, clockReads = 0;
uint64_t touchedAgo = 10000;
double engineSeconds = 0;
std::vector<std::string> lines;
uint64_t nowMs() { return fakeNow; }
void logf(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, args);
    va_end(args);
    lines.emplace_back(buf);
}
bool nativeExists(uint64_t id) {
    if (id == 0xB7253097FB1124C7ull) return scaleAvailable;
    if (id == 0x6D40C881B2E5A6F3ull || id == 0x04D21127C5AD3A60ull) return clockAvailable;
    return true;
}
void sendBlob(uint8_t, const std::vector<uint8_t>&) {}
namespace scripts { uint64_t worldTouchedAgoMs() { return touchedAgo; } }
namespace kit {
constexpr uint32_t kSun = 0;
void chatLine(const std::string&, const std::string&, uint32_t) {}
}
namespace vh {
template<typename R, typename... A> R invoke(uint64_t id, A... args) {
    if constexpr (std::is_same_v<R, int>) {
        if (id == 0x3D4E6E6637D30DF7ull) { ++clockReads; return gameHour; }
        if (id == 0x47DC2440B1E9DDCEull) { ++clockReads; return gameMinute; }
        return 0;
    } else {
        if constexpr (sizeof...(args) >= 1) {
            if (id == 0x6D40C881B2E5A6F3ull) {
                bool pause = static_cast<bool>(std::get<0>(std::make_tuple(args...)));
                if (!pause) ++releaseCalls;
                if (!pause && failRelease) throw std::runtime_error("simulated release failure");
                clockPaused = pause;
                ++pauseCalls;
            }
            if (id == 0xB7253097FB1124C7ull) ++scaleCalls;
        }
        if constexpr (sizeof...(args) >= 3) {
            if (id == 0x04D21127C5AD3A60ull) {
                auto values = std::make_tuple(args...);
                gameHour = static_cast<int>(std::get<0>(values));
                gameMinute = static_cast<int>(std::get<1>(values));
                gameSecond = static_cast<int>(std::get<2>(values));
                engineSeconds = gameHour * 3600 + gameMinute * 60 + gameSecond;
                ++sets;
            }
        }
    }
}
}
#include "worldsync.h"

static int failures = 0;
static void check(bool ok, const char* message) {
    std::printf("%s %s\n", ok ? "ok" : "FAIL", message);
    if (!ok) ++failures;
}
static bool contains(const char* text) {
    for (const auto& line : lines) if (line.find(text) != std::string::npos) return true;
    return false;
}
static void correction(uint64_t now, int from, int target) {
    fakeNow = now;
    gameHour = from / 60;
    gameMinute = from % 60;
    wsync::g_w.have = true;
    wsync::g_w.at = now;
    wsync::g_w.second = target * 60;
    wsync::g_w.msPerMinute = 2000;
    wsync::g_force = false;
    wsync::g_appliedAt = now - 1000;
    wsync::step(now);
}
static void world(uint64_t now, int second, uint16_t scale, uint8_t flags = 0, bool legacy = false) {
    std::vector<uint8_t> b{static_cast<uint8_t>(second / 3600), static_cast<uint8_t>(second / 60 % 60),
                           static_cast<uint8_t>(second % 60), flags, static_cast<uint8_t>(scale & 255),
                           static_cast<uint8_t>(scale >> 8), 0, 0, 0, 0};
    if (!legacy) { b.push_back(0); b.push_back(0); }
    fakeNow = now;
    wsync::onBlob(wsync::KIND_WORLD, b, now);
}
static void fresh() {
    wsync::reset();
    wsync::g_trace.stop();
    touchedAgo = 10000;
    clockAvailable = true;
    failRelease = false;
    gameHour = gameMinute = gameSecond = 0;
    engineSeconds = 0;
    sets = pauseCalls = scaleCalls = releaseCalls = clockReads = 0;
    lines.clear();
    g_myId = 1;
    g_cfg.worldSync = true;
}
static int secondNow() { return gameHour * 3600 + gameMinute * 60 + gameSecond; }
static void frame(uint64_t now, uint64_t elapsed, int nativeScale) {
    if (!clockPaused) {
        engineSeconds = std::fmod(engineSeconds + elapsed * 60.0 / nativeScale, 86400.0);
        int second = static_cast<int>(engineSeconds);
        gameHour = second / 3600;
        gameMinute = second / 60 % 60;
        gameSecond = second % 60;
    }
    fakeNow = now;
    wsync::step(now);
}
static void pacing(int nativeScale, bool available) {
    fresh();
    scaleAvailable = available;
    world(1000, 86390, 2000);
    frame(1000, 0, nativeScale);
    bool matches = true, forwards = true;
    int before = secondNow();
    for (uint64_t now = 1016; now <= 21000; now += 16) {
        frame(now, 16, nativeScale);
        int expected = (86390 + static_cast<int>((now - 1000) * 60 / 2000)) % 86400;
        matches = matches && std::abs(secondNow() - expected) <= 1 && clockPaused;
        int delta = (secondNow() - before + 86400) % 86400;
        forwards = forwards && delta <= 1;
        before = secondNow();
    }
    check(matches && forwards && scaleCalls == 0,
          available ? "server pace and midnight with faster native clock, scale setter not trusted"
                    : "server pace and midnight with unavailable scale setter");
}
int main() {
    correction(2000, 722, 720);
    check(sets == 1 && !contains("clock trace:"), "default off: two-minute correction is not traced");
    wsync::traceCommand({"clocktrace"}, 3000);
    gameHour = 12;
    gameMinute = 2;
    wsync::traceStep(3000);
    lines.clear();
    correction(4000, 722, 720);
    check(sets == 2 && contains("before=12:02 target=12:00:00 target_minus_before=-2") &&
          contains("drift_ge_2=1") && contains("after=12:00 after_minus_before=-2"),
          "two-minute backward SET attempt and immediate result");
    lines.clear();
    correction(5000, 1, 1439);
    check(sets == 3 && contains("target_minus_before=-2") && contains("after_minus_before=-2"),
          "backward SET across midnight");
    lines.clear();
    gameHour = 12;
    gameMinute = 0;
    wsync::traceStep(5250);
    gameMinute = 58;
    gameHour = 11;
    wsync::traceStep(5500);
    check(contains("observed=11:58 previous=12:00 delta=-2") && !contains("SET_CLOCK_TIME"),
          "independent observed jump without a synchronization attempt");
    lines.clear();
    fakeNow = 6000;
    wsync::g_w.at = 6000;
    wsync::g_w.second = 720 * 60;
    wsync::g_w.msPerMinute = 0;
    wsync::g_appliedAt = 5000;
    wsync::g_force = true;
    wsync::step(6000);
    check(sets == 4 && contains("force=1 frozen=1 drift_ge_2=1") && contains("scale=0"),
          "forced frozen correction records causes and scale");
    wsync::traceCommand({"clocktrace", "stop"}, 6100);
    lines.clear();
    correction(7000, 722, 720);
    check(sets == 5 && lines.empty(), "stop disables tracing, not synchronization");
    wsync::traceCommand({"clocktrace"}, 8000);
    wsync::traceStep(128000);
    lines.clear();
    correction(129000, 722, 720);
    check(sets == 6 && lines.empty(), "expiry disables tracing, not synchronization");
    pacing(1000, true);
    pacing(1000, false);
    pacing(2000, true);

    fresh();
    world(1000, 7200, 2000, 0, true);
    frame(1000, 0, 1000);
    frame(6000, 5000, 1000);
    check(secondNow() == 7350 && clockPaused, "resume after a stopped tick catches up to server, legacy WORLD");
    world(6016, 7100, 2000);
    frame(6016, 16, 1000);
    check(secondNow() == 7100, "intentional backward WORLD change takes effect within the weather throttle");
    world(6032, 7100, 0, 1);
    frame(6032, 16, 1000);
    frame(11032, 5000, 1000);
    check(secondNow() == 7100 && clockPaused, "frozen server holds world time");
    world(11048, 7100, 60000);
    frame(11048, 16, 1000);
    frame(13048, 2000, 1000);
    check(secondNow() == 7102 && clockPaused, "changed scale and real-time mode advance at server rate");

    // The resource host invokes this release before its native, not after the resource's PauseClock.
    check(wsync::unpause() && !clockPaused, "resource acquires a released clock");
    gameHour = 9; gameMinute = 10; gameSecond = 0;
    clockPaused = true;  // the resource's own PauseClock(TRUE)
    touchedAgo = 0;
    int beforeSets = sets, beforePauses = pauseCalls;
    frame(13064, 16, 1000);
    check(secondNow() == 33000 && clockPaused && sets == beforeSets && pauseCalls == beforePauses,
          "resource time and pause win without a world-sync native during yield");
    check(wsync::unpause() && clockPaused && pauseCalls == beforePauses,
          "release does not undo a resource-owned pause");
    touchedAgo = 10000;
    frame(23064, 10000, 1000);
    check(secondNow() == 7112 && clockPaused, "server time resumes after ownership expires");
    world(23072, 7111, 60000);
    frame(23072, 8, 1000);
    check(secondNow() == 7111, "one-second intentional backward packet is not suppressed as drift");
    world(23080, 0, 2000, 2);
    frame(23080, 16, 1000);
    check(!clockPaused, "no-clock WORLD releases the owned hold");
    fresh();
    world(1000, 7200, 2000);
    frame(1000, 0, 1000);
    g_cfg.worldSync = false;
    frame(1016, 16, 1000);
    check(!clockPaused, "world_sync off releases the owned hold");
    g_cfg.worldSync = true;
    frame(1032, 16, 1000);
    g_myId = -1;
    frame(1048, 16, 1000);
    check(!clockPaused, "disconnect releases the owned hold");
    g_myId = 1;
    frame(1064, 16, 1000);
    wsync::reset();
    check(!clockPaused && !wsync::g_w.have, "reset releases the clock and removes the time anchor");
    fresh();
    clockAvailable = false;
    world(1000, 7200, 2000);
    frame(1000, 0, 1000);
    check(wsync::g_broken && sets == 0 && pauseCalls == 0 && contains("off: a clock native"),
          "missing required clock native fails explicitly without applying a partial clock");
    fresh();
    world(1000, 7200, 2000);
    frame(1000, 0, 1000);
    failRelease = true;
    check(!wsync::unpause() && wsync::g_broken && contains("releasing PAUSE_CLOCK failed"),
          "clock release failure is reported instead of claiming successful handoff");
    frame(1016, 16, 1000);
    frame(1999, 983, 1000);
    check(releaseCalls == 1 && sets == 1 && clockPaused, "connected recovery is delayed, without clock reacquisition");
    frame(2000, 1, 1000);
    check(releaseCalls == 2 && clockPaused, "second recovery attempt runs despite broken world sync");
    failRelease = false;
    frame(2500, 500, 1000);
    frame(3000, 500, 1000);
    check(releaseCalls == 3 && !clockPaused && wsync::g_broken && contains("recovered on attempt 3"),
          "transient release failure recovers within the bounded budget");
    frame(3016, 16, 1000);
    check(!clockPaused && sets == 1, "recovered clock is not reacquired until reconnect");
    wsync::reset();
    check(!wsync::g_broken, "reconnect clears a previous fault only after the clock was released");
    world(4000, 7200, 2000);
    frame(4000, 984, 1000);
    check(clockPaused && sets == 2, "new session can synchronize again after recovered release");
    fresh();
    world(1000, 7200, 2000);
    frame(1000, 0, 1000);
    failRelease = true;
    g_cfg.worldSync = false;
    g_myId = -1;
    frame(1016, 16, 1000);
    check(releaseCalls == 1 && clockPaused, "disabled and disconnected release failure enters recovery");
    failRelease = false;
    frame(2016, 1000, 1000);
    check(releaseCalls == 2 && !clockPaused && wsync::g_broken,
          "recovery still releases the clock while disabled and disconnected");
    fresh();
    world(1000, 7200, 2000);
    frame(1000, 0, 1000);
    bool accurate = true;
    for (uint64_t now = 1010; now <= 61000; now += 10) {
        frame(now, 10, 1000);
        accurate = accurate && secondNow() == 7200 + static_cast<int>((now - 1000) * 60 / 2000);
    }
    check(accurate && sets == 1801 && clockReads == 12002 && pauseCalls == 6001,
          "default scale: 1800 second advances per minute, exact frame targets, no 1 Hz quantization");
    std::printf("native budget (100 simulated frames/s): SET_CLOCK_TIME=%d, PAUSE_CLOCK=%d, clock reads=%d over 60 s\n",
                sets, pauseCalls, clockReads);
    fresh();
    world(1000, 7200, 2000);
    frame(1000, 0, 1000);
    failRelease = true;
    wsync::unpause();
    frame(2000, 1000, 1000);
    frame(3000, 1000, 1000);
    for (uint64_t now = 3100; now <= 13000; now += 100) frame(now, 100, 1000);
    check(releaseCalls == 3 && clockPaused && wsync::g_broken && contains("restart client required"),
          "persistent fault exhausts exactly three attempts with an explicit restart warning");
    g_cfg.worldSync = false;
    frame(14000, 1000, 1000);
    failRelease = false;
    wsync::reset();
    world(15000, 7200, 2000);
    g_cfg.worldSync = true;
    frame(15000, 1000, 1000);
    check(releaseCalls == 3 && sets == 1 && wsync::g_broken,
          "disable and reconnect never renew an exhausted release budget");
    return failures ? 1 : 0;
}
