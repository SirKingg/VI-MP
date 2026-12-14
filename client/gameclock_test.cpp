// gameclock_test: the in-game clock text and its updates, no game.
#include "gameclock.h"

#include <cstdio>

static int g_failed = 0, g_checks = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failed;
        std::printf("FAILED: %s\n", what);
    }
}

int main() {
    using namespace gameclock;
    check(shouldDisplay(false, false, true, true, false, false), "display when the game HUD is available");
    check(!shouldDisplay(false, false, true, true, true, false), "hide during a later game loading screen");
    check(!shouldDisplay(true, false, true, true, false, false), "hide while joining");
    check(!shouldDisplay(false, true, true, true, false, false), "follow pause HUD visibility");
    check(!shouldDisplay(false, false, false, true, false, false), "hide before joining a server");
    check(!shouldDisplay(false, false, true, false, false, false), "hide without a valid local ped");
    check(!shouldDisplay(false, false, true, true, false, true), "respect the server UI override");

    check(format(0, 0) == "00:00", "midnight is zero-padded");
    check(format(9, 7) == "09:07", "single digits are zero-padded");
    check(format(23, 59) == "23:59", "the last minute of the day");
    check(format(-1, 0).empty() && format(24, 0).empty() && format(12, 60).empty(), "invalid native values are hidden");

    Display clock;
    check(clock.update(9, 7) && clock.value == "09:07", "first valid time is displayed");
    check(!clock.update(9, 7), "an unchanged minute is not an update");
    check(clock.update(9, 8) && clock.value == "09:08", "a changed minute refreshes the display");
    check(clock.update(0, 0) && clock.value == "00:00", "midnight refreshes from the native clock");
    check(clock.update(24, 0) && clock.value.empty(), "invalid time clears the displayed value");
    check(!clock.update(24, 0), "repeated invalid time does not keep updating");

    std::printf("gameclock_test: %d of %d checks passed\n", g_checks - g_failed, g_checks);
    return g_failed ? 1 : 0;
}
