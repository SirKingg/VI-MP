// scripts_test: the client scripts (scripts.cpp) against a real vimp-server, with no game.
//
//   vimp-server --bind 127.0.0.1:7799 --cfg <server.cfg>
//   scripts_test [127.0.0.1:7799] [seconds 12]
//   scripts_test --world-clock-test: offline resource ownership integration, no network.
//
// One client: joins, says HELLO_SCRIPTS, gets the resources and runs their client scripts here,
// with natives answered by stubs (zeros; PlayerPedId a ped, GetEntityCoords a fixed place).
// Prints what the scripts log. Exit code 0 when resources started and no script error happened.
// VIMP_TEST_REMOTE=1: there is also another player, whose copy is made again after 4 s and who leaves after 8 s,
// and the blips the scripts add and remove on it are counted.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <cstdio>
#include <cstring>

#include "main.h"
#include "native_prompts.h"
#include "scripts.h"
#include "voice.h"
#include "wire.h"

#pragma comment(lib, "ws2_32.lib")

using namespace wire;

// ---- native stubs (what ViceHook.dll gives in the game) ----
namespace {
uint64_t g_nativeId = 0;
uint64_t g_cells[16];
int g_nativeCalls = 0;
uint64_t g_pushed[16];
int g_pushedN = 0;
int g_blipsAdded = 0, g_blipsRemoved = 0;
uint64_t g_lastRemoved = 0;
std::vector<char> g_worldCalls;
bool g_releaseOk = true;
}  // namespace

VH_API void nativeInit(uint64_t id) {
    g_nativeId = id;
    g_pushedN = 0;
    ++g_nativeCalls;
}
VH_API void nativePush64(uint64_t v) {
    if (g_pushedN < 16) g_pushed[g_pushedN++] = v;
}
VH_API uint64_t* nativeCall() {
    memset(g_cells, 0, sizeof g_cells);
    if (g_nativeId == 0x04D21127C5AD3A60ull || g_nativeId == 0x6D40C881B2E5A6F3ull ||
        g_nativeId == 0x5E2192A205C1C357ull)
        g_worldCalls.push_back('N');
    if (g_nativeId == 0x6471F11FF69D8A77ull) {  // PLAYER_PED_ID
        g_cells[0] = 0x1111;
        g_cells[1] = 0x2222;
    } else if (g_nativeId == 0xA5AE6BE6FB06821Bull) {  // _UI_PROMPT_REGISTER_BEGIN: a prompt id
        g_cells[0] = 7;
    } else if (g_nativeId == 0x6C660BB25792A0F9ull) {  // GET_ENTITY_COORDS
        float v[4] = {-2349.1f, -5531.3f, 7.0f, 0};
        memcpy(g_cells, v, sizeof v);
    } else if (g_nativeId == 0xD1F0E9882BD42914ull) {  // DOES_ENTITY_EXIST
        g_cells[0] = 1;
    } else if (g_nativeId == 0x2591839EDC08B3D0ull) {  // BLIP_ADD_FOR_ENTITY: a blip handle
        g_cells[0] = 100 + static_cast<uint64_t>(++g_blipsAdded);
    } else if (g_nativeId == 0xB8555AB50D3C3625ull && g_pushedN == 1) {  // REMOVE_BLIP(&blip): read and clear it
        uint64_t* at = reinterpret_cast<uint64_t*>(g_pushed[0]);
        g_lastRemoved = *at;
        *at = 0;
        ++g_blipsRemoved;
    }
    return g_cells;
}
VH_API BOOL nativeExists(uint64_t) { return TRUE; }

