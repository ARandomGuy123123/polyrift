// Polyrift server entry point.
//   ./polyrift                      run the game server on http://localhost:3000
//   ./polyrift --help               list every option
//   ./polyrift --selftest 3000      no network: simulate every mode for N ticks and print stats
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "cli.hpp"
#include "moderation.hpp"
#include "net.hpp"
#include "room.hpp"
#include "tests.hpp"

static volatile std::sig_atomic_t g_stop = 0;
static void onSignal(int) { g_stop = 1; }

static bool fileExists(const std::string& p) { return bool(std::ifstream(p)); }

// --threads: the arenas of one tick are shared out between this many threads (the main one included),
// and the tick ends when every arena has finished. While they tick, what they send is queued (each
// arena has its own queue) and handed to the network afterwards, on the main thread, in arena order.
// Everything else (packets, connections, moderation) stays on the main thread, between ticks.
class TickPool {
public:
    explicit TickPool(int threads) {
        for (int i = 1; i < threads; i++) workers_.emplace_back([this] { loop(); });
    }
    ~TickPool() {
        {
            std::lock_guard<std::mutex> lk(m_);
            stop_ = true;
        }
        wake_.notify_all();
        for (std::thread& t : workers_) t.join();
    }
    void run(const std::vector<Room*>& rooms) {
        {
            std::lock_guard<std::mutex> lk(m_);
            jobs_ = &rooms;
            next_ = 0;
            left_ = rooms.size();
            gen_++;
        }
        wake_.notify_all();
        work();
        std::unique_lock<std::mutex> lk(m_);
        done_.wait(lk, [this] { return left_ == 0; });
        jobs_ = nullptr;
    }

private:
    void work() {
        for (;;) {
            Room* r = nullptr;
            {
                std::lock_guard<std::mutex> lk(m_);
                if (!jobs_ || next_ >= jobs_->size()) return;
                r = (*jobs_)[next_++];
            }
            r->tick();
            std::lock_guard<std::mutex> lk(m_);
            if (--left_ == 0) done_.notify_all();
        }
    }
    void loop() {
        uint64_t seen = 0;
        for (;;) {
            {
                std::unique_lock<std::mutex> lk(m_);
                wake_.wait(lk, [&] { return stop_ || gen_ != seen; });
                if (stop_) return;
                seen = gen_;
            }
            work();
        }
    }
    std::vector<std::thread> workers_;
    std::mutex m_;
    std::condition_variable wake_, done_;
    const std::vector<Room*>* jobs_ = nullptr;
    size_t next_ = 0, left_ = 0;
    uint64_t gen_ = 0;
    bool stop_ = false;
};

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
    if (!applyModeration(o, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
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
    server.joinToken = o.joinToken;
    for (const std::string& p : o.proxyAddresses) {  // (checked by parseOptions)
        uint32_t addr = 0, mask = 0;
        if (net::parseNet(p, addr, mask)) server.proxyNets.emplace_back(addr, mask);
    }
    // The pages that may connect (net.hpp, Server::allowedOrigins): this server's own, the servers of
    // its own server list (a page of one of them plays here when this server is picked in its list),
    // and --allow-origin.
    for (const std::string& a : o.allowOrigins) {
        if (a == "*") { server.anyOrigin = true; continue; }
        std::string site = net::originAuthority(a.find("://") == std::string::npos ? "http://" + a : a);
        if (site.empty()) {
            std::fprintf(stderr, "bad --allow-origin value \"%s\". Example: --allow-origin https://yourgame.example\n", a.c_str());
            return 1;
        }
        server.allowedOrigins.push_back(site);
        server.strictOrigin = true;
    }
    if (std::ifstream list(publicDir + "/servers.json"); list) {
        const std::string text((std::istreambuf_iterator<char>(list)), std::istreambuf_iterator<char>());
        for (size_t at = text.find("\"url\""); at != std::string::npos; at = text.find("\"url\"", at + 5)) {
            size_t q = text.find_first_not_of(" \t\r\n:", at + 5);
            if (q == std::string::npos || text[q] != '"') continue;
            const size_t end = text.find('"', q + 1);
            if (end == std::string::npos) break;
            const std::string url = text.substr(q + 1, end - q - 1);
            std::string site = net::originAuthority(url);
            if (site.empty() && !url.empty()) site = net::originAuthority("http://" + url);  // (the client takes a bare host:port too)
            if (!site.empty()) server.allowedOrigins.push_back(site);
        }
    }
    server.refuse = [](const std::string& ip) { return mod::banned(ip); };
    Room::kickClient = [&server](Client& c) { if (c.conn) server.kick(*static_cast<net::Conn*>(c.conn)); };
    Room::kickAddr = [&server](const std::string& ip) { return server.kickIp(ip); };
    // The changelog for the start screen's "What's new": the CHANGES.md the program was built with,
    // beside the client folder, in the working folder or beside the program.
    {
        std::string exeDir = argv[0];
        const size_t slash = exeDir.find_last_of("/\\");
        exeDir = slash == std::string::npos ? std::string(".") : exeDir.substr(0, slash);
        for (const std::string& p : {publicDir + "/../CHANGES.md", std::string("CHANGES.md"), exeDir + "/CHANGES.md", exeDir + "/../CHANGES.md"})
            if (fileExists(p)) { server.changesFile = p; break; }
    }
    // With --threads, what the arenas send while they tick is queued (one queue an arena) and sent after.
    const int threads = std::clamp(o.threads, 1, int(rooms.size()));
    using Queued = std::tuple<Client*, std::string, bool>;
    std::map<std::string, std::vector<Queued>> outbox;
    std::atomic<bool> queueing{false};
    for (auto& kv : rooms) {
        std::vector<Queued>* box = &outbox[kv.first];
        kv.second->send = [&server, &queueing, box](Client& c, const std::string& data, bool binary) {
            if (queueing.load(std::memory_order_relaxed)) box->emplace_back(&c, data, binary);
            else if (c.conn) server.send(*static_cast<net::Conn*>(c.conn), data, binary);
        };
    }
    std::vector<Room*> roomList;
    for (auto& kv : rooms) roomList.push_back(kv.second.get());
    std::unique_ptr<TickPool> pool;
    if (threads > 1) pool = std::make_unique<TickPool>(threads);

    server.onOpen = [&](net::Conn& conn) {
        // WebSocket path selects the slot: /ws/1, /ws/2, ...
        std::string key = conn.path.rfind("/ws/", 0) == 0 ? conn.path.substr(4) : "1";
        auto it = rooms.find(key);
        if (it == rooms.end()) it = rooms.find("1");
        Client* c = new Client();
        c->conn = &conn;
        c->addr = conn.ip;  // (Tag remembers a player who reloads the page by this)
        c->codesOk = !conn.foreignPage;  // a page of another site may play, but its codes are not looked at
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
               ",\"maxPlayersPerArena\":" + std::to_string(maxPlayers) + ",\"protocol\":" + std::to_string(PROTOCOL_VERSION) +
               ",\"private\":" + (o.joinToken.empty() ? "false" : "true") + ",\"arenas\":{" + arenas + "}}";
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
    if (trustProxy)
        std::printf("Reverse proxy: on. X-Forwarded-For is read only from connections that come from this machine%s; anyone else "
                    "is known by their own address.\n", o.proxyAddresses.empty() ? "" : " or a --proxy-address");
    if (mod::hasTokens()) std::printf("Staff tokens: on. Staff type their token into the start screen's code box, then use $help in chat.\n");
    if (threads > 1) std::printf("Arenas tick on %d threads.\n", threads);
    std::fflush(stdout);

    using clock = std::chrono::steady_clock;
    long long ticks = 0;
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
            // behind in an otherwise empty arena still goes after its minute; a Sandbox that was changed
            // runs on until it has been put back to how it started (Room::sandLeft).
            if (ticks++ % TICK_RATE == 0) Room::globalBoard = Room::buildGlobalBoard();  // (between ticks: the arenas only read it)
            if (!pool) {
                for (auto& kv : rooms)
                    if (kv.second->awake()) kv.second->tick();
            } else {
                std::vector<Room*> busy;
                for (Room* r : roomList)
                    if (r->awake()) busy.push_back(r);
                queueing = true;
                pool->run(busy);
                queueing = false;
                for (auto& kv : outbox) {  // (no connection can have closed meanwhile: that only happens in poll)
                    for (Queued& q : kv.second)
                        if (std::get<0>(q)->conn) server.send(*static_cast<net::Conn*>(std::get<0>(q)->conn), std::get<1>(q), std::get<2>(q));
                    kv.second.clear();
                }
            }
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
