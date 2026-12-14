#pragma once

#include <cstdint>

namespace clocktrace {

constexpr uint64_t kDuration = 120000;
constexpr uint64_t kSample = 250;
constexpr uint64_t kGap = 1500;

// Signed shortest distance from one minute of day to another; a 12-hour tie is positive.
inline int delta(int from, int to) {
    int d = to - from;
    if (d > 720) d -= 1440;
    if (d <= -720) d += 1440;
    return d;
}

struct Sample {
    bool taken = false, first = false, changed = false, gap = false, expired = false;
    int previous = 0, current = 0, change = 0;
    uint64_t gapMs = 0;
};

struct Trace {
    bool active = false, sampled = false;
    uint64_t startAt = 0, lastAt = 0;
    int previous = 0;

    void start(uint64_t now) { *this = Trace{}; active = true; startAt = now; }
    void stop() { active = false; }
    bool expired(uint64_t now) const { return active && (now < startAt || now - startAt >= kDuration); }
    bool due(uint64_t now) const {
        return active && (expired(now) || !sampled || now < lastAt || now - lastAt >= kSample);
    }
    Sample observe(uint64_t now, int minute) {
        Sample s;
        if (!due(now)) return s;
        if (expired(now)) { active = false; s.expired = true; return s; }
        s.taken = true;
        s.first = !sampled;
        s.current = minute;
        s.previous = previous;
        if (sampled) {
            s.gap = now < lastAt || now - lastAt > kGap;
            s.gapMs = now < lastAt ? 0 : now - lastAt;
            s.change = delta(previous, minute);
            s.changed = s.change != 0;
        }
        sampled = true;
        lastAt = now;
        previous = minute;
        return s;
    }
};

}  // namespace clocktrace
