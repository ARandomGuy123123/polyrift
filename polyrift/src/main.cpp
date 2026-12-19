// Polyrift server entry point.
//   ./polyrift                      run the game server on http://localhost:3000
//   ./polyrift --help               list every option
//   ./polyrift --selftest 3000      no network: simulate every mode for N ticks and print stats
#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "cli.hpp"
#include "net.hpp"
#include "room.hpp"
#include "tests.hpp"

static volatile std::sig_atomic_t g_stop = 0;
static void onSignal(int) { g_stop = 1; }

static bool fileExists(const std::string& p) { return bool(std::ifstream(p)); }

int main(int argc, char** argv) {
    // Reading the options lives in cli.cpp, where the self-test can check it.
    Options o;
    std::string error;
    switch (parseOptions(argc, argv, o, error)) {
        case ParseResult::Run: break;
        case ParseResult::Help: printUsage(argv[0]); return 0;
        case ParseResult::Usage: printUsage(argv[0]); return 1;
        case ParseResult::Error: std::fprintf(stderr, "%s\n", error.c_str()); return 1;
    }
    applyRoomDefaults(o);
    int port = o.port;
    const bool portGiven = o.portGiven;
    std::string publicDir = o.publicDir;
    const std::string& bindAddr = o.bindAddr;
    const int selftest = o.selftest, startLevel = o.startLevel, bots = o.bots, maxPlayers = o.maxPlayers, maxPerIp = o.maxPerIp;
    const int freeLevel = o.freeLevel, bossMinutes = o.bossMinutes;
    int arenaMinutes = o.arenaMinutes;
    const bool trustProxy = o.trustProxy, arenaMinutesSet = o.arenaMinutesSet;
    const std::string &devCode = o.devCode, &slotSpec = o.slotSpec, &simMode = o.simMode;
    const double mutations = o.mutations;
    const int simMinutes = o.simMinutes;
    const uint32_t simSeed = o.simSeed;
#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);
#endif
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    buildTankDefs();
    if (selftest > 0) return selfTest(selftest, startLevel);
    if (!simMode.empty()) {
        Room::mutationDefault = mutations;
        return simulate(simMode, simMinutes, simSeed, bots, freeLevel, bossMinutes);
    }

    // The PORT environment variable (hosting services set it) names the port unless --port did.
    // It has to be a whole number from 1 to 65535. Anything else used to be taken as it came:
    // "abc" became port 0, which makes the system pick a port at random, and 99999 wrapped round
    // to another port, while the address printed below was the wrong one either way.
    if (!portGiven)
        if (const char* env = std::getenv("PORT"); env && *env) {
            char* end = nullptr;
            const long v = std::strtol(env, &end, 10);
            while (end && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) end++;
            if (end != env && end && *end == '\0' && v >= 1 && v <= 65535) port = int(v);
            else std::fprintf(stderr, "warning: the PORT environment variable is \"%s\", which is not a port number (1 to 65535). Using port %d instead.\n", env, port);
        }

    // If the client folder isn't in the working directory, look next to the executable
    // (so double-clicking the program or running it from elsewhere still works).
    if (!fileExists(publicDir + "/index.html")) {
        std::string exe = argv[0];
        size_t slash = exe.find_last_of("/\\");
        std::string beside = (slash == std::string::npos ? std::string(".") : exe.substr(0, slash)) + "/public";
        if (fileExists(beside + "/index.html")) publicDir = beside;
        else std::fprintf(stderr, "warning: %s/index.html not found; the web client will not load (use --public DIR)\n", publicDir.c_str());
    }

    std::vector<std::vector<Variant>> slots = parseSlots(slotSpec);
    if (slots.empty()) {
        std::fprintf(stderr, "bad --slots value \"%s\". Example: --slots %s\n", slotSpec.c_str(), DEFAULT_SLOTS);
        return 1;
    }
    // Slots that switch between modes need their games to end now and then, so unless told otherwise
    // the modes with no ending of their own (FFA, Maze, Teams) restart every 45 minutes.
    bool rotating = false;
    for (const auto& sl : slots)
        if (sl.size() > 1) rotating = true;
    if (rotating && !arenaMinutesSet) arenaMinutes = 45;

    uint32_t seed = uint32_t(std::chrono::system_clock::now().time_since_epoch().count());
    Room::mutationDefault = mutations;  // before the arenas are built, so their first polygons follow it too
    Room::tanksPerAddr = maxPerIp;      // an address has at most this many tanks, waiting ones included (0 = no limit)
    std::map<std::string, std::unique_ptr<Room>> rooms;
    for (size_t i = 0; i < slots.size(); i++) {
        auto r = std::make_unique<Room>(slots[i], seed + uint32_t(i) * 7919u);
        r->slot = std::to_string(i + 1);
        r->startScore = levelScore(startLevel);
        r->maxPlayers = maxPlayers;
        r->freeLevel = freeLevel;
        r->devCode = devCode;
        r->bossEvery = bossMinutes * 60 * TICK_RATE;
        r->closeEvery = arenaMinutes * 60 * TICK_RATE;
        if (bots >= 0) r->setBots(bots);
        rooms[r->slot] = std::move(r);
    }

    net::Server server;
    server.maxPerIp = maxPerIp;
    server.trustProxy = trustProxy;
    for (auto& kv : rooms)
        kv.second->send = [&server](Client& c, const std::string& data, bool binary) {
            if (c.conn) server.send(*static_cast<net::Conn*>(c.conn), data, binary);
        };

    server.onOpen = [&](net::Conn& conn) {
        // WebSocket path selects the slot: /ws/1, /ws/2, ...
        std::string key = conn.path.rfind("/ws/", 0) == 0 ? conn.path.substr(4) : "1";
        auto it = rooms.find(key);
        if (it == rooms.end()) it = rooms.find("1");
        Client* c = new Client();
        c->conn = &conn;
        c->addr = conn.ip;  // (Tag remembers a player who reloads the page by this)
        conn.user = c;
        it->second->addClient(c);
        std::printf("[+] %s joined slot %s, %s (%zu connections)\n", conn.ip.c_str(), it->first.c_str(), it->second->title.c_str(), server.connections());
    };
    server.onMessage = [&](net::Conn& conn, const uint8_t* data, size_t n) {
        Client* c = static_cast<Client*>(conn.user);
        if (c && c->room) c->room->onMessage(*c, data, n);
    };
    server.onClose = [&](net::Conn& conn) {
        Client* c = static_cast<Client*>(conn.user);
        if (!c) return;
        c->conn = nullptr;
        if (c->room) c->room->removeClient(c);
        delete c;
        conn.user = nullptr;
        std::printf("[-] %s left\n", conn.ip.c_str());
    };
    // GET /status: a small JSON summary for uptime monitors and server lists.
    server.onStatus = [&]() {
        int total = 0;
        std::string arenas;
        for (auto& kv : rooms) {
            const int p = kv.second->players(), away = kv.second->away();  // (players counts the tanks waiting for their player too)
            total += p;
            arenas += std::string(arenas.empty() ? "" : ",") + "\"" + kv.first + "\":{\"mode\":\"" + kv.second->key + "\",\"title\":\"" +
                      kv.second->title + "\",\"players\":" + std::to_string(p) +
                      ",\"away\":" + std::to_string(away) +
                      ",\"watching\":" + std::to_string(int(kv.second->clients.size()) - (p - away)) + "}";
        }
        return "{\"players\":" + std::to_string(total) + ",\"connections\":" + std::to_string(server.connections()) +
               ",\"maxPlayersPerArena\":" + std::to_string(maxPlayers) + ",\"arenas\":{" + arenas + "}}";
    };

    if (!server.listen(port, publicDir, bindAddr)) {
        std::fprintf(stderr, "could not listen on %s port %d (port already in use, or bad --bind address?)\n", bindAddr.c_str(), port);
        return 1;
    }
    std::printf("Polyrift server running.  Open http://localhost:%d in a browser.  Ctrl+C stops it.\n", port);
    if (devCode.empty())
        std::printf("Developer tank: off. To use it, start the server with  --dev-code  and a private code of %d characters or more.\n", DEV_CODE_MIN);
    else
        std::printf("Developer tank: on, unlocked by the --dev-code you gave (%d characters).%s\n", int(devCode.size()),
                    trustProxy ? "" : "\n  (Behind a reverse proxy, add --trust-proxy: without it every player shares the proxy's address,"
                                      "\n  and five wrong codes from any of them lock out all of them, you included.)");
    std::fflush(stdout);

    using clock = std::chrono::steady_clock;
    const auto step = std::chrono::microseconds(1000000 / TICK_RATE);
    auto next = clock::now() + step;
    while (!g_stop) {
        auto now = clock::now();
        int waitMs = int(std::chrono::duration_cast<std::chrono::milliseconds>(next - now).count());
        server.poll(std::max(0, waitMs));
        now = clock::now();
        if (now >= next) {
            // Arenas with nobody connected are frozen, so an idle server uses no CPU. An arena where a
            // tank still waits for its player runs on until it is claimed or removed, so a tank left
            // behind in an otherwise empty arena still goes after its minute.
            for (auto& kv : rooms)
                if (!kv.second->clients.empty() || kv.second->away() > 0) kv.second->tick();
            next += step;
            if (now > next + step * 5) next = now + step;  // fell behind: don't try to catch up
            std::fflush(stdout);
        }
    }

    // Clean shutdown: tell everyone, then close. Browsers reconnect on their own once the server is back.
    for (auto& kv : rooms) kv.second->announce("Server is restarting. You will reconnect automatically.");
    server.shutdown();
    std::printf("stopped.\n");
    return 0;
}
