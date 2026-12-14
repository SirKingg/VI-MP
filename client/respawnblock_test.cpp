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
    check(e.observe(300, true, true, true) == Result::Death, "observed death triggers first scan");
    check(e.observe(400, true, true, false) == Result::None, "scan interval");
    check(e.observe(600, false, false, false) == Result::None, "no scan when loading or player missing");
    check(e.observe(700, true, true, false) == Result::Scan, "scan permitted while faded with valid player");
    check(e.observe(800, true, false, true) == Result::None, "recovery starts");
    for (uint64_t t = 900; t < 3800; t += 100) e.observe(t, true, false, true);
    check(e.observe(3800, true, false, true) == Result::Recovered && !e.active, "stable visible recovery stops");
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
    for (uint64_t t = 200200; t < 230100; t += 100) e.observe(t, true, true, false);
    check(e.observe(230100, true, true, false) == Result::Expired, "death window deadline");
    e.start(300000);
    for (int i = 0; i < kMaxEnds - 1; ++i) check(e.endedOne() == Result::None && e.active, "termination below cap");
    check(e.endedOne() == Result::Limit && !e.active, "termination cap");
    return failures ? 1 : 0;
}
