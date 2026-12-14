#pragma once
#include <cstdint>

namespace respawnblock {
constexpr uint64_t kArmMs = 120000, kDeathMs = 75000, kSampleMs = 100, kScanMs = 250, kGapMs = 1500;
constexpr uint64_t kAliveMs = 12000, kScanSettleMs = 3000;
constexpr int kMaxEnds = 128;

enum class Result { None, Scan, Death, DeathScan, Gap, Expired, Recovered, Limit };
enum class Target { Ignore, Match, Unsafe };
inline Target target(int self, int id, uint32_t hash) {
    if (self <= 0 || id <= 0) return Target::Unsafe;
    if (hash != 0xF024C932u) return Target::Ignore;
    return id == self ? Target::Unsafe : Target::Match;
}
struct Experiment {
    bool active = false, sawAlive = false, dead = false, sampled = false, scanned = false, aliveTiming = false;
    bool obscured = false, visibleTiming = false;
    uint64_t started = 0, deathAt = 0, lastSample = 0, lastScan = 0, aliveSince = 0, visibleSince = 0;
    int ended = 0;
    void start(uint64_t now) { *this = Experiment{}; active = true; started = now; }
    void stop() { active = false; }
    bool due(uint64_t now) const { return active && (!sampled || now - lastSample >= kSampleMs || now - started >= kArmMs || (dead && now - deathAt >= kDeathMs)); }
    Result observe(uint64_t now, bool available, bool isDead, bool visible) {
        if (!due(now)) return Result::None;
        if (sampled && now - lastSample > kGapMs) { stop(); return Result::Gap; }
        if (now - started >= kArmMs || (dead && now - deathAt >= kDeathMs)) { stop(); return Result::Expired; }
        sampled = true;
        lastSample = now;
        if (!available) {
            aliveTiming = false;
            if (dead) { obscured = true; visibleTiming = false; }
            return Result::None;
        }
        bool justDied = false;
        if (!dead) {
            if (!isDead) { sawAlive = true; return Result::None; }
            else if (sawAlive) { dead = true; deathAt = now; justDied = true; }
            else return Result::None;
        }
        if (!isDead && visible) {
            if (!aliveTiming) { aliveTiming = true; aliveSince = now; }
            if (now - aliveSince >= kAliveMs) { stop(); return Result::Recovered; }
        } else aliveTiming = false;
        if (!visible) { obscured = true; visibleTiming = false; }
        else if (obscured && !visibleTiming) { visibleTiming = true; visibleSince = now; }
        bool window = obscured && (!visible || now - visibleSince < kScanSettleMs);
        if (window && (!scanned || now - lastScan >= kScanMs)) {
            scanned = true;
            lastScan = now;
            return justDied ? Result::DeathScan : Result::Scan;
        }
        return justDied ? Result::Death : Result::None;
    }
    Result endedOne() {
        if (++ended >= kMaxEnds) { stop(); return Result::Limit; }
        return Result::None;
    }
};
}  // namespace respawnblock
