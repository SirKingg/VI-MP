#include "respawntrace.h"

#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* message) {
    std::printf("%s %s\n", ok ? "ok" : "FAIL", message);
    if (!ok) ++failures;
}

int main() {
    using namespace respawntrace;
    Trace t;
    check(!t.due(0) && !t.observe(0, 1, true).sample, "disabled");
    t.start(100);
    auto first = t.observe(100, 1, true);
    check(first.sample && first.changed && first.snapshot, "first observation");
    check(!t.due(349), "sample interval");
    auto dead = t.observe(350, 2, true);
    check(dead.sample && dead.changed && !dead.snapshot, "death transition");
    auto hidden = t.observe(600, 4, false);
    check(hidden.changed && !hidden.snapshot, "unobservable state");
    auto waiting = t.observe(1100, 4, false);
    check(waiting.sample && !waiting.changed && !waiting.snapshot, "unobservable period");
    auto alive = t.observe(1350, 1, true);
    check(alive.changed && alive.snapshot, "alive and observable again");
    auto gap = t.observe(3351, 1, true);
    check(gap.gap && gap.gapMs == 2001 && gap.snapshot, "unobserved gap");
    t.stop();
    check(!t.due(4000) && !t.observe(4000, 2, true).sample, "manual stop");
    t.start(5000);
    check(t.observe(5000, 1, false).changed, "restart resets previous state");
    auto expiry = t.observe(125000, 2, true);
    check(expiry.expired && expiry.gap && !expiry.sample && !expiry.snapshot && !t.active, "expiry after gap");
    check(!t.observe(125250, 1, true).sample, "stays off after expiry");
    t.start(200000);
    check(t.observe(200000, 1, true).snapshot, "restart snapshot");
    check(t.observe(319999, 2, true).sample, "before deadline");
    check(t.observe(320000, 1, true).expired, "exact deadline");

    Clock c;
    check(c.feed(0, 5000) == Rate::Unknown && c.permille == -1, "clock: first sample only starts a window");
    check(c.feed(999, 5999) == Rate::Unknown, "clock: no rate before a full window");
    check(c.feed(1000, 6000) == Rate::Normal && c.permille == 1000, "clock: game clock with the wall: normal");
    check(c.feed(2000, 6200) == Rate::Slowed && c.permille == 200, "clock: a fifth of the wall: slowed");
    check(c.feed(3000, 6250) == Rate::Slowed && c.permille == 50, "clock: a small positive advance is slowed, not stopped");
    check(c.feed(3500, 6250) == Rate::Slowed, "clock: keeps the last rate inside a window");
    check(c.feed(4000, 6250) == Rate::Stopped && c.permille == 0, "clock: no advance at all: stopped");
    check(c.feed(5000, 7400) == Rate::Fast, "clock: catching up after a stall: fast");
    check(c.feed(6000, 7300) == Rate::Unknown && c.permille == -1, "clock: timer going back: unknown");
    check(c.feed(7000, 8300) == Rate::Normal && c.permille == 1000, "clock: measured again from the restart");
    check(c.feed(7250, 8350) == Rate::Normal, "clock: inside the next window");
    check(c.feed(8751, 8400) == Rate::Unknown && c.permille == -1, "clock: unobserved gap: unknown, no mean over it");
    check(c.feed(9751, 9400) == Rate::Normal && c.permille == 1000, "clock: new window starts after the gap");
    c.reset();
    check(!c.have && c.rate == Rate::Unknown, "clock: reset");
    return failures ? 1 : 0;
}
