#pragma once

#include <cstdio>
#include <string>
#include <utility>

namespace gameclock {

inline bool shouldDisplay(bool joining, bool paused, bool connected, bool pedValid, bool loading, bool serverDisabled) {
    return !joining && !paused && connected && pedValid && !loading && !serverDisabled;
}

inline std::string format(int hour, int minute) {
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return {};
    char value[6];
    std::snprintf(value, sizeof value, "%02d:%02d", hour, minute);
    return value;
}

struct Display {
    std::string value;

    bool update(int hour, int minute) {
        std::string next = format(hour, minute);
        if (next == value) return false;
        value = std::move(next);
        return true;
    }
};

}  // namespace gameclock
