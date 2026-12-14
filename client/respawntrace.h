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

}  // namespace respawntrace
