#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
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
int gameHour = 0, gameMinute = 0, sets = 0;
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
bool nativeExists(uint64_t) { return true; }
void sendBlob(uint8_t, const std::vector<uint8_t>&) {}
namespace scripts { uint64_t worldTouchedAgoMs() { return 10000; } }
namespace kit {
constexpr uint32_t kSun = 0;
void chatLine(const std::string&, const std::string&, uint32_t) {}
}
namespace vh {
template<typename R, typename... A> R invoke(uint64_t id, A... args) {
    if constexpr (std::is_same_v<R, int>) {
        if (id == 0x3D4E6E6637D30DF7ull) return gameHour;
        if (id == 0x47DC2440B1E9DDCEull) return gameMinute;
        return 0;
    } else {
        if constexpr (sizeof...(args) >= 3) {
            if (id == 0x04D21127C5AD3A60ull) {
                auto values = std::make_tuple(args...);
                gameHour = static_cast<int>(std::get<0>(values));
                gameMinute = static_cast<int>(std::get<1>(values));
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
    wsync::g_w.minute = target;
    wsync::g_w.msPerMinute = 2000;
    wsync::g_force = false;
    wsync::g_appliedAt = now - 1000;
    wsync::step(now);
}
int main() {
    correction(2000, 722, 720);
    check(sets == 1 && lines.empty(), "default off: two-minute correction is not traced");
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
    wsync::g_w.minute = 720;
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
    return failures ? 1 : 0;
}
