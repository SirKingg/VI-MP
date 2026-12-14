// The game's own scripts (story, phone, ambient life), the FiveM way. FiveM does not hold a key down to keep the
// phone away: in its sessions the single-player scripts never run at all. GTA VI keeps its threads in a list we can
// walk with natives, so we can see which are running and end the ones a multiplayer world does not want.
//
// Included inside vimp.cpp's namespace, after population.h.
// - Once the world is up, then every 60 s: walk the threads and write each script we have not seen yet in the log,
//   "game scripts: thread <id> <hash> [<name>]". The hash is the game's (joaat of the script's name); names are only
//   ours, guessed (GTA V's names: VI's may differ).
// - kill_scripts=<hash>,<hash>,... in vimp.ini (or VIMP_KILL_SCRIPTS): every 2 s each thread running one of those
//   scripts is ended (TERMINATE_THREAD); "game scripts: ended thread <id> <hash>" the first times. Default: none.
// - "scripts" in the chat: the list now, in the chat and the log. "scripts kill <hash>": end that script now and
//   for the rest of the session (only in this game).
// Our own thread (the one ViceHook runs us in) is never ended. Every native here is guarded.
#pragma once

#include <set>
#include "respawntrace.h"
#include "respawnblock.h"

namespace gamescripts {

constexpr uint64_t kResetIter = 0x232797B2C6C7D147ull;  // SCRIPT_THREAD_ITERATOR_RESET
constexpr uint64_t kNextIter = 0x817C8283C31C04E9ull;   // SCRIPT_THREAD_ITERATOR_GET_NEXT_THREAD_ID
constexpr uint64_t kHashOf = 0xCA4D7C2F8DB34762ull;     // _GET_HASH_OF_THREAD
constexpr uint64_t kTerminate = 0xBF15E5AD7812AD51ull;  // TERMINATE_THREAD
constexpr uint64_t kThisThread = 0x9410969FAAADA3CBull; // GET_ID_OF_THIS_THREAD
constexpr int kMaxThreads = 1024;

uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        char c = *s >= 'A' && *s <= 'Z' ? *s + 32 : *s;
        h += static_cast<uint8_t>(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

// Names to try against the hashes. A match is a hint, not proof.
const char* const kGuesses[] = {
    "main", "main_persistent", "startup", "standard_global_init", "standard_global_reg", "initial", "ingamehud",
    "cellphone_controller", "cellphone_flashhand", "dialler", "phone", "phone_controller", "phone_main", "smartphone",
    "appcontacts", "appinternet", "appcamera", "appmedia", "appemail", "apptextmessage", "appsettings", "apptrackify",
    "appmpemail", "appjipmp", "social_controller", "selector", "player_controller", "player_timetable_scene",
    "flow_controller", "mission_triggerer_a", "mission_triggerer_b", "mission_triggerer_c", "mission_triggerer_d",
    "mission_stat_watcher", "randomchar_controller", "ambient_controller", "ambient_tonya", "blip_controller",
    "respawn_controller", "save_anywhere", "savegame_bed", "shop_controller", "stats_controller", "taxiservice",
    "vehicle_gen_controller", "family_scene_m", "event_controller", "comms_controller", "context_controller",
    "code_controller", "building_controller", "cheat_controller", "achievement_controller", "pickup_controller",
    "restrictedareas", "replay_controller", "dialogue_handler", "emergencycalllauncher", "emergencycall",
    "freemode", "am_mp_property_int", "net_main", "prologue1", "jason", "lucia",
};

struct State {
    bool started = false;
    std::set<uint32_t> seen;      // script hashes already written in the log
    std::set<uint32_t> kill;      // kill_scripts and "scripts kill"
    std::map<uint32_t, int> ended;  // how many times each was ended (for the log)
    uint64_t upSince = 0, lastList = 0, lastKill = 0;
    int self = -1;                // our own thread
    bool broken = false;          // a native failed: stop touching threads for the session
    bool askList = false;
} g;
respawntrace::Trace g_respawnTrace;
respawnblock::Experiment g_respawnBlock;
bool g_blockUnobservable = false;
int g_blockVisible = -1;

const char* guess(uint32_t h) {
    static std::map<uint32_t, const char*> names;
    if (names.empty())
        for (const char* n : kGuesses) names[joaat(n)] = n;
    auto it = names.find(h);
    return it == names.end() ? nullptr : it->second;
}

// Every running thread: (id, script hash). False if a native threw.
bool walk(std::vector<std::pair<int, uint32_t>>& out, bool* truncated = nullptr) {
    out.clear();
    if (truncated) *truncated = true;
    __try {
        vh::invoke<void>(kResetIter);
        for (int i = 0; i < kMaxThreads; ++i) {
            int id = vh::invoke<int>(kNextIter);
            if (id == 0) { if (truncated) *truncated = false; break; }
            uint32_t h = static_cast<uint32_t>(vh::invoke<int>(kHashOf, id));
            out.emplace_back(id, h);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Read-only signals around a death (clock rate, camera, fades); all guarded, none required. None of them shows the
// death screen itself: they only bound when it may appear.
constexpr uint64_t kGameTimer = 0x582C0998B0981713ull;    // GET_GAME_TIMER
constexpr uint64_t kFadingOut = 0x184772FFFD0C6410ull;    // IS_SCREEN_FADING_OUT
constexpr uint64_t kFadingIn = 0x005D10DBF313339Cull;     // IS_SCREEN_FADING_IN
constexpr uint64_t kFadedOut = 0x20D007B80AB8D37Full;     // IS_SCREEN_FADED_OUT
constexpr uint64_t kPlayerPlaying = 0x93551A734004CA67ull;  // IS_PLAYER_PLAYING(player)
constexpr uint64_t kGameplayCam = 0xB7CB1BED799F158Eull;  // IS_GAMEPLAY_CAM_RENDERING
constexpr uint64_t kRagdoll = 0xA7E3A4AAB81B1688ull;      // IS_PED_RAGDOLL(ped)
constexpr uint64_t kHealth = 0x158C3F087DC97878ull;       // GET_ENTITY_HEALTH(entity)
respawntrace::Clock g_traceClock;
int g_traceSignals = -1;
bool g_traceSignalsOn = false;

bool signalNativesAvailable() {
    __try {
        const uint64_t ids[] = {kGameTimer, kFadingOut, kFadingIn, kFadedOut, kPlayerPlaying, kGameplayCam, kRagdoll, kHealth};
        for (auto id : ids) if (!nativeExists(id)) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

struct Signals {
    bool fadingOut = false, fadingIn = false, fadedOut = false, cam = false;
    bool ped = false, playing = false, ragdoll = false;
    int health = 0;
    int64_t game = 0;
};
bool readSignals(Ped me, bool loading, Signals& s) {
    __try {
        s.game = vh::invoke<int>(kGameTimer);
        if (loading) return true;
        s.fadingOut = vh::invoke<BOOL>(kFadingOut) != 0;
        s.fadingIn = vh::invoke<BOOL>(kFadingIn) != 0;
        s.fadedOut = vh::invoke<BOOL>(kFadedOut) != 0;
        s.cam = vh::invoke<BOOL>(kGameplayCam) != 0;
        s.playing = vh::invoke<BOOL>(kPlayerPlaying, PLAYER::GET_PLAYER_INDEX()) != 0;
        s.ped = me.valid() && ENTITY::DOES_ENTITY_EXIST(me);
        if (s.ped) {
            s.ragdoll = vh::invoke<BOOL>(kRagdoll, me) != 0;
            s.health = vh::invoke<int>(kHealth, me);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

void traceSignals(Ped me, bool loading, uint64_t now, uint64_t elapsed) {
    if (!g_traceSignalsOn) return;
    Signals s;
    if (!readSignals(me, loading, s)) {
        g_traceSignalsOn = false;
        logf("respawn trace: t=%llu ms signal native failed; signals disabled", (unsigned long long)elapsed);
        return;
    }
    auto rate = g_traceClock.feed(now, s.game);
    int mask = static_cast<int>(rate) | (loading ? 8 : 0) | (s.fadingOut ? 16 : 0) | (s.fadingIn ? 32 : 0) |
               (s.fadedOut ? 64 : 0) | (s.cam ? 128 : 0) | (s.playing ? 256 : 0) | (s.ped ? 512 : 0) |
               (s.ragdoll ? 1024 : 0) | (s.health > 0 ? 2048 : 0);
    if (mask == g_traceSignals) return;
    g_traceSignals = mask;
    if (loading) {
        logf("respawn trace: t=%llu ms signals loading clock=%s(%d)", (unsigned long long)elapsed,
             respawntrace::rateName(rate), g_traceClock.permille);
        return;
    }
    logf("respawn trace: t=%llu ms signals clock=%s(%d) fading_out=%d fading_in=%d faded_out=%d gameplay_cam=%d "
         "playing=%d ped=%d ragdoll=%d health=%d",
         (unsigned long long)elapsed, respawntrace::rateName(rate), g_traceClock.permille, (int)s.fadingOut,
         (int)s.fadingIn, (int)s.fadedOut, (int)s.cam, (int)s.playing, (int)s.ped, (int)s.ragdoll, s.ped ? s.health : -1);
}

void traceCommand(const std::vector<std::string>& words, uint64_t now) {
    if (words.size() == 1) {
        g_respawnTrace.start(now);
        g_traceClock.reset();
        g_traceSignals = -1;
        g_traceSignalsOn = signalNativesAvailable();
        logf("respawn trace: started; 120 s maximum, sampling is not continuous; signals %s",
             g_traceSignalsOn ? "on (clock permille = game ms per 1000 ms)" : "unavailable");
        kit::chatLine("respawn trace", "started for 120 s; stop with respawntrace stop", kit::kSun);
    } else if (words.size() == 2 && words[1] == "stop") {
        if (g_respawnTrace.active) logf("respawn trace: stopped by user");
        g_respawnTrace.stop();
        kit::chatLine("respawn trace", "stopped", kit::kSun);
    } else {
        kit::chatLine("respawn trace", "usage: respawntrace [stop]", kit::kSun);
    }
}

void traceStep(Ped me, uint64_t now) {
    if (!g_respawnTrace.due(now)) return;
    // At expiry do not query any native; the missing interval is explicitly reported.
    if (now - g_respawnTrace.startAt >= respawntrace::kDuration) {
        auto d = g_respawnTrace.observe(now, 0, false);
        if (d.gap) logf("respawn trace: unobserved tick gap %llu ms", (unsigned long long)d.gapMs);
        logf("respawn trace: expired at %llu ms", (unsigned long long)d.elapsed);
        return;
    }
    bool valid = me.valid();
    bool loading = DLC::GET_IS_LOADING_SCREEN_ACTIVE();
    bool fadedIn = CAM::IS_SCREEN_FADED_IN();
    bool visible = valid && !loading && fadedIn;
    int life = visible ? (ENTITY::IS_ENTITY_DEAD(me) ? 2 : 1) : 0;
    bool safe = visible && g.upSince && now - g.upSince >= 3000 && !g.broken;
    int state = (valid ? 1 : 0) | (loading ? 2 : 0) | (fadedIn ? 4 : 0) | (life << 3) | (safe ? 32 : 0);
    auto d = g_respawnTrace.observe(now, state, safe);
    if (d.gap) logf("respawn trace: unobserved tick gap %llu ms", (unsigned long long)d.gapMs);
    if (d.changed)
        logf("respawn trace: t=%llu ms ped=%d loading=%d faded_in=%d life=%s", (unsigned long long)d.elapsed,
             (int)valid, (int)loading, (int)fadedIn, life == 2 ? "dead" : life == 1 ? "alive" : "unobservable");
    if (!safe && d.changed)
        logf("respawn trace: t=%llu ms threads unobservable (screen, ped, settling or iterator unavailable)",
             (unsigned long long)d.elapsed);
    if (d.sample) traceSignals(me, loading, now, d.elapsed);
    if (!d.snapshot) return;
    std::vector<std::pair<int, uint32_t>> threads;
    bool truncated = false;
    if (!walk(threads, &truncated)) {
        g.broken = true;
        logf("respawn trace: t=%llu ms thread iterator failed; snapshots disabled", (unsigned long long)d.elapsed);
        return;
    }
    logf("respawn trace: t=%llu ms snapshot count=%zu complete=%d", (unsigned long long)d.elapsed, threads.size(), (int)!truncated);
    for (const auto& [id, hash] : threads)
        logf("respawn trace: thread %d hash=0x%08X", id, hash);
}

bool terminate(int id) {
    __try {
        vh::invoke<void>(kTerminate, id);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

int thisThread() {
    __try { return vh::invoke<int>(kThisThread); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}

// These calls run only on the game's script fiber. A missing native is not a successful no-op.
bool blockNativesAvailable() {
    __try {
        const uint64_t ids[] = {kResetIter, kNextIter, kHashOf, kTerminate, kThisThread,
                                0x6F9A64F38E2B40A7ull, 0x0430B50DC8065BD9ull,
                                0xD1F0E9882BD42914ull, 0x18AFB44582A4E077ull};
        for (auto id : ids) if (!nativeExists(id)) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool blockObservation(Ped me, bool& loading, bool& available, bool& dead, bool& visible) {
    __try {
        loading = DLC::GET_IS_LOADING_SCREEN_ACTIVE() != 0;
        available = !loading && me.valid() && ENTITY::DOES_ENTITY_EXIST(me);
        dead = available && ENTITY::IS_ENTITY_DEAD(me);
        visible = available && CAM::IS_SCREEN_FADED_IN();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

enum class BlockEnd { Ended, Changed, Error };
BlockEnd blockEnd(int id) {
    __try {
        int self = vh::invoke<int>(kThisThread);
        if (self <= 0 || id <= 0 || id == self) return BlockEnd::Error;
        if (static_cast<uint32_t>(vh::invoke<int>(kHashOf, id)) != 0xF024C932u) return BlockEnd::Changed;
        vh::invoke<void>(kTerminate, id);
        return BlockEnd::Ended;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return BlockEnd::Error; }
}

void blockCommand(const std::vector<std::string>& words, uint64_t now) {
    if (words.size() == 2 && words[1] == "stop") {
        g_respawnBlock.stop();
        logf("respawn block: stopped by user");
        kit::chatLine("respawn block", "stopped", kit::kSun);
    } else if (words.size() == 1) {
        if (g.broken || !blockNativesAvailable() || thisThread() <= 0) {
            g_respawnBlock.stop();
            logf("respawn block: refused: iterator or required native unavailable");
            kit::chatLine("respawn block", "refused: required native or iterator unavailable", kit::kWarn);
            return;
        }
        g_respawnBlock.start(now);
        g_blockUnobservable = false;
        g_blockVisible = -1;
        logf("respawn block: armed, 120 s maximum; waits for observed alive-to-dead transition");
        kit::chatLine("respawn block", "armed for one death, max 120 s; stop: respawnblock stop", kit::kWarn);
    } else kit::chatLine("respawn block", "usage: respawnblock [stop]", kit::kWarn);
}

void blockStep(Ped me, uint64_t now) {
    if (!g_respawnBlock.due(now)) return;
    // Deadlines and tick gaps end the experiment without native calls.
    if ((g_respawnBlock.sampled && now - g_respawnBlock.lastSample > respawnblock::kGapMs) ||
        now - g_respawnBlock.started >= respawnblock::kArmMs ||
        (g_respawnBlock.dead && now - g_respawnBlock.deathAt >= respawnblock::kDeathMs)) {
        auto r = g_respawnBlock.observe(now, false, false, false);
        logf("respawn block: stopped, %s", r == respawnblock::Result::Gap ? "unobserved tick gap" : "deadline");
        return;
    }
    bool loading = false, available = false, dead = false, visible = false;
    if (g.broken || !blockObservation(me, loading, available, dead, visible)) {
        g_respawnBlock.stop();
        logf("respawn block: stopped: native or iterator failure");
        return;
    }
    auto r = g_respawnBlock.observe(now, available, dead, visible);
    if (!available && !g_blockUnobservable) logf("respawn block: unobservable while loading or player unavailable");
    if (available && g_blockUnobservable) logf("respawn block: local player observable again");
    g_blockUnobservable = !available;
    if (available && static_cast<int>(visible) != g_blockVisible) {
        g_blockVisible = static_cast<int>(visible);
        logf("respawn block: screen faded_in=%d", g_blockVisible);
    }
    if (r == respawnblock::Result::Recovered) { logf("respawn block: stopped: visible alive for 12 s"); return; }
    if (r == respawnblock::Result::Death || r == respawnblock::Result::DeathScan)
        logf("respawn block: death observed; extra scans only during fade and the 3 s after");
    if (r != respawnblock::Result::Scan && r != respawnblock::Result::DeathScan) return;
    std::vector<std::pair<int, uint32_t>> threads;
    bool truncated = false;
    int self = thisThread();
    if (self <= 0 || !walk(threads, &truncated) || truncated) {
        g_respawnBlock.stop();
        logf("respawn block: stopped: unknown current thread or incomplete iterator");
        return;
    }
    logf("respawn block: scan t=%llu ms count=%zu faded_in=%d",
         (unsigned long long)(now - g_respawnBlock.started), threads.size(), (int)visible);
    for (const auto& [id, hash] : threads) {
        auto target = respawnblock::target(self, id, hash);
        if (target == respawnblock::Target::Ignore) continue;
        if (target == respawnblock::Target::Unsafe) {
            g_respawnBlock.stop();
            logf("respawn block: stopped: unsafe thread identity");
            return;
        }
        BlockEnd result = blockEnd(id);
        if (result == BlockEnd::Error) {
            g_respawnBlock.stop();
            logf("respawn block: stopped: thread check or termination failed");
            return;
        }
        if (result == BlockEnd::Changed) { logf("respawn block: target changed before termination"); continue; }
        logf("respawn block: requested termination of thread %d hash=F024C932", id);
        if (g_respawnBlock.endedOne() == respawnblock::Result::Limit)
            logf("respawn block: stopped: termination limit");
        return;
    }
}

std::string label(uint32_t h) {
    char b[96];
    const char* n = guess(h);
    std::snprintf(b, sizeof b, "0x%08X%s%s%s", h, n ? " (" : "", n ? n : "", n ? "?)" : "");
    return b;
}

void addKills(const std::string& list) {
    size_t at = 0;
    while (at < list.size()) {
        size_t end = list.find_first_of(", ;", at);
        std::string one = list.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (!one.empty()) {
            char* stop = nullptr;
            unsigned long long v = std::strtoull(one.c_str(), &stop, 0);
            if (stop && *stop == 0 && v && v <= 0xFFFFFFFFull) g.kill.insert(static_cast<uint32_t>(v));
            else if (stop && *stop) g.kill.insert(joaat(one.c_str()));  // a name: its hash
        }
        if (end == std::string::npos) break;
        at = end + 1;
    }
}

// "scripts" and "scripts kill <hash or name>" in the chat.
bool command(const std::string& line) {
    std::string l = line[0] == '/' ? line.substr(1) : line;
    if (l == "scripts") { g.askList = true; return true; }
    if (l.rfind("scripts kill ", 0) == 0) {
        size_t before = g.kill.size();
        addKills(l.substr(13));
        kit::chatLine("scripts", g.kill.size() > before ? "ending it now and whenever it comes back" : "not a hash or a name",
                      kit::kSun);
        g.lastKill = 0;
        return true;
    }
    return false;
}

void list(bool toChat) {
    std::vector<std::pair<int, uint32_t>> all;
    if (!walk(all)) {
        g.broken = true;
        logf("game scripts: walking the threads failed (guarded); not tried again");
        return;
    }
    int fresh = 0;
    for (auto& [id, h] : all) {
        bool isNew = g.seen.insert(h).second;
        if (isNew) ++fresh;
        if (isNew || toChat)
            logf("game scripts: thread %d %s%s", id, label(h).c_str(), id == g.self ? " [ours]" : "");
        if (toChat) kit::chatLine("scripts", std::to_string(id) + "  " + label(h) + (id == g.self ? "  ours" : ""), kit::kSun);
    }
    logf("game scripts: %zu running, %d not seen before", all.size(), fresh);
    if (toChat) kit::chatLine("scripts", std::to_string(all.size()) + " running (list in " + g_logName + ")", kit::kSun);
}

void killStep() {
    std::vector<std::pair<int, uint32_t>> all;
    if (!walk(all)) {
        g.broken = true;
        logf("game scripts: walking the threads failed (guarded); not tried again");
        return;
    }
    for (auto& [id, h] : all) {
        if (id == g.self || !g.kill.count(h)) continue;
        bool ok = terminate(id);
        int n = ++g.ended[h];
        if (!ok) {
            g.broken = true;
            logf("game scripts: TERMINATE_THREAD %d %s failed (guarded); not tried again", id, label(h).c_str());
            return;
        }
        if (n <= 3 || n % 50 == 0) logf("game scripts: ended thread %d %s (%d times)", id, label(h).c_str(), n);
    }
}

// Every frame, from tick().
void step(Ped me, uint64_t now) {
    if (!g.started) {
        g.started = true;
        addKills(iniString("kill_scripts", ""));
        if (const char* e = std::getenv("VIMP_KILL_SCRIPTS")) addKills(e);
        g.self = thisThread();
        logf("game scripts: our thread %d; ending %zu script(s) when they run", g.self, g.kill.size());
    }
    blockStep(me, now);
    traceStep(me, now);
    if (g.broken) return;
    bool up = me.valid() && !DLC::GET_IS_LOADING_SCREEN_ACTIVE() && CAM::IS_SCREEN_FADED_IN();
    if (!up) { g.upSince = 0; return; }
    if (!g.upSince) g.upSince = now;
    if (now - g.upSince < 3000) return;
    if (g.askList) { g.askList = false; list(true); g.lastList = now; }
    else if (!g.lastList || now - g.lastList >= 60000) { list(false); g.lastList = now; }
    if (!g.kill.empty() && !g.broken && (!g.lastKill || now - g.lastKill >= 2000)) {
        killStep();
        g.lastKill = now;
    }
}

}  // namespace gamescripts
