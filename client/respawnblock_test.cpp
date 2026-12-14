#include "respawnblock.h"
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* text) {
    std::printf("%s %s\n", ok ? "ok" : "FAIL", text);
    if (!ok) ++failures;
}

int main() {
    using namespace respawnblock;
    Experiment e;
    check(target(4, 5, 0xF024C932u) == Target::Match, "only exact target hash");
    check(target(4, 5, 0x11111111u) == Target::Ignore, "other hashes ignored");
    check(target(4, 4, 0xF024C932u) == Target::Unsafe && target(-1, 5, 0xF024C932u) == Target::Unsafe &&
          target(4, -1, 0xF024C932u) == Target::Unsafe, "self or unknown thread refused");
    check(!e.due(0) && e.observe(0, true, true, true) == Result::None, "disabled");
    e.start(100);
    check(e.observe(100, true, true, true) == Result::None && !e.dead, "already dead does not arm a scan");
    check(e.observe(200, true, false, true) == Result::None, "observed alive");
    check(e.observe(300, true, true, true) == Result::Death && !e.scanned, "visible death waits for fade");
    check(e.observe(400, true, true, false) == Result::Scan, "first scan during fade");
    check(e.observe(500, true, true, false) == Result::None, "scan interval");
    check(e.observe(600, false, false, false) == Result::None, "no scan when loading or player missing");
    check(e.observe(700, true, true, false) == Result::Scan, "scan permitted while faded with valid player");
    check(e.observe(800, true, false, true) == Result::None, "recovery starts");
    for (uint64_t t = 900; t < 12800; t += 100) e.observe(t, true, false, true);
    check(e.observe(12800, true, false, true) == Result::Recovered && !e.active, "12 s stable visible recovery stops");
    e.start(5000);
    e.observe(5000, true, false, true);
    check(e.observe(6501, true, true, false) == Result::Gap && !e.active, "long tick gap stops");
    e.start(10000);
    e.observe(10000, true, false, true);
    e.stop();
    check(!e.due(10100), "manual stop");
    e.start(20000);
    for (uint64_t t = 20000; t < 140000; t += 100) e.observe(t, true, false, true);
    check(e.observe(140000, true, true, true) == Result::Expired, "arm deadline");
    e.start(200000);
    e.observe(200000, true, false, true);
    e.observe(200100, true, true, true);
    int visibleScans = 0;
    for (uint64_t t = 200200; t < 235700; t += 100)
        if (e.observe(t, true, true, true) == Result::Scan) { ++visibleScans; e.endedOne(); }
    check(e.active && visibleScans == 0 && e.ended == 0, "35.6 s visible with repeated targets preserves budget");
    int fadeScans = 0, recoveryScans = 0, secondFadeScans = 0;
    bool scannedAt40 = false;
    for (uint64_t t = 235700; t < 244700; t += 100)
        if (e.observe(t, true, true, false) == Result::Scan) {
            ++fadeScans; e.endedOne();
            if (t >= 240000 && t <= 240300) scannedAt40 = true;
        }
    check(e.active && fadeScans > 0 && e.ended < kMaxEnds, "9 s fade keeps experiment active despite repeated targets");
    check(scannedAt40, "scanning around 40 s after death");
    for (uint64_t t = 244700; t < 247700; t += 100)
        if (e.observe(t, true, false, true) == Result::Scan) { ++recoveryScans; e.endedOne(); }
    check(e.active && recoveryScans > 0 && e.ended < kMaxEnds, "3 s stabilization retains termination budget");
    check(e.observe(247700, true, false, true) == Result::None, "no extra scans after stabilization");
    for (uint64_t t = 247800; t < 250700; t += 100) e.observe(t, true, false, true);
    check(e.active, "still active after 6 s visible alive");
    for (uint64_t t = 250700; t < 259700; t += 100)
        if (e.observe(t, true, false, false) == Result::Scan) { ++secondFadeScans; e.endedOne(); }
    check(e.active && secondFadeScans > 0 && e.ended < kMaxEnds, "second 9 s fade after 6 s visible remains covered");
    for (uint64_t t = 259700; t < 271700; t += 100)
        if (e.observe(t, true, false, true) == Result::Scan) e.endedOne();
    check(e.observe(271700, true, false, true) == Result::Recovered, "second recovery ends after 12 s visible");
    e.start(200000);
    e.observe(200000, true, false, true);
    e.observe(200100, true, true, true);
    for (uint64_t t = 200200; t < 275100; t += 100) e.observe(t, true, true, true);
    check(e.observe(275100, true, true, false) == Result::Expired, "death window deadline at 75 s");
    e.start(400000);
    for (uint64_t t = 400000; t < 450000; t += 100) e.observe(t, true, false, true);
    check(e.observe(450000, true, true, true) == Result::Death, "late death observed");
    for (uint64_t t = 450100; t < 520000; t += 100) e.observe(t, true, true, false);
    check(e.observe(520000, true, true, false) == Result::Expired, "absolute deadline overrides death window");
    e.start(300000);
    for (int i = 0; i < kMaxEnds - 1; ++i) e.endedOne();
    check(e.active, "below termination cap");
    check(e.endedOne() == Result::Limit && !e.active, "termination cap");
    return failures ? 1 : 0;
}
