#include "clocktrace.h"

#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* message) {
    std::printf("%s %s\n", ok ? "ok" : "FAIL", message);
    if (!ok) ++failures;
}

int main() {
    using namespace clocktrace;
    check(delta(600, 598) == -2 && delta(600, 602) == 2, "signed two-minute corrections");
    check(delta(1439, 0) == 1 && delta(0, 1439) == -1, "midnight in both directions");
    check(delta(720, 0) == 720 && delta(0, 720) == 720, "half-day tie");
    Trace t;
    check(!t.due(0) && !t.observe(0, 1).taken, "disabled by default");
    t.start(100);
    check(t.observe(100, 600).first && !t.due(349), "start and sample interval");
    auto backward = t.observe(350, 598);
    check(backward.changed && backward.change == -2 && !backward.gap, "observe backward jump");
    auto gap = t.observe(2000, 599);
    check(gap.gap && gap.gapMs == 1650, "report sampling gap");
    t.stop();
    check(!t.due(3000), "manual stop");
    t.start(5000);
    check(t.observe(5000, 0).first, "restart resets history");
    check(t.due(124999) && !t.expired(124999), "before deadline");
    check(t.observe(125000, 1).expired && !t.active, "expiry at deadline");
    check(!t.due(125001), "remains disabled after expiry");
    return failures ? 1 : 0;
}
