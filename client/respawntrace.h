#pragma once

#include <cstdint>

namespace respawntrace {

constexpr uint64_t kDuration = 120000;
constexpr uint64_t kSample = 250;
constexpr uint64_t kSnapshot = 1000;
constexpr uint64_t kGap = 1500;

struct Decision {
    bool sample = false, snapshot = false, changed = false, gap = false, expired = false;
    uint64_t elapsed = 0, gapMs = 0;
};

struct Trace {
    bool active = false, sampled = false, snapped = false;
    uint64_t startAt = 0, lastSample = 0, lastSnapshot = 0;
    int previous = -1;

    void start(uint64_t now) {
        *this = Trace{};
        active = true;
        startAt = now;
    }
    void stop() { active = false; }
    bool due(uint64_t now) const { return active && (!sampled || now - lastSample >= kSample || now - startAt >= kDuration); }
    Decision observe(uint64_t now, int state, bool canSnapshot) {
        Decision d;
        if (!due(now)) return d;
        d.elapsed = now - startAt;
        if (sampled && now - lastSample > kGap) {
            d.gap = true;
            d.gapMs = now - lastSample;
        }
        if (d.elapsed >= kDuration) {
            active = false;
            d.expired = true;
            return d;
        }
        d.sample = true;
        d.changed = previous != state;
        previous = state;
        sampled = true;
        lastSample = now;
        if (canSnapshot && (!snapped || now - lastSnapshot >= kSnapshot)) {
            d.snapshot = true;
            snapped = true;
            lastSnapshot = now;
        }
        return d;
    }
};

// Game clock (GET_GAME_TIMER) against our wall clock over windows of at least kClockWindow: tells a slowed
// (slow motion) or stopped (paused) game while dead, which the screen state alone cannot. Stopped means the game
// clock did not move at all; any positive advance under 90 % is slowed. A timer going back or a gap between our
// samples over kGap drops the rate to unknown and starts a new window, so a mean never spans an unobserved period.
constexpr uint64_t kClockWindow = 1000;
enum class Rate { Unknown, Stopped, Slowed, Normal, Fast };
inline const char* rateName(Rate r) {
    switch (r) {
        case Rate::Stopped: return "stopped";
        case Rate::Slowed: return "slowed";
        case Rate::Normal: return "normal";
        case Rate::Fast: return "fast";
        default: return "unknown";
    }
}
struct Clock {
    bool have = false;
    uint64_t wall0 = 0, lastWall = 0;
    int64_t game0 = 0, lastGame = 0;
    Rate rate = Rate::Unknown;
    int permille = -1;  // game ms per 1000 wall ms over the last window (-1: unknown)
    void reset() { *this = Clock{}; }
    Rate feed(uint64_t wall, int64_t game) {
        if (!have || wall < lastWall || game < lastGame || wall - lastWall > kGap) {
            *this = Clock{};
            have = true;
            wall0 = lastWall = wall;
            game0 = lastGame = game;
            return rate;
        }
        lastWall = wall;
        lastGame = game;
        uint64_t dw = wall - wall0;
        if (dw < kClockWindow) return rate;
        int64_t dg = game - game0;
        int64_t w = static_cast<int64_t>(dw);
        permille = static_cast<int>(dg * 1000 / w);
        rate = dg == 0 ? Rate::Stopped : dg * 10 < w * 9 ? Rate::Slowed : dg * 10 > w * 11 ? Rate::Fast : Rate::Normal;
        wall0 = wall;
        game0 = game;
        return rate;
    }
};

}  // namespace respawntrace