namespace {

SOCKET g_s = INVALID_SOCKET;
sockaddr_in g_server{};
int g_id = -1;
RelSend g_tx;
RelRecv g_rx;
std::vector<uint8_t> g_blob;
uint8_t g_blobKind = 0;
int g_errors = 0;
int g_blobs[32] = {};
int g_rels = 0;
int g_prompts = 0;  // prompts the scripts registered (native_prompts saw them)

void send(const Writer& w) {
    sendto(g_s, reinterpret_cast<const char*>(w.b.data()), static_cast<int>(w.b.size()), 0,
           reinterpret_cast<const sockaddr*>(&g_server), sizeof g_server);
}

void sendBlob(uint8_t kind, const std::vector<uint8_t>& body) {
    size_t off = 0;
    do {
        size_t n = std::min(kMaxData, body.size() - off);
        Item it;
        it.kind = ITEM_BLOB;
        it.blobKind = kind;
        it.more = off + n < body.size() ? 1 : 0;
        it.data.assign(body.begin() + off, body.begin() + off + n);
        g_tx.push(it);
        off += n;
    } while (off < body.size());
}

void receive() {
    uint8_t buf[1500];
    for (;;) {
        int n = recv(g_s, reinterpret_cast<char*>(buf), sizeof buf, 0);
        if (n < 3) break;
        Reader r{buf + 3, static_cast<size_t>(n - 3)};
        switch (buf[2]) {
        case WELCOME: {
            uint16_t got = r.get<uint16_t>();
            if (r.ok && g_id < 0) {
                g_id = got;
                printf("welcome, id %d\n", g_id);
                sendBlob(14, {});  // HELLO_LATENT
                sendBlob(1, {});   // HELLO_SCRIPTS
            }
            break;
        }
        case REFUSE:
            printf("refused: %s\n", r.str().c_str());
            exit(2);
        case REL: {
            uint32_t sq = r.get<uint32_t>();
            Item it = r.item();
            ++g_rels;
            if (!r.ok) { printf("bad REL item kind %u\n", it.kind); break; }
            for (const Item& got : g_rx.onRel(sq, std::move(it))) {
                if (got.kind != ITEM_BLOB) continue;
                if (g_blobKind != got.blobKind) {
                    g_blob.clear();
                    g_blobKind = got.blobKind;
                }
                g_blob.insert(g_blob.end(), got.data.begin(), got.data.end());
                if (!got.more) {
                    std::vector<uint8_t> body;
                    body.swap(g_blob);
                    g_blobKind = 0;
                    if (got.blobKind < 32) ++g_blobs[got.blobKind];
                    scripts::onBlob(got.blobKind, body);
                }
            }
            break;
        }
        case ACK: {
            uint32_t upto = r.get<uint32_t>(), mask = r.get<uint32_t>();
            if (r.ok) g_tx.onAck(upto, mask);
            break;
        }
        default: break;
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    // Offline integration through the real Lua/native dispatcher: no socket, server, or game.
    if (argc > 1 && std::string(argv[1]) == "--world-clock-test") {
        scripts::Env env;
        env.log = [](const char* line) { printf("%s\n", line); };
        env.releaseWorldClock = []() { g_worldCalls.push_back('R'); return g_releaseOk; };
        scripts::init(env, "");
        auto put = [](std::vector<uint8_t>& b, const std::string& s) {
            b.push_back(static_cast<uint8_t>(s.size()));
            b.push_back(static_cast<uint8_t>(s.size() >> 8));
            b.insert(b.end(), s.begin(), s.end());
        };
        std::vector<uint8_t> rejectedFile;
        put(rejectedFile, "clock_rejected"); put(rejectedFile, "client.lua");
        const std::string rejectedSource =
            "assert(not pcall(Citizen.InvokeNative, {}, true))\n"
            "assert(not pcall(Citizen.InvokeNative, 0, true))\n";
        rejectedFile.insert(rejectedFile.end(), rejectedSource.begin(), rejectedSource.end());
        scripts::onBlob(3, rejectedFile);
        std::vector<uint8_t> rejectedStart;
        put(rejectedStart, "clock_rejected"); put(rejectedStart, "client.lua");
        scripts::onBlob(4, rejectedStart);
        bool rejectedUntouched = scripts::lastError().empty() && g_worldCalls.empty() &&
                                 scripts::worldTouchedAgoMs() == UINT64_MAX;
        std::vector<uint8_t> file;
        put(file, "clock_test"); put(file, "client.lua");
        const std::string source =
            "SetClockTime(2, 26, 0, false)\n"
            "PauseClock(true, false)\n"
            "Citizen.InvokeNative(0x04D21127C5AD3A60, 3, 0, 0, false)\n"
            "SetCurrWeatherState(1, 2, 0.5, true)\n"
            "RegisterCommand('clock_coerce', function() SetClockTime({}, nil, false, nil) end, false)\n"
            "RegisterCommand('clock_fail', function() PauseClock(true, false) end, false)\n";
        file.insert(file.end(), source.begin(), source.end());
        scripts::onBlob(3, file);  // KIND_FILE
        std::vector<uint8_t> start;
        put(start, "clock_test"); put(start, "client.lua");
        scripts::onBlob(4, start);  // KIND_START
        bool ordered = scripts::running() == 2 && scripts::lastError().empty() &&
                       g_worldCalls == std::vector<char>{'R','N','R','N','R','N','R','N'} &&
                       scripts::worldTouchedAgoMs() < 10000;
        g_worldCalls.clear();
        bool coerced = scripts::command("clock_coerce") && scripts::lastError().empty() &&
                       g_worldCalls == std::vector<char>{'R','N'} && g_pushedN == 4 &&
                       g_pushed[0] == 0 && g_pushed[1] == 0 && g_pushed[2] == 0 && g_pushed[3] == 0 &&
                       scripts::worldTouchedAgoMs() < 10000;
        g_worldCalls.clear();
        g_releaseOk = false;
        bool handled = scripts::command("clock_fail");
        bool failedSafely = handled && g_worldCalls == std::vector<char>{'R'} &&
                            scripts::lastError().find("world clock release failed") != std::string::npos;
        printf("%s rejected Lua native id leaves clock ownership and yield window untouched\n",
               rejectedUntouched ? "ok" : "FAIL");
        printf("%s known-native argument coercion still calls the native and takes ownership\n",
               coerced ? "ok" : "FAIL");
        printf("%s release precedes named, hash, pause and weather natives\n", ordered ? "ok" : "FAIL");
        printf("%s failed release prevents native and reports script error\n", failedSafely ? "ok" : "FAIL");
        scripts::reset();
        return rejectedUntouched && coerced && ordered && failedSafely ? 0 : 1;
    }
    std::string addr = argc > 1 ? argv[1] : "127.0.0.1:7799";
    int seconds = argc > 2 ? atoi(argv[2]) : 12;
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    g_s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    u_long nb = 1;
    ioctlsocket(g_s, FIONBIO, &nb);
    g_server.sin_family = AF_INET;
    size_t colon = addr.find(':');
    g_server.sin_port = htons(static_cast<u_short>(atoi(addr.c_str() + colon + 1)));
    inet_pton(AF_INET, addr.substr(0, colon).c_str(), &g_server.sin_addr);

    scripts::Env env;
    env.sendBlob = [](uint8_t kind, const std::vector<uint8_t>& body) { sendBlob(kind, body); };
    env.pending = []() { return g_tx.pending.size(); };
    env.log = [](const char* line) {
        printf("%s\n", line);
        if (strstr(line, "script error")) ++g_errors;
    };
    // No game here: native_prompts stays off, but with debug it says which prompts the scripts registered.
    native_prompts::init(0, 0, [](const char* line) {
        printf("%s\n", line);
        if (strstr(line, " registered by ")) ++g_prompts;
    }, true);
    env.myServerId = []() { return g_id; };
    env.myName = []() { return std::string("scripts_test"); };
    static bool fakeRemote = getenv("VIMP_TEST_REMOTE") != nullptr;
    static uint64_t began = GetTickCount64();
    env.remotes = []() {
        std::vector<scripts::Env::Remote> out;
        uint64_t t = GetTickCount64() - began;
        if (fakeRemote && g_id >= 0 && t < 8000) {
            Entity ped;
            ped.a = t < 4000 ? 0x3333u : 0x4444u;  // the copy is made again: another ped
            ped.b = 1;
            out.push_back({g_id + 1, "Other", ped});
        }
        return out;
    };
    char tmp[MAX_PATH];
    GetTempPathA(MAX_PATH, tmp);
    scripts::init(env, tmp);

    uint64_t start = GetTickCount64(), lastHello = 0, lastPing = 0;
    while (GetTickCount64() - start < static_cast<uint64_t>(seconds) * 1000) {
        uint64_t now = GetTickCount64();
        receive();
        if (g_id < 0 && now - lastHello >= 300) {
            Writer w(HELLO);
            w.put<uint16_t>(kVersion);
            w.str("scripts_test");
            send(w);
            lastHello = now;
        }
        if (now - lastPing >= 1000) {
            Writer w(PING);
            w.put<uint64_t>(now);
            send(w);
            lastPing = now;
        }
        scripts::tick();
        if (g_id >= 0) g_tx.due(now, 32, [](const Writer& w) { send(w); });
        if (g_rx.ackDue) {
            send(g_rx.ack());
            g_rx.ackDue = false;
        }
        static uint64_t lastStat = 0;
        if (now - lastStat >= 1000) {
            lastStat = now;
            printf("t=%llus rel=%d blobs: event %d file %d start %d state %d convar %d latent %d\n", (unsigned long long)((now - start) / 1000),
                   g_rels, g_blobs[2], g_blobs[3], g_blobs[4], g_blobs[6], g_blobs[7], g_blobs[15]);
        }
        Sleep(16);
    }
    {
        const voice::Scripted& v = voice::scripted();
        printf("voice from scripts: %s, channel %d, %zu listened, target %s (%zu channels, %zu players), heard at %.1f m\n",
               v.active ? "set" : "not set", v.channel, v.listens.size(), v.hasTarget ? "set" : "none",
               v.targetChannels.size(), v.targetPlayers.size(), v.proximity);
    }
    send(Writer(BYE));
    printf("resources running: %zu, natives called: %d, script errors: %d, prompts registered: %d\n", scripts::running(), g_nativeCalls,
           g_errors, g_prompts);
    if (fakeRemote)
        printf("blips: %d added, %d removed, last removed %llu\n", g_blipsAdded, g_blipsRemoved, (unsigned long long)g_lastRemoved);
    return scripts::running() > 0 && g_errors == 0 ? 0 : 1;
}
