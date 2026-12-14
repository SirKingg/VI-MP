// The server's clock and weather (world_sync=1, with a server whose vimp_world is on; docs/PROTOCOL.md, KIND_WORLD).
// Included by vimp.cpp inside its anonymous namespace.
//
// The server says the time of day and how fast it runs (or that there is no clock: each game keeps its own), the
// weather and how long a change of it takes (KIND_WORLD: on joining, every 30 s and on each change). The native clock
// is held while we own it; each frame advances its seconds from the server's time, independent of the native rate.
// Weather is said again once a second (the game's own scripts change it now and then). A new weather blends over
// the server's requested seconds
// (SET_CURR_WEATHER_STATE, each frame), else at once. A resource that sets the time or weather itself
// (vimp-timeweather, the trainer) wins: while one did in the last 10 s, this sets nothing.
#pragma once
#include "clocktrace.h"

namespace wsync {

constexpr uint8_t KIND_HELLO_WORLD = 39, KIND_WORLD = 40;
constexpr uint64_t kYieldMs = 10000;
constexpr uint64_t kSetCurrWeatherState = 0x5E2192A205C1C357ull;

struct World {
    bool have = false;
    uint64_t at = 0;              // when it came (nowMs)
    uint32_t second = 0;          // second of the day then (WORLD has integer seconds)
    uint16_t msPerMinute = 2000;  // 0: stands still
    bool noClock = false;         // each game keeps its own clock
    uint32_t weather = 0;         // 0: the game's own
    uint16_t blendS = 0;
};
World g_w;
uint64_t g_appliedAt = 0;
uint64_t g_clockAt = 0;
bool g_yielded = false, g_broken = false, g_paused = false, g_force = true;
int g_clockSecond = -1;
constexpr unsigned kReleaseAttempts = 3;
constexpr uint64_t kReleaseRetryMs = 1000;
unsigned g_releaseAttempts = 0;
uint64_t g_releaseRetryAt = 0;
// The weather we last put on (0: none yet), and a change coming in: from, to, since when, how long.
uint32_t g_shown = 0;
struct Blend {
    uint32_t from = 0, to = 0;
    uint64_t since = 0, ms = 0;
} g_blend;
// Counters for the minute's line.
uint64_t g_sumAt = 0;
int g_clockSets = 0, g_weatherChanges = 0, g_yields = 0;
clocktrace::Trace g_trace;

void hello() {
    if (g_cfg.worldSync) sendBlob(KIND_HELLO_WORLD, {});
}

bool unpause() {
    if (!g_paused) return true;
    uint64_t now = nowMs();
    if (g_releaseAttempts >= kReleaseAttempts || (g_releaseAttempts && now < g_releaseRetryAt)) return false;
    ++g_releaseAttempts;
    __try { vh::invoke<void>(0x6D40C881B2E5A6F3ull, FALSE, FALSE); }  // PAUSE_CLOCK
    __except (EXCEPTION_EXECUTE_HANDLER) {
        logf("world: off: releasing PAUSE_CLOCK failed (guarded), attempt %u/%u",
             g_releaseAttempts, kReleaseAttempts);
        g_broken = true;
        g_releaseRetryAt = now + kReleaseRetryMs;
        if (g_releaseAttempts == kReleaseAttempts)
            logf("world: clock release exhausted: clock may remain held; no further native retries; restart client required");
        return false;
    }
    if (g_releaseAttempts > 1)
        logf("world: clock release recovered on attempt %u; world sync remains off until reconnect", g_releaseAttempts);
    g_paused = false;
    g_releaseAttempts = 0;
    g_releaseRetryAt = 0;
    g_clockSecond = -1;
    g_clockAt = 0;
    g_force = true;
    return true;
}

// We join (again): nothing said yet; a clock we stopped runs again.
void reset() {
    bool released = unpause();
    if (released && g_broken) {
        logf("world: new session: previous clock released; world sync can be tried again");
        g_broken = false;
    }
    g_w = World{};
    g_blend = Blend{};
    g_yielded = false;
    g_shown = 0;
    g_appliedAt = g_clockAt = 0;
    g_clockSecond = -1;
    g_force = true;
}

bool onBlob(uint8_t kind, const std::vector<uint8_t>& b, uint64_t now) {
    if (kind != KIND_WORLD) return false;
    if (b.size() < 10 || b[0] > 23 || b[1] > 59 || b[2] > 59) return true;
    World w;
    w.have = true;
    w.at = now;
    w.second = b[0] * 3600u + b[1] * 60u + b[2];
    w.noClock = (b[3] & 2) != 0;
    w.msPerMinute = (b[3] & 1) ? 0 : static_cast<uint16_t>(b[4] | b[5] << 8);
    std::memcpy(&w.weather, b.data() + 6, 4);
    w.blendS = b.size() >= 12 ? static_cast<uint16_t>(b[10] | b[11] << 8) : 0;
    if (!g_w.have || w.weather != g_w.weather || w.msPerMinute != g_w.msPerMinute || w.noClock != g_w.noClock)
        logf("world: the server's clock %s, weather 0x%08X (a change takes %u s)%s",
             w.noClock ? "none (each game keeps its own)"
                       : (std::to_string(b[0]) + ":" + (b[1] < 10 ? "0" : "") + std::to_string(b[1]) +
                          (w.msPerMinute ? ", " + std::to_string(w.msPerMinute) + " ms a game minute" : ", stands still"))
                             .c_str(),
             w.weather, w.blendS, g_cfg.worldSync ? "" : " (world_sync=0: not applied)");
    g_w = w;
    g_appliedAt = 0;  // at once
    return true;
}

// Integer packet seconds and elapsed milliseconds avoid rounding an exact second down at minute boundaries.
int secondNow(uint64_t now) {
    uint64_t elapsed = g_w.msPerMinute ? (now - g_w.at) * 60 / g_w.msPerMinute : 0;
    return static_cast<int>((g_w.second + elapsed) % 86400);
}

bool applyClock(int h, int m, int s, bool setClock) {
    __try {
        if (!g_paused && (!nativeExists(0x04D21127C5AD3A60ull) || !nativeExists(0x6D40C881B2E5A6F3ull)))
            return false;
        if (setClock) vh::invoke<void>(0x04D21127C5AD3A60ull, h, m, s, FALSE);  // SET_CLOCK_TIME
        vh::invoke<void>(0x6D40C881B2E5A6F3ull, TRUE, FALSE);  // PAUSE_CLOCK: the server advances it, not the native rate
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool sayWeather(uint32_t weather) {
    __try {
        vh::invoke<void>(0x01F6A4A5A6E8B0E5ull, weather, TRUE, FALSE, TRUE, 0.0f, FALSE, FALSE);  // SET_WEATHER_TYPE
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool blendWeather(uint32_t from, uint32_t to, float share) {
    __try {
        vh::invoke<void>(kSetCurrWeatherState, from, to, share, TRUE);  // SET_CURR_WEATHER_STATE
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool clockNow(int& h, int& m) {
    __try {
        h = vh::invoke<int>(0x3D4E6E6637D30DF7ull);  // GET_CLOCK_HOURS
        m = vh::invoke<int>(0x47DC2440B1E9DDCEull);  // GET_CLOCK_MINUTES
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

void traceCommand(const std::vector<std::string>& words, uint64_t now) {
    if (words.size() == 1) {
        g_trace.start(now);
        logf("clock trace: started monotonic=%llu ms; maximum 120 s, sampled every 250 ms",
             (unsigned long long)now);
        kit::chatLine("clock trace", "started for 120 s; stop with clocktrace stop", kit::kSun);
    } else if (words.size() == 2 && words[1] == "stop") {
        if (g_trace.active) logf("clock trace: stopped monotonic=%llu ms", (unsigned long long)now);
        g_trace.stop();
        kit::chatLine("clock trace", "stopped", kit::kSun);
    } else {
        kit::chatLine("clock trace", "usage: clocktrace [stop]", kit::kSun);
    }
}

void traceStep(uint64_t now) {
    if (!g_trace.due(now)) return;
    if (g_trace.expired(now)) {
        g_trace.stop();
        logf("clock trace: expired monotonic=%llu ms", (unsigned long long)now);
        return;
    }
    int h = 0, m = 0;
    if (!clockNow(h, m) || h < 0 || h > 23 || m < 0 || m > 59) {
        g_trace.stop();
        logf("clock trace: stopped monotonic=%llu ms; clock read failed or invalid", (unsigned long long)now);
        return;
    }
    auto sample = g_trace.observe(now, h * 60 + m);
    if (sample.gap)
        logf("clock trace: monotonic=%llu ms unobserved gap=%llu ms", (unsigned long long)now,
             (unsigned long long)sample.gapMs);
    if (sample.first || sample.changed)
        logf("clock trace: monotonic=%llu ms observed=%02d:%02d previous=%02d:%02d delta=%+d min%s",
             (unsigned long long)now, h, m, sample.previous / 60, sample.previous % 60, sample.change,
             sample.first ? " (first sample; no previous)" : sample.gap ? " (gap; change unobserved)" : "");
}

void off(const char* what) {
    unpause();
    g_broken = true;
    logf("world: off: %s failed (guarded)", what);
}

void summary(uint64_t now) {
    if (now - g_sumAt < 60000) return;
    if (g_sumAt && (g_clockSets || g_weatherChanges || g_yields))
        logf("world: last minute: clock set %d times, weather changed %d times, %s", g_clockSets, g_weatherChanges,
             g_yielded ? "a resource owns the world now" : g_yields ? "a resource took it and gave it back" : "the server's");
    g_sumAt = now;
    g_clockSets = g_weatherChanges = g_yields = 0;
}

// Every frame: drive the world's clock; weather is refreshed once a second.
void step(uint64_t now) {
    // Recovery must run before the disabled/broken guards, without reacquiring the clock after a fault.
    if (g_paused && g_releaseAttempts) {
        unpause();
        return;
    }
    if (!g_cfg.worldSync || !g_w.have || g_myId < 0) {
        unpause();
        return;
    }
    if (g_broken) return;
    summary(now);
    const uint64_t previousApply = g_clockAt;
    if (scripts::worldTouchedAgoMs() < kYieldMs) {
        if (!g_yielded) {
            g_yielded = true;
            ++g_yields;
            g_blend = Blend{};
            logf("world: a resource sets the time or weather: it wins here (the server's clock waits)");
        }
        return;
    }
    if (g_yielded) {
        g_yielded = false;
        g_force = true;
        g_shown = 0;  // the resource put its own on: ours goes back at once
        logf("world: no resource set the time or weather for %llu s: the server's clock again", (unsigned long long)(kYieldMs / 1000));
    }
    if (g_w.noClock) {
        if (!unpause()) return;
    } else {
        int second = secondNow(now);
        int h = second / 3600, m = second / 60 % 60, s = second % 60;
        int gh = 0, gm = 0;
        if (!clockNow(gh, gm)) return off("GET_CLOCK_HOURS");
        if (gh < 0 || gh > 23 || gm < 0 || gm > 59) return off("invalid game clock");
        int diff = std::abs((gh * 60 + gm) - (h * 60 + m));
        if (diff > 720) diff = 1440 - diff;
        bool frozen = g_w.msPerMinute == 0;
        bool setClock = g_force || second != g_clockSecond || diff != 0;
        const uint64_t traceAt = g_trace.active ? nowMs() : now;
        const bool tracing = g_trace.active && !g_trace.expired(traceAt) && setClock && (g_force || diff != 0);
        if (tracing)
            logf("clock trace: monotonic=%llu ms SET_CLOCK_TIME attempt before=%02d:%02d target=%02d:%02d:%02d "
                 "target_minus_before=%+d min force=%d frozen=%d drift_ge_2=%d scale=%u ms/game_min "
                 "world_age_at_tick=%llu ms apply_interval=%s%llu ms",
                 (unsigned long long)traceAt, gh, gm, h, m, s, clocktrace::delta(gh * 60 + gm, h * 60 + m),
                 (int)g_force, (int)frozen, (int)(diff >= 2), g_w.msPerMinute,
                 (unsigned long long)(now - g_w.at), previousApply ? "" : "unknown/",
                 (unsigned long long)(previousApply ? now - previousApply : 0));
        bool applied = applyClock(h, m, s, setClock);
        if (tracing) {
            int ah = 0, am = 0;
            if (clockNow(ah, am) && ah >= 0 && ah <= 23 && am >= 0 && am <= 59)
                logf("clock trace: monotonic=%llu ms SET_CLOCK_TIME result apply_ok=%d after=%02d:%02d "
                     "after_minus_before=%+d min target_minus_after=%+d min (immediate read)",
                     (unsigned long long)nowMs(), (int)applied, ah, am,
                     clocktrace::delta(gh * 60 + gm, ah * 60 + am),
                     clocktrace::delta(ah * 60 + am, h * 60 + m));
            else
                logf("clock trace: monotonic=%llu ms SET_CLOCK_TIME result apply_ok=%d after=unavailable",
                     (unsigned long long)nowMs(), (int)applied);
        }
        if (!applied) return off("a clock native");
        g_clockAt = now;
        g_clockSecond = second;
        if (setClock && !frozen) ++g_clockSets;
        if (setClock && !frozen && (g_force || diff >= 5)) logf("world: clock set to %02d:%02d (it was %02d:%02d)", h, m, gh, gm);
        if (!g_paused)
            logf("world: clock driven from server time each frame (%u ms/game_min); native clock held", g_w.msPerMinute);
        g_paused = true;
    }
    g_force = false;
    if (g_blend.to) {
        float share = g_blend.ms ? static_cast<float>(now - g_blend.since) / g_blend.ms : 1.f;
        if (share >= 1.f) {
            if (!sayWeather(g_blend.to)) return off("SET_WEATHER_TYPE");
            g_blend = Blend{};
        } else if (!blendWeather(g_blend.from, g_blend.to, share)) {
            logf("world: SET_CURR_WEATHER_STATE failed (guarded): weather changes at once from now on");
            g_w.blendS = 0;
            g_blend.ms = 0;
        }
    }
    if (g_appliedAt && now - g_appliedAt < 1000) return;
    g_appliedAt = now;
    if (!g_w.weather) return;
    if (g_w.weather != g_shown) {
        ++g_weatherChanges;
        bool blend = g_shown && g_w.blendS && nativeExists(kSetCurrWeatherState);
        logf("world: weather 0x%08X%s", g_w.weather, blend ? (" over " + std::to_string(g_w.blendS) + " s").c_str() : "");
        if (blend) {
            g_blend = Blend{g_shown, g_w.weather, now, static_cast<uint64_t>(g_w.blendS) * 1000};
            g_shown = g_w.weather;
            return;
        }
        g_shown = g_w.weather;
        g_blend = Blend{};
    }
    if (!g_blend.to && !sayWeather(g_w.weather)) off("SET_WEATHER_TYPE");
}

}  // namespace wsync
