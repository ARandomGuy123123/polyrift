// The self-test (--selftest N) and the balance simulation (--sim MODE MINUTES). Neither opens a
// socket: they drive Room objects directly, with scripted clients where a check needs a player.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cmath>
#include <limits>
#include <initializer_list>
#include <iterator>
#include <map>
#include <set>
#include <memory>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <filesystem>
#include <fstream>

#include "moderation.hpp"
#include "net.hpp"
#include "room.hpp"
#include "room_internal.hpp"
#include "tests.hpp"

// A folder of this run's own among the system's temporary files: two self-tests at once must not share one.
static std::filesystem::path testFolder(const std::string& name) {
    static const std::string run = std::to_string(std::random_device{}()) + "-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    std::error_code ec;
    return std::filesystem::temp_directory_path(ec) / (name + "-" + run);
}

// Every playable class must be reachable from Basic through the upgrade tree.
static int checkTree() {
    std::vector<char> seen(TANKS.size(), 0);
    std::vector<int> todo{0};
    seen[0] = 1;
    while (!todo.empty()) {
        int i = todo.back();
        todo.pop_back();
        for (int u : TANKS[size_t(i)].upgrades)
            if (!seen[size_t(u)]) { seen[size_t(u)] = 1; todo.push_back(u); }
    }
    int playable = 0, lost = 0;
    for (size_t i = 0; i < TANKS.size(); i++) {
        if (TANKS[i].hidden) continue;
        playable++;
        if (!seen[i]) { lost++; std::printf("UNREACHABLE CLASS: %s\n", TANKS[i].name.c_str()); }
    }
    // Every class except the ramming ones must have something that shoots; a class with nothing
    // usually means a block of definitions was pasted into the wrong place.
    for (const TankDef& d : TANKS) {
        bool armed = !d.turrets.empty();
        for (const GunDef& g : d.guns)
            if (g.type != G_DECOR) armed = true;
        if (!armed && d.ai != AI_RAMMER) { lost++; std::printf("CLASS WITHOUT WEAPONS: %s\n", d.name.c_str()); }
    }
    std::printf("classes: %d playable, %zu computer-controlled, %d unreachable\n", playable, TANKS.size() - size_t(playable), lost);
    return lost;
}

// A slot that keeps switching mode: close the arena again and again and check every restart works.
static int rotationTest(int ticks) {
    std::vector<Variant> every;  // every version the default slots play, in one slot
    for (const auto& sl : parseSlots(DEFAULT_SLOTS)) every.insert(every.end(), sl.begin(), sl.end());
    Room room(every, 4321u);
    room.bossEvery = 300;
    room.send = [](Client&, const std::string&, bool) {};
    Client c;
    room.addClient(&c);
    Rng rng(7);
    std::string seen;
    int rounds = 0;
    for (int t = 0; t < std::max(ticks, 100) * 30 && rounds < 40; t++) {  // (a short --selftest still sees a few restarts)
        if (c.tankId == 0 && t % 30 == 0) {
            const uint8_t spawn[] = {0, 'R', 'o', 't'};
            room.onMessage(c, spawn, sizeof(spawn));
        }
        if (t % 15 == 0) {
            ByteWriter w;
            w.u8(1);
            w.u8(uint32_t(rng.irange(0, 15)) | 16 | 64);
            w.f32(rng.range(-400, 400));
            w.f32(rng.range(-400, 400));
            room.onMessage(c, (const uint8_t*)w.buf.data(), w.buf.size());
        }
        if (!room.closing() && t % 400 == 399) room.closeArena("");
        room.tick();
        if (room.statRounds != rounds) {
            rounds = room.statRounds;
            seen += (seen.empty() ? "" : " > ") + room.key;
        }
    }
    std::printf("slot rotation: %d restarts: %s\n", rounds, seen.c_str());
    room.removeClient(&c);
    if (rounds < 3) std::printf("SLOT ROTATION CHECK FAILED: only %d restarts\n", rounds);
    return rounds >= 3 ? 0 : 1;
}

// --- shared helpers for the scripted checks --------------------------------------------------------
// Every check drives a Room directly, as a browser would over its WebSocket: it builds the same
// binary messages (session.cpp, Room::onMessage) and reads back the text ones it is sent. These are
// the pieces each check used to write again for itself.
namespace {
struct TestEnv {
    std::string prefix;  // starts every failure line, so a log shows at once which check it came from
    int bad = 0;
    std::map<Client*, std::string> inbox;  // the text messages each client was sent (after wire), one per line

    explicit TestEnv(std::string failPrefix = "RULE CHECK FAILED") : prefix(std::move(failPrefix)) {}

    void fail(const std::string& what) {
        std::printf("%s: %s\n", prefix.c_str(), what.c_str());
        bad++;
    }
    bool ok() const { return bad == 0; }

    // Text messages go to inbox; snapshots are dropped. The env must outlive the room.
    void wire(Room& room) {
        room.send = [this](Client& c, const std::string& d, bool binary) { if (!binary) inbox[&c] += d + "\n"; };
    }
    static void mute(Room& room) { room.send = [](Client&, const std::string&, bool) {}; }
    bool has(Client& c, const std::string& part) { return inbox[&c].find(part) != std::string::npos; }
    int occurrences(Client& c, const std::string& part) {
        int n = 0;
        const std::string& text = inbox[&c];
        for (size_t p = text.find(part); p != std::string::npos; p = text.find(part, p + 1)) n++;
        return n;
    }

    // --- messages a client sends (the first byte is the opcode, as in Room::onMessage)
    static void sendRaw(Room& room, Client& c, const std::string& bytes) {
        room.onMessage(c, (const uint8_t*)bytes.data(), bytes.size());
    }
    static void sendOp(Room& room, Client& c, uint8_t op) { room.onMessage(c, &op, 1); }  // 4 keep-alive, 6 dominator key, 7 self-destruct
    static void spawn(Room& room, Client& c, const std::string& name) { sendRaw(room, c, std::string(1, '\0') + name); }  // 0: Play
    static void join(Room& room, Client& c, const std::string& name) {  // connect, then press Play
        room.addClient(&c);
        spawn(room, c, name);
    }
    static void input(Room& room, Client& c, Vec2 aim, uint32_t flags) {  // 1: keys and mouse
        ByteWriter w;
        w.u8(1);
        w.u8(flags);
        w.f32(aim.x);
        w.f32(aim.y);
        sendRaw(room, c, w.buf);
    }
    static void spend(Room& room, Client& c, int stat, int times = 1) {  // 2: one skill point a message
        const uint8_t m[] = {2, uint8_t(stat)};
        for (int i = 0; i < times; i++) room.onMessage(c, m, 2);
    }
    static void upgrade(Room& room, Client& c, int def) {  // 3: take a class by its index
        ByteWriter u;
        u.u8(3);
        u.u16(uint32_t(def));
        sendRaw(room, c, u.buf);
    }
    static void become(Room& room, Client& c, std::initializer_list<const char*> path) {
        for (const char* cls : path) upgrade(room, c, tankIndex(cls));
    }
    static void sand(Room& room, Client& c, uint32_t cmd, uint32_t a, uint32_t b, Vec2 at) {  // 10: a Sandbox panel command
        ByteWriter w;
        w.u8(10); w.u8(cmd); w.u8(a); w.u8(b); w.f32(at.x); w.f32(at.y);
        sendRaw(room, c, w.buf);
    }

    // --- looking at the arena
    static Entity* entity(Room& room, uint32_t id) {  // entities are freed once destroyed, so look them up afresh
        for (Entity* e : room.ents)
            if (e->id == id && !e->dead) return e;
        return nullptr;
    }
    static Entity* tankOf(Room& room, const Client& c) { return c.tankId ? entity(room, c.tankId) : nullptr; }
    static void clearFood(Room& room) {  // no polygons in the way (none grow back: the arena still counts them)
        for (Entity* e : room.ents)
            if (e->kind == K_FOOD) e->dead = true;
    }
    static int drones(Room& room, const Entity* owner) {  // drones that count towards the owner's limit
        int n = 0;
        for (Entity* e : room.ents)
            if (!e->dead && e->hp > 0 && e->kind == K_DRONE && e->owner == owner->id && e->counted) n++;
        return n;
    }
    static int count(Room& room, Kind k, const Entity* owner) {
        int n = 0;
        for (Entity* e : room.ents)
            if (!e->dead && e->hp > 0 && e->kind == k && e->owner == owner->id) n++;
        return n;
    }
};
}  // namespace

// Class data, regeneration and shield, the trap limit, drones kept through a class change and
// starter drones, weaving bullets, and the bounty on the leader.
static int testCoreAndDrones() {
    TestEnv env;
    // --- what destroyed a tank: not something that only scratched it long before
    {
        Room room(M_FFA, 21u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client a, b;
        env.join(room, a, "Ann");
        env.sendRaw(room, a, std::string(1, char(11)) + std::string(TOKEN_BYTES, 'q'));
        env.join(room, b, "Ben");
        room.tick();
        env.clearFood(room);
        Entity *ea = env.tankOf(room, a), *eb = env.tankOf(room, b);
        ea->tank->invuln = eb->tank->invuln = 0;
        Entity crasher, shot;
        crasher.kind = K_FOOD;
        crasher.crasher = true;
        crasher.shape = F_TRIANGLE;
        crasher.team = TEAM_FOOD;
        shot.kind = K_BULLET;
        shot.owner = eb->id;
        shot.team = eb->team;
        room.hurtFor(*ea, 1, &crasher);
        room.removeClient(&b);  // Ben is gone, but one of his bullets is still in the air
        room.tick();
        env.inbox.clear();
        room.hurtFor(*ea, 1e6f, &shot);
        room.tick();
        if (!env.has(a, "\"t\":\"dead\"") || env.has(a, "Crasher")) env.fail("a tank shot down by someone who has gone is not said to be a crasher's");
        env.spawn(room, a, "Ann");
        room.tick();
        if ((ea = env.tankOf(room, a))) {
            ea->tank->invuln = 0;
            room.hurtFor(*ea, 1e6f, &crasher);
        }
        env.inbox.clear();
        room.tick();
        if (!env.has(a, "\"killer\":\"Crasher\"")) env.fail("...and one that a crasher destroyed is");
        // Away, and shot down by a tank that has gone too: told as it was, not as a tank that was waited out.
        env.spawn(room, a, "Ann");
        room.tick();
        const uint32_t id = a.tankId;
        room.removeClient(&a);
        if ((ea = env.entity(room, id))) room.hurtFor(*ea, 1e6f, &shot);
        room.tick();
        Client back;
        room.addClient(&back);
        env.sendRaw(room, back, std::string(1, char(11)) + std::string(TOKEN_BYTES, 'q'));
        if (!env.has(back, "was destroyed while you were away") || env.has(back, "waited a minute")) env.fail("a waiting tank that was shot down is not said to have run out of time");
        room.removeClient(&back);
    }
    // --- class data
    {
        const TankDef& quad = TANKS[size_t(tankIndex("Quadruplex"))];
        bool forward = false;
        for (const GunDef& g : quad.guns) forward = forward || std::fabs(g.ang) < 0.01f;
        if (!forward) env.fail("Quadruplex has a barrel that fires where it aims");
        const TankDef& dual = TANKS[size_t(tankIndex("Dual"))];
        if (dual.guns.size() != 4 || std::fabs(dual.guns[2].delay - dual.guns[0].delay - 0.5f) > 0.01f) env.fail("Dual's two pairs alternate");
        if (std::fabs(dual.guns[0].reload - 1.6f * 1.3f) > 0.01f) env.fail("Dual reloads 1.3 times slower than Hunter");
        if (TANKS[size_t(tankIndex("Smasher"))].statCap != 10 || TANKS[size_t(tankIndex("Spike"))].statCap != 10) env.fail("the Smasher line's stats stop at 10");
        if (TANKS[size_t(tankIndex("Tri-Angle"))].thrust <= 3 || TANKS[size_t(tankIndex("Booster"))].thrust <= 3 ||
            TANKS[size_t(tankIndex("Eagle"))].thrust <= 3 || TANKS[size_t(tankIndex("Basic"))].thrust > 0 || TANKS[size_t(tankIndex("Destroyer"))].thrust > 0)
            env.fail("rear thrusters are recognised (Tri-Angle line)");
        if (TANKS[size_t(tankIndex("Desmos"))].wave == 0 || TANKS[size_t(tankIndex("Desmos"))].waveSym || !TANKS[size_t(tankIndex("Helix"))].waveSym ||
            !TANKS[size_t(tankIndex("Triplex"))].waveSym || TANKS[size_t(tankIndex("Twin"))].wave != 0)
            env.fail("weaving barrels are recognised (Desmos line)");
        const std::pair<const char*, int> styles[] = {{"Smasher", BS_RAMMER}, {"Overlord", BS_DRONES}, {"Hexa-Trapper", BS_TRAPPER}, {"Ranger", BS_SNIPER},
                                                      {"Booster", BS_BRAWLER}, {"Annihilator", BS_HEAVY}, {"Medic", BS_HEALER}, {"Streamliner", BS_SPRAY},
                                                      {"Triplet", BS_BALANCED}};
        for (const auto& s : styles)
            if (TANKS[size_t(tankIndex(s.first))].style != s.second) { std::printf("  (%s)\n", s.first); env.fail("every class gets the bot build that suits it"); }
    }

    // --- regeneration, shield, trap limit, kept drones, starter drones (an empty FFA arena)
    {
        Room::mutationDefault = 0;
        Room room(M_FFA, 31u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        env.wire(room);
        Client reg, sep, ovr, nec;
        env.join(room, reg, "Reg");
        env.join(room, sep, "Sep");
        env.join(room, ovr, "Ovr");
        env.join(room, nec, "Nec");
        room.tick();
        env.clearFood(room);
        Entity *er = env.tankOf(room, reg), *es = env.tankOf(room, sep), *eo = env.tankOf(room, ovr), *en = env.tankOf(room, nec);
        if (!er || !es || !eo || !en) { env.fail("players spawn"); return env.bad; }
        er->pos = {1000, 1000}; es->pos = {4000, 1000}; eo->pos = {1000, 4000}; en->pos = {4000, 4000};
        for (Entity* e : {er, es, eo, en}) e->tank->invuln = 0;

        // Health: 0.025% of the maximum a tick, three times that after ten seconds without damage.
        er->hp = er->maxHp * 0.5f;
        er->tank->lastHurt = room.tickNo;
        float h0 = er->hp;
        for (int t = 0; t < 30; t++) room.tick();
        float perSec = (er->hp - h0) / er->maxHp;
        if (std::fabs(perSec - 0.00025f * 30) > 0.0005f) env.fail("health comes back at 0.75% a second without the Regeneration stat");
        er->tank->lastHurt = room.tickNo - 400;
        h0 = er->hp;
        for (int t = 0; t < 30; t++) room.tick();
        perSec = (er->hp - h0) / er->maxHp;
        if (std::fabs(perSec - 0.00025f * 3 * 30) > 0.001f) env.fail("health comes back three times faster after ten seconds without damage");
        // Shield with Shield Regeneration at 9: nothing for 54 ticks, full about 72 ticks later.
        env.spend(room, reg, S_REGEN, 9);
        if (er->tank->skills[S_REGEN] != 9) env.fail("Shield Regeneration takes nine points");
        er->shield = 0;
        er->tank->lastHurt = room.tickNo;
        for (int t = 0; t < 53; t++) room.tick();
        if (er->shield > 0) env.fail("the shield waits 1.8 seconds before it refills at Shield Regeneration 9");
        for (int t = 0; t < 40; t++) room.tick();
        if (er->shield <= 0 || er->shield >= er->maxShield) env.fail("the shield refills gradually");
        for (int t = 0; t < 40; t++) room.tick();
        if (er->shield < er->maxShield) env.fail("the shield is full about 2.4 seconds after it starts to refill");

        // Septa-Trapper: never more than 45 traps out, however fast it fires.
        env.become(room, sep, {"Trapper", "Tri-Trapper", "Septa-Trapper"});
        env.spend(room, sep, S_RELOAD, 9);
        int most = 0;
        for (int t = 0; t < 12 * TICK_RATE; t++) {
            es->pos = {4000, 1000};
            es->vel = {0, 0};
            env.input(room, sep, {200, 0}, 16);
            room.tick();
            most = std::max(most, env.count(room, K_TRAP, es));
        }
        if (TANKS[size_t(es->tank->def)].name != "Septa-Trapper") env.fail("Tri-Trapper upgrades to Septa-Trapper");
        const int cap = TANKS[size_t(es->tank->def)].maxTraps;
        if (cap != 45 || most > cap || most < cap - 5 || room.statTrapCaps == 0) { std::printf("  (most traps out: %d)\n", most); env.fail("a Septa-Trapper has at most 45 traps out"); }

        // Drones survive a class change, up to the new class's limit.
        env.become(room, ovr, {"Director", "Overseer"});
        for (int t = 0; t < 30 * TICK_RATE && env.drones(room, eo) < 8; t++) { eo->pos = {1000, 4000}; room.tick(); }
        if (env.drones(room, eo) != 8) env.fail("an Overseer builds eight drones");
        env.become(room, ovr, {"Overlord"});
        room.tick();
        if (TANKS[size_t(eo->tank->def)].name != "Overlord" || env.drones(room, eo) != 8 || eo->tank->drones != 8) env.fail("an Overseer keeps its drones when it becomes an Overlord");
        // ...and the Necromancer line starts with a few.
        env.become(room, nec, {"Director", "Underseer"});
        room.tick();
        if (env.drones(room, en) != 0) env.fail("an Underseer starts without drones");
        env.become(room, nec, {"Necromancer"});
        room.tick();
        if (TANKS[size_t(en->tank->def)].name != "Necromancer" || env.drones(room, en) != 4 || en->tank->drones != 4) env.fail("a Necromancer starts with four drones");
        for (Client* c : {&reg, &sep, &ovr, &nec}) room.removeClient(c);
    }

    // --- weaving bullets: aiming off by waveAimFix lands shots that aiming straight at the target misses
    {
        Room::mutationDefault = 0;
        Room room(M_FFA, 36u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        env.wire(room);
        Client des, tgt;
        env.join(room, des, "Des");
        env.join(room, tgt, "Tgt");
        room.tick();
        env.clearFood(room);
        Entity *ed = env.tankOf(room, des), *et = env.tankOf(room, tgt);
        if (!ed || !et) { env.fail("players spawn"); return env.bad; }
        env.become(room, des, {"Desmos"});
        float straight = 0, fixed = 0;
        int landed = 0;
        const float dists[4] = {230, 300, 370, 440};
        for (int pass = 0; pass < 8; pass++) {
            const float dist = dists[pass / 2];
            const bool fix = pass % 2 == 1;
            et->hits.clear();
            for (int t = 0; t < 8 * TICK_RATE; t++) {
                ed->pos = {2000, 2500}; et->pos = {2000 + dist, 2500};
                ed->vel = et->vel = {0, 0};
                et->hp = et->maxHp;
                et->shield = et->maxShield;
                et->size = 10;  // a small target: at full size a tank is wide enough to be grazed by most of the swing
                ed->tank->invuln = et->tank->invuln = 0;
                const float a = fix ? room.waveAimFix(*ed, dist) : 0;
                env.input(room, des, fromAngle(a, dist), t < 6 * TICK_RATE ? 16 : 0);
                room.tick();
            }
            float dealt = 0;
            for (const Entity::Hit& h : et->hits) dealt += h.dmg;
            (fix ? fixed : straight) += dealt;
            if (fix && dealt > 20) landed++;
        }
        if (landed != 4 || fixed < straight * 1.5f) { std::printf("  (aimed straight %.0f, aimed off %.0f, %d of 4 distances)\n", straight, fixed, landed); env.fail("bots allow for the weave of Desmos-line bullets"); }
        room.removeClient(&des);
        room.removeClient(&tgt);
    }

    // --- the bounty on the leader
    {
        Room::mutationDefault = 0;
        Room room(M_FFA, 32u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        env.wire(room);
        Client ann, bea, vic;
        env.join(room, ann, "Ann");
        env.join(room, bea, "Bea");
        env.join(room, vic, "Vic");
        room.tick();
        env.clearFood(room);
        Entity *ea = env.tankOf(room, ann), *eb = env.tankOf(room, bea), *ev = env.tankOf(room, vic);
        if (!ea || !eb || !ev) { env.fail("players spawn"); return env.bad; }
        ev->tank->score += 30000;  // Vic is far ahead (and earned it: the level 45 --start-level gave is free)
        for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
        env.inbox.clear();
        const double a0 = ea->tank->score;
        for (int t = 0; t < 3000 && vic.tankId; t++) {
            ea->pos = {2250, 2500}; eb->pos = {600, 600}; ev->pos = {2500, 2500};
            ea->vel = ev->vel = {0, 0};
            env.input(room, ann, ev->pos - ea->pos, 16);
            room.tick();
        }
        if (vic.tankId) env.fail("the leader is destroyed");
        const double bounty = std::floor(30000 * 0.25);  // a quarter of what the leader earned
        const std::string amount = std::to_string((long long)bounty);
        if (room.statBounties != 1 || !env.has(bea, "Ann claimed the bounty on Vic (+" + amount + ")")) env.fail("destroying the leader pays the bounty and everyone is told");
        if (ea->tank->score - a0 < 12000 + bounty - 5) env.fail("the bounty comes on top of the usual reward");
        if (!env.has(vic, "there was a bounty of " + amount + " on you")) env.fail("the leader's death screen mentions the bounty");
        for (Client* c : {&ann, &bea, &vic}) room.removeClient(c);
    }
    return env.bad;
}

// Domination's Bastion and its ring, a dominator's driver coming back as they left, and the
// bots' plans, builds and dodging at every difficulty.
static int testDominationAndBots() {
    TestEnv env;
    // --- the Bastion Dominator: one in every Domination, and what is fired from outside its ring barely scratches it
    {
        Room room(M_DOM, 61u);
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        env.wire(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity* bas = nullptr;
        std::string kinds;
        for (Entity* e : room.ents)
            if (e->kind == K_TANK && e->tank->role == R_DOM) {
                kinds += TANKS[size_t(e->tank->def)].name[0];
                if (TANKS[size_t(e->tank->def)].armourRing > 0) bas = e;
            }
        std::sort(kinds.begin(), kinds.end());
        if (kinds != "BDGT" || !bas) env.fail("Domination has one dominator of each kind: Bastion, Destroyer, Gunner, Trapper");
        if (!env.tankOf(room, ann)) env.fail("a player spawns in Domination");
        else if (bas) {
            const float ring = TANKS[size_t(bas->tank->def)].armourRing;
            const Vec2 out = (bas->pos - Vec2{room.W / 2, room.H / 2}).norm();  // the side away from the other dominators
            auto volley = [&](float dist) {  // Ann stands this far away and fires at it for five seconds: the health it loses
                for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();  // (let what is still in the air land first)
                bas->hp = bas->maxHp;
                for (int t = 0; t < 5 * TICK_RATE; t++) {
                    Entity* a = env.tankOf(room, ann);
                    if (!a) break;
                    a->pos = bas->pos + out * dist;
                    a->vel = {0, 0};
                    a->hp = a->maxHp;
                    for (auto& g : bas->tank->gunT) g = 10;  // it holds its fire: its shells would meet hers head-on and stop them
                    env.input(room, ann, out * -dist, 16);
                    room.tick();
                }
                return bas->maxHp - bas->hp;
            };
            const float nearLoss = volley(ring - 120), farLoss = volley(ring + 120);
            if (nearLoss < 10) env.fail("a tank inside a Bastion's ring damages it in full");
            if (farLoss <= 0 || farLoss > nearLoss * 0.25f) env.fail("a tank outside a Bastion's ring does a tenth of the damage");
            // its barrel turns as slowly for a player who takes control of it as for the computer
            env.input(room, ann, out * -100.f, 0);
            for (int t = 0; t < 6 * TICK_RATE; t++) {  // (nobody takes a seat while under fire: wait that out)
                for (auto& g : bas->tank->gunT) g = 10;
                room.tick();
            }
            if (Entity* a = env.tankOf(room, ann)) {
                bas->team = a->team;
                bas->hp = bas->maxHp;
                env.sendOp(room, ann, 6);  // the dominator key
                room.tick();
            }
            if (!ann.inDom || bas->tank->client != &ann) env.fail("a player can take control of a Bastion their team holds");
            else {
                const float turn = TANKS[size_t(bas->tank->def)].aimTurn, a0 = bas->angle;
                for (int t = 0; t < 10; t++) {
                    env.input(room, ann, fromAngle(a0 + 2.8f, 300), 0);  // the cursor is almost straight behind it
                    room.tick();
                }
                const float moved = std::fabs(wrapAngle(bas->angle - a0));
                if (moved < turn * 8 || moved > turn * 10.5f) env.fail("a Bastion's barrel turns slowly for a player too");
            }
        }
        room.removeClient(&ann);
    }

    // --- the dominator key in Domination: a dominator stands still, so its driver comes back exactly where
    //     the tank was put away
    {
        Room room(M_DOM, 53u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity* ea = env.tankOf(room, ann);
        Entity* dom = nullptr;
        for (Entity* e : room.ents)
            if (!dom && e->kind == K_TANK && e->tank->role == R_DOM && e->tank->def == tankIndex("Trapper Dominator")) dom = e;
        if (!ea || !dom) { env.fail("Domination has a Trapper Dominator"); return env.bad; }
        dom->team = ea->team;
        const Vec2 left = dom->pos + (dom->pos - Vec2{room.W / 2, room.H / 2}).norm() * 300.f;  // the side away from the other dominators
        ea->tank->invuln = 0;
        ea->pos = left;
        ea->vel = {0, 0};
        ea->hp = ea->maxHp * 0.5f;
        const uint8_t h = 6;  // the dominator key
        env.sendOp(room, ann, h);
        room.tick();
        if (!ann.inDom) env.fail("a player beside a dominator their team holds can control it");
        env.sendOp(room, ann, h);
        room.tick();
        Entity* back = env.tankOf(room, ann);
        if (ann.inDom || !back) env.fail("the key gives the tank back");
        else if ((back->pos - left).len() > 8 || std::fabs(back->hp / back->maxHp - 0.5f) > 0.02f || back->tank->invuln != 0)
            env.fail("a dominator's driver comes back where the tank was put away, as it was");
        // The driver's keys do not stay down on the seat: neither when they let go of it, nor when their connection goes.
        for (int how = 0; how < 2 && back; how++) {
            if (Entity* own = env.tankOf(room, ann)) { own->pos = left; own->tank->lastHurt = -100000; }
            ann.domReadyTick = 0;
            env.sendOp(room, ann, h);
            env.input(room, ann, {200, 0}, 1 | 16 | 32 | 128);  // up, fire, second button, override
            if (!ann.inDom || !dom->tank->alt || !dom->tank->manual) { env.fail("set-up: a driver holding every kind of key"); break; }
            if (how == 0) env.sendOp(room, ann, h);
            else room.removeClient(&ann);
            if (dom->tank->client || dom->tank->fire || dom->tank->alt || dom->tank->manual || dom->tank->move.len2() > 0)
                env.fail(how == 0 ? "a driver who lets go of a seat leaves none of their keys down on it" : "a driver whose connection goes leaves no keys down on the seat");
        }
        if (ann.room) room.removeClient(&ann);
    }

    // --- bots: a plan, a preset build, the class they aimed for
    for (int level = 0; level <= 2; level++) {
        Room::botLevelDefault = level;
        Room room(M_FFA, 33u + uint32_t(level));
        Room::botLevelDefault = 1;
        env.mute(room);
        room.bossEvery = 0;
        Client watcher;
        room.addClient(&watcher);
        for (int t = 0; t < 70 * TICK_RATE; t++) room.tick();
        int bots = 0, built = 0, onGoal = 0, spent = 0;
        for (Entity* e : room.ents) {
            if (e->dead || e->kind != K_TANK || !e->tank->bot || e->tank->level < MAX_LEVEL) continue;
            if (room.tickNo - e->tank->spawnTick < 45 * TICK_RATE) continue;  // not long enough alive to have finished
            bots++;
            const TankData& t = *e->tank;
            if (int(t.ai.level) != level) env.fail("bots play at the level the server asks for");
            int sum = 0;
            for (int s : t.skills) sum += s;
            if (sum == 42 && t.skillPts == 0) spent++;
            if (t.ai.build >= 0) built++;
            if (t.ai.goalDef >= 0 && t.def == t.ai.goalDef) onGoal++;
        }
        if (bots < 1 || spent != bots) env.fail("bots spend all 42 points");  // (how many bots get this far in so short a game is luck, so only "none at all" fails)
        if (level == 0 ? built != 0 : (built != bots || onGoal != bots)) env.fail("normal and hard bots follow a preset build to the class they aimed for; easy bots do not plan");
        if (level == 0 ? room.statDodges != 0 : room.statDodges == 0) env.fail("normal and hard bots dodge bullets; easy bots do not");
        room.removeClient(&watcher);
    }
    return env.bad;
}

// Tag (including a tag kept through a page reload), King of the Hill and Capture the Flag.
static int testArenaModes() {
    TestEnv env;
    // --- Tag: the loser joins the winner's team, and a team that has everyone wins
    {
        Room room(M_TAG, 41u);
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        env.wire(room);
        Client ann, bea;
        env.join(room, ann, "Ann");
        env.join(room, bea, "Bea");
        room.tick();
        env.clearFood(room);
        Entity *ea = env.tankOf(room, ann), *eb = env.tankOf(room, bea);
        if (!ea || !eb || ann.team == bea.team) { env.fail("Tag deals the players onto different teams"); return env.bad; }
        const int annTeam = ann.team;
        for (int t = 0; t < 3000 && bea.tankId; t++) {
            ea->pos = {2250, 2500}; eb->pos = {2500, 2500};
            ea->vel = eb->vel = {0, 0};
            env.input(room, ann, eb->pos - ea->pos, 16);
            room.tick();
        }
        if (bea.tankId || bea.team != annTeam || room.statTagged != 1) env.fail("a tagged tank joins the team that destroyed it");
        if (!env.has(bea, "You were tagged")) env.fail("the death screen says which team the tank joined");
        env.spawn(room, bea, "Bea");
        for (int t = 0; t < 25 * TICK_RATE; t++) room.tick();
        Entity* eb2 = env.tankOf(room, bea);
        if (room.statWins != 1) env.fail("Tag ends when every tank is on one team");
        if (eb2 && eb2->team != annTeam) env.fail("a tagged player respawns on the new team");
        room.removeClient(&ann);
        room.removeClient(&bea);
    }

    // --- Tag: reloading the page is no way out of the team that tagged you
    {
        Room room(M_TAG, 57u);
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        env.wire(room);
        Client ann, bea, cal, dee;
        ann.addr = "10.0.0.1"; bea.addr = "10.0.0.2"; cal.addr = "10.0.0.3"; dee.addr = "10.0.0.4";
        env.join(room, ann, "Ann");
        env.join(room, bea, "Bea");
        env.join(room, cal, "Cal");
        env.join(room, dee, "Dee");
        room.tick();
        env.clearFood(room);
        for (Client* v : {&bea, &cal})  // Ann tags Bea, then Cal
            for (int t = 0; t < 3000 && v->tankId; t++) {
                Entity *ea = env.tankOf(room, ann), *ev = env.tankOf(room, *v);
                if (!ea || !ev) break;
                ea->pos = {2250, 2500}; ev->pos = {2500, 2500};
                ea->vel = ev->vel = {0, 0};
                ea->tank->invuln = ev->tank->invuln = 0;
                ea->hp = ea->maxHp;
                env.input(room, ann, ev->pos - ea->pos, 16);
                room.tick();
            }
        if (bea.team != ann.team || cal.team != ann.team || dee.team == ann.team) { env.fail("Ann tags two of the three others"); }
        room.removeClient(&bea);  // Bea reloads the page: the old connection goes, a new one comes from the same address
        Client bea2, eve;
        bea2.addr = "10.0.0.2";
        env.join(room, bea2, "Bea");
        room.tick();
        if (bea2.team != ann.team) { std::printf("  (team %d, Ann's is %d)\n", bea2.team, ann.team); env.fail("a tagged player who reloads the page is still on the team that tagged them"); }
        eve.addr = "10.0.0.5";   // a newcomer from another address is dealt the smallest team as before
        env.join(room, eve, "Eve");
        room.tick();
        if (eve.team == ann.team) env.fail("a new player in Tag joins the smallest team");
        for (Client* c : {&ann, &bea2, &cal, &dee, &eve}) room.removeClient(c);
    }

    // --- King of the Hill: a team alone on the hill scores once a second
    {
        Room room(M_KOTH, 42u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity* ea = env.tankOf(room, ann);
        if (!ea) { env.fail("players spawn"); return env.bad; }
        ea->tank->invuln = 0;
        for (int t = 0; t < (KOTH_GOAL + 3) * TICK_RATE && room.statWins == 0; t++) {
            ea->pos = {room.W / 2, room.H / 2};
            ea->vel = {0, 0};
            ea->hp = ea->maxHp;
            room.tick();
        }
        if (room.statWins != 1 || room.summary().find("hill " + std::to_string(ann.team == 0 ? KOTH_GOAL : 0) + ":" + std::to_string(ann.team == 1 ? KOTH_GOAL : 0)) == std::string::npos)
            env.fail("holding the hill alone for 150 seconds wins King of the Hill");
        room.removeClient(&ann);
    }

    // --- Capture the Flag: take it, carry it home, score
    {
        Room room(M_CTF, 43u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity* ea = env.tankOf(room, ann);
        if (!ea) { env.fail("players spawn"); return env.bad; }
        ea->tank->invuln = 0;
        const Vec2 own{room.W * (ann.team ? 0.8f : 0.2f), room.H / 2}, theirs{room.W * (ann.team ? 0.2f : 0.8f), room.H / 2};
        for (int cap = 0; cap < CTF_GOAL; cap++) {
            ea->pos = theirs;
            for (int t = 0; t < 3; t++) { ea->hp = ea->maxHp; room.tick(); }
            if (room.statFlagGrabs != cap + 1) env.fail("touching the enemy flag picks it up");
            ea->pos = own;
            for (int t = 0; t < 3; t++) { ea->hp = ea->maxHp; room.tick(); }
            if (room.statFlagCaps != cap + 1) env.fail("carrying the flag to your own stand captures it");
        }
        if (room.statWins != 1) env.fail("three captures win Capture the Flag");
        if (!env.has(ann, "\"ctf\":{\"score\":[")) env.fail("the flag state is sent to the players");
        room.removeClient(&ann);
    }
    return env.bad;
}

// Siege: the map, gates as doors, strict order, the clock and overtime, spawns that follow the
// front, the dominator key, and respawn waves.
static int testSiege() {
    TestEnv env;
    // --- Siege: the hand-drawn map, gates that are doors for the defenders, strict order, the
    //     clock with its cap and overtime, spawns that follow the front, and the dominator key
    {
        // One Siege arena with no bots: Ann attacks (Blue), Bob defends (Green).
        struct Siege {
            Room room;
            Client ann, bob;
            std::vector<Entity*> doms;  // the gates in the order they fall, then the Citadel
            explicit Siege(uint32_t seed) : room(M_SIEGE, seed) {
                room.setBots(0);
                room.bossEvery = 0;
            }
        };
        auto open = [&](Siege& g, bool dev) {
            env.wire(g.room);
            g.room.addClient(&g.ann);
            g.ann.dev = dev;  // a developer may take any class: the door check needs the biggest and the fastest
            env.spawn(g.room, g.ann, "Ann");
            g.room.tick();
            env.join(g.room, g.bob, "Bob");
            g.room.tick();
            for (Entity* e : g.room.ents)
                if (e->kind == K_TANK && e->tank->role == R_DOM) g.doms.push_back(e);
            std::sort(g.doms.begin(), g.doms.end(), [](Entity* x, Entity* y) { return x->tank->dom < y->tank->dom; });
            return g.doms.size() >= 2 && env.tankOf(g.room, g.ann) && env.tankOf(g.room, g.bob) && g.ann.team == 0 && g.bob.team == 1;
        };
        auto shut = [&](Siege& g) {
            g.room.removeClient(&g.ann);
            g.room.removeClient(&g.bob);
        };
        auto blueDestroys = [&](Siege& g, Entity* d) {
            d->lastHitTeam = 0;
            d->lastHitTick = g.room.tickNo;
            d->hp = 0;
            g.room.tick();
        };
        auto respawn = [&](Siege& g, Client& c) -> Entity* {  // destroy the client's tank and let it come back
            if (Entity* e = env.tankOf(g.room, c)) {
                e->tank->invuln = 0;
                e->hp = 0;
                e->lastHitBy = 0;
                e->lastHitTick = -100000;
            }
            g.room.tick();
            env.spawn(g.room, c, c.name);
            g.room.tick();
            return env.tankOf(g.room, c);
        };
        // The step from a gate's cell to the open cell beside it that lies in `zone` (gate k has zone k in front of it, zone k + 1 behind).
        auto sideOf = [&](Siege& g, Entity* gate, int zone) {
            for (Vec2 d : {Vec2{0, 1}, Vec2{0, -1}, Vec2{1, 0}, Vec2{-1, 0}}) {
                const Vec2 p = gate->pos + d * g.room.gridCell();
                if (!g.room.gridWall(int(p.x / g.room.gridCell()), int(p.y / g.room.gridCell())) && g.room.siegeZoneAt(p) == zone) return d;
            }
            return Vec2{0, 0};
        };
        // Put the client's tank at `from` and hold the stick towards `dir` (optionally firing that way). Returns where it ends up.
        auto drive = [&](Siege& g, Client& c, Vec2 from, Vec2 dir, int ticks, bool fire) {
            Entity* e = env.tankOf(g.room, c);
            if (!e) return Vec2{-1, -1};
            e->pos = from;
            e->vel = {0, 0};
            const uint32_t flags = (dir.y < 0 ? 1u : 0u) | (dir.y > 0 ? 2u : 0u) | (dir.x < 0 ? 4u : 0u) | (dir.x > 0 ? 8u : 0u) | (fire ? 16u : 0u);
            Vec2 at = from;
            for (int t = 0; t < ticks; t++) {
                env.input(g.room, c, dir * 300.f, flags);
                e->tank->invuln = 0;
                e->hp = e->maxHp;  // (a gate's guns and its body would otherwise end the test early)
                g.room.tick();
                e = env.tankOf(g.room, c);
                if (!e) return Vec2{-1, -1};
                at = e->pos;
            }
            env.input(g.room, c, dir * 300.f, 0);
            return at;
        };

        // ---- the map
        {
            Siege g(44u);
            if (!open(g, false)) { env.fail("Siege starts with its dominators and a player on each side"); return env.bad; }
            Room& room = g.room;
            const int gates = int(g.doms.size()) - 1, cols = room.gridCols(), rows = room.gridRows();
            const float cell = room.gridCell();
            Entity* citadel = g.doms.back();
            bool kinds = TANKS[size_t(citadel->tank->def)].name == "Citadel" && gates == 3;
            for (int i = 0; i < gates; i++) {
                const std::string& kind = TANKS[size_t(g.doms[size_t(i)]->tank->def)].name;
                kinds = kinds && (kind == "Gunner Dominator" || kind == "Trapper Dominator") && g.doms[size_t(i)]->size == SIEGE_GATE_SIZE;
            }
            if (!kinds) env.fail("Siege has three gates, each a Gunner or Trapper Dominator that fills its gap, and the Citadel");
            for (size_t i = 0; i < g.doms.size(); i++)
                if (g.doms[i]->team != 1 || g.doms[i]->tank->invincible != (i > 0)) env.fail("at the start every Siege dominator is Green's and only the first gate can be hurt");
            if (cols < 20 || rows < 20 || cell != 200) { env.fail("Siege has a grid of walls"); return env.bad; }
            auto cellOf = [&](Vec2 p) { return std::clamp(int(p.y / cell), 0, rows - 1) * cols + std::clamp(int(p.x / cell), 0, cols - 1); };
            // Flood from one cell over open ground; `blocked` is treated as one more wall.
            auto flood = [&](int from, int blocked) {
                std::vector<uint8_t> seen(size_t(cols * rows), 0);
                std::vector<int> q{from};
                seen[size_t(from)] = 1;
                for (size_t head = 0; head < q.size(); head++) {
                    const int c = q[head], cx = c % cols, cy = c / cols;
                    const int nx[4] = {cx + 1, cx - 1, cx, cx}, ny[4] = {cy, cy, cy + 1, cy - 1};
                    for (int k = 0; k < 4; k++) {
                        if (nx[k] < 0 || ny[k] < 0 || nx[k] >= cols || ny[k] >= rows || room.gridWall(nx[k], ny[k])) continue;
                        const int o = ny[k] * cols + nx[k];
                        if (o == blocked || seen[size_t(o)]) continue;
                        seen[size_t(o)] = 1;
                        q.push_back(o);
                    }
                }
                return seen;
            };
            const int start = cellOf(env.tankOf(room, g.ann)->pos);
            const std::vector<uint8_t> all = flood(start, -1);
            if (!all[size_t(cellOf(citadel->pos))]) env.fail("the Citadel can be reached from Blue's spawn");
            for (int i = 0; i < gates; i++) {
                if (flood(start, cellOf(g.doms[size_t(i)]->pos))[size_t(cellOf(citadel->pos))]) env.fail("every Siege gate is the only way through its wall");
                // The plaza: three rows of open ground, five cells wide, in front of the gate.
                const Vec2 out = sideOf(g, g.doms[size_t(i)], i), across{out.y, out.x};
                bool plaza = out.len2() > 0;
                for (int depth = 1; depth <= 3 && plaza; depth++)
                    for (int w = -2; w <= 2; w++) {
                        const Vec2 p = g.doms[size_t(i)]->pos + (out * float(depth) + across * float(w)) * cell;
                        if (room.siegeZoneAt(p) != i) plaza = false;
                    }
                if (!plaza) env.fail("every Siege gate has an open plaza in front of it");
            }
            std::vector<int> zoneCells(size_t(gates) + 1, 0);
            bool sealed = false;
            for (int c = 0; c < cols * rows; c++) {
                if (room.gridWall(c % cols, c / cols)) continue;
                if (!all[size_t(c)]) sealed = true;
                const int zone = room.siegeZoneAt({(c % cols + 0.5f) * cell, (c / cols + 0.5f) * cell});
                if (zone >= 0 && zone <= gates) zoneCells[size_t(zone)]++;
                else sealed = true;
            }
            if (sealed) env.fail("no part of the Siege map is walled off");
            for (int n : zoneCells)
                if (n < 3 * cols) env.fail("every Siege zone is at least three rows of open ground");
            int bases = 0;
            for (Entity* e : room.ents)
                if (e->kind == K_TANK && e->tank->role == R_PROTECTOR) {  // a protector stands in the middle of its base
                    if (!all[size_t(cellOf(e->pos))] || room.siegeZoneAt(e->pos) != (e->team == 0 ? 0 : gates)) env.fail("the Siege bases are at the two ends of the route");
                    bases |= 1 << e->team;
                }
            if (bases != 3) env.fail("both Siege teams have a base");
            shut(g);
        }

        // ---- doors: a gate stops the attackers and lets the defenders through; a captured gate stops nobody and does not fire
        {
            Siege g(45u);
            if (!open(g, true)) { env.fail("Siege starts with its dominators and a player on each side"); return env.bad; }
            Room& room = g.room;
            Entity* gate = g.doms[0];
            const Vec2 front = sideOf(g, gate, 0), back = sideOf(g, gate, 1);
            size_t biggest = 0;  // the playable class with the biggest body
            for (size_t i = 0; i < TANKS.size(); i++)
                if (!TANKS[i].hidden && TANKS[i].size > TANKS[biggest].size) biggest = i;
            struct Try { std::string cls; bool fire; int stat; float size; };
            const Try tries[] = {{"Developer", false, -1, 0},                 // the biggest body in the game
                                 {TANKS[biggest].name, false, S_MOVE, 0},     // the biggest a player can have, at full speed
                                 {"Booster", true, S_RELOAD, 0},              // rear thrusters: the fastest way to arrive
                                 {"Spike", false, S_RELOAD, 0},               // the Smasher line: Engine Acceleration
                                 {"Basic", false, S_MOVE, 8}};                // smaller than any tank: is there a crack beside the gate?
            for (const Try& tr : tries) {
                env.become(room, g.ann, {tr.cls.c_str()});
                if (tr.stat >= 0) env.spend(room, g.ann, tr.stat, 12);
                Entity* ea = env.tankOf(room, g.ann);
                if (!ea || TANKS[size_t(ea->tank->def)].name != tr.cls || ea->tank->level != MAX_LEVEL) { env.fail("a developer can take any class at level 45"); break; }
                if (tr.size > 0) ea->size = tr.size;
                const Vec2 end = drive(g, g.ann, gate->pos + front * 700.f, front * -1.f, 300, tr.fire);  // a long run-up
                const Vec2 rel = end - gate->pos;  // it must still be on the attackers' side of the gate, and outside its body
                if (rel.x * front.x + rel.y * front.y <= 0 || rel.len() < gate->size) {
                    std::printf("      (%s ended at %.0f, %.0f)\n", tr.cls.c_str(), end.x, end.y);
                    env.fail("a Siege gate that still stands stops every attacker");
                }
            }
            if (Entity* ea = env.tankOf(room, g.ann)) ea->pos = {room.W / 2, room.H - 150};  // out of the way
            Vec2 end = drive(g, g.bob, gate->pos + back * 400.f, back * -1.f, 240, false);
            if (room.siegeZoneAt(end) != 0) env.fail("a Siege gate is a door for the defenders");
            end = drive(g, g.bob, end, front * -1.f, 300, false);
            if (room.siegeZoneAt(end) != 1) env.fail("the defenders can come back through their gate");

            const float hpBefore = gate->hp;
            blueDestroys(g, gate);
            if (gate->team != 0 || gate->size != SIEGE_TAKEN_SIZE || !gate->tank->invincible || room.siegeTaken() != 1) env.fail("a gate Blue destroys shrinks and is out of the game");
            if (hpBefore >= gate->maxHp) env.fail("an attacker pressing against the front gate damages it");
            env.become(room, g.ann, {"Basic"});
            end = drive(g, g.ann, gate->pos + front * 400.f, front * -1.f, 240, false);
            if (room.siegeZoneAt(end) != 1) env.fail("a captured gate lets the attackers through");
            end = drive(g, g.bob, gate->pos + back * 400.f, back * -1.f, 240, false);
            if (room.siegeZoneAt(end) != 0) env.fail("a captured gate lets the defenders through");
            // Bob stands right in front of it for a while: a gate that still fired would be shooting at him.
            if (Entity* eb = env.tankOf(room, g.bob)) eb->pos = gate->pos + front * 260.f;
            int shots = 0;
            for (int t = 0; t < 200; t++) {
                if (Entity* eb = env.tankOf(room, g.bob)) { eb->hp = eb->maxHp; eb->tank->invuln = 0; }
                room.tick();
                shots += env.count(room, K_BULLET, gate) + env.count(room, K_TRAP, gate);
            }
            if (shots || gate->tank->fire) env.fail("a captured gate does not fire");
            shut(g);
        }

        // ---- strict order: only the front dominator takes damage, each capture unlocks the next, the Citadel is last
        {
            Siege g(46u);
            if (!open(g, false)) { env.fail("Siege starts with its dominators and a player on each side"); return env.bad; }
            Room& room = g.room;
            const int gates = int(g.doms.size()) - 1;
            Entity* ea = env.tankOf(room, g.ann);
            Entity* citadel = g.doms.back();
            auto press = [&](Entity* d, Vec2 from) {  // Ann leans on a dominator for a second; returns the health it lost
                const float before = d->hp;
                for (int t = 0; t < 30; t++) {
                    ea->pos = d->pos + from * (d->size + ea->size - 4);
                    ea->vel = {0, 0};
                    ea->tank->invuln = 0;
                    ea->hp = ea->maxHp;
                    room.tick();
                }
                return before - d->hp;
            };
            if (press(g.doms[1], sideOf(g, g.doms[1], 1)) != 0 || press(citadel, {1, 0}) != 0) env.fail("a Siege dominator behind the front cannot be damaged");
            // (Only the attackers can damage one at all: a polygon pushed against the front gate does nothing.)
            Entity* rock = nullptr;
            for (Entity* e : room.ents)
                if (e->kind == K_FOOD && !e->crasher && e->size > 14 && e->size < 40) { rock = e; break; }
            if (rock) {
                for (int t = 0; t < 20; t++) {
                    rock->pos = g.doms[0]->pos + sideOf(g, g.doms[0], 0) * (g.doms[0]->size + rock->size - 4);
                    rock->vel = {0, 0};
                    rock->hp = rock->maxHp;
                    room.tick();
                }
                rock->dead = true;
            }
            if (g.doms[0]->hp != g.doms[0]->maxHp) env.fail("only the attackers can damage a Siege dominator");
            if (press(g.doms[0], sideOf(g, g.doms[0], 0)) <= 0) env.fail("the front Siege dominator can be damaged");
            ea->pos = {room.W / 2, room.H - 150};
            g.doms[2]->hp = 0;  // out of order: nothing happens
            room.tick();
            if (g.doms[2]->team != 1 || room.siegeTaken() != 0 || g.doms[2]->hp != g.doms[2]->maxHp) env.fail("Siege dominators fall in order only");
            for (int i = 0; i < gates; i++) {
                blueDestroys(g, g.doms[size_t(i)]);
                bool ok = room.siegeTaken() == i + 1 && room.statWins == 0;
                for (int k = 0; k <= gates; k++) {
                    const bool open = k == i + 1;  // the one that can be hurt now
                    ok = ok && g.doms[size_t(k)]->team == (k <= i ? 0 : 1) && (g.doms[size_t(k)]->tank->invincible != open);
                }
                if (!ok) env.fail("each Siege capture unlocks the next dominator and no other");
                if (env.has(g.ann, "THE CITADEL IS EXPOSED") != (i == gates - 1)) env.fail("the Citadel is exposed when the last gate falls, and announced");
            }
            if (citadel->tank->skills[S_RELOAD] <= 0) env.fail("the exposed Citadel fires faster");
            if (press(citadel, {1, 0}) <= 0) env.fail("the exposed Citadel can be damaged");
            blueDestroys(g, citadel);
            if (room.statWins != 1 || !env.has(g.ann, "BLUE HAS WON THE GAME!")) env.fail("taking the Citadel wins Siege for the attackers");
            shut(g);
        }

        // ---- the clock: add with a cap; no overtime when nobody is attacking
        {
            Siege g(47u);
            if (!open(g, false)) { env.fail("Siege starts with its dominators and a player on each side"); return env.bad; }
            Room& room = g.room;
            if (room.siegeLeft() < SIEGE_TIME - 2 || room.siegeLeft() > SIEGE_TIME) env.fail("the Siege clock starts at SIEGE_TIME");
            blueDestroys(g, g.doms[0]);  // at once: the bonus would take the clock past the cap
            if (room.siegeLeft() != std::min(SIEGE_TIME + SIEGE_BONUS, SIEGE_CAP) && room.siegeLeft() != std::min(SIEGE_TIME + SIEGE_BONUS, SIEGE_CAP) - 1)
                env.fail("a Siege capture adds time, and the clock is capped right after it");
            while (room.siegeLeft() > 40 && room.statWins == 0) room.tick();
            blueDestroys(g, g.doms[1]);  // late: the whole bonus fits under the cap
            if (std::abs(room.siegeLeft() - (40 + SIEGE_BONUS)) > 1 || 40 + SIEGE_BONUS > SIEGE_CAP) env.fail("a late Siege capture adds the whole bonus");
            for (int t = 0; t < (40 + SIEGE_BONUS + 2) * TICK_RATE; t++) room.tick();
            if (room.statWins != 1 || !env.has(g.ann, "GREEN HAS WON THE GAME!") || env.has(g.ann, "OVERTIME")) env.fail("the defenders win Siege when the clock runs out and nobody is attacking");
            shut(g);
        }

        // ---- overtime: it starts at zero while Blue is damaging the objective and ends after SIEGE_GRACE quiet seconds;
        //      a capture in overtime adds time and the game goes on
        for (int capture = 0; capture < 2; capture++) {
            Siege g(48u + uint32_t(capture));
            if (!open(g, false)) { env.fail("Siege starts with its dominators and a player on each side"); return env.bad; }
            Room& room = g.room;
            Entity* ea = env.tankOf(room, g.ann);
            Entity* gate = g.doms[0];
            const Vec2 front = sideOf(g, gate, 0);
            auto lean = [&](int ticks) {  // Ann presses against the gate: her body damages it every tick
                for (int t = 0; t < ticks; t++) {
                    ea->pos = gate->pos + front * (gate->size + ea->size - 4);
                    ea->vel = {0, 0};
                    ea->tank->invuln = 0;
                    ea->hp = ea->maxHp;
                    room.tick();
                }
            };
            ea->pos = {room.W / 2, room.H - 150};
            while (room.siegeLeft() > 2) { ea->hp = ea->maxHp; room.tick(); }
            lean(4 * TICK_RATE);
            if (!room.siegeOvertime() || room.statWins != 0 || room.siegeLeft() != 0 || !env.has(g.ann, "OVERTIME")) env.fail("Siege goes to overtime when the clock runs out while Blue is damaging the objective");
            lean(3 * SIEGE_GRACE * TICK_RATE);
            if (!room.siegeOvertime() || room.statWins != 0) env.fail("Siege overtime lasts while Blue keeps damaging the objective");
            if (capture) {
                blueDestroys(g, gate);
                if (room.siegeOvertime() || room.statWins != 0 || std::abs(room.siegeLeft() - SIEGE_BONUS) > 1 || !env.has(g.ann, "Taken in overtime"))
                    env.fail("a capture in Siege overtime adds time and ends the overtime");
                ea->pos = {room.W / 2, room.H - 150};
                for (int t = 0; t < 2 * SIEGE_GRACE * TICK_RATE; t++) { ea->hp = ea->maxHp; room.tick(); }
                if (room.statWins != 0 || room.siegeTaken() != 1) env.fail("after a capture in overtime the Siege goes on");
            } else {
                ea->pos = {room.W / 2, room.H - 150};  // the attack breaks off
                for (int t = 0; t < (SIEGE_GRACE - 1) * TICK_RATE; t++) { ea->hp = ea->maxHp; room.tick(); }
                if (room.statWins != 0) env.fail("Siege overtime allows SIEGE_GRACE seconds without damage");
                for (int t = 0; t < 2 * TICK_RATE; t++) { ea->hp = ea->maxHp; room.tick(); }
                if (room.statWins != 1 || !env.has(g.ann, "The attack broke off in overtime")) env.fail("Siege overtime ends with a Green win after SIEGE_GRACE quiet seconds");
            }
            shut(g);
        }

        // ---- spawns follow the front, and the dominator key
        {
            Siege g(50u);
            if (!open(g, false)) { env.fail("Siege starts with its dominators and a player on each side"); return env.bad; }
            Room& room = g.room;
            const int gates = int(g.doms.size()) - 1;
            for (int taken = 0; taken <= gates; taken++) {
                if (taken) blueDestroys(g, g.doms[size_t(taken) - 1]);
                for (int round = 0; round < 6; round++) {
                    Entity* ea = respawn(g, g.ann);
                    Entity* eb = respawn(g, g.bob);
                    if (!ea || !eb) { env.fail("Siege players can respawn"); break; }
                    if (room.siegeZoneAt(ea->pos) != taken) env.fail("Siege attackers respawn in the zone behind the last gate they took");
                    if (room.siegeZoneAt(eb->pos) != std::min(taken + 1, gates)) env.fail("Siege defenders respawn one zone behind the front");
                    const Entity* frontDom = g.doms[size_t(taken)];
                    if ((eb->pos - frontDom->pos).len() < 1200 || (ea->pos - frontDom->pos).len() < 1200) env.fail("nobody respawns right at the Siege front");
                    if (ea->tank->invuln <= 0 || eb->tank->invuln <= 0) env.fail("Siege respawns are spawn-protected like any other");
                }
                if (taken == 1) {  // the dominator key: not for a gate the attackers took; the defenders still man their own
                    const uint8_t h = 6;  // the dominator key
                    if (Entity* ea = env.tankOf(room, g.ann)) ea->pos = g.doms[0]->pos + Vec2{0, 150};
                    env.sendOp(room, g.ann, h);
                    room.tick();
                    if (g.ann.inDom || !env.tankOf(room, g.ann) || env.tankOf(room, g.ann)->tank->role != R_PLAYER || g.doms[0]->tank->client) env.fail("H does nothing on a captured Siege gate");
                    if (Entity* eb = env.tankOf(room, g.bob)) eb->pos = g.doms[1]->pos + Vec2{1600, -300};  // open ground, far from every dominator
                    env.sendOp(room, g.bob, h);
                    room.tick();
                    if (g.bob.inDom) env.fail("the dominator key only works beside a dominator");
                    const Vec2 beside = g.doms[1]->pos + Vec2{0, -260};
                    if (Entity* eb = env.tankOf(room, g.bob)) eb->pos = beside;
                    env.sendOp(room, g.bob, h);
                    room.tick();
                    if (!g.bob.inDom) env.fail("Siege defenders can still control their own dominators");
                    env.sendOp(room, g.bob, h);
                    room.tick();
                    Entity* back = env.tankOf(room, g.bob);
                    if (g.bob.inDom || !back) env.fail("a Siege defender gets their tank back when they leave a dominator");
                    else if ((back->pos - beside).len() > 40 || back->tank->invuln > 0) env.fail("the tank comes back where it was put away, without spawn protection");
                }
            }
            if (!env.has(g.ann, "\"siege\":{\"left\":") || !env.has(g.ann, "\"ot\":0")) env.fail("the Siege clock and stage are sent to the players");
            shut(g);
        }

        // ---- respawn waves (off unless Room::siegeWave is set): attackers that die come back together
        {
            Siege g(51u);
            if (!open(g, false)) { env.fail("Siege starts with its dominators and a player on each side"); return env.bad; }
            Room& room = g.room;
            room.siegeWave = 8;
            for (int t = 0; t < 40; t++) room.tick();
            Entity* ea = respawn(g, g.ann);
            Entity* eb = respawn(g, g.bob);
            if (ea || !eb) env.fail("with Siege respawn waves on, a defender comes back at once and an attacker waits");
            int waited = 0;
            while (!env.tankOf(room, g.ann) && waited < 20 * TICK_RATE) { room.tick(); waited++; }
            if (!env.tankOf(room, g.ann) || room.tickNo % (8 * TICK_RATE) != 0) env.fail("Siege attackers come back together when the wave is due");
            shut(g);
        }
    }
    return env.bad;
}

// Mothership (driving it, the seat's range, leash, cooldown and hand-over), Battle Royale and
// Endless Boss Rush.
static int testMothershipBrEndless() {
    TestEnv env;
    // --- Mothership: driving it with the dominator key; losing it loses the game
    {
        Room room(M_MOTHER, 46u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity* ea = env.tankOf(room, ann);
        Entity* ships[2] = {nullptr, nullptr};
        for (Entity* e : room.ents)
            if (e->kind == K_TANK && e->tank->role == R_MOTHER && e->team >= 0 && e->team < 2) ships[e->team] = e;
        if (!ea || !ships[0] || !ships[1]) { env.fail("Mothership mode has one Mothership a team"); return env.bad; }
        if ((ea->pos - ships[ann.team]->pos).len() > 600) env.fail("players spawn beside their Mothership");
        const uint8_t h = 6;  // the dominator key
        env.sendOp(room, ann, h);
        room.tick();
        if (!ann.inDom || ann.tankId != ships[ann.team]->id) env.fail("the dominator key puts a player in their team's Mothership");
        const Vec2 before = ships[ann.team]->pos;
        for (int t = 0; t < 60; t++) { env.input(room, ann, {300, 0}, 2 | 16); room.tick(); }
        if (ships[ann.team]->pos.y - before.y < 20) env.fail("a player can steer the Mothership");
        if (ships[ann.team]->tank->drones < 10) env.fail("the Mothership launches its drones");
        env.sendOp(room, ann, h);
        room.tick();
        if (ann.inDom || !env.tankOf(room, ann) || env.tankOf(room, ann)->tank->role != R_PLAYER) env.fail("the key gives the player their own tank back");
        ships[1 - ann.team]->hp = 0;
        room.tick();
        if (room.statWins != 1) env.fail("destroying the enemy Mothership wins the game");
        room.removeClient(&ann);
    }

    // --- kills from a seat: a player driving the Mothership (or a dominator) earns the kills, assists,
    //     boss kills and bounties made with it, as they earn its score, and keeps them when they leave
    {
        Room room(M_MOTHER, 47u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client cl[6];
        const char* names[6] = {"Ann", "Bob", "Cid", "Dee", "Eve", "Fay"};
        for (int i = 0; i < 6; i++) env.join(room, cl[i], names[i]);
        room.tick();
        Client& ann = cl[0];
        Client* mate = nullptr;
        std::vector<Client*> foes;
        for (int i = 1; i < 6; i++) {
            if (cl[i].team != ann.team) foes.push_back(&cl[i]);
            else if (!mate) mate = &cl[i];
        }
        Entity *ship = nullptr, *empty = nullptr;
        for (Entity* e : room.ents)
            if (e->kind == K_TANK && e->tank->role == R_MOTHER) (e->team == ann.team ? ship : empty) = e;
        // a hit that finishes the target (share 1) or takes that share of what it has left
        auto hit = [&](Entity& target, Entity& by, float share) {
            target.tank->invuln = 0;
            room.hurtFor(target, share >= 1 ? target.hp + target.shield + 1000 : (target.hp + target.shield) * share, &by);
        };
        const uint8_t h = 6;  // the dominator key
        env.sendOp(room, ann, h);
        room.tick();
        if (!mate || foes.size() < 3 || !ship || !empty || !ann.inDom || ann.tankId != ship->id) {
            env.fail("six players in Mothership mode, and one of them driving their Mothership");
        } else {
            // a kill
            hit(*env.tankOf(room, *foes[0]), *ship, 1);
            room.tick();
            if (ann.domKills != 1) env.fail("a kill from the Mothership counts for its driver");
            if (!env.has(ann, "You killed " + foes[0]->name + "'s")) env.fail("the driver of the Mothership is told about their kill");
            if (!env.has(*foes[0], "\"killer\":\"Ann\",\"killerTank\":\"Mothership\"")) env.fail("the death screen names the player driving the Mothership");
            // an assist: the Mothership does 40%, a team-mate finishes the job
            Entity* v = env.tankOf(room, *foes[1]);
            hit(*v, *ship, 0.4f);
            room.tick();
            hit(*v, *env.tankOf(room, *mate), 1);
            room.tick();
            if (ann.domAssists != 1 || !env.has(ann, "You assisted in killing")) env.fail("an assist from the Mothership counts for its driver");
            if (!env.has(*foes[1], "\"helpers\":[\"Ann\"]")) env.fail("the death screen lists the driver of the Mothership among the helpers");
            // the bounty on the leader
            env.tankOf(room, *foes[2])->tank->score = 200000;
            for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();  // (the leader is picked once a second)
            if (Entity* leader = env.tankOf(room, *foes[2])) {
                hit(*leader, *ship, 1);
                room.tick();
            }
            if (!env.has(ann, "Ann claimed the bounty on " + foes[2]->name)) env.fail("destroying the leader from the Mothership pays the bounty");
            // a boss
            room.bossEvery = 40;
            Entity* boss = nullptr;
            for (int t = 0; t < 400 && !boss; t++) {
                room.tick();
                for (Entity* e : room.ents)
                    if (!e->dead && e->hp > 0 && e->kind == K_TANK && e->tank->role == R_BOSS) boss = e;
            }
            room.bossEvery = 0;
            if (boss) {
                hit(*boss, *ship, 1);
                room.tick();
            }
            if (!boss || ann.domBossKills != 1 || !env.has(ann, "Ann has defeated")) env.fail("a boss destroyed from the Mothership counts for its driver");
            // leaving the seat: the tank comes back with what was earned in it
            env.sendOp(room, ann, h);
            room.tick();
            Entity* own = env.tankOf(room, ann);
            if (ann.inDom || !own || own->tank->kills != 2 || own->tank->assists != 1 || own->tank->bossKills != 1)
                env.fail("the kills, assists and boss kills made from the Mothership stay with the player's own tank");
            // unchanged: a Mothership with nobody driving it gets no kill
            if (own) {
                hit(*own, *empty, 1);
                room.tick();
            }
            if (!env.has(ann, "\"killer\":\"" + empty->tank->name + "\",\"killerTank\":\"\"")) env.fail("a Mothership that nobody drives gets no kill");
        }
        for (Client& c : cl) room.removeClient(&c);
    }

    // --- the dominator key is not a repair, a trip home or a seat for life: range, the tank as it
    //     left, a cooldown, skill points for levels gained in the seat, the Mothership's leash, the hand-over
    {
        Room room(M_MOTHER, 52u);
        room.setBots(0);
        room.bossEvery = 0;
        room.freeLevel = 0;
        room.startScore = levelScore(30);
        env.wire(room);
        Client ann, bea, cal;  // Ann and Cal end up on one team, Bea on the other
        env.join(room, ann, "Ann");
        env.join(room, bea, "Bea");
        env.join(room, cal, "Cal");
        room.tick();
        Entity* ship = nullptr;
        for (Entity* e : room.ents)
            if (e->kind == K_TANK && e->tank->role == R_MOTHER && e->team == ann.team) ship = e;
        Entity* ea = env.tankOf(room, ann);
        if (!ship || !ea || !env.tankOf(room, cal) || ann.team != cal.team || ann.team == bea.team) { env.fail("three players make two teams in Mothership mode"); return env.bad; }
        const Vec2 post = ship->pos;
        const uint8_t h = 6;  // the dominator key
        auto pointsOf = [](const Entity* e) { int n = e->tank->skillPts; for (int s : e->tank->skills) n += s; return n; };
        env.spend(room, ann, S_HEALTH, 9);
        ea->tank->invuln = 0;
        ea->tank->lastHurt = room.tickNo - 6 * TICK_RATE;
        ea->pos = post + Vec2{0, SEAT_RANGE + 600};
        env.sendOp(room, ann, h);
        if (ann.inDom) env.fail("the dominator key does nothing far from the seat");
        // Poisoned, burning or leeched: no seat until it wears off. (The tank that came back would have
        // no effects on it, so the key would wipe a lethal dose and cost its owner the kill.)
        {
            Entity* eb = env.tankOf(room, bea);
            if (!eb) { env.fail("Bea has a tank to poison Ann with"); return env.bad; }
            ea->pos = post + Vec2{0, 320};
            ea->vel = {0, 0};
            room.applyFx(*ea, ST_POISON, 1, 2, 1, 0, 0, eb);
            if (!ea->st || !ea->st->dot(room.tickNo)) env.fail("Ann is poisoned for the check");
            env.sendOp(room, ann, h);
            if (ann.inDom || !env.has(ann, "poisoned, burning or leeched")) env.fail("the dominator key is no way out of damage over time");
            for (int t = 0; t < 5 * TICK_RATE && ea->st && ea->st->dot(room.tickNo); t++) {
                ea->pos = post + Vec2{0, 320};
                ea->vel = {0, 0};
                room.tick();
            }
            if (ea->st && ea->st->dot(room.tickNo)) env.fail("a short poison wears off");
        }
        const Vec2 left = post + Vec2{0, 320};
        ea->pos = left;
        ea->hp = ea->maxHp * 0.4f;
        ea->shield = 0;
        env.sendOp(room, ann, h);
        room.tick();
        if (!ann.inDom || ann.tankId != ship->id) { env.fail("the dominator key works beside the seat"); return env.bad; }
        ann.domScore = levelScore(MAX_LEVEL);  // what the Mothership's kills would have earned its driver (Room::addScore)
        // Held hard towards the enemy for 40 seconds, it gets no farther than the leash.
        float far = 0;
        const Vec2 enemyWay{ann.team == 0 ? 1.f : -1.f, 0};
        Entity* ec = env.tankOf(room, cal);
        for (int t = 0; t < 40 * TICK_RATE; t++) {
            env.input(room, ann, enemyWay * 300.f, ann.team == 0 ? 8u : 4u);
            ec->hp = ec->maxHp;  // (Cal waits his turn; no stray polygon ends the check early)
            room.tick();
            far = std::max(far, (ship->pos - post).len());
        }
        if (far < MOTHER_LEASH * 0.8f || far > MOTHER_LEASH + 40) { std::printf("  (it got %.0f from its post)\n", far); env.fail("a player steers the Mothership no farther from its post than the computer does"); }
        // Cal wants the seat: not before Ann has had her minute, then it changes hands.
        ec->tank->invuln = 0;
        ec->tank->lastHurt = -100000;
        ec->pos = ship->pos + Vec2{0, -300};
        env.sendOp(room, cal, h);
        if (cal.inDom || !ann.inDom || !env.has(cal, "You can take over in")) env.fail("an occupied seat cannot be taken before its driver has had their turn");
        while (room.tickNo - ann.domSince < SEAT_TURN * TICK_RATE) {
            ec->pos = ship->pos + Vec2{0, -300};
            ec->vel = {0, 0};
            ec->hp = ec->maxHp;
            room.tick();
        }
        ec->tank->lastHurt = -100000;
        env.sendOp(room, cal, h);
        room.tick();
        Entity* back = env.tankOf(room, ann);
        if (!cal.inDom || ann.inDom || !back || room.statHandovers != 1) { env.fail("a team-mate takes the seat over once its driver has had it for a minute"); return env.bad; }
        if (back->tank->level != MAX_LEVEL || pointsOf(back) != 42 || back->tank->skills[S_HEALTH] != 9) { std::printf("  (level %d, %d points)\n", back->tank->level, pointsOf(back)); env.fail("levels gained in the seat bring their skill points"); }
        const float frac = back->hp / back->maxHp;
        if (frac < 0.38f || frac > 0.46f || back->shield > back->maxShield * 0.2f) { std::printf("  (health %.0f%%)\n", frac * 100); env.fail("the tank comes back with the health and shield it left with"); }
        if (back->tank->invuln != 0) env.fail("the tank comes back without spawn protection");
        if ((back->pos - ship->pos).len() > 600) env.fail("a Mothership's driver comes back beside it");
        back->tank->lastHurt = room.tickNo - 6 * TICK_RATE;
        env.sendOp(room, ann, h);
        if (ann.inDom || !env.has(ann, "again in")) env.fail("the dominator key has a cooldown after leaving a seat");
        for (Client* c : {&ann, &bea, &cal}) room.removeClient(c);
    }

    // --- Battle Royale: a lobby without damage, then no respawns, a closing circle and one winner
    {
        Room room(M_BR, 47u);
        room.bossEvery = 0;
        env.wire(room);
        Client ann;
        env.join(room, ann, "Ann");
        int t = 0;
        for (; t < (BR_LOBBY + 5) * TICK_RATE && !room.battleBegun(); t++) room.tick();
        if (!room.battleBegun() || t < 20 * TICK_RATE) env.fail("the battle begins after the lobby");
        if (room.statKills != 0) env.fail("tanks cannot destroy each other in the Battle Royale lobby");
        if (Entity* ea = env.tankOf(room, ann)) { ea->tank->invuln = 0; ea->hp = 0; }
        room.tick();
        env.inbox.clear();
        env.spawn(room, ann, "Ann");
        room.tick();
        if (ann.tankId || !env.has(ann, "nospawn")) env.fail("nobody respawns once the battle has begun");
        for (t = 0; t < (BR_SHRINK + 30) * TICK_RATE && room.statWins == 0; t++) room.tick();
        if (room.statWins != 1) env.fail("a Battle Royale ends with a winner before the circle has closed");
        int left = 0;
        for (Entity* e : room.ents)
            if (!e->dead && e->hp > 0 && e->kind == K_TANK && e->tank->role == R_PLAYER) left++;
        if (left > 1) env.fail("at most one tank is left when a Battle Royale ends");
        room.removeClient(&ann);
    }
    // ...the lobby does no damage even to two tanks pressed together (bots seldom fight that early), the battle does
    {
        Room room(M_BR, 47u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client ann, bea;
        env.join(room, ann, "Ann");
        env.join(room, bea, "Bea");
        room.tick();
        env.clearFood(room);
        auto pressed = [&](int ticks) {  // what Bea loses with Ann on top of her
            const Entity* b0 = env.tankOf(room, bea);
            const float before = b0 ? b0->hp + b0->shield : 0;
            for (int t = 0; t < ticks; t++) {
                Entity *ea = env.tankOf(room, ann), *eb = env.tankOf(room, bea);
                if (!ea || !eb) return before;  // destroyed
                ea->pos = {room.W / 2, room.H / 2};
                eb->pos = ea->pos + Vec2{20, 0};
                ea->tank->invuln = eb->tank->invuln = 0;
                room.tick();
            }
            const Entity* b1 = env.tankOf(room, bea);
            return b1 ? before - b1->hp - b1->shield : before;
        };
        if (pressed(30) > 0 || room.battleBegun()) env.fail("tanks cannot hurt each other in the Battle Royale lobby");
        for (int t = 0; t < (BR_LOBBY + 5) * TICK_RATE && !room.battleBegun(); t++) room.tick();
        if (!room.battleBegun() || pressed(5) <= 0) env.fail("tanks hurt each other once the battle has begun");
        room.removeClient(&ann);
        room.removeClient(&bea);
    }
    // ...one tank alone waits for a second, however long, and then both get the ten seconds and the notice
    {
        Room room(M_BR, 47u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client ann, bea;
        env.join(room, ann, "Ann");
        env.inbox.clear();
        for (int t = 0; t < (BR_LOBBY + 27) * TICK_RATE; t++) room.tick();
        const int alone = env.occurrences(ann, "The battle begins in 10 seconds");
        env.join(room, bea, "Bea");
        int t = 0, told = -1;
        for (; t < 15 * TICK_RATE && !room.battleBegun(); t++) {
            room.tick();
            if (told < 0 && env.has(bea, "The battle begins in 10 seconds")) told = t;
        }
        if (!room.battleBegun() || told < 0 || std::abs(t - told - 10 * TICK_RATE) > 2 || alone != 1) env.fail("a tank that joins somebody waiting alone gets the ten-second notice, ten seconds before the battle");
        room.removeClient(&ann);
        room.removeClient(&bea);
    }
    // ...and when only bots are there to begin it, whoever watches is told ten seconds before
    {
        Room room(M_BR, 47u);
        room.bossEvery = 0;
        env.wire(room);
        Client visitor;
        env.inbox.clear();
        room.addClient(&visitor);
        int t = 0, told = -1;
        for (; t < 110 * TICK_RATE && !room.battleBegun(); t++) {
            room.tick();
            if (told < 0 && env.has(visitor, "The battle begins in 10 seconds")) told = t;
        }
        if (!room.battleBegun() || told < 0 || std::abs(t - told - 10 * TICK_RATE) > 2) env.fail("the ten-second notice comes ten seconds before a battle of bots");
        room.removeClient(&visitor);
    }

    // --- Endless Boss Rush: wave 21 follows wave 20, and the server keeps the record
    {
        Room room(M_ENDLESS, 48u);
        env.mute(room);
        Client watcher;
        room.addClient(&watcher);
        for (int t = 0; t < 400 * TICK_RATE && room.wave() < 23; t++) {
            if (t % 20 == 0)
                for (Entity* e : room.ents)
                    if (!e->dead && e->kind == K_TANK && e->tank->role == R_BOSS) e->hp = 0;  // every boss falls at once
            room.tick();
        }
        if (room.wave() < 23 || room.bestWave() < 22 || room.statWins != 0) env.fail("Endless Boss Rush goes on past wave 20 and records the waves cleared");
        room.removeClient(&watcher);
    }
    return env.bad;
}

// The Polygon Kings and the Legionary Crasher, and which bosses the waves of Boss Rush and Endless bring.
static int testBossWaves() {
    TestEnv env;
    auto kindOf = [](const std::string& name) -> const BossKind* {
        for (const BossKind& k : BOSS_KINDS)
            if (name == k.name) return &k;
        return nullptr;
    };
    // --- a king for every polygon, in five tiers, each stronger than the one before
    int kings = 0;
    for (const BossKind& k : BOSS_KINDS) {
        kings += k.king ? 1 : 0;
        if (tankIndex(k.name) < 0) env.fail(std::string("every boss has a class (") + k.name + ")");
    }
    if (kings != F_COUNT * KING_TIERS) env.fail("one king for every polygon and tier");
    for (int f = 0; f < F_COUNT; f++) {
        const BossKind* last = nullptr;
        for (int tier = 1; tier <= KING_TIERS; tier++) {
            const std::string name = std::string(FOODS[f].name) + " King " + std::to_string(tier);
            const BossKind* k = kindOf(name);
            if (!k || k->king != tier) { env.fail(name + " exists"); break; }
            if (last && !(k->hp > last->hp && k->size > last->size && k->reward > last->reward && k->body > last->body)) env.fail(name + " is stronger than the tier below it");
            last = k;
        }
    }
    // --- the Legionary Crasher keeps its size and carries every crasher's weapons
    {
        const BossKind* k = kindOf("Legionary Crasher");
        const TankDef& d = TANKS[size_t(std::max(0, tankIndex("Legionary Crasher")))];
        bool type[G_ORBIT + 1] = {false}, missile = false;
        auto look = [&](const std::vector<GunDef>& guns) {
            for (const GunDef& g : guns) { type[g.type] = true; missile = missile || g.sub >= 0; }
        };
        look(d.guns);
        for (const TurretDef& t : d.turrets) look(t.guns);
        if (!k || k->size != 110 || d.shape != SH_TRI || d.size != 3.2f) env.fail("the Legionary Crasher is as big as it was");
        if (!type[G_BULLET] || !type[G_TRAP] || !type[G_SWARM] || !type[G_MINION] || !missile || d.crashers == 0 || !d.charge) env.fail("the Legionary Crasher has every crasher's weapons");
    }
    // What each wave brings, with a full arena (the waves are dealt for the tanks there are). The bosses fall as soon as they have been counted.
    auto deal = [&](Room& room, int waves, const std::function<void(int, const std::vector<std::string>&)>& check) {
        env.mute(room);
        room.setBots(12);
        int seen = 0;
        for (int t = 0; t < waves * 12 * TICK_RATE && seen < waves; t++) {
            room.tick();
            if (room.wave() == seen) continue;
            seen = room.wave();
            room.tick();
            std::vector<std::string> names;
            std::vector<Entity*> bosses;
            for (Entity* e : room.ents)
                if (!e->dead && e->kind == K_TANK && e->tank->role == R_BOSS) bosses.push_back(e);
            for (size_t i = 0; i < bosses.size(); i++) {
                Entity* e = bosses[i];
                for (size_t k = 0; k < i; k++) {
                    if ((e->pos - bosses[k]->pos).len() < e->size + bosses[k]->size - 12) env.fail("no boss of a wave arrives on top of another (wave " + std::to_string(seen) + ")");
                    if (e->tank->name == bosses[k]->tank->name && e->tank->name.compare(0, 5, "Shiny") != 0) env.fail("two bosses at once have two names (" + e->tank->name + ")");
                }
                const BossKind* k = kindOf(TANKS[size_t(e->tank->def)].name);
                const float health = k ? e->maxHp / k->hp : 0;
                if (k && health > 0.3f && !TANKS[size_t(e->tank->def)].minor && std::fabs(e->xp / (k->reward * health) - 1) > 0.02f) env.fail(std::string("a boss is worth as much more as its health (") + k->name + ")");
                names.push_back(TANKS[size_t(e->tank->def)].name);
                e->hp = 0;
            }
            check(seen, names);
        }
        if (seen < waves) env.fail("every wave comes (stopped at " + std::to_string(seen) + ")");
    };
    auto big = [](const std::string& name) {  // a special boss: a terrestrial, a celestial or bigger
        const TankDef& d = TANKS[size_t(tankIndex(name))];
        return name == "Legionary Crasher" || (d.npc == NC_BIG && name != "Riftwarden" && name.find(" King ") == std::string::npos);
    };
    // --- Boss Rush: nothing before its time, nobody twice, and no two games alike
    std::set<std::string> games;
    for (uint32_t seed = 0; seed < 12; seed++) {
        Room room(M_RUSH, 900u + seed);
        std::set<std::string> specials;
        std::string game;
        int bigWaves = 0;
        deal(room, RUSH_WAVES, [&](int w, const std::vector<std::string>& names) {
            int bigs = 0;
            if (names.empty() || names.size() > 11) env.fail("a wave of Boss Rush has one to seven bosses, and perhaps guests or Sentries");
            if (std::all_of(names.begin(), names.end(), [](const std::string& n) { return TANKS[size_t(tankIndex(n))].minor; })) env.fail("no wave of Boss Rush is only Sentries");
            std::vector<std::string> full;  // (wave 1's Sentries may be alike)
            for (const std::string& n : names)
                if (!TANKS[size_t(tankIndex(n))].minor) full.push_back(n);
            if (std::set<std::string>(full.begin(), full.end()).size() != full.size()) env.fail("no two bosses of a Boss Rush wave are alike");
            for (const std::string& n : names) {
                game += n + ",";
                const int tier = kindOf(n) ? kindOf(n)->king : 0;
                const int from[KING_TIERS + 1] = {1, 1, 4, 8, 12, 16};
                if (w < from[tier]) env.fail(n + " does not come in wave " + std::to_string(w));
                if (!big(n)) continue;
                bigs++;
                if (w < 5 || (n == "Legionary Crasher" && w < 12)) env.fail(n + " does not come in wave " + std::to_string(w));
                if (!specials.insert(n).second) env.fail("a special boss comes once a game");
            }
            bigWaves += bigs ? 1 : 0;
            if (bigs > 2 || (w == RUSH_WAVES && bigs != 1)) env.fail("at most two special bosses in a wave, and one in the last");
        });
        if (bigWaves != 8) env.fail("eight waves of a Boss Rush bring a special boss (" + std::to_string(bigWaves) + " did)");
        games.insert(game);
    }
    if (games.size() != 12) env.fail("no two games of Boss Rush are the same");
    // --- The rescue rule: with every sanctuary down, a wave that is cleared wins nothing, and none begins. (The lost
    //     sanctuaries stay lost here: there are no bots to win one back.)
    {
        Room room(M_RUSH, 930u);
        env.mute(room);
        room.setBots(0);
        for (int t = 0; t < 14 * TICK_RATE && room.wave() < 1; t++) room.tick();
        room.tick();
        const int wins = room.statWins;
        auto fell = [&] {  // every boss and every sanctuary, in the same tick
            for (Entity* e : room.ents)
                if (!e->dead && e->kind == K_TANK && (e->tank->role == R_BOSS || (e->tank->role == R_SANCT && e->team == 0))) e->hp = 0;
        };
        fell();
        for (int t = 0; t < 28 * TICK_RATE; t++) room.tick();
        if (room.wave() != 1 || room.closing()) env.fail("no wave begins while every sanctuary is down");
        for (int t = 0; t < 12 * TICK_RATE; t++) room.tick();
        if (room.statWins != wins || room.wave() > 1 || !room.closing()) env.fail("a game without a sanctuary for 30 seconds is lost");
    }
    // --- Maze: the bosses leave their corners and march, whether or not they see somebody on the way
    for (uint32_t seed = 0; seed < 4; seed++) {
        Room room(Variant(M_RUSH, true, seed % 2 == 1), 940u + seed);
        env.mute(room);
        room.setBots(0);
        for (int t = 0; t < 14 * TICK_RATE && room.wave() < 1; t++) room.tick();
        room.tick();
        std::vector<std::pair<uint32_t, Vec2>> from;
        for (Entity* e : room.ents)
            if (e->kind == K_TANK && e->tank->role == R_BOSS && !TANKS[size_t(e->tank->def)].minor) from.push_back({e->id, e->pos});
        int astray = 0;  // ticks in which a boss that floats over the walls does not head straight for the nearest sanctuary
        for (int t = 0; t < 25 * TICK_RATE; t++) {
            room.tick();
            for (const auto& f : from) {
                const Entity* e = room.entity(f.first);
                if (!e || t < TICK_RATE || t > 8 * TICK_RATE) continue;
                Vec2 to;
                for (const Entity* s : room.ents)
                    if (!s->dead && s->kind == K_TANK && s->tank->role == R_SANCT && s->team == 0 && (to.len2() == 0 || (s->pos - e->pos).len2() < to.len2())) to = s->pos - e->pos;
                const Vec2 way = to.norm();
                if (to.len() > 600 && way.x * e->tank->move.x + way.y * e->tank->move.y < 0.98f) astray++;
            }
        }
        if (astray > 0) env.fail("a boss that floats over the walls of a maze keeps one straight course (seed " + std::to_string(seed) + ")");
        for (const auto& f : from)
            if (Entity* e = room.entity(f.first); e && (e->pos - f.second).len() < 500) env.fail("a boss in a maze marches on the sanctuaries (seed " + std::to_string(seed) + ")");
    }
    // --- Maze: the bots find their way. The shortest one often leads past the guns of a bosses' corner; pushed away from
    //     those, a bot was held against a wall there, with nobody in sight, until the game was over.
    {
        Room room(Variant(M_RUSH, true), 159u);
        env.mute(room);
        Client watcher;
        room.addClient(&watcher);
        struct Still { int since = 0, idle = 0; Vec2 at; };
        std::map<uint32_t, Still> bots;
        int held = 0;  // times a bot that had nobody to shoot stayed on one spot for 25 seconds
        for (int t = 0; t < 40000; t++) {
            room.tick();
            if (t % 10) continue;
            for (const Entity* e : room.ents) {
                if (e->dead || e->hp <= 0 || e->kind != K_TANK || !e->tank->bot) continue;
                Still& s = bots[e->id];
                if (!s.since || (e->pos - s.at).len2() > 90 * 90) { s.since = room.tickNo; s.idle = 0; s.at = e->pos; continue; }
                if (!room.entity(e->tank->ai.target)) s.idle++;
                if (room.tickNo - s.since < 25 * TICK_RATE) continue;
                if (s.idle > 60) held++;
                s = {room.tickNo, 0, e->pos};
            }
        }
        if (held > 4) env.fail("bots find their way through the maze of a Boss Rush (" + std::to_string(held) + " times one was stuck)");
        room.removeClient(&watcher);
    }
    // --- a wave is made for the whole team, also when most of it is waiting to respawn
    {
        Room room(M_RUSH, 960u);
        env.mute(room);
        room.setBots(12);
        for (int t = 0; t < 14 * TICK_RATE && room.wave() < 1; t++) {
            int n = 0;
            for (Entity* e : room.ents)
                if (room.tickNo > 9 * TICK_RATE && !e->dead && e->kind == K_TANK && e->tank->role == R_PLAYER && ++n > 2) e->hp = 0;
            room.tick();
        }
        room.tick();
        int lesser = 0;
        for (Entity* e : room.ents) {
            if (e->dead || e->kind != K_TANK || e->tank->role != R_BOSS || TANKS[size_t(e->tank->def)].minor) continue;
            const BossKind* k = kindOf(TANKS[size_t(e->tank->def)].name);
            const float full = k ? k->hp * 0.33f * (0.45f + 0.045f * 12) * std::min(1.f, 6500.f / k->hp) : 0;
            if (k && std::fabs(e->maxHp / full - 1) > 0.01f) env.fail("a wave is as strong as the whole team, whoever is alive");
            lesser++;
        }
        if (lesser != 2) env.fail("a team of twelve meets two bosses in wave 1, whoever is alive");
    }
    // --- the tips of a triangle boss can be shot, and the empty space beside them cannot
    {
        int tried = 0;
        for (uint32_t seed = 0; seed < 40 && tried < 6; seed++) {
            Room room(M_RUSH, 970u + seed);
            env.mute(room);
            room.setBots(2);
            for (int t = 0; t < 14 * TICK_RATE && room.wave() < 1; t++) room.tick();
            room.tick();
            Entity* boss = nullptr;
            Entity* shot = nullptr;
            for (int t = 0; t < 20 * TICK_RATE && !(boss && shot); t++) {
                room.tick();
                boss = shot = nullptr;
                for (Entity* e : room.ents) {
                    if (e->dead) continue;
                    if (e->kind == K_TANK && e->tank->role == R_BOSS && TANKS[size_t(e->tank->def)].shape == SH_TRI && !TANKS[size_t(e->tank->def)].minor) boss = e;
                    if (e->kind == K_BULLET && e->team == 0) shot = e;
                }
            }
            if (!boss || !shot) continue;
            // Somewhere with nobody and nothing else about. The shot stands still beside the boss, out of its circle.
            for (Entity* e : room.ents)
                if (e != boss && e != shot && (e->kind == K_BULLET || e->kind == K_FOOD || e->kind == K_DRONE || e->kind == K_TRAP)) e->hp = 0;
            Vec2 at{room.W / 2, room.H / 2};
            for (float x = 1400; x < room.W - 1400; x += 200) {
                float gap = 1e9f;
                for (Entity* e : room.ents)
                    if (e != boss && e->kind == K_TANK) gap = std::min(gap, (e->pos - Vec2{x, room.H / 2}).len());
                if (gap > 700) { at = {x, room.H / 2}; break; }
            }
            tried++;
            const bool tip = tried % 2 == 1;
            boss->pos = at;
            boss->vel = shot->vel = {};
            boss->hp = boss->maxHp;
            shot->hp = shot->maxHp = 50;
            shot->size = 6;
            shot->pos = at + fromAngle(boss->angle + (tip ? 0.f : TAU / 6), boss->size * 1.3f);
            room.tick();
            if ((boss->hp < boss->maxHp) != tip) env.fail(tip ? "a shot hits the tip of a triangle boss" : "a shot beside a triangle boss misses it");
        }
        if (tried < 6) env.fail("there are triangle bosses to shoot at");
    }
    // --- Endless: the fixed waves up to 20, then anything, twice if it likes
    {
        Room room(M_ENDLESS, 950u);
        int twice = 0, several = 0;
        deal(room, 140, [&](int w, const std::vector<std::string>& names) {
            int bigs = 0;
            for (const std::string& n : names) bigs += big(n) ? 1 : 0;
            if (w <= RUSH_WAVES) {
                const int want = (w == 14) ? 2 : (w % 5 == 0 || w == 8 || w == 12 || w == 17 || w == 19) ? 1 : 0;
                if (bigs != want) env.fail("Endless keeps its big bosses on their waves up to 20 (wave " + std::to_string(w) + ")");
                if (w == 12 && std::find(names.begin(), names.end(), "Legionary Crasher") == names.end()) env.fail("wave 12 of Endless is the Legionary Crasher's");
                if (w == 20 && std::find(names.begin(), names.end(), "Ragnarok") == names.end()) env.fail("wave 20 of Endless is Ragnarok's");
                return;
            }
            if (std::set<std::string>(names.begin(), names.end()).size() != names.size()) twice++;
            if (bigs > 2) several++;
        });
        if (!twice || !several) env.fail("after wave 20 of Endless the same boss can come twice, and many big ones together");
    }
    return env.bad;
}

// The Sandbox (its panel, its host, each player's own bosses, bots and polygon share) and idle
// players being sent back to the start screen.
static int testSandboxAndIdle() {
    TestEnv env;
    // --- Sandbox: free levels, any class, and the panel's commands
    {
        Room room(M_SANDBOX, 49u);
        room.freeLevel = 0;  // even with the level-up key switched off on this server
        env.wire(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity* ea = env.tankOf(room, ann);
        if (!ea) { env.fail("players spawn"); return env.bad; }
        auto cmd = [&](uint32_t c, uint32_t a, uint32_t b, Vec2 at) { env.sand(room, ann, c, a, b, at); };
        env.become(room, ann, {"Annihilator"});
        if (TANKS[size_t(ea->tank->def)].name != "Annihilator") env.fail("a Sandbox player can take any class at any level");
        env.become(room, ann, {"Arena Closer"});
        if (TANKS[size_t(ea->tank->def)].name != "Annihilator") env.fail("computer-controlled classes stay out of reach in the Sandbox");
        for (int t = 0; t < 4 * TICK_RATE; t++) { env.input(room, ann, {100, 0}, 64); room.tick(); }
        if (ea->tank->level != MAX_LEVEL) env.fail("the level-up key always works in the Sandbox");
        cmd(5, 20, 0, {0, 0});
        if (ea->tank->level != 20 || ea->tank->skillPts != 19) env.fail("the Sandbox can set a level");
        const int food0 = room.countKind(K_FOOD);
        cmd(1, F_PENTAGON, T_ALPHA | (MU_SHINY << 3), {300, 0});
        room.tick();
        bool found = false;
        for (Entity* e : room.ents)
            if (e->kind == K_FOOD && e->shape == F_PENTAGON && e->tier == T_ALPHA && e->mut == MU_SHINY && (e->pos - ea->pos).len() < 400) found = true;
        if (!found || room.countKind(K_FOOD) < food0) env.fail("the Sandbox can spawn a polygon of any shape, size and mutation");
        cmd(2, 0, 0, {600, 0});
        room.tick();
        if (room.statBosses != 1) env.fail("the Sandbox can spawn a boss");
        cmd(4, 0, 0, {0, 0});
        cmd(3, 0, 0, {0, 0});
        room.tick();
        room.tick();
        int bosses = 0;
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_TANK && e->tank->role == R_BOSS) bosses++;
        if (bosses != 0 || room.countKind(K_FOOD) != 0) env.fail("the Sandbox can clear bosses and polygons");
        cmd(7, 0, 0, {0, 0});
        if (!ea->tank->invincible) env.fail("the Sandbox can switch damage off");
        for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
        cmd(6, 1, 0, {0, 0});
        cmd(6, 1, 0, {0, 0});
        for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
        int bots = 0;
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_TANK && e->tank->bot) bots++;
        if (bots != 2) env.fail("the Sandbox can add bots");
        for (int i = 0; i < 40; i++) cmd(1, F_SQUARE, 0, {200, 200});  // far more than the allowance
        room.tick();
        if (room.countKind(K_FOOD) > 8) env.fail("Sandbox commands are rate-limited");
        Room other(M_FFA, 50u);
        env.mute(other);
        other.setBots(0);
        Client bob;
        env.join(other, bob, "Bob");
        other.tick();
        const int before = other.countKind(K_FOOD);
        env.sand(other, bob, 1, F_SQUARE, 0, {100, 0});
        env.become(other, bob, {"Annihilator"});
        other.tick();
        Entity* eb = env.tankOf(other, bob);
        if (other.countKind(K_FOOD) > before + 4 || !eb || TANKS[size_t(eb->tank->def)].name != "Basic") env.fail("Sandbox commands do nothing outside the Sandbox");
        other.removeClient(&bob);
        room.removeClient(&ann);
    }

    // --- Sandbox with company: the host's commands, each player's own bosses and bots, announcements
    {
        Room room(M_SANDBOX, 54u);
        env.wire(room);
        Client ann, bea;
        env.join(room, ann, "Ann");
        room.tick();
        env.join(room, bea, "Bea");
        room.tick();
        auto cmd = [&](Client& c, uint32_t k, uint32_t a) { env.sand(room, c, k, a, 0, {300, 0}); };
        auto wait = [&](int secs) { for (int t = 0; t < secs * TICK_RATE; t++) room.tick(); };
        auto bossCount = [&]() { int n = 0; for (Entity* e : room.ents) n += (!e->dead && e->kind == K_TANK && e->tank->role == R_BOSS) ? 1 : 0; return n; };
        cmd(ann, 7, 0);  // (damage off for both, so the bosses of this check cannot end it early)
        cmd(bea, 7, 0);
        cmd(ann, 2, 0);  // Ann summons a boss and adds a bot
        cmd(ann, 6, 1);
        wait(2);
        const int food = room.countKind(K_FOOD);
        if (room.statBosses != 1 || !env.has(ann, "Bots in the Sandbox: 1") || !env.has(bea, "Ann is now the Sandbox host")) env.fail("the first player in the Sandbox is its host");
        cmd(bea, 3, 0);  // Bea tries to clear the map, send Ann's boss away, remove Ann's bot and change the bots' skill
        cmd(bea, 4, 0);
        cmd(bea, 6, 0);
        cmd(bea, 8, 0);
        wait(2);
        if (room.countKind(K_FOOD) < food / 2 || bossCount() != 1 || room.botLevel != Room::botLevelDefault || !env.has(bea, "Only the Sandbox host (Ann)") ||
            !env.has(bea, "You can only remove the bots you added") || !env.has(bea, "You can only send away the bosses you summoned"))
            env.fail("in the Sandbox only the host clears the map, and nobody else removes a player's bosses and bots");
        cmd(bea, 2, 1);  // her own boss and bot are hers to add and remove
        cmd(bea, 6, 1);
        wait(2);
        if (room.statBosses != 2 || bossCount() != 2 || !env.has(bea, "Bots in the Sandbox: 2")) env.fail("every Sandbox player can add bosses and bots of their own");
        env.inbox[&bea].clear();
        cmd(bea, 4, 0);
        cmd(bea, 6, 0);
        wait(2);
        if (bossCount() != 1 || !env.has(bea, "Bots in the Sandbox: 1")) env.fail("a Sandbox player can remove the bosses and bots they added");
        // Announcements: Ann hammers a command that everyone is told about.
        wait(SAND_SAY);
        env.inbox[&bea].clear();
        for (int t = 0; t < 4 * TICK_RATE; t++) {
            if (t % 10 == 0) cmd(ann, 8, 0);
            room.tick();
        }
        const int lines = env.occurrences(bea, "Bot difficulty");
        if (lines != 1) { std::printf("  (%d lines)\n", lines); env.fail("a Sandbox player's commands are announced to the others at most once in five seconds"); }
        room.removeClient(&ann);  // the host leaves: Bea takes over
        wait(2);
        cmd(bea, 3, 0);
        wait(1);
        if (room.countKind(K_FOOD) != 0 || !env.has(bea, "Bea is now the Sandbox host")) env.fail("when the Sandbox host leaves, the next player becomes the host");
        room.removeClient(&bea);
    }

    {   // ...and the next host is whoever has played longest, not whoever opened the page first
        Room room(M_SANDBOX, 55u);
        env.wire(room);
        Client ann, bea, cat;
        room.addClient(&bea);  // Bea stays on the start screen while Cat plays
        env.join(room, ann, "Ann");
        room.tick();
        env.join(room, cat, "Cat");
        for (int t = 0; t < 3 * TICK_RATE; t++) room.tick();
        env.spawn(room, bea, "Bea");
        room.tick();
        room.removeClient(&ann);
        for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
        if (!env.has(bea, "Cat is now the Sandbox host")) env.fail("the next Sandbox host is the player who has played there longest");
        room.removeClient(&bea);
        room.removeClient(&cat);
    }

    // --- Sandbox: the host's switches rest ten seconds, and spawned polygons are shared out
    {
        Room room(M_SANDBOX, 58u);
        env.wire(room);
        Client ann, bea;
        env.join(room, ann, "Ann");
        room.tick();
        env.join(room, bea, "Bea");
        room.tick();
        auto cmd = [&](Client& c, uint32_t k, uint32_t a) { env.sand(room, c, k, a, 0, {300, 0}); };
        cmd(ann, 7, 0);
        cmd(bea, 7, 0);
        cmd(ann, 3, 0);  // the host clears the map...
        room.tick();
        room.tick();
        cmd(ann, 3, 1);  // ...and cannot flick it straight back on
        for (int t = 0; t < 3 * TICK_RATE; t++) room.tick();
        if (room.countKind(K_FOOD) != 0 || !env.has(ann, "The map was cleared or restored a moment ago")) env.fail("the Sandbox host's map switch works once in ten seconds");
        const int level0 = room.botLevel;
        cmd(ann, 8, 0);
        cmd(ann, 8, 0);
        if (room.botLevel != (level0 + 1) % 4) env.fail("the Sandbox host's bot-skill switch works once in ten seconds");
        for (int t = 0; t < SAND_SWITCH * TICK_RATE; t++) room.tick();
        cmd(ann, 3, 1);
        for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
        if (room.countKind(K_FOOD) == 0) env.fail("after ten seconds the Sandbox host can switch the polygons back on");
        cmd(ann, 3, 0);  // (too soon: refused, the natural polygons stay)
        // Bea spawns polygons as fast as the server lets her; with two players her share is half of the limit.
        int spawned = 0;
        for (int i = 0; i < SAND_POLYGONS; i++) {
            bea.sandTokens = 6;  // (skip the wait between commands: this check is about the share, not the rate)
            cmd(bea, 1, F_SQUARE);
            if (i % 50 == 49) room.tick();
        }
        room.tick();
        for (Entity* e : room.ents) spawned += (!e->dead && e->kind == K_FOOD && e->sandBy == bea.uid) ? 1 : 0;
        if (spawned != SAND_POLYGONS / 2 || !env.has(bea, "spawned polygons on the map at a time")) { std::printf("  (%d spawned)\n", spawned); env.fail("with two players in the Sandbox each can spawn half of the polygons"); }
        room.removeClient(&ann);
        room.removeClient(&bea);
    }

    // --- idle players go back to the start screen; a keep-alive is not playing
    {
        Room room(M_TAG, 55u);
        room.setBots(0);
        room.bossEvery = 0;
        room.idleTicks = 180 * TICK_RATE;
        env.wire(room);
        Client ann, cal;
        env.join(room, ann, "Ann");
        env.join(room, cal, "Cal");
        room.tick();
        if (Entity* ec = env.tankOf(room, cal)) {  // Cal is destroyed by something that is not a tank, and stays on the death screen
            ec->tank->invuln = 0;
            ec->hp = 0;
            ec->lastHitBy = 0;
            ec->lastHitTick = -100000;
        }
        const uint8_t keepAlive = 4;
        auto run = [&](int secs, bool annPlays) {
            for (int t = 0; t < secs * TICK_RATE; t++) {
                if (t % TICK_RATE == 0) {
                    if (annPlays) env.input(room, ann, {100, 0}, (t / TICK_RATE) % 2 ? 1u : 2u);  // a key changes every second
                    else env.input(room, ann, {100, float(t)}, 16);                              // the same keys held down, the aim wandering (autospin)
                    env.sendOp(room, ann, keepAlive);
                    env.sendOp(room, cal, keepAlive);
                }
                if (Entity* ea = env.tankOf(room, ann)) ea->hp = ea->maxHp;
                room.tick();
            }
        };
        run(80, true);
        if (!cal.played || cal.team < 0) env.fail("a player on the death screen keeps their place for a while");
        run(15, true);
        if (cal.played || cal.team >= 0 || !env.has(cal, "\"t\":\"nospawn\"")) env.fail("a player parked on the death screen is sent back to the start screen (half the idle time)");
        if (!ann.tankId || !ann.played) env.fail("a player who keeps pressing keys is never idle");
        env.inbox[&ann].clear();
        run(155, false);
        if (!ann.tankId || !env.has(ann, "Are you still there?")) env.fail("an idle player is warned first");
        run(30, false);
        if (ann.tankId || ann.played || room.statIdle != 2) env.fail("a player who touches nothing for three minutes is sent back to the start screen");
        env.spawn(room, ann, "Ann");
        room.tick();
        if (!ann.tankId || !ann.played) env.fail("a player sent back for idling can press Play again");
        room.removeClient(&ann);
        room.removeClient(&cal);
    }

    // --- a short idle time: no warning while the player is playing, one warning when they stop
    {
        Room room(M_FFA, 56u);
        room.setBots(0);
        room.bossEvery = 0;
        room.idleTicks = 20 * TICK_RATE;
        env.wire(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        env.inbox[&ann].clear();
        auto warnings = [&]() { return env.occurrences(ann, "Are you still there?"); };
        for (int t = 0; t < 40 * TICK_RATE; t++) {
            if (t % TICK_RATE == 0) env.input(room, ann, {100, 0}, (t / TICK_RATE) % 2 ? 1u : 2u);  // a key changes every second
            if (Entity* ea = env.tankOf(room, ann)) ea->hp = ea->maxHp;
            room.tick();
        }
        if (warnings() != 0 || !ann.tankId) { std::printf("  (%d warnings)\n", warnings()); env.fail("a player who is playing is not warned, however short the idle time"); }
        for (int t = 0; t < 15 * TICK_RATE; t++) {
            if (Entity* ea = env.tankOf(room, ann)) ea->hp = ea->maxHp;
            room.tick();
        }
        if (warnings() != 1 || !ann.tankId) env.fail("with a short idle time the warning comes once, when half the time is up");
        for (int t = 0; t < 8 * TICK_RATE; t++) room.tick();
        if (ann.tankId || ann.played) env.fail("a short idle time still sends the player back when it is up");
        room.removeClient(&ann);
    }
    return env.bad;
}

// The scoring and stat rules, checked on a small arena with scripted players: score shared by
// damage, kills and assists, the death summary, the Smasher line's stats, and Assembler blocks.
static int rulesTest() {
    TestEnv env;
    Room::mutationDefault = 0;
    Room room(M_FFA, 2024u);
    Room::mutationDefault = 100;
    room.setBots(0);
    room.bossEvery = 0;
    room.startScore = levelScore(MAX_LEVEL);
    env.wire(room);
    Client ann, bea, vic, sam, mia;
    const std::pair<Client*, const char*> everyone[] = {{&ann, "Ann"}, {&bea, "Bea"}, {&vic, "Vic"}, {&sam, "Sam"}, {&mia, "Mia"}};
    for (const auto& who : everyone) env.join(room, *who.first, who.second);
    room.tick();
    Entity *ea = env.tankOf(room, ann), *eb = env.tankOf(room, bea), *ev = env.tankOf(room, vic), *es = env.tankOf(room, sam), *em = env.tankOf(room, mia);
    if (!ea || !eb || !ev || !es || !em) { env.fail("players spawn"); return env.bad; }

    // --- Smasher line: bullet points come back, five stats, ten points each, Reload is its engine
    env.spend(room, sam, S_BDMG, 5);
    if (es->tank->skills[S_BDMG] != 5) env.fail("a Basic can spend on Bullet Damage");
    env.become(room, sam, {"Smasher"});
    if (TANKS[size_t(es->tank->def)].name != "Smasher") env.fail("Basic upgrades to Smasher");
    if (es->tank->skills[S_BDMG] != 0 || es->tank->skillPts != 42) env.fail("becoming a Smasher hands back the bullet points");
    env.spend(room, sam, S_BODY, 14);
    env.spend(room, sam, S_BSPEED, 3);
    env.spend(room, sam, S_MOVE, 3);
    env.spend(room, sam, S_RELOAD, 3);
    if (es->tank->skills[S_BODY] != 10) env.fail("Smasher stats stop at 10");
    if (es->tank->skills[S_BSPEED] != 0 || es->tank->skills[S_MOVE] != 0) env.fail("a Smasher has no bullet or movement stats");
    if (es->tank->skills[S_RELOAD] != 3) env.fail("a Smasher can raise Engine Acceleration");
    es->pos = {600, 600};

    // --- one pentagon for the damage-share check; every other polygon is cleared out of the way
    Entity* pent = nullptr;
    for (Entity* e : room.ents) {
        if (e->kind != K_FOOD) continue;
        if (!pent && e->shape == F_PENTAGON && e->tier == T_NORMAL && !e->crasher) pent = e;
        else e->dead = true;
    }
    if (!pent) { env.fail("a pentagon exists"); return env.bad; }
    auto park = [&]() {  // Ann and Bea stand either side of the middle; Vic and Max wait far away
        ea->pos = {2250, 2500}; eb->pos = {2750, 2500};
        ea->vel = eb->vel = {0, 0};
    };
    ev->pos = {4200, 600};
    em->pos = {600, 4200};
    pent->pos = {2500, 2500};
    pent->vel = {0, 0};
    double a0 = ea->tank->score, b0 = eb->tank->score;
    const int xp = pent->xp;
    const uint32_t pentId = pent->id;
    for (int t = 0; t < 900 && (pent = env.entity(room, pentId)) != nullptr; t++) {
        park();
        pent->pos = {2500, 2500};
        env.input(room, ann, pent->pos - ea->pos, 16);
        env.input(room, bea, pent->pos - eb->pos, 16);
        room.tick();
    }
    double ga = ea->tank->score - a0, gb = eb->tank->score - b0;
    if (ga <= 0 || gb <= 0) env.fail("both players who damaged a polygon are paid");
    if (std::abs(ga + gb - xp) > 1.0) env.fail("a polygon's score is shared out exactly");
    if (ea->tank->polys + eb->tank->polys != 1) env.fail("the polygon counts as destroyed for whoever finished it");

    // --- a kill and an assist: both fire at Vic until he dies
    a0 = ea->tank->score;
    b0 = eb->tank->score;
    const double pool = std::max(20.0, std::min(Room::earnedScore(*ev->tank), 24000.0) * 0.5);  // (free score pays nothing)
    for (int t = 0; t < 3000 && vic.tankId; t++) {
        park();
        ev->pos = {2500, 2500};
        ev->vel = {0, 0};
        env.input(room, ann, ev->pos - ea->pos, 16);
        env.input(room, bea, ev->pos - eb->pos, 16);
        room.tick();
    }
    if (vic.tankId) { env.fail("the target is destroyed"); return env.bad; }
    ga = ea->tank->score - a0;
    gb = eb->tank->score - b0;
    if (ga <= 0 || gb <= 0 || std::abs(ga + gb - pool) > 2.0) env.fail("a kill's score is shared by damage");
    if (ea->tank->kills + eb->tank->kills != 1 || ea->tank->assists + eb->tank->assists != 1) env.fail("one kill and one assist are counted");
    Client& killer = ea->tank->kills ? ann : bea;
    Client& helper = ea->tank->kills ? bea : ann;
    if (env.inbox[&killer].find("You killed Vic's Basic.") == std::string::npos) env.fail("the killer is told");
    if (env.inbox[&helper].find("You assisted in killing Vic's Basic.") == std::string::npos) env.fail("the helper is told");
    const std::string& dead = env.inbox[&vic];
    if (dead.find("\"t\":\"dead\"") == std::string::npos || dead.find("\"assists\":0") == std::string::npos ||
        dead.find("\"polys\":0") == std::string::npos || dead.find("\"bosses\":0") == std::string::npos ||
        dead.find(std::string("\"helpers\":[\"") + (&helper == &ann ? "Ann" : "Bea") + "\"]") == std::string::npos)
        env.fail("the death summary lists kills, assists, bosses, polygons and who helped");

    // --- Assembler: blocks fired onto the same spot fuse
    env.become(room, mia, {"Pounder"});
    env.become(room, mia, {"Builder"});
    env.become(room, mia, {"Assembler"});
    if (TANKS[size_t(em->tank->def)].name != "Assembler") env.fail("Builder upgrades to Assembler");
    for (int t = 0; t < 400; t++) {
        em->pos = {600, 4200};
        em->vel = {0, 0};
        env.input(room, mia, {0, -200}, 16);
        room.tick();
    }
    if (room.statMerges == 0) env.fail("Assembler blocks merge");

    // --- self-destruct: refused once spawn protection is over, accepted while it lasts
    const uint8_t boom = 7;  // self-destruct
    env.sendOp(room, sam, boom);
    room.tick();
    if (!sam.tankId) env.fail("self-destruct is refused after spawn protection ends");
    Client zed;
    env.join(room, zed, "Zed");
    room.tick();
    if (!zed.tankId) env.fail("a new player spawns");
    env.sendOp(room, zed, boom);
    room.tick();
    if (zed.tankId || env.inbox[&zed].find("self-destruct") == std::string::npos) env.fail("self-destruct works while spawn-protected");
    room.removeClient(&zed);
    // Standing still keeps the protection (and with it self-destruct) for up to twenty seconds;
    // a tank that has moved loses it after three.
    {
        Client still, walker, idler;
        for (Client* c : {&still, &walker, &idler}) env.join(room, *c, "New");
        for (int t = 0; t < 5 * TICK_RATE; t++) {
            env.input(room, walker, {100, 0}, 8);  // the walker holds "right"
            room.tick();
        }
        env.sendOp(room, still, boom);
        env.sendOp(room, walker, boom);
        room.tick();
        if (still.tankId) env.fail("a tank that stood still can self-destruct five seconds after spawning");
        if (!walker.tankId) env.fail("a tank that moved cannot self-destruct five seconds after spawning");
        for (int t = 0; t < 17 * TICK_RATE; t++) room.tick();
        env.sendOp(room, idler, boom);
        room.tick();
        if (!idler.tankId) env.fail("spawn protection ends after twenty seconds even for a tank standing still");
        for (Client* c : {&still, &walker, &idler}) room.removeClient(c);
    }
    for (const auto& who : everyone) room.removeClient(who.first);

    // --- secondary guns: an Eagle's thrusters follow the fire button, its front barrel follows alt-fire
    {
        Client ed, zoe, kit;
        for (const auto& who : {std::pair<Client*, const char*>{&ed, "Ed"}, {&zoe, "Zoe"}, {&kit, "Kit"}}) env.join(room, *who.first, who.second);
        room.tick();
        Entity* ee = env.tankOf(room, ed);
        if (!ee) { env.fail("the secondary-gun tester spawns"); return env.bad; }
        env.become(room, ed, {"Flank Guard", "Tri-Angle", "Eagle"});
        const TankDef& eagle = TANKS[size_t(ee->tank->def)];
        if (eagle.name != "Eagle" || !eagle.altFire || !eagle.guns[0].alt || eagle.guns[1].alt) env.fail("the Eagle's front barrel is a secondary gun");
        for (const char* n : {"Falcon", "Vulture", "Phoenix"})
            if (!TANKS[size_t(tankIndex(n))].altFire) env.fail("Falcon, Vulture and Phoenix have a secondary gun");
        for (const char* n : {"Basic", "Tri-Angle", "Trap Guard", "Hunter", "Desmos", "Overseer"})
            if (TANKS[size_t(tankIndex(n))].altFire) env.fail("ordinary classes have no secondary gun");
        ee->tank->invuln = 0;
        // Count the bullets an Eagle launches in two seconds: big ones come from the front barrel.
        auto volley = [&](uint32_t flags, int& front, int& rear) {
            front = rear = 0;
            std::set<uint32_t> seen;
            for (Entity* e : room.ents)
                if (e->kind == K_BULLET && e->owner == ee->id) seen.insert(e->id);
            for (int t = 0; t < 2 * TICK_RATE; t++) {
                ee->pos = {1200, 1200};
                ee->vel = {0, 0};
                env.input(room, ed, {300, 0}, flags);
                room.tick();
                for (Entity* e : room.ents)
                    if (e->kind == K_BULLET && e->owner == ee->id && seen.insert(e->id).second) (e->vel.x > 0 ? front : rear)++;
            }
            for (int t = 0; t < TICK_RATE; t++) {  // let go of everything
                env.input(room, ed, {300, 0}, 0);
                room.tick();
            }
        };
        int front = 0, rear = 0;
        volley(16, front, rear);
        if (front != 0 || rear < 4) env.fail("the fire button fires an Eagle's thrusters and not its front barrel");
        volley(32, front, rear);
        if (front < 1 || rear != 0) env.fail("alt-fire fires an Eagle's front barrel and not its thrusters");
        volley(16 | 32, front, rear);
        if (front < 1 || rear < 4) env.fail("both buttons fire everything");

        // --- chat: cleaned, delivered to everyone, rate-limited, only from a tank in the arena
        auto say = [&](Client& c, const std::string& text) { env.sendRaw(room, c, std::string(1, '\x09') + text); };  // 9: chat
        env.inbox.clear();
        say(zoe, "  hello \x01\x02  \"there\"\n<b>  ");
        if (!env.has(ed, "\"t\":\"chat\"") || !env.has(kit, "\"name\":\"Zoe\",\"text\":\"hello \\\"there\\\" <b>\"") || !env.has(zoe, "\"t\":\"chat\""))
            env.fail("a chat line is cleaned up and reaches everyone in the arena, the sender included");
        // --- text that is not well-formed UTF-8 never reaches a browser: one such byte in a
        //     text frame makes the browser close its connection, for everyone who receives it
        {
            const std::string overlong = "\xC1\x81", overlong3 = "\xE0\x81\x81", surrogate = "\xED\xA0\x80", beyond = "\xF4\x90\x80\x80";
            const std::string fine = "h\xC3\xA9llo \xE4\xBD\xA0 \xF0\x9F\x98\x80";  // two, three and four bytes a character
            for (const std::string& bad : {overlong, std::string("\xC0\x80"), overlong3, surrogate, beyond, std::string("\xF8\x88\x80\x80\x80"),
                                           std::string("\x80"), std::string("\xE4\xBD")}) {
                if (sanitizeName("A" + bad + "B") != "A") env.fail("a name ends where its bytes stop being UTF-8");
                if (sanitizeChat("hi" + bad + " there") != "hi") env.fail("a chat line ends where its bytes stop being UTF-8");
                uint32_t cp = 0;
                const std::string out = jsonEscape("a" + bad + "b");
                for (size_t i = 0; i < out.size();) {
                    const size_t n = utf8Next(out, i, cp);
                    if (n == 0) { env.fail("text put into a message is always well-formed UTF-8"); break; }
                    i += n;
                }
            }
            if (sanitizeName(fine) != fine || sanitizeChat(fine) != fine || jsonEscape(fine) != fine) env.fail("accented letters, Chinese and emoji pass through unchanged");
            // Names leave out what chat leaves out: invisible and text-direction characters (a name
            // could look blank, or flip every kill message that names it), DEL and the C1 controls.
            const std::string rlo = "\xE2\x80\xAE", zwsp = "\xE2\x80\x8B", shy = "\xC2\xAD", bom = "\xEF\xBB\xBF", lri = "\xE2\x81\xA6";
            if (sanitizeName(rlo + "evil") != "evil" || sanitizeName("ab" + lri + "c") != "abc") env.fail("a name loses its text-direction characters");
            if (!sanitizeName(zwsp + zwsp + zwsp).empty() || !sanitizeName(shy + bom).empty()) env.fail("a name of nothing but invisible characters is empty");
            if (sanitizeName("a\x7f" "b\xC2\x85" "c") != "abc") env.fail("a name loses DEL and the C1 control characters");
            if (!sanitizeName("\xC2\xA0\xE3\x80\x80\xC2\xA0").empty() || sanitizeName("\xC2\xA0" "Al" "\xE3\x80\x80") != "Al")
                env.fail("the spaces that look blank in a name trim like plain ones");
            if (sanitizeName(zwsp + std::string(20, 'z')) != std::string(18, 'z')) env.fail("left-out characters do not count towards a name's 18");
            if (sanitizeName("  Bo  b  ") != "Bo  b") env.fail("a name is trimmed at the ends only, as before");
            env.inbox.clear();
            say(kit, "bad " + overlong + " line");
            if (!env.has(ed, "\"name\":\"Kit\",\"text\":\"bad\"") || env.has(ed, overlong.c_str())) env.fail("a chat line with a bad byte is cut there, not passed on");
        }
        env.inbox.clear();
        say(zoe, std::string(300, 'x'));
        if (!env.has(ed, (std::string(CHAT_MAX_CHARS, 'x') + "\"").c_str()) || env.has(ed, std::string(CHAT_MAX_CHARS + 1, 'x').c_str()))
            env.fail("a long chat line is cut to the limit");
        env.inbox.clear();
        say(zoe, std::string(4 * CHAT_MAX_CHARS + 1, 'y'));
        say(zoe, " \x01 \xe2\x80\x8b ");  // nothing but spaces and invisible characters
        if (env.has(ed, "\"t\":\"chat\"")) env.fail("oversized and empty chat lines are dropped");
        say(zoe, "three");
        env.inbox.clear();
        say(zoe, "four");
        if (env.has(ed, "four") || !env.has(zoe, "too fast")) env.fail("the fourth chat line in a row is refused");
        for (int t = 0; t < 2 * TICK_RATE + 2; t++) room.tick();
        env.inbox.clear();
        say(zoe, "five");
        if (!env.has(ed, "five")) env.fail("a chat line is allowed again two seconds later");
        for (int t = 0; t < 3 * TICK_RATE; t++) room.tick();
        env.inbox.clear();
        say(zoe, "five");
        if (env.has(ed, "\"t\":\"chat\"") || !env.has(zoe, "just said")) env.fail("repeating the same chat line is refused");
        Client menu;  // connected, but still on the start screen
        room.addClient(&menu);
        env.inbox.clear();
        say(menu, "boo");
        if (env.has(ed, "boo")) env.fail("only a tank in the arena can chat");
        for (int t = 0; t < 8 * TICK_RATE; t++) room.tick();
        room.chat = false;
        env.inbox.clear();
        say(kit, "anyone?");
        if (env.has(ed, "anyone")) env.fail("--no-chat turns chat off");
        room.chat = true;
        for (Client* c : {&ed, &zoe, &kit, &menu}) room.removeClient(c);
    }

    // --- Team Polygon: neutral dominators and the arena closers of a closing arena
    {
        Room dom(M_DOM, 99u);
        env.mute(dom);
        dom.tick();
        int doms = 0, closers = 0;
        for (Entity* e : dom.ents)
            if (e->kind == K_TANK && e->tank->role == R_DOM) { doms++; if (e->team != TEAM_FOOD) env.fail("a neutral dominator is on Team Polygon"); }
        dom.closeArena("");
        dom.tick();
        for (Entity* e : dom.ents)
            if (e->kind == K_TANK && e->tank->role == R_CLOSER) { closers++; if (e->team != TEAM_FOOD || !e->ghost) env.fail("an arena closer is on Team Polygon"); }
        if (doms != 4 || closers < 3) env.fail("dominators and arena closers exist");
    }
    {   // a fallen sanctuary joins Team Polygon; restoring it gives it back to the players' team
        Room rush(M_RUSH, 77u);
        env.mute(rush);
        rush.setBots(0);
        rush.tick();
        Entity* s = nullptr;
        for (Entity* e : rush.ents)
            if (e->kind == K_TANK && e->tank->role == R_SANCT) s = e;
        if (!s || s->team != 0) env.fail("a standing sanctuary is on the players' team");
        if (s) {
            s->hp = 0;
            rush.tick();
            if (s->dead || s->team != TEAM_FOOD) env.fail("a fallen sanctuary is on Team Polygon");
            s->hp = 0;
            rush.tick();
            if (s->dead || s->team != 0) env.fail("a restored sanctuary is back on the players' team");
        }
    }
    {   // Boss Rush: the four corners are the bosses' bases. An Anti-Tank Machine Gun guards each, and every boss arrives inside one.
        Room rush(M_ENDLESS, 78u);
        env.mute(rush);
        rush.setBots(0);
        Client kim;
        env.join(rush, kim, "Kim");
        rush.tick();
        std::vector<Entity*> guns;
        for (Entity* e : rush.ents)
            if (e->kind == K_TANK && e->tank->role == R_PROTECTOR) guns.push_back(e);
        bool right = guns.size() == 4;
        for (Entity* g : guns)
            right = right && TANKS[size_t(g->tank->def)].name == "Anti-Tank Machine Gun" && g->team == TEAM_BOSS && g->tank->invincible && g->size == 46;
        if (!right) { env.fail("an Anti-Tank Machine Gun the size of a Base Protector guards each corner of Boss Rush"); return env.bad; }
        // A tank that waits beyond the guns' reach is left alone; one that waits within it is destroyed, long before the first wave.
        auto wait = [&](float dist, int ticks) -> Entity* {
            Entity* k = nullptr;
            for (int t = 0; t <= ticks; t++) {
                k = env.tankOf(rush, kim);
                if (!k || t == ticks) break;
                k->pos = guns[0]->pos + (Vec2{rush.W / 2, rush.H / 2} - guns[0]->pos).norm() * dist;
                k->vel = {0, 0};
                k->tank->invuln = 0;
                rush.tick();
            }
            return k;
        };
        Entity* k = wait(1000, 3 * TICK_RATE);
        if (!k || k->hp < k->maxHp) env.fail("a corner's gun leaves a tank beyond its reach alone");
        if (wait(700, 6 * TICK_RATE)) env.fail("a corner's gun destroys a tank that waits within its reach");
        for (int t = 0; t < 20 * TICK_RATE && rush.wave() < 1; t++) rush.tick();
        rush.tick();
        int bosses = 0, astray = 0;
        for (Entity* e : rush.ents) {
            if (e->kind != K_TANK || e->tank->role != R_BOSS) continue;
            bool home = false;
            for (Entity* g : guns) home = home || (std::fabs(e->pos.x - g->pos.x) < rush.W * 0.07f && std::fabs(e->pos.y - g->pos.y) < rush.W * 0.07f);
            bosses++;
            astray += home ? 0 : 1;
        }
        if (!bosses || astray) env.fail("every boss of a wave arrives inside a corner");
        rush.removeClient(&kim);
    }
    std::printf("rules: %s (shared score, kill + assist, death summary, Smasher stats, Assembler merge, self-destruct, Team Polygon, the corners of Boss Rush,\n"
                "       secondary guns, chat, well-formed text, names without hidden characters)\n", env.ok() ? "ok" : "FAILED");
    return env.bad;
}

// --- snapshots ---------------------------------------------------------------------------------
// A client is sent most objects in short form (where it is, not what it is: Room::writeSnapshot).
// This test is a second client: it reads the stream exactly as onUpdate in public/net.js does, and after
// every snapshot compares what it has built with a snapshot of the same moment in which every
// record is full. They must be the same in every field, or the short form has lost something.
namespace {
struct SnapEnt {
    int kind = 0, shape = 0, color = 0, x = 0, y = 0, angle = 0, hp = 0, shield = 0, flags = 0, alpha = 0, def = 0, level = 0;
    float size = 0;
    uint32_t score = 0, seq = 0, status = 0, tether = 0;
    std::vector<int> tur;
    std::string name;
    bool quiet = false;     // its last record was tagged quiet (0x08): the client keeps it when a snapshot leaves it out...
    uint32_t keptSeq = 0;   // ...as the last one did if this is that snapshot's number
    // The same in every field. A quiet polygon left out of the snapshot being compared has the angle
    // it was last sent with (the browser turns it on its own meanwhile): its angle is not compared.
    bool same(const SnapEnt& o, bool kept = false) const {
        return kind == o.kind && shape == o.shape && color == o.color && x == o.x && y == o.y && (kept || angle == o.angle) && hp == o.hp &&
               shield == o.shield && flags == o.flags && alpha == o.alpha && def == o.def && level == o.level && size == o.size &&
               score == o.score && tur == o.tur && name == o.name && status == o.status && tether == o.tether;
    }
};
struct SnapView {
    std::string head;  // everything before the objects: the client's own numbers
    std::map<uint32_t, SnapEnt> ents;
    uint32_t seq = 0;
    int shorts = 0, fulls = 0;
};
// Apply one snapshot the way the browser does. Returns false when the packet cannot be read, or
// holds a short record for an object this client does not have.
bool applySnapshot(const std::string& packet, SnapView& v) {
    ByteReader r((const uint8_t*)packet.data(), packet.size());
    if (r.u8() != 1) return false;
    r.u32(); r.u8(); r.f32(); r.f32(); r.f32(); r.u32(); r.u32(); r.u8(); r.f32(); r.u8();
    for (int i = 0; i < S_COUNT; i++) r.u8();
    r.u16();
    for (uint32_t n = r.u8(); n > 0; n--) r.u16();
    r.u16(); r.u16(); r.u16(); r.u16();
    r.u8(); r.u8();  // (protocol 13: the own tank's Frost and flag slowdowns, for the client's prediction)
    if (!r.ok) return false;
    v.head = packet.substr(0, packet.size() - r.left());
    v.seq++;
    uint32_t id = 0;
    for (uint32_t n = r.u16(); n > 0 && r.ok; n--) {
        id += r.var();
        const uint32_t tag = r.u8();
        const bool full = (tag & 0x80) != 0;
        auto it = v.ents.find(id);
        if (it == v.ents.end()) {
            if (!full) return false;
            it = v.ents.emplace(id, SnapEnt()).first;
        }
        SnapEnt& e = it->second;
        (full ? v.fulls : v.shorts)++;
        if (full) {
            e.kind = int(tag & 7);
            e.shape = int(r.u8());
            e.color = int(r.u8());
            e.size = r.f32();
        } else if (e.kind != int(tag & 7)) {
            return false;
        }
        e.x = int(r.u16()); e.y = int(r.u16()); e.angle = int(r.u16()); e.hp = int(r.u8());
        e.flags = (tag & 0x40) ? 4 : 0;
        if (e.kind == K_TANK) {
            e.shield = int(r.u8());
            e.flags |= int(r.u8());
            e.alpha = int(r.u8());
            e.tur.assign(r.u8(), 0);
            for (int& a : e.tur) a = int(r.u8());
            if (full) { e.def = int(r.u16()); e.level = int(r.u8()); e.name = r.str8(); }
            if (tag & 0x20) e.score = r.u32();
            else if (full) return false;  // a full tank record always carries the score
        }
        if (tag & 0x10) {  // status effects: as sent; a full record without them means none
            e.status = r.u8();
            e.tether = (e.status & 32u) ? r.var() : 0;
        } else if (full) {
            e.status = e.tether = 0;
        }
        if ((tag & 0x08) && e.kind != K_FOOD) return false;  // only polygons are ever quiet
        e.quiet = (tag & 0x08) != 0;
        e.seq = v.seq;
    }
    // Protocol 12: the quiet polygons to forget. Each must be one the client keeps, not one it was just sent.
    uint32_t goneId = 0;
    for (uint32_t n = r.var(); n > 0 && r.ok; n--) {
        goneId += r.var();
        auto it = v.ents.find(goneId);
        if (it == v.ents.end() || !it->second.quiet || it->second.seq == v.seq) return false;
        v.ents.erase(it);
    }
    if (!r.ok || r.left() != 0) return false;
    for (auto it = v.ents.begin(); it != v.ents.end();) {  // an object that is not in the snapshot is forgotten, unless it is quiet
        if (it->second.seq != v.seq && it->second.quiet) {
            it->second.keptSeq = v.seq;
            ++it;
        } else {
            it = it->second.seq == v.seq ? std::next(it) : v.ents.erase(it);
        }
    }
    return true;
}
}  // namespace

static int snapshotTest() {
    TestEnv env("SNAPSHOT TEST FAILED");
    size_t sentBytes = 0, fullBytes = 0;
    int shorts = 0, fulls = 0, compared = 0, kept = 0;
    const Mode modes[] = {M_FFA, M_TDM2, M_SIEGE, M_TAG, M_SANDBOX, M_DOM, M_RUSH};
    for (size_t mi = 0; mi < sizeof(modes) / sizeof(modes[0]) && env.ok(); mi++) {
        Room room(modes[mi], 4242u + uint32_t(mi));
        std::map<Client*, std::string> packet;  // the snapshot each client was sent this tick, if any
        room.send = [&](Client& c, const std::string& d, bool binary) { if (binary) packet[&c] = d; };
        Client ann, bob;  // ann plays; bob never leaves the start screen
        SnapView annView, bobView;
        room.addClient(&ann);
        room.addClient(&bob);
        Rng rng(7 + uint32_t(mi));
        int bobPackets = 0, annPlayPackets = 0, annPlayTicks = 0;
        const int ticks = 1500, spawnAt = 45;
        for (int t = 0; t < ticks && env.ok(); t++) {
            if (t >= spawnAt && ann.tankId == 0 && t % 45 == 0) env.spawn(room, ann, "Ann");
            if (t % 10 == 0) {  // wander, fire, hold the level-up key, take whatever upgrade is offered, spend points
                // (one draw a statement: the order of the draws is what makes the run repeatable)
                const uint32_t flags = uint32_t(rng.irange(0, 15)) | (rng.chance(0.7f) ? 16u : 0u) | (rng.chance(0.3f) ? 32u : 0u) | 64u;
                const float ax = rng.range(-400, 400);
                const float ay = rng.range(-400, 400);
                env.input(room, ann, {ax, ay}, flags);
                env.upgrade(room, ann, rng.irange(0, int(TANKS.size()) - 1));
                env.spend(room, ann, rng.irange(0, 9));
            }
            if (t % 200 == 150) env.sendOp(room, ann, 6);  // in and out of a dominator
            if (t == 900) room.closeArena("");  // everyone is destroyed and a new game starts: nothing of the old one may linger
            packet.clear();
            room.tick();
            for (auto who : {std::make_pair(&ann, &annView), std::make_pair(&bob, &bobView)}) {
                auto it = packet.find(who.first);
                if (it == packet.end()) continue;
                if (!applySnapshot(it->second, *who.second)) { env.fail(room.key + ": a snapshot could not be read, or used an object the client does not have"); break; }
                SnapView truth;
                const std::string all = room.fullSnapshot(*who.first);
                if (!applySnapshot(all, truth)) { env.fail(room.key + ": the all-full snapshot could not be read"); break; }
                sentBytes += it->second.size();
                fullBytes += all.size();
                compared++;
                bool same = truth.head == who.second->head && truth.ents.size() == who.second->ents.size();
                for (auto a = truth.ents.begin(), b = who.second->ents.begin(); same && a != truth.ents.end(); ++a, ++b) {
                    same = a->first == b->first && a->second.same(b->second, b->second.keptSeq == who.second->seq);
                    if (b->second.keptSeq == who.second->seq) kept++;
                }
                if (!same) env.fail(room.key + ", tick " + std::to_string(t) + ": what the client has built differs from the all-full snapshot");
            }
            if (packet.count(&bob)) bobPackets++;
            if (ann.played) {  // (as things stand once the tick is over: a new game starts inside a tick)
                annPlayTicks++;
                if (packet.count(&ann)) annPlayPackets++;
            }
        }
        shorts += annView.shorts + bobView.shorts;
        fulls += annView.fulls + bobView.fulls;
        // On the start screen: one snapshot in SNAP_MENU_EVERY ticks. Having played: every tick, alive or not
        // (a new game puts everyone back on the start screen, so the count is of ticks spent as a player).
        if (bobPackets < ticks / SNAP_MENU_EVERY - 2 || bobPackets > ticks / SNAP_MENU_EVERY + 2)
            env.fail(room.key + ": a client on the start screen got " + std::to_string(bobPackets) + " snapshots in " + std::to_string(ticks) + " ticks");
        if (annPlayPackets != annPlayTicks) env.fail(room.key + ": a client that has played gets a snapshot every tick, with a tank or without");
        if (annPlayTicks < ticks / 3) env.fail(room.key + ": the snapshot tester played");
    }
    // (a quiet polygon left out of a snapshot is a short record not sent: it counts with them)
    if (env.ok() && (shorts + kept < 20 * fulls || sentBytes * 4 > fullBytes * 3)) env.fail("nearly every record is short, and the stream is well under its all-full size");
    if (env.ok() && Room::quietEvery > 1 && kept < compared) env.fail("quiet polygons are left out of snapshots and kept by the client");
    std::printf("snapshots: %s (%d compared in 7 modes; %d short and %d full records; %d quiet polygons kept while left out; %.0f%% of the bytes of sending every record in full)\n",
                env.ok() ? "ok" : "FAILED", compared, shorts, fulls, kept, fullBytes ? 100.0 * double(sentBytes) / double(fullBytes) : 0.0);
    return env.bad;
}

// --- malformed and hostile packets -------------------------------------------------------------
// Room::onMessage (session.cpp) reads whatever arrives on a WebSocket: from the browser client, or
// from anything else that connects. Truncated packets, unknown opcodes, numbers that are not numbers,
// ids that do not exist and oversized text must be ignored or trimmed. They must never crash the
// server, never touch anyone else's game, and never make the server send something a browser cannot
// read (proto.cpp): every text frame is checked to be JSON in well-formed UTF-8, and every snapshot
// is decoded by a reader that follows public/net.js.

// A strict JSON check (RFC 8259): one value, nothing after it, no raw control characters in strings,
// every string well-formed UTF-8.
namespace {
struct JsonCheck {
    const std::string& s;
    size_t i = 0;
    int depth = 0;
    void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++; }
    bool lit(const char* w) {
        const size_t n = std::strlen(w);
        if (s.compare(i, n, w) != 0) return false;
        i += n;
        return true;
    }
    bool str() {
        if (i >= s.size() || s[i] != '"') return false;
        i++;
        while (i < s.size()) {
            const unsigned char ch = (unsigned char)s[i];
            if (ch == '"') { i++; return true; }
            if (ch < 0x20) return false;
            if (ch == '\\') {
                if (++i >= s.size()) return false;
                const char e = s[i];
                if (e == 'u') {
                    for (int k = 1; k <= 4; k++)
                        if (i + size_t(k) >= s.size() || !std::isxdigit((unsigned char)s[i + size_t(k)])) return false;
                    i += 5;
                } else if (std::strchr("\"\\/bfnrt", e) && e) {
                    i++;
                } else {
                    return false;
                }
                continue;
            }
            uint32_t cp = 0;
            const size_t n = utf8Next(s, i, cp);
            if (n == 0) return false;
            i += n;
        }
        return false;
    }
    bool num() {
        const size_t a = i;
        if (i < s.size() && s[i] == '-') i++;
        if (i >= s.size() || !std::isdigit((unsigned char)s[i])) return false;
        if (s[i] == '0') i++;
        else while (i < s.size() && std::isdigit((unsigned char)s[i])) i++;
        if (i < s.size() && s[i] == '.') {
            i++;
            if (i >= s.size() || !std::isdigit((unsigned char)s[i])) return false;
            while (i < s.size() && std::isdigit((unsigned char)s[i])) i++;
        }
        if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
            i++;
            if (i < s.size() && (s[i] == '+' || s[i] == '-')) i++;
            if (i >= s.size() || !std::isdigit((unsigned char)s[i])) return false;
            while (i < s.size() && std::isdigit((unsigned char)s[i])) i++;
        }
        return i > a;
    }
    bool value() {
        if (++depth > 64) return false;
        ws();
        bool ok = false;
        if (i >= s.size()) ok = false;
        else if (s[i] == '{') {
            i++;
            ws();
            if (i < s.size() && s[i] == '}') { i++; ok = true; }
            else for (;;) {
                ws();
                if (!str()) break;
                ws();
                if (i >= s.size() || s[i] != ':') break;
                i++;
                if (!value()) break;
                ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == '}') { i++; ok = true; }
                break;
            }
        } else if (s[i] == '[') {
            i++;
            ws();
            if (i < s.size() && s[i] == ']') { i++; ok = true; }
            else for (;;) {
                if (!value()) break;
                ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == ']') { i++; ok = true; }
                break;
            }
        } else if (s[i] == '"') ok = str();
        else if (s[i] == 't') ok = lit("true");
        else if (s[i] == 'f') ok = lit("false");
        else if (s[i] == 'n') ok = lit("null");
        else ok = num();
        depth--;
        return ok;
    }
};
bool validJson(const std::string& text) {
    JsonCheck j{text};
    if (!j.value()) return false;
    j.ws();
    return j.i == text.size();
}

// A float that is not a number, or not a sensible one: what a hand-made packet may hold.
float oddFloat(Rng& rng) {
    static const float odd[] = {std::numeric_limits<float>::quiet_NaN(), -std::numeric_limits<float>::quiet_NaN(),
                                std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
                                std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(),
                                std::numeric_limits<float>::denorm_min(), -0.0f, 1e30f, -1e30f};
    return rng.chance(0.5f) ? odd[rng.irange(0, int(sizeof(odd) / sizeof(odd[0])) - 1)] : rng.range(-3000, 3000);
}
}  // namespace

static int testMalformedInput() {
    TestEnv env("MALFORMED INPUT TEST FAILED");
    // Every frame a room sends is checked as it goes: JSON for text, the net.js reading for snapshots.
    std::map<Client*, SnapView> views;
    int badJson = 0, badSnaps = 0;
    size_t texts = 0, snaps = 0;
    auto watch = [&](Room& room) {  // (a new room: what was sent before is forgotten, as a browser forgets it on a reconnect)
        views.clear();
        env.inbox.clear();
        room.send = [&](Client& c, const std::string& d, bool binary) {
            if (binary) {
                snaps++;
                if (!applySnapshot(d, views[&c])) badSnaps++;
                return;
            }
            texts++;
            env.inbox[&c] += d + "\n";
            if (!validJson(d) && ++badJson <= 3) std::printf("  (not JSON: %.160s)\n", d.c_str());
        };
    };
    auto pong = [&](Client& c) { return env.has(c, "\"t\":\"pong\""); };

    // ---- one opcode at a time, in an ordinary arena
    {
        Room::mutationDefault = 0;
        Room room(M_FFA, 71u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        watch(room);
        Client ann, menu;  // ann plays; menu stays on the start screen
        env.join(room, ann, "Ann");
        room.addClient(&menu);
        room.tick();
        Entity* ea = env.tankOf(room, ann);
        if (!ea) { env.fail("the tester spawns"); return env.bad; }
        TankData& t = *ea->tank;
        const uint8_t none = 0;
        room.onMessage(ann, &none, 0);  // an empty frame
        room.onMessage(menu, &none, 0);

        // input (1): flags, aim x, aim y. Anything shorter than the whole message changes nothing.
        ByteWriter in;
        in.u8(1); in.u8(16 | 8); in.f32(123); in.f32(-45);
        t.aim = {7, 7};
        t.fire = false;
        for (size_t n = 1; n < in.buf.size(); n++) env.sendRaw(room, ann, in.buf.substr(0, n));
        if (t.aim.x != 7 || t.aim.y != 7 || t.fire || t.move.x != 0) env.fail("a truncated input packet changes nothing");
        env.sendRaw(room, ann, in.buf);
        if (t.aim.x != 123 || t.aim.y != -45 || !t.fire) env.fail("a whole input packet is read");
        // Not-a-number and infinite aims are thrown away; huge ones are held to the edge of the view.
        for (float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()}) {
            env.input(room, ann, {bad, 10}, 0);
            env.input(room, ann, {10, bad}, 0);
        }
        if (t.aim.x != 123 || t.aim.y != -45 || !t.fire) env.fail("an input packet with a NaN or infinite aim is ignored");
        env.input(room, ann, {1e30f, -1e30f}, 16);
        if (t.aim.x != 5000 || t.aim.y != -5000) env.fail("a huge aim is clamped to 5000");
        env.input(room, ann, {std::numeric_limits<float>::denorm_min(), -0.0f}, 16);
        if (!std::isfinite(t.aim.x) || !std::isfinite(t.aim.y) || std::fabs(t.aim.x) > 1) env.fail("tiny and negative-zero aims are read as they are");
        room.tick();
        if (!std::isfinite(ea->pos.x) || !std::isfinite(ea->pos.y) || !std::isfinite(ea->angle)) env.fail("odd aims leave the tank's position and angle finite");

        // skill (2): no index, or one past the last stat.
        const int pts = t.skillPts;
        int sum = 0;
        for (int s : t.skills) sum += s;
        env.sendRaw(room, ann, std::string(1, '\x02'));
        for (int stat : {int(S_COUNT), int(S_COUNT) + 1, 200, 255}) env.spend(room, ann, stat);
        int sum2 = 0;
        for (int s : t.skills) sum2 += s;
        if (t.skillPts != pts || sum2 != sum) env.fail("a skill packet with no stat or an unknown stat spends nothing");

        // upgrade (3): half an id, ids past the end, and a computer-controlled class.
        const int def0 = t.def;
        env.sendRaw(room, ann, std::string("\x03\x05", 2));
        for (int id : {int(TANKS.size()), int(TANKS.size()) + 1, 0x7fff, 0xffff, tankIndex("Arena Closer"), tankIndex("Developer")})
            env.upgrade(room, ann, id);
        if (t.def != def0) env.fail("an upgrade to a class that does not exist, or that is out of reach, is refused");
        ann.dev = true;  // even a developer, who may take any class, only gets ones that exist
        for (int id : {int(TANKS.size()), 0xffff}) env.upgrade(room, ann, id);
        if (t.def != def0) env.fail("a developer's upgrade to a class that does not exist is refused");
        ann.dev = false;

        // latency probe (8): a short one gets no answer, a whole one gets its number back.
        for (size_t n = 0; n < 4; n++) env.sendRaw(room, ann, std::string("\x08\x01\x02\x03", n + 1));
        if (pong(ann)) env.fail("a truncated latency probe gets no answer");
        env.sendRaw(room, ann, std::string("\x08\x2a\x00\x00\x00", 5));
        if (!env.has(ann, "\"t\":\"pong\",\"v\":42")) env.fail("a latency probe gets its number back");

        // Unknown opcodes, with and without a payload: no answer, no change, and not counted as playing.
        env.inbox.clear();
        const int act = ann.lastActTick;
        const Vec2 aim = t.aim;
        Rng rng(5);
        for (int op = 13; op <= 255; op++)  // (11, the tab's token, is checked in testKeepTank; 12, team chat, in the rules)
            for (int len : {0, 1, 9, 64}) {
                std::string m(1, char(op));
                for (int k = 0; k < len; k++) m.push_back(char(rng.irange(0, 255)));
                env.sendRaw(room, ann, m);
                env.sendRaw(room, menu, m);
            }
        if (!env.inbox[&ann].empty() || !env.inbox[&menu].empty() || t.def != def0 || t.aim.x != aim.x || ann.lastActTick != act || ann.dev)
            env.fail("unknown opcodes are ignored");

        // A client still on the start screen has no tank: what needs one does nothing.
        for (int op = 1; op <= 10; op++) {
            if (op == 5) continue;  // (the developer-code reply is checked below)
            std::string m(1, char(op));
            for (int k = 0; k < 12; k++) m.push_back(char(rng.irange(0, 255)));
            env.sendRaw(room, menu, m);
        }
        if (menu.tankId || menu.played || menu.inDom) env.fail("packets from the start screen do not make a tank");

        // Names and chat lines far beyond their limits.
        Client bob;
        env.join(room, bob, std::string(100000, 'B'));
        Client eve;
        env.join(room, eve, std::string("\x01\x02\x03\x1f", 4));
        Client quo;
        env.join(room, quo, "\"</script>\\\n\x7f\xC3\xA9");
        room.tick();
        if (!env.tankOf(room, bob) || bob.name.size() != 18) env.fail("a very long name is cut to 18 characters");
        if (eve.name != "Unnamed") env.fail("a name of nothing but control characters becomes Unnamed");
        Client ghost, flip;
        env.join(room, ghost, "\xE2\x80\x8B\xE2\x80\x8B\xC2\xAD\xE2\x81\xA0");  // zero-width spaces, a soft hyphen, a word joiner
        env.join(room, flip, "\xE2\x80\xAE" "Flip");                               // a right-to-left override
        room.tick();
        if (ghost.name != "Unnamed" || !env.tankOf(room, ghost)) env.fail("a name of nothing but invisible characters becomes Unnamed");
        if (flip.name != "Flip" || !env.tankOf(room, flip)) env.fail("a right-to-left override is taken out of a name");
        if (quo.name.find('\n') != std::string::npos || !env.tankOf(room, quo)) env.fail("control characters are taken out of a name");
        env.inbox.clear();
        auto say = [&](Client& c, const std::string& text) { env.sendRaw(room, c, std::string(1, '\x09') + text); };
        say(ann, std::string(1 << 20, 'z'));  // a megabyte
        if (env.has(bob, "\"t\":\"chat\"")) env.fail("a chat line of a megabyte is dropped");
        say(ann, std::string(4 * CHAT_MAX_CHARS, 'q'));  // the most the server reads, cut to the most it sends
        if (!env.has(bob, std::string(CHAT_MAX_CHARS, 'q') + "\"") || env.has(bob, std::string(CHAT_MAX_CHARS + 1, 'q')))
            env.fail("a chat line at the size limit is cut to the line length");
        for (int t2 = 0; t2 < 3 * TICK_RATE; t2++) room.tick();
        env.inbox.clear();
        say(quo, std::string("a\0b\"c\\d", 7));
        if (!env.has(bob, "\"text\":\"a b\\\"c\\\\d\"")) env.fail("a chat line with a NUL byte, a quote and a backslash is escaped");
        // A developer code far too long for any box: refused, and the reply is ordinary.
        room.devCode = "a-long-enough-code";
        env.inbox.clear();
        env.sendRaw(room, menu, std::string(1, '\x05') + std::string(200000, 'k'));
        if (menu.dev || !env.has(menu, "\"t\":\"dev\",\"ok\":0")) env.fail("an oversized developer code is refused");
        for (Client* c : {&ann, &menu, &bob, &eve, &quo, &ghost, &flip}) room.removeClient(c);
    }

    // ---- the Sandbox panel (10): truncated commands, ids past the end, NaN positions
    {
        Room room(M_SANDBOX, 72u);
        watch(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity* ea = env.tankOf(room, ann);
        if (!ea) { env.fail("the Sandbox tester spawns"); return env.bad; }
        env.sand(room, ann, 3, 0, 0, {0, 0});  // no natural polygons, so every polygon is one the panel made
        room.tick();
        ann.sandTokens = 6;
        ByteWriter w;
        w.u8(10); w.u8(1); w.u8(F_SQUARE); w.u8(0); w.f32(200); w.f32(0);
        for (size_t n = 1; n < w.buf.size(); n++) env.sendRaw(room, ann, w.buf.substr(0, n));
        room.tick();
        if (room.countKind(K_FOOD) != 0 || ann.sandTokens < 5.9f) env.fail("a truncated Sandbox command does nothing and costs nothing");
        for (float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
            env.sand(room, ann, 1, F_SQUARE, 0, {bad, 0});
            env.sand(room, ann, 1, F_SQUARE, 0, {0, bad});
        }
        room.tick();
        if (room.countKind(K_FOOD) != 0) env.fail("a Sandbox command at a NaN or infinite position does nothing");
        ann.sandTokens = 6;
        const int bosses = room.statBosses;
        env.sand(room, ann, 2, 255, 0, {300, 0});  // a boss that does not exist
        env.sand(room, ann, 1, 255, 255, {1e30f, -1e30f});  // shape, size, crasher and mutation all past their ends, far off the map
        room.tick();
        bool shaped = false;
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_FOOD)
                shaped = e->shape < F_COUNT && e->mut < MU_COUNT && e->pos.x >= 0 && e->pos.y >= 0 && e->pos.x <= room.W && e->pos.y <= room.H;
        if (room.statBosses != bosses) env.fail("a Sandbox boss that does not exist is not summoned");
        if (!shaped) env.fail("a Sandbox polygon with every field past its end is made in range, inside the arena");
        ann.sandTokens = 6;
        env.sand(room, ann, 5, 255, 0, {0, 0});
        if (ea->tank->level != MAX_LEVEL) env.fail("a Sandbox level past the last is the last level");
        env.sand(room, ann, 5, 0, 0, {0, 0});
        if (ea->tank->level != 1) env.fail("a Sandbox level of 0 is level 1");
        for (uint32_t cmd : {0u, 11u, 99u, 255u}) env.sand(room, ann, cmd, 255, 255, {0, 0});
        room.tick();
        if (!env.tankOf(room, ann)) env.fail("unknown Sandbox commands are ignored");
        room.removeClient(&ann);
    }

    // ---- jsonEscape (proto.cpp puts names and chat through it) makes a JSON string of any bytes at all
    {
        bool fine = true;
        for (int b = 0; b < 256 && fine; b++)
            fine = validJson("\"" + jsonEscape(std::string(1, char(b)) + "x" + std::string(1, char(b))) + "\"");
        Rng rng(77);
        for (int k = 0; k < 2000 && fine; k++) {
            std::string s;
            for (int n = rng.irange(0, 40); n > 0; n--) s.push_back(char(rng.irange(0, 255)));
            fine = validJson("\"" + jsonEscape(s) + "\"");
        }
        if (!fine) env.fail("jsonEscape turns any bytes, control characters and broken UTF-8 included, into a valid JSON string");
    }

    // ---- fuzzing: random packets from three clients, with ticks in between, in four kinds of arena
    int fuzzed = 0;
    for (Mode mode : {M_SANDBOX, M_DOM, M_MOTHER, M_TAG}) {
        Room room(mode, 73u + uint32_t(mode));
        room.devCode = "fuzzing-code-123";
        watch(room);
        Client ann, bea, menu;
        env.join(room, ann, "Ann");
        env.join(room, bea, "Bea");
        room.addClient(&menu);
        Rng rng(1000 + uint32_t(mode));
        for (int i = 0; i < 3000; i++) {
            Client& who = i % 3 == 0 ? ann : i % 3 == 1 ? bea : menu;
            const int op = rng.chance(0.85f) ? rng.irange(0, 11) : rng.irange(0, 255);
            ByteWriter m;
            m.u8(uint32_t(op));
            if (rng.chance(0.5f)) {  // the shape of a real message, with odd values in it
                if (op == 1) { m.u8(uint32_t(rng.irange(0, 255))); m.f32(oddFloat(rng)); m.f32(oddFloat(rng)); if (rng.chance(0.5f)) m.u8(uint32_t(rng.irange(0, 255))); }
                else if (op == 2) m.u8(uint32_t(rng.irange(0, 15)));
                else if (op == 3) m.u16(uint32_t(rng.chance(0.5f) ? rng.irange(0, int(TANKS.size()) + 3) : rng.irange(0, 0xffff)));
                else if (op == 10) { for (int k = 0; k < 3; k++) m.u8(uint32_t(rng.irange(0, 12))); m.f32(oddFloat(rng)); m.f32(oddFloat(rng)); }
            }
            const int extra = rng.chance(0.7f) ? rng.irange(0, 12) : rng.irange(0, 300);
            for (int k = 0; k < extra; k++) m.u8(uint32_t(rng.irange(0, 255)));
            const size_t cut = rng.chance(0.2f) ? size_t(rng.irange(0, int(m.buf.size()))) : m.buf.size();
            room.onMessage(who, (const uint8_t*)m.buf.data(), cut);
            fuzzed++;
            if (i % 3 == 2) room.tick();
            if (i % 600 == 599) { env.spawn(room, ann, "Ann"); env.spawn(room, bea, "Bea"); }  // keep them playing
        }
        for (int t = 0; t < 60; t++) room.tick();
        // Whatever was sent, the arena is still a sensible one.
        int odd = 0;
        for (Entity* e : room.ents) {
            if (e->dead) continue;
            if (!std::isfinite(e->pos.x) || !std::isfinite(e->pos.y) || !std::isfinite(e->vel.x) || !std::isfinite(e->vel.y) ||
                !std::isfinite(e->angle) || !std::isfinite(e->hp) || e->hp > e->maxHp + 1e-3f || !std::isfinite(e->size) || e->size <= 0)
                odd++;
            if (e->kind == K_TANK) {
                const TankData& t = *e->tank;
                if (t.def < 0 || size_t(t.def) >= TANKS.size() || t.skillPts < 0 || t.level < 1 || t.level > MAX_LEVEL || !std::isfinite(t.score) ||
                    !std::isfinite(t.aim.x) || !std::isfinite(t.aim.y) || std::fabs(t.aim.x) > 5000 || std::fabs(t.aim.y) > 5000)
                    odd++;
                for (int s : t.skills)
                    if (s < 0 || s > 15) odd++;
            }
        }
        if (odd) { std::printf("  (%s: %d odd entities)\n", room.key.c_str(), odd); env.fail("random packets leave every entity finite and in range"); }
        for (Client* c : {&ann, &bea, &menu}) room.removeClient(c);
    }
    if (badJson) env.fail(std::to_string(badJson) + " text frames were not well-formed JSON");
    if (badSnaps) env.fail(std::to_string(badSnaps) + " snapshots could not be read the way net.js reads them");
    if (texts < 100 || snaps < 1000) env.fail("the frames the server sent were checked");
    std::printf("malformed input: %s (truncated, unknown and out-of-range packets, NaN and infinite numbers, oversized names, chat and codes; "
                "%d random packets in 4 modes; %zu text frames all JSON, %zu snapshots all readable)\n",
                env.ok() ? "ok" : "FAILED", fuzzed, texts, snaps);
    return env.bad;
}

// --- spawn protection and drones ------------------------------------------------------------------
// A drone class has its drones out before its protection ends. They must not be a way to fight
// from behind it: while the tank is protected they keep beside it and hurt nothing, even what they
// touch; ordering them about ends the protection, and from then on they fight as ever.
// The developer code: wrong codes lock out the address they came from and nobody else.
static int devCodeTest() {
    TestEnv env("DEVELOPER CODE TEST FAILED");
    Room::devGuardClear();
    Room::devClockShift = 0;
    Room::devQuiet = true;
    Room room(M_FFA, 77u);
    std::unordered_map<Client*, std::string> last;
    room.send = [&](Client& c, const std::string& d, bool) { if (d.find("\"t\":\"dev\"") != std::string::npos) last[&c] = d; };
    const std::string right = "selftest-code";
    auto code = [&](Client& c, const std::string& text) {  // 5: a developer code
        last[&c].clear();
        env.sendRaw(room, c, std::string(1, char(5)) + text);
        return last[&c];
    };
    auto waitOf = [](const std::string& reply) {
        size_t p = reply.find("\"wait\":");
        return p == std::string::npos ? 0 : std::atoi(reply.c_str() + p + 7);
    };
    auto later = [](double seconds) { Room::devClockShift += seconds; };
    Client off, ann, ann2, bea, cal, dee, late;
    ann.addr = ann2.addr = "10.1.0.1"; bea.addr = "10.1.0.2"; cal.addr = "10.1.0.3"; dee.addr = "10.1.0.4"; late.addr = "10.1.0.1";
    for (Client* c : {&off, &ann, &ann2, &bea, &cal, &dee, &late}) room.addClient(c);

    // 1. No code set: nobody gets in, and the reply says so.
    off.addr = "10.1.0.9";
    if (code(off, right).find("\"off\":1") == std::string::npos || off.dev) env.fail("a server without a code says so and lets nobody in");
    room.devCode = right;

    // 2. Five wrong codes from one address lock that address out for ten minutes ...
    std::string r;
    for (int i = 0; i < 5; i++) { r = code(ann, "wrong-guess-" + std::to_string(i)); later(1.1); }
    if (waitOf(r) != 600) env.fail("the fifth wrong code locks the address out for 600 seconds");
    r = code(ann, right);
    if (ann.dev || waitOf(r) < 590) env.fail("a locked-out address is refused even with the right code");
    r = code(ann2, right);
    if (ann2.dev || waitOf(r) < 590) env.fail("a second connection from the locked-out address is refused too");
    // ... and nobody else: the owner, on another address, gets in.
    if (code(bea, right).find("\"ok\":1") == std::string::npos || !bea.dev) env.fail("another address still gets in with the right code");

    // 3. One code a second per connection: a code sent sooner is not looked at and not counted.
    code(cal, "wrong-guess");
    r = code(cal, right);
    if (cal.dev || waitOf(r) != 1) env.fail("a code sent within a second of the last one is not looked at");
    later(1.1);
    if (!(code(cal, right).find("\"ok\":1") != std::string::npos && cal.dev)) env.fail("the right code is accepted a second later");
    if (Room::devGuardCount() != 1) env.fail("an address that gets the code right is forgotten (only the locked-out one is remembered)");

    // 4. The lock-out ends, and the next one for the same address is twice as long.
    later(600);
    for (int i = 0; i < 5; i++) { r = code(ann, "wrong-again-" + std::to_string(i)); later(1.1); }
    if (waitOf(r) != 1200) env.fail("the second lock-out of an address lasts 1200 seconds");
    later(1200);
    if (code(late, right).find("\"ok\":1") == std::string::npos || !late.dev) env.fail("after the lock-out the right code is accepted again");

    // 5. Four wrong codes, a long pause, four more: no lock-out (old mistakes are forgotten).
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < 4; i++) { r = code(dee, "typo-" + std::to_string(i)); later(1.1); }
        later(601);
    }
    if (waitOf(r) != 0 || !(code(dee, right).find("\"ok\":1") != std::string::npos)) env.fail("slow typing mistakes do not add up to a lock-out");

    // 6. Guesses from very many addresses: none of them gets in, the table stays small, and the
    //    owner is still let in afterwards. (This is what locked everybody out up to v8.)
    Room::devGuardClear();
    std::vector<std::unique_ptr<Client>> crowd;
    for (int i = 0; i < 6000; i++) {
        crowd.push_back(std::make_unique<Client>());
        crowd.back()->addr = "172." + std::to_string(16 + i / 65536) + "." + std::to_string((i / 256) % 256) + "." + std::to_string(i % 256);
        room.addClient(crowd.back().get());
        code(*crowd.back(), "guess-" + std::to_string(i));
        if (crowd.back()->dev) env.fail("a wrong code let somebody in");
    }
    if (Room::devGuardCount() > 4096) env.fail("the table of addresses stays at 4096 or fewer");
    Client owner;
    owner.addr = "10.1.0.50";
    room.addClient(&owner);
    if (code(owner, right).find("\"ok\":1") == std::string::npos || !owner.dev) env.fail("the owner gets in while thousands of addresses are guessing");
    for (auto& c : crowd) room.removeClient(c.get());

    // 7. A page of another site (net::Conn::foreignPage) on the owner's own address: its codes are not
    //    looked at, the right one included, and its wrong ones lock nobody out.
    Room::devGuardClear();
    Client page, mine;
    page.addr = mine.addr = "127.0.0.1";
    page.codesOk = false;
    room.addClient(&page);
    room.addClient(&mine);
    bool foreignOk = true;
    for (int i = 0; i < 6; i++) { foreignOk = foreignOk && code(page, "wrong-from-elsewhere-" + std::to_string(i)).find("\"foreign\":1") != std::string::npos; later(1.1); }
    foreignOk = foreignOk && code(page, right).find("\"foreign\":1") != std::string::npos && !page.dev;
    if (!foreignOk || Room::devGuardCount() != 0) env.fail("codes from a page that is not this server's own are not looked at, nor counted");
    if (code(mine, right).find("\"ok\":1") == std::string::npos || !mine.dev) env.fail("another site's wrong codes do not lock the owner on the same address out");
    for (Client* c : {&off, &ann, &ann2, &bea, &cal, &dee, &late, &owner, &page, &mine}) room.removeClient(c);
    Room::devGuardClear();
    Room::devClockShift = 0;
    Room::devQuiet = false;
    if (env.ok()) std::printf("developer code: ok (off without a code; five wrong codes lock out one address and nobody else; one code a second; "
                          "the next lock-out is twice as long; 6000 guessing addresses do not keep the owner out; another site's page is not listened to)\n");
    return env.bad;
}

// The "Whole server" leaderboard holds score earned in play: no Sandbox tanks, no developers. And the
// snapshot tells a player how much Frost and a flag slow their own tank, for the browser's prediction.
static int boardAndMoveTest() {
    TestEnv env("LEADERBOARD AND MOVEMENT TEST FAILED");
    Room::devGuardClear();
    Room ffa(M_FFA, 501u), box(M_SANDBOX, 502u), ctf(M_CTF, 503u);
    for (Room* r : {&ffa, &box, &ctf}) TestEnv::mute(*r);
    ffa.devCode = "selftest-dev-code";
    Client player, sandy, dev, runner;
    TestEnv::join(ffa, player, "Earned");
    TestEnv::join(box, sandy, "Sandboxer");
    ffa.addClient(&dev);
    TestEnv::sendRaw(ffa, dev, std::string(1, char(5)) + "selftest-dev-code");
    TestEnv::spawn(ffa, dev, "Devtank");
    TestEnv::join(ctf, runner, "Runner");
    for (int t = 0; t < 40; t++) { ffa.tick(); box.tick(); ctf.tick(); }
    auto tankOf = [](Room& r, const Client& c) -> Entity* {
        for (Entity* e : r.ents)
            if (!e->dead && e->kind == K_TANK && e->tank->client == &c) return e;
        return nullptr;
    };
    Entity *mine = tankOf(ffa, player), *sand = tankOf(box, sandy), *devTank = tankOf(ffa, dev);
    if (!mine || !sand || !devTank || !dev.dev) { env.fail("the players are in their arenas"); return env.bad; }
    mine->tank->score = 1e6;                          // ahead of the bots
    sand->tank->score = devTank->tank->score = 5e7;  // far ahead of anyone
    const std::string board = Room::buildGlobalBoard();
    if (board.find("\"Earned\"") == std::string::npos) env.fail("a player's tank is on the whole-server leaderboard");
    if (board.find("Sandboxer") != std::string::npos) env.fail("a Sandbox tank is not on the whole-server leaderboard");
    if (board.find("Devtank") != std::string::npos) env.fail("a developer's tank is not on the whole-server leaderboard");
    // ...nor while it waits, in an ordinary class, for a developer whose tab has gone
    Client away;
    ffa.addClient(&away);
    TestEnv::sendRaw(ffa, away, std::string(1, char(11)) + "selftest-token-0");
    TestEnv::sendRaw(ffa, away, std::string(1, char(5)) + "selftest-dev-code");
    TestEnv::spawn(ffa, away, "Awaydev");
    ffa.tick();
    Entity* waiting = tankOf(ffa, away);
    if (!waiting || !away.dev) { env.fail("the second developer is in the arena"); return env.bad; }
    const uint32_t waitingId = waiting->id;
    waiting->tank->def = tankIndex("Twin");
    waiting->tank->score = 5e7;
    ffa.removeClient(&away);
    ffa.tick();
    if (std::none_of(ffa.ents.begin(), ffa.ents.end(), [&](const Entity* e) { return e->id == waitingId && !e->dead && !e->tank->client; })) env.fail("a developer's tank waits for them");
    if (Room::buildGlobalBoard().find("Awaydev") != std::string::npos) env.fail("a developer's waiting tank is not on the whole-server leaderboard");

    // The two numbers after the kill bar: the part of its speed the tank covers, and how hard it accelerates.
    auto moveBytes = [](const std::string& packet, int& cover, int& push) {
        ByteReader r((const uint8_t*)packet.data(), packet.size());
        r.u8(); r.u32(); r.u8(); r.f32(); r.f32(); r.f32(); r.u32(); r.u32(); r.u8(); r.f32(); r.u8();
        for (int i = 0; i < S_COUNT; i++) r.u8();
        r.u16();
        for (uint32_t n = r.u8(); n > 0; n--) r.u16();
        r.u16(); r.u16(); r.u16(); r.u16();
        cover = int(r.u8());
        push = int(r.u8());
        return r.ok;
    };
    int cover = 0, push = 0;
    Entity* run = tankOf(ctf, runner);
    if (!run || !moveBytes(ctf.fullSnapshot(runner), cover, push) || cover != 255 || push != 255) env.fail("an unslowed tank is told 255 and 255");
    if (run) {
        run->tank->invuln = 0;
        ctf.applyFx(*run, ST_ICE, 0.3f, 3, 1, 0, 0, nullptr);
        const float slow = run->st ? run->st->iSlow : 0;
        moveBytes(ctf.fullSnapshot(runner), cover, push);
        if (slow <= 0 || std::abs(cover - int((1 - slow) * 255 + 0.5f)) > 1 || push != 255) env.fail("a tank under Frost is told the part of its speed it covers");
        // Pick up the enemy flag: a carrier accelerates 15% less.
        const int enemy = 1 - run->team;
        const Vec2 flag = ctf.flagAt(enemy);
        for (int t = 0; t < 3; t++) {
            run->pos = flag;
            run->vel = {};
            run->tank->invuln = 0;
            ctf.tick();
        }
        run->pos = flag + Vec2{90, 0};  // a carrier takes the flag along
        ctf.tick();
        const bool carrying = (ctf.flagAt(enemy) - run->pos).len() < 1;
        moveBytes(ctf.fullSnapshot(runner), cover, push);
        if (!carrying || push != int(0.85f * 255 + 0.5f)) env.fail("a flag carrier is told it accelerates 15% less");
    }
    ffa.removeClient(&player); ffa.removeClient(&dev); box.removeClient(&sandy); ctf.removeClient(&runner);
    Room::devGuardClear();
    if (env.ok()) std::printf("leaderboard and movement: ok (the whole-server list leaves out the Sandbox and developers; Frost and a flag reach the player's prediction)\n");
    return env.bad;
}

static int protectionTest() {
    TestEnv env("SPAWN PROTECTION TEST FAILED");
    Room room(M_SANDBOX, 31u);
    env.mute(room);
    Client zed, ann;
    env.join(room, zed, "Zed");
    env.join(room, ann, "Ann");
    room.tick();
    Entity* ez = env.tankOf(room, zed);
    Entity* ea = env.tankOf(room, ann);
    if (!ez || !ea) { env.fail("the testers spawn"); return env.bad; }
    env.sand(room, zed, 3, 0, 0, {0, 0});    // no natural polygons
    env.sand(room, zed, 5, 45, 0, {0, 0});   // level 45
    env.become(room, zed, {"Overlord"});
    const Vec2 home{2000, 2000};
    ez->pos = home;
    const float orbit = ez->size * 3.2f + 30;  // where idle drones circle (Room::thinkDrone)
    env.sand(room, zed, 1, uint32_t(F_SQUARE), 0, {0, -orbit});  // a square and an unprotected enemy tank, both right in the drones' path
    ea->tank->invuln = 0;
    room.tick();
    Entity* square = nullptr;
    for (Entity* e : room.ents)
        if (!e->dead && e->kind == K_FOOD) square = e;
    if (!square) { env.fail("the test's square exists"); return env.bad; }
    const uint32_t squareId = square->id;
    auto squareNow = [&]() { return env.entity(room, squareId); };
    auto hold = [&]() {  // nobody drifts: the drones shove what they touch
        ez->pos = home; ez->vel = {0, 0};
        ea->pos = home + Vec2{orbit, 0}; ea->vel = {0, 0};
        if (Entity* sq = squareNow()) { sq->pos = home + Vec2{0, -orbit}; sq->vel = {0, 0}; }
    };
    int touches = 0;
    float farthest = 0;
    for (int t = 0; t < 8 * TICK_RATE && env.ok(); t++) {  // eight seconds: well past the plain three, the tank has not moved or fired
        hold();
        env.input(room, zed, {100, 0}, 0);
        room.tick();
        Entity* sq = squareNow();
        if (ez->tank->invuln <= 0) env.fail("a tank that neither moves nor fires stays protected");
        else if (!sq || sq->hp < sq->maxHp) env.fail("a protected tank's drones do not hurt a polygon");
        else if (ea->hp < ea->maxHp || ea->shield < ea->maxShield) env.fail("a protected tank's drones do not hurt a tank");
        for (Entity* e : room.ents) {
            if (e->dead || e->kind != K_DRONE || e->owner != ez->id) continue;
            if (e->hp < e->maxHp) { env.fail("a protected tank's drones are not hurt either"); break; }
            farthest = std::max(farthest, (e->pos - ez->pos).len());
            for (Entity* x : {ea, sq})
                if (x && (e->pos - x->pos).len() < e->size + x->size) touches++;
        }
    }
    if (env.ok() && ez->tank->drones != TANKS[size_t(ez->tank->def)].maxDrones) env.fail("a protected drone tank still has its drones launched and waiting");
    if (env.ok() && touches < 20) env.fail("the test never had a drone touch the square or the tank (it proves nothing)");
    if (env.ok() && farthest > orbit + 80) env.fail("a protected tank's drones keep beside it");
    // the second button orders drones about: that is fighting, and ends the protection
    hold();
    env.input(room, zed, {-300, 0}, 32);
    room.tick();
    if (env.ok() && ez->tank->invuln != 0) env.fail("ordering drones about with the second button ends spawn protection");
    bool hurt = false;
    for (int t = 0; t < 10 * TICK_RATE && env.ok() && !hurt; t++) {
        hold();
        env.input(room, zed, {orbit, 0}, 16);  // send them at Ann
        room.tick();
        hurt = ea->hp < ea->maxHp || ea->shield < ea->maxShield || env.tankOf(room, ann) == nullptr;
        if (!env.tankOf(room, ann)) break;
    }
    if (env.ok() && !hurt) env.fail("once protection has ended the drones fight as before");
    // a Hunter's second button only zooms: it must not cost the tank its protection
    Client hal;
    room.addClient(&hal);
    env.spawn(room, hal, "Hal");
    room.tick();
    if (Entity* eh = env.tankOf(room, hal)) {
        env.become(room, hal, {"Hunter"});
        for (int t = 0; t < 2 * TICK_RATE; t++) { env.input(room, hal, {200, 0}, 32); room.tick(); }
        if (TANKS[size_t(eh->tank->def)].name != "Hunter" || eh->tank->invuln <= 0) env.fail("zooming with the second button does not end spawn protection");
    } else env.fail("the zoom tester spawns");
    for (Client* c : {&zed, &ann, &hal}) room.removeClient(c);
    std::printf("spawn protection: %s (drones launched but passive and harmless: %d contacts without damage; the second button ends it; zoom does not)\n",
                env.ok() ? "ok" : "FAILED", touches);
    return env.bad;
}

// --- how rounds are decided (modes.cpp) ----------------------------------------------------------
// How a round is decided when nobody reaches the goal: Capture the Flag and Mothership when time is up, overtime and a
// draw; a contested hill; the closing circle of Battle Royale, and a battle that nobody survives.
static int testEndings() {
    TestEnv env("ENDING TEST FAILED");
    struct Duel {  // Blue's Ann and Green's Ben, whom nothing hurts, and nobody else
        Room room;
        Client a, b;
        Entity *ann = nullptr, *ben = nullptr;
        Duel(TestEnv& env, Variant v, uint32_t seed) : room(v, seed) {
            room.setBots(0);
            room.bossEvery = 0;
            room.idleTicks = 0;
            env.wire(room);
            env.join(room, a, "Ann");
            env.join(room, b, "Ben");
            room.tick();
            ann = env.tankOf(room, a);
            ben = env.tankOf(room, b);
            if (ann && ben && ann->team == 1) { std::swap(ann, ben); }
            if (ann && ben) ready();
        }
        void ready() {
            for (Entity* e : {ann, ben}) { e->tank->invuln = 0; e->tank->invincible = true; }
        }
        ~Duel() {
            room.removeClient(&a);
            room.removeClient(&b);
        }
        void put(Entity* e, Vec2 at) { e->pos = at; e->vel = {0, 0}; }
        void capture() {  // Ann fetches Green's flag
            const Vec2 home = room.flagAt(0);
            put(ann, room.flagAt(1));
            room.tick();
            put(ann, home);
            room.tick();
            put(ann, {room.W / 2, 60});
        }
    };
    // --- Capture the Flag, level at the end: overtime, and the next capture wins
    for (bool level : {true, false}) {
        env.inbox.clear();
        Duel d(env, M_CTF, 610u);
        if (!d.ann || !d.ben || d.ann->team != 0 || d.ben->team != 1) { env.fail("set-up: one tank on each side"); return env.bad; }
        d.put(d.ben, {d.room.W / 2, d.room.H - 60});
        d.put(d.ann, {d.room.W / 2, 60});
        const double score = d.ann->tank->score;
        if (!level) {
            d.capture();
            if (d.room.statFlagCaps != 1 || d.room.statWins != 0) env.fail("one capture counts, and does not win Capture the Flag yet");
            if (d.ann->tank->score < score + 3000) env.fail("a capture is worth 3,000 score");
        }
        for (int t = 0; t < (CTF_TIME - 5) * TICK_RATE; t++) d.room.tick();
        if (d.room.statWins != 0 || env.has(d.a, "OVERTIME")) env.fail("Capture the Flag is not decided before its time");
        for (int t = 0; t < 7 * TICK_RATE; t++) d.room.tick();
        if (level) {
            if (d.room.statWins != 0 || !env.has(d.a, "OVERTIME")) env.fail("Capture the Flag goes to overtime when the score is level");
            d.capture();
        }
        if (d.room.statWins != 1 || !env.has(d.a, "BLUE HAS WON THE GAME!")) env.fail(level ? "the first capture in overtime wins" : "the team with more captures wins when time is up");
    }
    // ...and when both flags are captured in the same tick, both count: level at the goal or in overtime is a draw
    for (int blue : {0, 1, 2}) {  // (the captures each side has before: 2 to 2, 2 to 0, and 0 to 0 in overtime)
        env.inbox.clear();
        Duel d(env, M_CTF, 615u);
        if (!d.ann || !d.ben || d.ann->team != 0 || d.ben->team != 1) { env.fail("set-up: one tank on each side"); return env.bad; }
        const Vec2 home[2] = {d.room.flagAt(0), d.room.flagAt(1)};
        auto carry = [&](bool ann, bool ben) {  // each named one fetches the other side's flag and brings it home, in the same tick
            d.put(d.ann, ann ? home[1] : Vec2{d.room.W / 2, 60});
            d.put(d.ben, ben ? home[0] : Vec2{d.room.W / 2, d.room.H - 60});
            d.room.tick();
            if (ann) d.put(d.ann, home[0]);
            if (ben) d.put(d.ben, home[1]);
            d.room.tick();
            d.put(d.ann, {d.room.W / 2, 60});
            d.put(d.ben, {d.room.W / 2, d.room.H - 60});
            d.room.tick();
        };
        int caps = 0;
        if (blue < 2)
            for (int i = 0; i < 2; i++) {
                carry(true, false);
                caps++;
                if (blue == 0) { carry(false, true); caps++; }
            }
        else
            for (int t = 0; t < (CTF_TIME + 2) * TICK_RATE; t++) d.room.tick();
        if (d.room.statFlagCaps != caps || d.room.statWins != 0 || (blue == 2) != env.has(d.a, "OVERTIME")) env.fail("set-up: the captures before the last ones");
        carry(true, true);
        if (d.room.statFlagCaps != caps + 2 || d.room.statWins != 1) env.fail("two flags captured in one tick both count, and end the game");
        const bool draw = env.has(d.a, "\"text\":\"DRAW\""), won = env.has(d.a, "BLUE HAS WON THE GAME!");
        if (env.has(d.a, "GREEN HAS WON THE GAME!") || draw != (blue != 1) || won != (blue == 1)) env.fail(blue == 1 ? "...and the side with more captures wins" : "...and a level score is a draw");
    }
    // --- King of the Hill: nobody scores while the hill is contested, nor for a tank that waits for its player
    {
        env.inbox.clear();
        Duel d(env, M_KOTH, 611u);
        auto points = [&] {  // Blue's and Green's, from the latest leaderboard message
            const std::string& in = env.inbox[&d.a];
            const size_t at = in.rfind("\"koth\":{\"score\":[");
            return at == std::string::npos ? std::string("?") : in.substr(at + 16, in.find(']', at) - at - 15);
        };
        auto hold = [&](bool ann, bool ben, int seconds) {
            for (int t = 0; t < seconds * TICK_RATE; t++) {
                d.put(d.ann, ann ? d.room.hill() + Vec2{-150, 0} : Vec2{d.room.W / 2, 60});
                d.put(d.ben, ben ? d.room.hill() + Vec2{150, 0} : Vec2{d.room.W / 2, d.room.H - 60});
                d.room.tick();
            }
        };
        hold(true, false, 5);
        hold(true, true, 2);
        const std::string before = points();
        hold(true, true, 10);
        if (before == "[0,0]" || before == "?" || points() != before) env.fail("nobody scores on a contested hill (" + before + ", then " + points() + ")");
        hold(false, true, 5);
        if (points() == before) env.fail("a team alone on the hill scores");
    }
    // --- Mothership: when time is up the one in better shape wins; two that are level make a draw
    for (int hurt : {-1, 0, 1}) {
        env.inbox.clear();
        Duel d(env, M_MOTHER, 612u);
        for (int t = 0; t < (MOTHER_TIME - 4) * TICK_RATE; t++) d.room.tick();
        if (d.room.statWins != 0) env.fail("a Mothership game is not decided before its time");
        for (int t = 0; t < 8 * TICK_RATE && !d.room.closing() && d.room.statWins == 0; t++) {
            for (Entity* e : d.room.ents)
                if (!e->dead && e->kind == K_TANK && e->tank->role == R_MOTHER) e->hp = e->maxHp * (e->team == hurt ? 0.5f : 1.f);
            d.room.tick();
        }
        const char* const want = hurt < 0 ? "DRAW" : hurt == 0 ? "GREEN HAS WON THE GAME!" : "BLUE HAS WON THE GAME!";
        if (d.room.statWins != 1 || !env.has(d.a, want)) env.fail(std::string("when time is up a Mothership game ends as it stands (") + want + ")");
    }
    // --- Battle Royale: the ground outside the circle hurts, inside it does not; and nobody may survive
    {
        env.inbox.clear();
        Duel d(env, M_BR, 613u);
        for (int t = 0; t < 90 * TICK_RATE && !d.room.battleBegun(); t++) d.room.tick();
        if (!d.room.battleBegun()) { env.fail("set-up: the battle begins"); return env.bad; }
        const Vec2 mid = d.room.zoneCentre({10, 10}), out{mid.x < d.room.W / 2 ? d.room.W - 300 : 300, mid.y};
        for (int t = 0; t < BR_SHRINK * TICK_RATE && d.room.safeAt(out); t++) d.room.tick();
        TestEnv::clearFood(d.room);
        for (Entity* e : {d.ann, d.ben}) { e->tank->invincible = false; e->hp = e->maxHp; e->shield = 0; }
        for (int t = 0; t < TICK_RATE; t++) {
            d.put(d.ann, mid);
            d.put(d.ben, out);
            d.room.tick();
        }
        if (d.ann->hp < d.ann->maxHp || d.ben->hp > d.ben->maxHp * 0.95f) env.fail("the ground outside the safe circle hurts, and only that");
        d.ann->hp = d.ben->hp = 0;
        for (int t = 0; t < 3; t++) d.room.tick();
        if (d.room.statWins != 1 || !env.has(d.a, "NOBODY SURVIVED")) env.fail("a battle that nobody survives ends too");
    }
    // ...and one whose last tanks cannot be destroyed (two developers with damage off) ends once the circle has closed
    {
        env.inbox.clear();
        Duel d(env, M_BR, 614u);
        for (Entity* e : {d.ann, d.ben}) e->tank->god = true;  // (it stays so when they gain a level)
        for (int t = 0; t < 90 * TICK_RATE && !d.room.battleBegun(); t++) { d.ready(); d.room.tick(); }
        if (!d.room.battleBegun()) { env.fail("set-up: the battle begins"); return env.bad; }
        for (int t = 0; t < (BR_SHRINK - 2) * TICK_RATE; t++) d.room.tick();
        if (d.room.statWins != 0) env.fail("two tanks that nothing can destroy fight on while the circle is open");
        for (int t = 0; t < 4 * TICK_RATE; t++) d.room.tick();
        if (d.room.statWins != 1 || !env.has(d.a, "Nothing can destroy the last tanks")) env.fail("a battle between tanks that nothing can destroy ends in a draw once the circle has closed");
    }
    if (env.ok()) std::printf("endings: ok (Capture the Flag and Mothership when time is up, overtime, a draw; a contested hill; outside the circle of Battle Royale; nobody survives)\n");
    return env.bad;
}

// --- the command line (cli.cpp) ----------------------------------------------------------------
// --slots and the options with a range: what is accepted, what is refused, and where numbers stop.
static int testCommandLine() {
    TestEnv env("COMMAND LINE TEST FAILED");
    // ---- --slots
    {
        const auto def = parseSlots(DEFAULT_SLOTS);
        const std::vector<Variant> first{{M_FFA}, {M_MAZE, true}, {M_FFA, false, true}, {M_MAZE, true, true}};
        if (def.size() != 8 || def[0] != first || def[7] != std::vector<Variant>{{M_SANDBOX}}) env.fail("the default --slots makes eight slots");
        size_t versions = 0;
        for (const auto& sl : def) versions += sl.size();
        if (versions != 4 + 8 + 4 + 8 + 3 + 8 + 10 + 1) env.fail("the default slots hold all 46 versions");
        // Versions: "maze" and "portal" in front of a mode's name, in either order.
        struct V { const char* name; Variant v; };
        const V good[] = {{"maze", {M_MAZE, true}}, {"portalmaze", {M_MAZE, true, true}}, {"mazeportal", {M_MAZE, true, true}}, {"mazedom", {M_MAZEDOM, true}},
                          {"portalmazedom", {M_MAZEDOM, true, true}}, {"mazeportaldom", {M_MAZEDOM, true, true}}, {"portaldom", {M_DOM, false, true}},
                          {"maze2tdm", {M_TDM2, true}}, {"portalmaze4tdm", {M_TDM4, true, true}}, {"mazeportalrush", {M_RUSH, true, true}},
                          {"portalassault", {M_ASSAULT, false, true}}, {"mazekoth", {M_KOTH, true}}, {"portalffa", {M_FFA, false, true}},
                          {"mazeffa", {M_MAZE, true}}, {"assault", {M_ASSAULT}}};
        for (const V& g : good) {
            Variant v;
            if (!parseVariant(g.name, v) || v != g.v) env.fail(std::string("the version name ") + g.name + " is read");
        }
        for (const char* n : {"mazesiege", "portalsiege", "portalsandbox", "mazesandbox", "mazemaze2tdm", "portalportalffa", "mazemazedom", "portal",
                              "mazedomportal", "2tdmmaze", "portal-ffa", "Portalffa", "mazemaze"}) {
            Variant v;
            if (parseVariant(n, v)) env.fail(std::string("the version name ") + n + " is refused");
        }
        if (parseSlots("ffa|maze") != parseSlots("ffa/maze") || parseSlots("ffa/maze").size() != 1 || parseSlots("ffa/maze")[0].size() != 2)
            env.fail("| separates the modes of a slot like /");
        const char* const names[] = {"ffa", "maze", "2tdm", "4tdm", "dom", "mazedom", "rush", "sandbox", "tag", "br", "mother", "koth", "siege", "ctf", "endless", "assault"};
        std::string all;
        for (const char* n : names) {
            Mode m;
            if (!parseMode(n, m)) env.fail(std::string("every mode name is known (") + n + ")");
            all += (all.empty() ? "" : "/") + std::string(n);
        }
        const auto one = parseSlots(all);
        if (one.size() != 1 || one[0].size() != 16) env.fail("one slot can rotate through all sixteen modes");
        std::string twelve = "ffa";
        for (int i = 1; i < 12; i++) twelve += ",ffa";
        if (parseSlots(twelve).size() != 12) env.fail("twelve slots are allowed");
        if (!parseSlots(twelve + ",maze").empty()) env.fail("a thirteenth slot is refused");
        const std::string bad[] = {"", ",", "/", "ffa,", ",ffa", "ffa,,maze", "ffa/", "/ffa", "ffa//maze", "ffa/,maze", "FFA", "Ffa", " ffa", "ffa ",
                                   "ffa, maze", "ffa;maze", "ffa\tmaze", "ffa.maze", "ffa,mazee", "ffa,unknown", "tdm", "2TDM", std::string("ffa\0", 4),
                                   "ffa\xC3\xA9", std::string(100000, ',')};
        for (const std::string& b : bad)
            if (!parseSlots(b).empty()) env.fail("a malformed --slots value is refused (\"" + b.substr(0, 20) + "\")");
        Mode m = M_FFA;
        if (parseMode("", m) || parseMode("ffa2", m) || parseMode("sandbox ", m)) env.fail("an unknown mode name is refused");
    }

    // ---- the options
    auto parse = [](std::vector<std::string> args, Options& o, std::string& err) {
        args.insert(args.begin(), "polyrift");
        std::vector<char*> argv;
        for (std::string& a : args) argv.push_back(&a[0]);
        argv.push_back(nullptr);
        o = Options();
        err.clear();
        return parseOptions(int(args.size()), argv.data(), o, err);
    };
    Options o;
    std::string err;
    const int level0 = Room::botLevelDefault, idle0 = Room::idleDefault;
    const bool chat0 = Room::chatDefault;
    if (parse({}, o, err) != ParseResult::Run || o.port != 3000 || o.bots != -1 || o.mutations != 100 || !o.devCode.empty() || o.slotSpec != DEFAULT_SLOTS)
        env.fail("no options: the defaults");
    if (parse({"--help"}, o, err) != ParseResult::Help) env.fail("--help asks for the usage");
    {   // a seed may be any 32-bit number: the upper half used to be read past the range of an int
        Options big, bigger;
        parse({"--seed", "4294967295"}, big, err);
        parse({"--seed", "4294967301"}, bigger, err);  // (2^32 + 5: longer numbers keep their last 32 bits)
        if (big.simSeed != 4294967295u || bigger.simSeed != 5) env.fail("--seed takes any 32-bit number");
    }
    for (const std::vector<std::string>& a : {std::vector<std::string>{"--bogus"}, {"--bots"}, {"--dev-code"}, {"--sim", "ffa"}, {"--port", "80", "--slots"},
                                              {"-bots", "3"}, {"--BOTS", "3"}, {"--bots=3"}, {"stray"}})
        if (parse(a, o, err) != ParseResult::Usage) env.fail("an unknown option, or one without its value, gets the usage (" + a.back() + ")");
    // Whole numbers are held to their range; what is not a number counts as 0, and a number too big for an int is the top of the range.
    struct Range { const char* opt; int Options::*field; int lo, hi; };
    const Range ranges[] = {{"--port", &Options::port, 1, 65535}, {"--bots", &Options::bots, 0, 60}, {"--max-players", &Options::maxPlayers, 1, 500},
                            {"--max-per-ip", &Options::maxPerIp, 0, 100000}, {"--idle-seconds", &Options::idleSeconds, 0, 86400},
                            {"--start-level", &Options::startLevel, 1, MAX_LEVEL}, {"--free-level", &Options::freeLevel, 0, MAX_LEVEL},
                            {"--boss-minutes", &Options::bossMinutes, 0, 100000}, {"--arena-minutes", &Options::arenaMinutes, 0, 100000},
                            {"--selftest", &Options::selftest, 1, 100000000}};
    for (const Range& r : ranges) {
        const std::pair<std::string, int> cases[] = {{std::to_string(r.lo), r.lo}, {std::to_string(r.hi), r.hi}, {std::to_string(r.lo - 1), r.lo},
                                                     {std::to_string(r.hi + 1), r.hi}, {"-2147483648", r.lo}, {"2147483648", r.hi}, {"4294967295", r.hi}, {"99999999999", r.hi},
                                                     {"-99999999999", r.lo}, {"abc", std::clamp(0, r.lo, r.hi)}, {"", std::clamp(0, r.lo, r.hi)},
                                                     {"7xyz", std::clamp(7, r.lo, r.hi)}};
        for (const auto& c : cases)
            if (parse({r.opt, c.first}, o, err) != ParseResult::Run || o.*r.field != c.second)
                env.fail(std::string(r.opt) + " " + c.first + " is " + std::to_string(c.second) + " (got " + std::to_string(o.*r.field) + ")");
    }
    if (parse({"--port", "8080"}, o, err) != ParseResult::Run || !o.portGiven) env.fail("--port is remembered as given");
    if (parse({"--arena-minutes", "0"}, o, err) != ParseResult::Run || !o.arenaMinutesSet) env.fail("--arena-minutes 0 is remembered as given");
    if (parse({"--sim", "ffa", "0"}, o, err) != ParseResult::Run || o.simMode != "ffa" || o.simMinutes != 1) env.fail("--sim takes a mode and at least one minute");
    if (parse({"--bots", "5", "--bots", "7"}, o, err) != ParseResult::Run || o.bots != 7) env.fail("the last of a repeated option counts");
    // --mutations: a multiplier from 0 to a billion; what is not a number is 0.
    const std::pair<const char*, double> muts[] = {{"0", 0}, {"0.5", 0.5}, {"20000", 20000}, {"-1", 0}, {"1e12", 1e9}, {"inf", 1e9},
                                                   {"-inf", 0}, {"nan", 0}, {"NaN", 0}, {"abc", 0}, {"", 0}};
    for (const auto& m : muts)
        if (parse({"--mutations", m.first}, o, err) != ParseResult::Run || !std::isfinite(o.mutations) || o.mutations != m.second)
            env.fail(std::string("--mutations ") + m.first + " is " + std::to_string(m.second));
    // --bot-level: four names or their numbers.
    const std::pair<const char*, int> levels[] = {{"easy", 0}, {"normal", 1}, {"hard", 2}, {"mixed", 3}, {"0", 0}, {"3", 3}};
    for (const auto& l : levels)
        if (parse({"--bot-level", l.first}, o, err) != ParseResult::Run || o.botLevel != l.second) env.fail(std::string("--bot-level ") + l.first + " is read");
    for (const char* b : {"4", "-1", "Hard", "", "easy ", "01"})
        if (parse({"--bot-level", b}, o, err) != ParseResult::Error || err.find("bad --bot-level value") == std::string::npos)
            env.fail(std::string("--bot-level \"") + b + "\" is refused with a message");
    // --dev-code: 8 to 64 characters, or "off".
    const std::pair<std::string, bool> codes[] = {{std::string(7, 'c'), false}, {std::string(8, 'c'), true}, {std::string(64, 'c'), true},
                                                  {std::string(65, 'c'), false}, {std::string(100000, 'c'), false}, {"off", true}, {"", true},
                                                  {"OFF", false}, {"\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", true}};
    for (const auto& c : codes) {
        const ParseResult r = parse({"--dev-code", c.first}, o, err);
        if (c.second ? r != ParseResult::Run : (r != ParseResult::Error || err.find("8 to 64 characters") == std::string::npos))
            env.fail("--dev-code of " + std::to_string(c.first.size()) + " bytes is " + (c.second ? "accepted" : "refused with a message"));
    }
    if (parse({"--dev-code", "off"}, o, err) != ParseResult::Run || !o.devCode.empty()) env.fail("--dev-code off means no code");
    if (parse({"--dev-code", "abcdefgh"}, o, err) != ParseResult::Run || o.devCode != "abcdefgh") env.fail("a --dev-code of 8 characters is kept as given");
    // Reading options changes nothing about the arenas until main() applies them.
    parse({"--bot-level", "hard", "--no-chat", "--idle-seconds", "30"}, o, err);
    if (Room::botLevelDefault != level0 || Room::chatDefault != chat0 || Room::idleDefault != idle0) env.fail("parseOptions changes nothing outside its Options");
    applyRoomDefaults(o);
    if (Room::botLevelDefault != 2 || Room::chatDefault || Room::idleDefault != 30) env.fail("the arena defaults are applied from the options");
    Room::botLevelDefault = level0;
    Room::chatDefault = chat0;
    Room::idleDefault = idle0;
    std::printf("command line: %s (--slots: separators, case, spaces, empty and unknown modes, at most 12 slots; ranges and garbage for every "
                "number option; --mutations nan and inf; --bot-level; --dev-code from 7 to 100000 characters)\n", env.ok() ? "ok" : "FAILED");
    return env.bad;
}

// --- keep the tank ---------------------------------------------------------------------------------
// A tab sends its token (packet 11) when it connects. Reloading the page brings back the same tank;
// closing it leaves the tank still and open to damage for a minute, then it goes; a copy of the tab
// does not share the tank; the score carried over is kept for the token; a dominator is let go
// first; waiting tanks count against the player limit; and a new game forgets them all.
static std::string testToken(char fill) {  // a token as a tab sends it: TOKEN_BYTES bytes
    std::string t(TOKEN_BYTES, fill);
    t[0] = '\x7f';
    t[TOKEN_BYTES - 1] = char(fill ^ 0x55);
    return t;
}
static void sendToken(Room& room, Client& c, const std::string& token) {
    const std::string m = std::string(1, '\x0b') + token;
    room.onMessage(c, (const uint8_t*)m.data(), m.size());
}

static int testKeepTank() {
    TestEnv env("KEEP THE TANK CHECK FAILED");
    auto tabsOn = [](Room& room, uint32_t id) {  // clients whose tank is this one
        int n = 0;
        for (Client* c : room.clients) n += c->tankId == id ? 1 : 0;
        return n;
    };
    auto maxId = [](Room& room) {
        uint32_t m = 0;
        for (Entity* e : room.ents) m = std::max(m, e->id);
        return m;
    };
    const std::string tA = testToken('a'), tB = testToken('b'), tC = testToken('c');
    int reloads = 0, expired = 0;

    // ---- an ordinary arena: reload, a copy of the tab, closing the tab, a tank destroyed while away
    {
        Room::mutationDefault = 0;
        Room room(M_FFA, 81u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(30);
        env.wire(room);
        Client ann, bob;
        room.addClient(&ann);
        sendToken(room, ann, tA);
        env.spawn(room, ann, "Ann");
        room.addClient(&bob);
        sendToken(room, bob, tB);
        env.spawn(room, bob, "Bob");
        room.tick();
        env.clearFood(room);
        Entity *ea = env.tankOf(room, ann), *eb = env.tankOf(room, bob);
        if (!ea || !eb || ea == eb) { env.fail("two tabs, each with its own token, get a tank each"); return env.bad; }
        if (ann.token != tA || bob.token != tB) env.fail("a tab's token is taken from packet 11");
        // Ann makes a tank worth keeping: another class, some score, moving and firing.
        env.upgrade(room, ann, TANKS[size_t(ea->tank->def)].upgrades[0]);
        ea->pos = {1500, 2500};
        eb->pos = {3500, 2500};
        ea->tank->invuln = eb->tank->invuln = 0;
        for (int t = 0; t < 20; t++) {
            env.input(room, ann, {300, 0}, 8 | 16);
            env.input(room, bob, {300, 0}, 0);
            room.tick();
        }
        const uint32_t id0 = ann.tankId;
        const int def0 = ea->tank->def;
        const double score0 = ea->tank->score;
        if (def0 == 0) env.fail("the tester changes class");

        // Reload: the old connection goes...
        room.removeClient(&ann);
        Entity* kept = env.entity(room, id0);
        if (!kept || kept->tank->client || room.away() != 1 || room.players() != 2)
            env.fail("the tank of a tab that closes stays in the arena, waiting, and still counts as a player");
        if (kept) {
            const uint32_t before = maxId(room);
            for (int t = 0; t < 30; t++) room.tick();  // (what it was doing dies away)
            const Vec2 p1 = kept->pos;
            for (int t = 0; t < 60; t++) room.tick();
            int fired = 0;
            for (Entity* e : room.ents)
                if (!e->dead && e->owner == id0 && e->id > before && e->kind == K_BULLET) fired++;
            if (fired) env.fail("a tank waiting for its player does not fire");
            if ((kept->pos - p1).len() > 1.5f) env.fail("a tank waiting for its player does not move");
            // ...and it can be hurt: Bob comes close and fires at it.
            const float hp0 = kept->hp + kept->shield;
            if (kept->tank->invuln > 0) env.fail("a tank waiting for its player has no spawn protection");
            for (int t = 0; t < 25; t++) {
                eb->pos = kept->pos + Vec2{-260, 0};
                eb->vel = {0, 0};
                env.input(room, bob, {260, 0}, 16);
                room.tick();
            }
            env.input(room, bob, {260, 0}, 0);
            if (!env.entity(room, id0) || kept->hp + kept->shield >= hp0) env.fail("a tank waiting for its player can be damaged");
            eb->pos = {3500, 2500};
            for (int t = 0; t < 40; t++) room.tick();  // (Bob's last bullets land or fly off)
        }
        // ...and the same tab comes back: the same tank, as it was, and straight into play.
        Client ann2;
        room.addClient(&ann2);
        env.inbox[&ann2].clear();
        sendToken(room, ann2, tA);
        Entity* back = env.tankOf(room, ann2);
        if (ann2.tankId != id0 || !back || back->tank->client != &ann2 || back->tank->def != def0 || back->tank->score < score0 ||
            !env.has(ann2, "\"t\":\"resume\"") || !env.has(ann2, "\"name\":\"Ann\"") || !ann2.played || room.away() != 0)
            env.fail("reloading the page brings back the same tank, and tells the page to resume play");
        else reloads++;
        if (back) {
            const float x0 = back->pos.x;
            for (int t = 0; t < 30; t++) { env.input(room, ann2, {300, 0}, 8); room.tick(); }
            if (back->pos.x < x0 + 30) env.fail("the tank that came back answers its player's keys");
        }

        // A copy of the tab (the same token) while the first is still connected: they never share
        // the tank. The newest connection gets it, and the other is sent back to the start screen.
        Client dup;
        room.addClient(&dup);
        env.inbox[&ann2].clear();
        sendToken(room, dup, tA);
        if (dup.tankId != id0 || ann2.tankId != 0 || tabsOn(room, id0) != 1 || (back && back->tank->client != &dup) ||
            !env.has(ann2, "\"t\":\"taken\"") || !ann2.token.empty() || ann2.played)
            env.fail("two tabs with one token never share a tank: the newest connection has it, the other goes back to the start screen");
        // The tab that lost it makes a new token and plays a tank of its own.
        sendToken(room, ann2, tC);
        env.spawn(room, ann2, "Ann");
        room.tick();
        if (!ann2.tankId || ann2.tankId == id0 || tabsOn(room, id0) != 1) env.fail("a tab with a new token plays a tank of its own");
        // One token per connection; a packet of the wrong length is not a token.
        sendToken(room, dup, tB);
        if (dup.token != tA || bob.tankId == 0 || tabsOn(room, bob.tankId) != 1) env.fail("a connection sends its token once");
        Client zed;
        room.addClient(&zed);
        for (size_t len : {size_t(0), size_t(1), TOKEN_BYTES - 1, TOKEN_BYTES + 1, size_t(300)}) {
            const std::string m = std::string(1, '\x0b') + std::string(len, 'a');
            room.onMessage(zed, (const uint8_t*)m.data(), m.size());
        }
        if (!zed.token.empty() || zed.tankId) env.fail("a token of the wrong length is ignored");
        room.removeClient(&zed);

        // Closing the tab for good: the tank waits a minute, then it is removed, and what a
        // destroyed tank carries over is kept for the token.
        Entity* gone = env.tankOf(room, dup);
        const double scoreLeft = gone ? gone->tank->score : 0;
        room.removeClient(&dup);
        for (int t = 0; t < HOLD_TANK * TICK_RATE - 10; t++) room.tick();
        if (!env.entity(room, id0)) env.fail("a tank waits a whole minute for its player");
        for (int t = 0; t < 20; t++) room.tick();
        if (env.entity(room, id0) || room.away() != 0 || room.players() != 2) env.fail("a tank whose player does not come back is removed after a minute");
        else expired++;
        Client ann3;
        room.addClient(&ann3);
        sendToken(room, ann3, tA);
        const double keep = std::min(std::floor(scoreLeft * 0.33), levelScore(30));
        if (ann3.tankId || std::fabs(ann3.keepScore - keep) > 1 || !env.has(ann3, "\"t\":\"away\"") || !env.has(ann3, "waited a minute"))
            { std::printf("  (kept %.0f, expected %.0f)\n", ann3.keepScore, keep); env.fail("after the minute the tab gets the score a destroyed tank carries over, and is told why"); }
        env.spawn(room, ann3, "Ann");
        room.tick();
        if (Entity* e3 = env.tankOf(room, ann3); !e3 || e3->tank->score + 1 < keep) env.fail("the score kept for the token is carried into the next life");

        // Destroyed while its player is away: the kill counts, and the score waits for them.
        Entity* e3 = env.tankOf(room, ann3);
        const uint32_t id3 = ann3.tankId;
        const int bobKills = eb->tank->kills;
        room.removeClient(&ann3);
        if (e3 && env.entity(room, id3)) {
            e3->hits.push_back({eb->id, e3->maxHp, room.tickNo});
            e3->lastHitBy = eb->id;
            e3->lastHitTick = room.tickNo;
            e3->hp = 0;
        }
        room.tick();
        if (env.entity(room, id3) || eb->tank->kills != bobKills + 1) env.fail("a tank destroyed while its player is away counts as a kill");
        Client ann4;
        room.addClient(&ann4);
        sendToken(room, ann4, tA);
        if (ann4.tankId || ann4.keepScore <= 0 || !env.has(ann4, "destroyed by Bob")) env.fail("a player whose tank was destroyed while they were away is told so, and keeps its score");
        // The start screen: leaving from there keeps the score too.
        room.removeClient(&ann4);
        Client ann5;
        room.addClient(&ann5);
        sendToken(room, ann5, tA);
        if (ann5.keepScore <= 0) env.fail("a player who leaves from the start screen keeps the score they carry over");
        for (Client* c : {&ann2, &bob, &ann5}) room.removeClient(c);
    }

    // ---- a player in a dominator: it goes back to the computer, and the player's own tank waits
    {
        Room room(M_DOM, 82u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client ann;
        room.addClient(&ann);
        sendToken(room, ann, tA);
        env.spawn(room, ann, "Ann");
        room.tick();
        Entity* ea = env.tankOf(room, ann);
        Entity* dom = nullptr;
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_TANK && e->tank->role == R_DOM) { dom = e; break; }
        if (!ea || !dom) { env.fail("a player and a dominator in Domination"); return env.bad; }
        dom->team = ea->team;
        ea->pos = dom->pos + Vec2{dom->size + 120, 0};
        ea->vel = {0, 0};
        env.sendOp(room, ann, 6);
        room.tick();
        if (!ann.inDom || dom->tank->client != &ann) env.fail("the tester takes a dominator");
        room.removeClient(&ann);
        room.tick();  // (the tank the dominator gave back joins the arena)
        uint32_t own = 0;
        for (const Entity* e : room.ents)
            if (!e->dead && e->kind == K_TANK && e->tank->role == R_PLAYER) own = e->id;
        Entity* waiting = own ? env.entity(room, own) : nullptr;
        if (dom->tank->client || !waiting || waiting->tank->client || room.away() != 1)
            env.fail("a tab that closes in a dominator lets it go first, and its own tank waits");
        Client ann2;
        room.addClient(&ann2);
        sendToken(room, ann2, tA);
        Entity* back = env.tankOf(room, ann2);
        if (!back || back->tank->role != R_PLAYER || ann2.inDom || dom->tank->client) env.fail("coming back after a dominator brings back the player's own tank");
        room.removeClient(&ann2);
    }

    // ---- the player limit, and a new game
    {
        Room::mutationDefault = 0;
        Room room(M_FFA, 83u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        room.maxPlayers = 2;
        env.wire(room);
        Client ann, bob, cal;
        room.addClient(&ann);
        sendToken(room, ann, tA);
        env.spawn(room, ann, "Ann");
        env.join(room, bob, "Bob");
        room.tick();
        const uint32_t id0 = ann.tankId;
        room.removeClient(&ann);
        env.join(room, cal, "Cal");
        room.tick();
        if (cal.tankId || !env.has(cal, "\"t\":\"full\"")) env.fail("a tank waiting for its player counts against the player limit");
        Client ann2;
        room.addClient(&ann2);
        sendToken(room, ann2, tA);
        if (ann2.tankId != id0) env.fail("a full arena still gives a returning player their tank");
        room.removeClient(&ann2);
        const int rounds = room.statRounds;
        room.closeArena("");
        for (int t = 0; t < 60 * TICK_RATE && room.statRounds == rounds; t++) room.tick();
        if (room.statRounds != rounds + 1 || room.away() != 0) env.fail("the arena restarts");
        Client ann3;
        room.addClient(&ann3);
        sendToken(room, ann3, tA);
        if (ann3.tankId || ann3.keepScore != 0) env.fail("a new game forgets the tanks and the scores kept for players who left");
        for (Client* c : {&bob, &cal, &ann3}) room.removeClient(c);
    }

    // ---- Tag: a waiting tank stays on its team; one tagged while its player is away brings them back on the new team
    {
        Room room(M_TAG, 86u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client ann, bob;
        room.addClient(&ann);
        sendToken(room, ann, tA);
        env.spawn(room, ann, "Ann");
        env.join(room, bob, "Bob");
        room.tick();
        Entity *ea = env.tankOf(room, ann), *eb = env.tankOf(room, bob);
        if (!ea || !eb || ea->team == eb->team) { env.fail("two players on two Tag teams"); return env.bad; }
        const int annTeam = ea->team, bobTeam = eb->team;
        Client cal;  // Bob's team-mate (Tag declares a winner only with two tanks or more on the board)
        room.addClient(&cal);
        cal.played = true;
        cal.team = bobTeam;
        env.spawn(room, cal, "Cal");
        for (int t = 0; t < 21 * TICK_RATE; t++) room.tick();  // (Tag looks for a winner only after its first twenty seconds)
        room.removeClient(&ann);
        for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();  // (the team count is looked at once a second)
        // Ann's team still has a member, her waiting tank: Bob has not won yet.
        if (room.closing() || room.statWins) env.fail("in Tag a waiting tank still counts for its team");
        ea->hits.push_back({eb->id, ea->maxHp, room.tickNo});
        ea->lastHitBy = eb->id;
        ea->lastHitTick = room.tickNo;
        ea->hp = 0;
        room.tick();
        Client ann2;
        room.addClient(&ann2);
        sendToken(room, ann2, tA);
        env.spawn(room, ann2, "Ann");
        room.tick();
        if (ann2.team != bobTeam || ann2.team == annTeam) env.fail("a player whose tank was tagged while they were away comes back on the team that tagged it");
        for (Client* c : {&bob, &cal, &ann2}) room.removeClient(c);
    }
    // ...in a new tab as well: it does not have the token, so it is the team remembered for the address that counts (Room::tagRemember)
    {
        Room room(M_TAG, 87u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client ann, bob, ann2;
        ann.addr = ann2.addr = "10.8.7.1";
        bob.addr = "10.8.7.2";
        room.addClient(&ann);
        sendToken(room, ann, tA);
        env.spawn(room, ann, "Ann");
        env.join(room, bob, "Bob");
        room.tick();
        Entity *ea = env.tankOf(room, ann), *eb = env.tankOf(room, bob);
        if (!ea || !eb || ea->team == eb->team) { env.fail("two players on two Tag teams, each from an address of its own"); return env.bad; }
        const int bobTeam = eb->team;
        room.removeClient(&ann);
        room.tick();
        ea->tank->invuln = 0;
        room.hurtFor(*ea, 1e6f, eb);
        room.tick();
        room.addClient(&ann2);
        sendToken(room, ann2, tB);
        env.spawn(room, ann2, "Ann");
        if (ann2.team != bobTeam) env.fail("a player whose waiting tank was tagged comes back on the new team in a new tab too");
        for (Client* c : {&bob, &ann2}) room.removeClient(c);
    }

    // ---- one address: at most Room::tanksPerAddr tanks in the whole server, waiting ones included.
    // Without this a script could open a tab, spawn, close it and repeat, and fill every arena with
    // waiting tanks: --max-per-ip only counts connections that are open.
    int capped = 0;
    {
        const int savedCap = Room::tanksPerAddr;
        Room::tanksPerAddr = 2;
        Room room(M_FFA, 87u), other(M_FFA, 88u);  // two arenas: the limit is for the whole server
        for (Room* r : {&room, &other}) {
            r->setBots(0);
            r->bossEvery = 0;
            env.wire(*r);
        }
        const std::string home = "198.51.100.9";
        const std::string tP = testToken('p'), tQ = testToken('q'), tR = testToken('r'), tS = testToken('s');
        Client a, b, c, far, a2, a3;
        for (Client* x : {&a, &b, &c, &a2, &a3}) x->addr = home;
        far.addr = "203.0.113.50";
        room.addClient(&a);
        sendToken(room, a, tP);
        env.spawn(room, a, "A");
        other.addClient(&b);
        sendToken(other, b, tQ);
        env.spawn(other, b, "B");
        room.tick();
        other.tick();
        const uint32_t idA = a.tankId, idB = b.tankId;
        // Under the limit, tanks wait as before, in any arena.
        room.removeClient(&a);
        other.removeClient(&b);
        room.tick();
        other.tick();
        if (!env.entity(room, idA) || !env.entity(other, idB) || room.away() != 1 || other.away() != 1)
            env.fail("under the limit for its address, a closed tab's tank waits for it (in every arena)");
        // At the limit (two tanks waiting for this address), the next tab that closes takes its tank with it.
        room.addClient(&c);
        sendToken(room, c, tR);
        env.spawn(room, c, "C");
        room.tick();
        const uint32_t idC = c.tankId;
        room.removeClient(&c);
        room.tick();
        if (!idC || env.entity(room, idC) || room.away() != 1 || room.statHoldRefused != 1)
            env.fail("an address with as many tanks as --max-per-ip leaves no more waiting tanks behind");
        else capped++;
        Client c2;  // ...and nothing was kept for that tab's token
        c2.addr = home;
        env.inbox[&c2].clear();  // (a client of an earlier check may have had this address in memory)
        room.addClient(&c2);
        sendToken(room, c2, tR);
        if (c2.tankId || c2.keepScore != 0 || env.has(c2, "\"t\":\"away\"")) env.fail("a tank over the limit leaves no record for its token");
        room.removeClient(&c2);
        // Another address is not affected.
        room.addClient(&far);
        sendToken(room, far, tS);
        env.spawn(room, far, "Far");
        room.tick();
        const uint32_t idFar = far.tankId;
        room.removeClient(&far);
        room.tick();
        if (!env.entity(room, idFar) || room.away() != 2) env.fail("the limit is per address: another address's tank still waits");
        // Coming back is never refused, and a copy of the tab takes the tank over even at the limit.
        room.addClient(&a2);
        sendToken(room, a2, tP);
        if (a2.tankId != idA) env.fail("at the limit a returning tab still gets its tank back");
        room.addClient(&a3);
        sendToken(room, a3, tP);
        if (a3.tankId != idA || a2.tankId || tabsOn(room, idA) != 1 || !env.entity(room, idA) || env.entity(room, idA)->tank->client != &a3)
            env.fail("at the limit a copy of the tab still takes the tank over: one tank, one tab");
        for (Client* x : {&a2, &a3}) room.removeClient(x);
        Room::tanksPerAddr = savedCap;
    }

    // ---- a tab without a token (an old page): its tank goes with its connection, as before
    {
        Room room(M_FFA, 84u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client old;
        env.join(room, old, "Old");
        room.tick();
        const uint32_t id0 = old.tankId;
        room.removeClient(&old);
        room.tick();
        if (env.entity(room, id0) || room.away() != 0) env.fail("without a token a tank goes when its connection does");
    }

    // ---- closing the tab in a fight (no token, so the tank goes at once): the attacker still gets the
    // kill and the bounty. Leaving when nobody has hit the tank lately still credits nobody.
    {
        Room room(M_FFA, 85u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client lead, hunter, third, calm;
        env.join(room, lead, "Lead");
        env.join(room, hunter, "Hunter");
        env.join(room, third, "Third");
        env.join(room, calm, "Calm");
        room.tick();
        env.clearFood(room);
        Entity *el = env.tankOf(room, lead), *eh = env.tankOf(room, hunter);
        if (!el || !eh) { env.fail("four players get a tank each"); return env.bad; }
        for (Entity* x : {el, eh}) { x->tank->invuln = 0; x->tank->stirred = true; }
        el->pos = {1000, 1000};
        eh->pos = {1600, 1000};
        el->tank->score += 60000;  // the leader, with a bounty on it
        for (int k = 0; k < TICK_RATE; k++) room.tick();
        room.hurtFor(*el, 30, eh);
        for (int k = 0; k < 3 * TICK_RATE; k++) room.tick();  // (three seconds later: still within the window)
        const double before = eh->tank->score;
        room.removeClient(&lead);
        room.tick();
        eh = env.tankOf(room, hunter);
        if (!eh || eh->tank->kills != 1 || eh->tank->score - before < 15000) env.fail("closing the tab in a fight gives the attacker the kill and the bounty");
        // nobody has hit this one: leaving credits nobody, as before
        const int killsBefore = eh ? eh->tank->kills : 0;
        room.removeClient(&calm);
        room.tick();
        eh = env.tankOf(room, hunter);
        if (!eh || eh->tank->kills != killsBefore) env.fail("leaving out of a fight credits nobody");
        // no direct hit at all, but Poison still at work (a toxic cloud poisons without one): its owner gets the kill
        if (Entity* e3 = env.tankOf(room, third); e3 && eh) {
            e3->tank->invuln = 0;
            e3->tank->stirred = true;
            e3->lastHitBy = 0;
            e3->lastHitTick = -100000;
            room.applyFx(*e3, ST_POISON, 2, 6, 1, 0, 0, eh);
            room.tick();
            room.removeClient(&third);
            room.tick();
            eh = env.tankOf(room, hunter);
            if (!eh || eh->tank->kills != killsBefore + 1) env.fail("closing the tab under Poison gives its owner the kill");
        } else {
            env.fail("a third tank to poison");
        }
        room.removeClient(&hunter);
    }
    // ---- ...and in Tag the player who closed the tab comes back on the team that would have tagged them
    {
        Room room(M_TAG, 86u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client prey, tagger, mate;
        prey.addr = "10.9.0.1"; tagger.addr = "10.9.0.2"; mate.addr = "10.9.0.3";
        env.join(room, prey, "Prey");
        env.join(room, tagger, "Tagger");
        env.join(room, mate, "Mate");
        room.tick();
        Entity *ep = env.tankOf(room, prey), *et = env.tankOf(room, tagger);
        if (!ep || !et) { env.fail("Tag: three players get a tank each"); return env.bad; }
        if (mate.team != prey.team) {  // (prey's team must not be emptied by its leaving: put the mate on it)
            mate.team = prey.team;
            if (Entity* em = env.tankOf(room, mate)) em->team = prey.team;
        }
        if (et->team == ep->team) env.fail("Tag: the first three players are dealt onto different teams");
        for (Entity* x : {ep, et}) { x->tank->invuln = 0; x->tank->stirred = true; }
        room.hurtFor(*ep, 20, et);
        room.tick();
        const int taggers = et->team;
        room.removeClient(&prey);
        room.tick();
        Client back;
        back.addr = "10.9.0.1";
        env.join(room, back, "Prey");
        room.tick();
        if (back.team != taggers) env.fail("Tag: closing the tab before the last hit is no way out of being tagged");
        for (Client* x : {&back, &tagger, &mate}) room.removeClient(x);
    }
    // ---- no tank may point at a connection that is gone (its Client is deleted): another tab with the same token
    //      comes while the old connection still closes, just after a self-destruct (0) or a $kick (1)
    for (int kicked = 0; kicked < 2; kicked++) {
        Room room(M_FFA, 88u);
        room.setBots(0);
        env.wire(room);
        const std::string token = std::string(1, char(11)) + "selftest-token-9";
        Client old, tab;
        room.addClient(&old);
        TestEnv::sendRaw(room, old, token);
        env.spawn(room, old, "Old");
        for (int t = 0; t < 5; t++) room.tick();
        const uint32_t id = old.tankId;
        if (!id) { env.fail("the tester spawns"); return env.bad; }
        if (kicked) old.removed = true;
        else TestEnv::sendOp(room, old, 7);
        room.addClient(&tab);
        TestEnv::sendRaw(room, tab, token);
        room.removeClient(&old);
        for (const Entity* e : room.ents)
            if (e->kind == K_TANK && e->tank->client == &old) env.fail(std::string("a tank is let go when its player's connection closes (") + (kicked ? "kicked)" : "self-destruct)"));
        for (Entity* e : room.ents)
            if (e->kind == K_TANK && e->tank->client == &old) e->tank->client = nullptr;  // (the check goes on safely)
        room.tick();
        room.tick();
        if (std::any_of(room.ents.begin(), room.ents.end(), [&](const Entity* e) { return e->id == id && !e->dead; }) || tab.tankId) env.fail("a tank that was destroyed or kicked is not handed on to another tab");
        room.removeClient(&tab);
    }
    std::printf("keep the tank: %s (%d reload, a copy of the tab does not share the tank, %d removed after %d s, score kept after a removal, "
                "a destruction and the start screen, a dominator let go, the player limit, a new game, Tag, tokens of the wrong length, "
                "%d tank over its address's limit not kept; closing the tab in a fight gives the kill, the bounty and the Tag)\n",
                env.ok() ? "ok" : "FAILED", reloads, expired, HOLD_TANK, capped);
    return env.bad;
}

// --- drone repel ------------------------------------------------------------------------------------
// Right-click (or Shift) pushes a drone class's drones away from the cursor, as in arras, and it
// wins over the fire button: with autofire on, or both buttons held, the drones still go away.
static int testDroneRepel() {
    TestEnv env("DRONE REPEL CHECK FAILED");
    Room::mutationDefault = 0;
    Room room(M_FFA, 85u);
    Room::mutationDefault = 100;
    room.setBots(0);
    room.bossEvery = 0;
    room.startScore = levelScore(MAX_LEVEL);
    env.wire(room);
    Client ovr;
    env.join(room, ovr, "Ovr");
    room.tick();
    env.clearFood(room);
    Entity* eo = env.tankOf(room, ovr);
    if (!eo) { env.fail("the tester spawns"); return env.bad; }
    env.become(room, ovr, {"Director", "Overseer"});
    for (int t = 0; t < 30 * TICK_RATE && env.drones(room, eo) < 8; t++) { eo->pos = {2500, 2500}; eo->tank->invuln = 0; room.tick(); }
    // Where the drones are, on average, after three seconds of these buttons with the cursor 400 to the right.
    auto spread = [&](uint32_t flags) {
        for (int t = 0; t < 3 * TICK_RATE; t++) {
            eo->pos = {2500, 2500};
            eo->vel = {0, 0};
            eo->tank->invuln = 0;
            env.input(room, ovr, {400, 0}, flags);
            room.tick();
        }
        float d = 0;
        int n = 0;
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_DRONE && e->owner == eo->id) { d += (e->pos - Vec2{2900, 2500}).len(); n++; }
        return n ? d / float(n) : 0.f;
    };
    // How far the drones are from the cursor after each phase (each starts where the last left them).
    const float start = spread(0), pulled = spread(16), pushed = spread(32), both = spread(16 | 32), again = spread(16);
    if (env.drones(room, eo) < 8) env.fail("an Overseer has its drones");
    if (pulled > 120 || pulled > start - 150) env.fail("clicking sends the drones to the cursor");
    if (pushed < pulled + 200) env.fail("right-click pushes the drones away from the cursor");
    if (both < pushed + 200) { std::printf("  (drones %.0f from the cursor, %.0f before)\n", both, pushed); env.fail("right-click repels even while the fire button (or autofire) is held, as in arras"); }
    if (again > both - 200) env.fail("letting go of right-click brings the drones back to the cursor");
    std::printf("drone repel: %s (drones from the cursor: %.0f idle, %.0f after click, %.0f after right-click, %.0f after both held, %.0f after click again)\n",
                env.ok() ? "ok" : "FAILED", start, pulled, pushed, both, again);
    room.removeClient(&ovr);
    return env.bad;
}

// --- the portal and maze versions ------------------------------------------------------------------
// Every version the default slots play: it is built with the right name and map, a maze keeps what
// the mode sets up clear of walls and is mirrored where teams need it to be fair, and a portal
// version opens its wormholes in symmetric sets on open ground. Then each is played for a while.
static int testVersions(int ticks) {
    TestEnv env("PORTAL AND MAZE VERSIONS CHECK FAILED");
    std::set<std::string> keys;
    int versions = 0, mazes = 0, portals = 0, sets = 0, trips = 0, holes = 0;
    for (const auto& sl : parseSlots(DEFAULT_SLOTS))
        for (const Variant& v : sl) {
            versions++;
            Room room(v, 900u + uint32_t(versions));
            room.bossEvery = 600;
            TestEnv::mute(room);
            const bool mazeName = v.maze && v.mode != M_MAZE && v.mode != M_MAZEDOM;
            const std::string want = std::string(v.portal ? "Portal " : "") + (mazeName ? "Maze " : "");
            if (room.title.rfind(want, 0) != 0 || keys.count(room.key) || room.maze != v.maze || room.portal != v.portal)
                env.fail("the version " + room.key + " (" + room.title + ") is built as asked, with a name of its own");
            keys.insert(room.key);
            if (v.maze) {
                mazes++;
                const int cols = room.gridCols(), rows = room.gridRows();
                if (!cols) env.fail(room.key + " has a maze");
                for (const auto& [p, r] : room.objectiveSpots())
                    if (!room.spotOpen(p, std::min(r, 150.f))) env.fail(room.key + ": what the mode sets up stands on open ground");
                const bool lr = v.mode == M_TDM2 || v.mode == M_MAZEDOM || v.mode == M_MOTHER || v.mode == M_CTF || v.mode == M_KOTH || v.mode == M_ASSAULT;
                const bool both = v.mode == M_TDM4 || v.mode == M_TAG || v.mode == M_RUSH || v.mode == M_ENDLESS;
                for (int y = 0; y < rows; y++)
                    for (int x = 0; x < cols; x++) {
                        if ((lr || both) && room.gridWall(x, y) != room.gridWall(cols - 1 - x, y)) { env.fail(room.key + ": the maze is mirrored left to right"); y = rows; break; }
                        if (both && room.gridWall(x, y) != room.gridWall(x, rows - 1 - y)) { env.fail(room.key + ": the maze is mirrored top to bottom"); y = rows; break; }
                    }
            }
            if (v.portal) {  // four parts with a wall between them from edge to edge, and nothing else crosses it
                const int cols = room.gridCols(), mid = cols / 2;
                bool sealed = cols == PORTAL_CELLS && room.gridRows() == PORTAL_CELLS;
                for (int i = 0; i < cols && sealed; i++) sealed = room.gridWall(mid, i) && room.gridWall(i, mid);
                if (!sealed) env.fail(room.key + " is four parts with a wall between them");
                for (const auto& [p, r] : room.objectiveSpots())  // (Assault's map is drawn by hand: its dominators stand against the fortress walls)
                    if (room.quadrantOf(p) < 0 || (v.mode != M_ASSAULT && !room.spotOpen(p, std::min(r, 120.f))))
                        env.fail(room.key + ": what the mode sets up stands in one of the parts, on open ground");
                if (v.maze)  // each part a mirror image of the others
                    for (int y = 0; y < cols && sealed; y++)
                        for (int x = 0; x < cols; x++)
                            if (room.gridWall(x, y) != room.gridWall(cols - 1 - x, y) || room.gridWall(x, y) != room.gridWall(x, cols - 1 - y)) {
                                env.fail(room.key + ": the four parts of the maze mirror each other");
                                y = cols;
                                break;
                            }
            }
            Client c;
            room.addClient(&c);
            Rng rng(17u + uint32_t(versions));
            bool symmetric = true, onOpen = true;
            std::map<uint32_t, int> part;  // portal versions: the part each tank and drone was in last tick
            int strays = 0;
            for (int t = 0; t < ticks; t++) {
                if (c.tankId == 0 && t % 60 == 0) env.spawn(room, c, "Tester");
                if (t % 15 == 0) env.input(room, c, {rng.range(-400, 400), rng.range(-400, 400)}, uint32_t(rng.irange(0, 15)) | 16 | 64);
                room.tick();
                for (const Room::Wormhole& h : room.wormholes()) {
                    // Its twin is in another part, and the other two of its set stand at its mirror images.
                    const Room::Wormhole* tw = nullptr;
                    int mirrors = 0;
                    for (const Room::Wormhole& o : room.wormholes()) {
                        if (o.id == h.twin) tw = &o;
                        if (o.born == h.born)
                            for (Vec2 m : {Vec2{room.W - h.pos.x, h.pos.y}, Vec2{h.pos.x, room.H - h.pos.y}, Vec2{room.W - h.pos.x, room.H - h.pos.y}})
                                if ((o.pos - m).len() < 1) mirrors++;
                    }
                    if (!tw || tw->twin != h.id || room.quadrantOf(tw->pos) == room.quadrantOf(h.pos) || room.quadrantOf(h.pos) < 0 || mirrors != 3) symmetric = false;
                    if (!room.spotOpen(h.pos, WH_RADIUS)) onOpen = false;
                }
                holes = std::max(holes, int(room.wormholes().size()));
                if (v.portal && !room.closing())
                    for (Entity* e : room.ents) {
                        if (e->dead || e->hp <= 0 || (e->kind != K_TANK && e->kind != K_DRONE)) continue;
                        const int q = room.quadrantOf(e->pos);
                        Entity* o = e->kind == K_DRONE ? env.entity(room, e->owner) : e;
                        // Bosses and their drones cross the wall between the parts, and the arena closers
                        // float over every wall: they go where they like. A swarm drone (short-lived, not
                        // counted against any limit) can be let out by a hive its tank left behind when it
                        // went through a wormhole: it is a shot in flight, not a drone that has lost its way.
                        if (o && o->tank && (o->tank->role == R_BOSS || o->tank->role == R_CLOSER)) continue;
                        if (e->kind == K_DRONE && !e->counted && e->life > 0) continue;
                        const bool warped = o && o->tank && o->tank->warpTick == room.tickNo;
                        auto it = part.find(e->id);
                        if ((e->kind == K_TANK && q < 0) || (it != part.end() && q >= 0 && it->second != q && !warped)) strays++;
                        if (q >= 0) part[e->id] = q;
                        // a drone in another part than its tank (it could never get back)
                        if (e->kind == K_DRONE && o && o->kind == K_TANK && q >= 0 && room.quadrantOf(o->pos) >= 0 && room.quadrantOf(o->pos) != q) strays++;
                    }
            }
            if (strays) { std::printf("  (%s: %d)\n", room.key.c_str(), strays); env.fail(room.key + ": no tank or drone gets past the wall between the parts but through a wormhole"); }
            if (v.portal) {
                portals++;
                sets += room.statHoleSets;
                trips += room.statWarps;
                if (room.statHoleSets == 0) env.fail(room.key + " opens wormholes");
            } else if (room.statHoleSets || !room.wormholes().empty()) {
                env.fail(room.key + " has no wormholes");
            }
            if (!symmetric) env.fail(room.key + ": wormholes come four at a time, one in each part as mirror images, each linked to one in another part");
            if (!onOpen) env.fail(room.key + ": wormholes open on open ground");
            room.removeClient(&c);
        }
    if (versions != 46 || mazes != 21 || portals != 21) { std::printf("  (%d versions, %d mazes, %d portal)\n", versions, mazes, portals); env.fail("the default slots hold 46 versions: 21 in a maze, 21 with wormholes"); }
    if (holes > 4 * WH_SETS) env.fail("at most two sets of wormholes are open at once");
    std::printf("versions: %s (%d built and played %d ticks each; %d mazes keep their objectives clear and are mirrored for teams; %d portal versions "
                "are four sealed parts and opened %d sets of wormholes, one in each part, mirror images, on open ground; %d trips through them)\n",
                env.ok() ? "ok" : "FAILED", versions, ticks, mazes, portals, sets, trips);
    return env.bad;
}

// Wormholes up close: through one and out of its twin with the drones; not straight back; nothing
// while one opens; a flag does not go through; and they close and go.
static int testPortals() {
    TestEnv env("WORMHOLE CHECK FAILED");
    {
        Room::mutationDefault = 0;
        Room room(Variant(M_FFA, false, true), 91u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        env.wire(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        env.clearFood(room);
        Entity* ea = env.tankOf(room, ann);
        if (!ea) { env.fail("the tester spawns"); return env.bad; }
        env.become(room, ann, {"Director", "Overseer"});
        const Vec2 home{150, 1400};  // (wormholes never open this close to the edge)
        for (int t = 0; t < 30 * TICK_RATE && env.drones(room, ea) < 8; t++) { ea->pos = home; ea->tank->invuln = 0; room.tick(); }
        // A wormhole that is still opening: nothing goes through yet.
        const Room::Wormhole* opening = nullptr;
        for (int t = 0; t < 40 * TICK_RATE && !opening; t++) {
            ea->pos = home;
            room.tick();
            for (const Room::Wormhole& h : room.wormholes())
                if (room.tickNo < h.openAt - 5 && room.quadrantOf(h.pos) == room.quadrantOf(home)) opening = &h;
        }
        if (!opening) { env.fail("wormholes open"); return env.bad; }
        const uint32_t hid = opening->id;
        ea->pos = opening->pos;
        ea->vel = {0, 0};
        room.tick();
        if (room.statWarps != 0) env.fail("nothing goes through a wormhole while it is still opening");
        auto find = [&](uint32_t id) -> const Room::Wormhole* {
            for (const Room::Wormhole& h : room.wormholes())
                if (h.id == id) return &h;
            return nullptr;
        };
        while (find(hid) && !find(hid)->open(room.tickNo)) { ea->pos = home; room.tick(); }
        const Room::Wormhole* h = find(hid);
        const Room::Wormhole* tw = h ? find(h->twin) : nullptr;
        if (!h || !tw) { env.fail("an open wormhole and its twin"); return env.bad; }
        const Vec2 in = h->pos, out = tw->pos;
        // In it goes, moving right: it comes out of the twin, still moving right, with its drones.
        auto gathered = [&]() {  // the drones are round the tank
            for (Entity* e : room.ents)
                if (!e->dead && e->kind == K_DRONE && e->owner == ea->id && (e->pos - ea->pos).len() > 400) return false;
            return true;
        };
        for (int t = 0; t < 15 * TICK_RATE && !(t > TICK_RATE && gathered()); t++) {  // (first it waits beside it, and its drones gather round)
            ea->pos = in - Vec2{WH_RADIUS + 200, 0};
            ea->vel = {0, 0};
            room.tick();
        }
        // Two drones out of place: one far away (it used to be left behind, across the wall for good),
        // and one where the shift would put it in the wall between the parts (it used to be pushed out
        // of the wall on whichever side was nearer).
        std::vector<Entity*> mine;
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_DRONE && e->owner == ea->id) mine.push_back(e);
        const float lo = (PORTAL_CELLS / 2) * PORTAL_CELL;
        if (mine.size() >= 2) {
            mine[0]->pos = {200, 200};
            const Vec2 shift = out - in;
            mine[1]->pos = Vec2{lo + 60, out.y} - shift;  // (shifted, it lands in the wall right beside the twin's part)
        }
        ea->pos = in;
        ea->vel = {4, 0};
        room.tick();
        room.tick();
        for (Entity* e : mine)
            if (!e->dead && room.quadrantOf(e->pos) != room.quadrantOf(out)) { env.fail("every drone comes through with its tank, into the same part"); break; }
        int dronesThere = 0;
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_DRONE && e->owner == ea->id && (e->pos - out).len() < 1000) dronesThere++;
        if (room.statWarps != 1 || (ea->pos - out).len() > WH_RADIUS + ea->size + 40 || ea->pos.x <= out.x)
            env.fail("a tank that drives into a wormhole comes out of its twin, going the same way");
        if (dronesThere < 8) { std::printf("  (%d drones came along)\n", dronesThere); env.fail("the drones round a tank come through with it"); }
        // Straight back in: not yet.
        ea->pos = out;
        ea->vel = {0, 0};
        room.tick();
        if (room.statWarps != 1) env.fail("a tank that has just come through cannot go straight back");
        for (int t = 0; t < int(WH_COOLDOWN * TICK_RATE) + 5 && room.statWarps == 1; t++) {
            ea->pos = out;
            ea->vel = {0, 0};
            room.tick();
        }
        if (room.statWarps != 2 || (ea->pos - in).len() > WH_RADIUS + ea->size + 40) env.fail("after a moment it can go back the other way");
        // They close, and go.
        for (int t = 0; t < (WH_OPEN_MAX + 2 * WH_OPENING + 2) * TICK_RATE && find(hid); t++) { ea->pos = home; room.tick(); }
        if (find(hid)) env.fail("a wormhole closes and is gone after its time");
        if (!env.has(ann, "Wormholes have opened")) env.fail("everyone is told when the first wormholes open");
        room.removeClient(&ann);
    }
    {   // The wall between the parts holds, and the three kinds of set link every part with every other.
        Room room(Variant(M_FFA, false, true), 93u);
        room.setBots(0);
        room.bossEvery = 0;
        TestEnv::mute(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity* ea = env.tankOf(room, ann);
        if (!ea) { env.fail("the tester spawns"); return env.bad; }
        const float lo = (PORTAL_CELLS / 2) * PORTAL_CELL;
        for (int t = 0; t < 4 * TICK_RATE; t++) {  // driving hard at the wall, from the top left part
            ea->pos.x = std::min(ea->pos.x, lo - 40);
            if (t == 0) ea->pos = {lo - 200, 1400};
            ea->tank->invuln = 0;
            env.input(room, ann, {300, 0}, 8);
            room.tick();
        }
        if (room.quadrantOf(ea->pos) != 0) env.fail("a tank cannot drive through the wall between the parts");
        bool linked[4][4] = {};
        for (int t = 0; t < 120 * TICK_RATE; t++) {
            room.tick();
            for (const Room::Wormhole& h : room.wormholes())
                for (const Room::Wormhole& o : room.wormholes())
                    if (o.id == h.twin && room.quadrantOf(h.pos) >= 0 && room.quadrantOf(o.pos) >= 0)
                        linked[room.quadrantOf(h.pos)][room.quadrantOf(o.pos)] = true;
        }
        bool all = true;
        for (int a = 0; a < 4; a++)
            for (int b = 0; b < 4; b++) all = all && (a == b || linked[a][b]);
        if (!all) env.fail("in two minutes the wormholes link every part directly with every other (across, side to side, top to bottom)");
        room.removeClient(&ann);
    }
    {   // Capture the Flag: the flags are in different parts, so a flag goes through.
        Room room(Variant(M_CTF, false, true), 92u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity* ea = env.tankOf(room, ann);
        if (!ea) { env.fail("the CTF tester spawns"); return env.bad; }
        const int enemy = 1 - ann.team;
        for (int t = 0; t < 4 * TICK_RATE; t++) {  // (spawn protection: a protected tank picks up nothing)
            ea->tank->invuln = 0;
            ea->pos = room.flagAt(enemy);
            room.tick();
        }
        const Room::Wormhole* h = nullptr;
        for (int t = 0; t < 40 * TICK_RATE && !h; t++) {
            room.tick();
            for (const Room::Wormhole& w : room.wormholes())
                if (w.open(room.tickNo) && w.closeAt - room.tickNo > 3 * TICK_RATE) h = &w;
        }
        const Vec2 flag0 = room.flagAt(enemy);
        if (!h || (flag0 - ea->pos).len() > 1) { env.fail("the tester carries the enemy flag to an open wormhole"); return env.bad; }
        const Vec2 at = h->pos;
        ea->pos = at;
        ea->vel = {0, 0};
        room.tick();
        if (room.quadrantOf(room.flagAt(0)) == room.quadrantOf(room.flagAt(1))) env.fail("in Portal Capture the Flag the two flags are in different parts");
        if (room.statWarps != 1 || (room.flagAt(enemy) - ea->pos).len() > 1 || room.quadrantOf(ea->pos) == room.quadrantOf(at))
            env.fail("a tank carrying a flag goes through a wormhole, flag and all");
        room.removeClient(&ann);
    }
    {   // Battle Royale: four circles, mirror images; King of the Hill: the hill moves from part to part.
        Room br(Variant(M_BR, false, true), 94u);
        TestEnv::mute(br);
        Client a, b;
        env.join(br, a, "A");
        env.join(br, b, "B");
        for (int t = 0; t < 120 * TICK_RATE && !br.battleBegun(); t++) br.tick();
        const Vec2 c = br.zoneCentre({10, 10});
        bool four = br.battleBegun() && br.quadrantOf(c) == 0;
        for (Vec2 m : {Vec2{br.W - c.x, c.y}, Vec2{c.x, br.H - c.y}, Vec2{br.W - c.x, br.H - c.y}})
            four = four && (br.zoneCentre(m) - m).len() < 1 && br.safeAt(m);
        if (!four) env.fail("in Portal Battle Royale each part has its own safe circle, a mirror image of the others");
        for (Client* x : {&a, &b}) br.removeClient(x);
        // In a maze the circles close on open ground. (With no wide spot found, the last one tried was taken: now and then a wall.)
        int begun = 0;  // (not all of them do: a tank may be killed by a polygon while it waits)
        for (uint32_t seed = 1000; seed < 1040; seed++) {
            Room maze(Variant(M_BR, true, true), seed);
            TestEnv::mute(maze);
            maze.setBots(0);
            Client c1, c2;
            env.join(maze, c1, "A");
            env.join(maze, c2, "B");
            for (int t = 0; t < 120 * TICK_RATE && !maze.battleBegun(); t++) maze.tick();
            bool open = true;
            for (Vec2 p : {Vec2{10, 10}, Vec2{maze.W - 10, 10}, Vec2{10, maze.H - 10}, Vec2{maze.W - 10, maze.H - 10}}) open = open && maze.spotOpen(maze.zoneCentre(p), 60);
            if (maze.battleBegun() && !open) env.fail("the safe circle of a maze closes on open ground (seed " + std::to_string(seed) + ")");
            begun += maze.battleBegun() ? 1 : 0;
            for (Client* x : {&c1, &c2}) maze.removeClient(x);
        }
        if (begun < 30) env.fail("two tanks begin a battle");
        Room tour(Variant(M_KOTH, false, true), 95u);
        TestEnv::mute(tour);
        Client g;
        tour.addClient(&g);
        std::set<int> parts;
        int part = tour.quadrantOf(tour.hill()), moves = 0, early = 0;
        Vec2 site = tour.hill();
        bool elsewhere = true;  // every move goes to a part other than the one the hill was in
        for (int t = 0; t < 600 * TICK_RATE; t++) {  // (a move picks one of the three other parts by chance: in 200 seconds one arena in 27 sees two parts only)
            tour.tick();
            const int q = tour.quadrantOf(tour.hill());
            if ((tour.hill() - site).len() > 1) { moves++; elsewhere = elsewhere && q != part; site = tour.hill(); part = q; }
            parts.insert(q);
            if (t == 200 * TICK_RATE - 1) early = moves;
        }
        if (parts.size() < 3 || parts.count(-1) || early < 4 || !elsewhere) env.fail("in Portal King of the Hill the hill moves from part to part");
        env.wire(tour);  // ...and the announcement of a new game says so: no hill is in the middle there
        tour.closeArena("");
        for (int t = 0; t < 90 * TICK_RATE && !env.has(g, "NEW GAME: Portal King of the Hill"); t++) tour.tick();
        if (!env.has(g, "NEW GAME: Portal King of the Hill") || env.has(g, "hill in the middle")) env.fail("a new game of Portal King of the Hill is not announced with a hill in the middle");
        tour.removeClient(&g);
        Room hill(Variant(M_KOTH, false, true), 95u);
        TestEnv::mute(hill);
        Client k;
        hill.addClient(&k);
        for (int t = 0; t < 200 * TICK_RATE; t++) hill.tick();
        // A later game, which starts on any tick at all: the warning still comes, and so does the wormholes' announcement.
        hill.tick();
        hill.closeArena("");
        const int rounds = hill.statRounds;
        for (int t = 0; t < 60 * TICK_RATE && hill.statRounds == rounds; t++) hill.tick();
        env.wire(hill);
        int warnings = 0;
        for (int t = 0; t < 50 * TICK_RATE; t++) {
            hill.tick();
            if (env.has(k, "moves to another part of the map in 10 seconds")) { warnings++; env.inbox[&k].clear(); }
        }
        if (hill.tickNo % TICK_RATE == 0 || warnings != 1) env.fail("the hill's ten-second warning comes once in every game, whatever tick it began on");
        env.inbox[&k].clear();
        hill.removeClient(&k);
    }
    {   // A visiting boss is not held in its part: it crosses the wall between the parts (no wormhole
        // needed), and never stays inside that wall.
        Room::mutationDefault = 0;
        Room room(Variant(M_FFA, false, true), 97u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 90;
        TestEnv::mute(room);
        Client a;
        room.addClient(&a);
        std::map<uint32_t, int> lastPart, inWall;
        int bossTicks = 0, crossings = 0, stuck = 0, goalsAway = 0;
        for (int t = 0; t < 240 * TICK_RATE; t++) {
            room.tick();
            for (Entity* e : room.ents) {
                if (e->dead || e->kind != K_TANK || e->tank->role != R_BOSS) continue;
                bossTicks++;
                const int q = room.quadrantOf(e->pos);
                if (q < 0) {
                    if (++inWall[e->id] > 10 * TICK_RATE) stuck++;  // in the wall for more than ten seconds on end
                    continue;
                }
                inWall[e->id] = 0;
                if (e->tank->ai.goal.len2() > 0 && room.quadrantOf(e->tank->ai.goal) >= 0 && room.quadrantOf(e->tank->ai.goal) != q) goalsAway++;
                auto it = lastPart.find(e->id);
                if (it != lastPart.end() && it->second != q) crossings++;
                lastPart[e->id] = q;
            }
        }
        if (bossTicks < 100 || crossings == 0 || goalsAway == 0) {
            std::printf("  (%d boss ticks, %d crossings, %d ticks heading for another part)\n", bossTicks, crossings, goalsAway);
            env.fail("a boss goes from one part to another without a wormhole");
        }
        if (stuck) env.fail("a boss never stays inside the wall between the parts");
        room.removeClient(&a);
    }
    {   // Every game announces its first wormholes, not only the arena's first game.
        Room room(Variant(M_FFA, false, true), 96u);
        room.setBots(0);
        env.wire(room);
        Client a;
        room.addClient(&a);
        int told = 0;
        for (int game = 0; game < 2; game++) {
            for (int t = 0; t < 30 * TICK_RATE; t++) room.tick();
            told += env.has(a, "Wormholes have opened") ? 1 : 0;
            env.inbox[&a].clear();
            const int rounds = room.statRounds;
            room.closeArena("");
            for (int t = 0; t < 60 * TICK_RATE && room.statRounds == rounds; t++) room.tick();
        }
        if (told != 2) env.fail("every game announces its first wormholes");
        room.removeClient(&a);
    }
    std::printf("wormholes: %s (nothing goes through while one opens; a tank comes out of the twin going the same way, with its drones; "
                "not straight back, but after %.1f s; they close and go; the wall between the parts holds; bosses cross it; every part is linked to every other; "
                "a flag goes through; Battle Royale has a circle in each part; the hill moves from part to part)\n", env.ok() ? "ok" : "FAILED", double(WH_COOLDOWN));
    return env.bad;
}

// --- Assault ----------------------------------------------------------------------------------------
// D-Day: the map, Green's fortress and its door, captures both ways, the clock that stands still,
// the door that opens, the sanctuary, and the four-part portal version.
// --- status effects --------------------------------------------------------------------------------
// The rules of status.cpp, one at a time, on scripted tanks: the two-effect limit, Shock's cooldown per
// target, the damage-over-time beat that a stream of hits never resets, Poison through the shield, a
// hybrid's cap raised by a dedicated Poison class, a weak Frost that cannot keep a strong one going,
// Burn and Acid, Leech's tethers and heal cap, Catalyst, Tesla, Wildfire and Meteor, a hidden tank given
// away, computer-controlled targets that resist, kills by damage over time (with the bounty, a rare
// polygon's announcement and a dropped flag), the Battle Royale lobby, and the snapshot that tells the
// clients only when something changed. Then a few measurements for balance.
namespace {
// The tag byte of each record of a snapshot, by object id (to see which records carried status effects).
std::map<uint32_t, uint32_t> snapTags(const std::string& packet) {
    std::map<uint32_t, uint32_t> out;
    ByteReader r((const uint8_t*)packet.data(), packet.size());
    if (r.u8() != 1) return out;
    r.u32(); r.u8(); r.f32(); r.f32(); r.f32(); r.u32(); r.u32(); r.u8(); r.f32(); r.u8();
    for (int i = 0; i < S_COUNT; i++) r.u8();
    r.u16();
    for (uint32_t n = r.u8(); n > 0; n--) r.u16();
    r.u16(); r.u16(); r.u16(); r.u16();
    r.u8(); r.u8();  // (protocol 13: the own tank's Frost and flag slowdowns, for the client's prediction)
    uint32_t id = 0;
    for (uint32_t n = r.u16(); n > 0 && r.ok; n--) {
        id += r.var();
        const uint32_t tag = r.u8();
        if (tag & 0x80) { r.u8(); r.u8(); r.f32(); }
        r.u16(); r.u16(); r.u16(); r.u8();
        if ((tag & 7) == K_TANK) {
            r.u8(); r.u8(); r.u8();
            for (uint32_t nt = r.u8(); nt > 0; nt--) r.u8();
            if (tag & 0x80) { r.u16(); r.u8(); r.str8(); }
            if (tag & 0x20) r.u32();
        }
        if (tag & 0x10) {
            const uint32_t st = r.u8();
            if (st & 32u) r.var();
        }
        out[id] = tag;
    }
    return out;
}
float hitBy(const Entity& e, uint32_t by) {
    float d = 0;
    for (const Entity::Hit& h : e.hits)
        if (h.by == by) d += h.dmg;
    return d;
}
}  // namespace

static int testStatus() {
    TestEnv env("STATUS EFFECT CHECK FAILED");
    const auto near = [](float a, float b, float tol = 0.01f) { return std::fabs(a - b) <= tol; };
    // ---------------------------------------------------------------- scripted tanks in an empty FFA arena
    {
        Room::mutationDefault = 0;
        Room room(M_FFA, 51u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        std::string lastPacketA;
        room.send = [&](Client& c, const std::string& d, bool binary) {
            if (!binary) env.inbox[&c] += d + "\n";
            else if (c.name == "A") lastPacketA = d;
        };
        Client ca, cb, cv, cx, cy, cz;
        env.join(room, ca, "A"); env.join(room, cb, "B"); env.join(room, cv, "V");
        env.join(room, cx, "X"); env.join(room, cy, "Y"); env.join(room, cz, "Z");
        room.tick();
        env.clearFood(room);
        Entity *a = env.tankOf(room, ca), *b = env.tankOf(room, cb), *v = env.tankOf(room, cv);
        Entity *x = env.tankOf(room, cx), *y = env.tankOf(room, cy), *z = env.tankOf(room, cz);
        if (!a || !b || !v || !x || !y || !z) { env.fail("players spawn"); return env.bad; }
        auto place = [&]() {  // (looked up afresh: a tank that is destroyed is freed)
            const std::pair<Entity**, Client*> who[] = {{&a, &ca}, {&b, &cb}, {&v, &cv}, {&x, &cx}, {&y, &cy}, {&z, &cz}};
            const Vec2 at[] = {{1000, 1000}, {1000, 1500}, {1400, 1000}, {1400, 1300}, {1480, 1000}, {1400, 700}};
            for (int i = 0; i < 6; i++) {
                Entity* e = env.tankOf(room, *who[i].second);
                *who[i].first = e;
                if (!e) continue;
                e->pos = at[i];
                e->vel = {0, 0};
                e->tank->invuln = 0;
            }
        };
        auto fresh = [&](Entity* e) {
            e->st.reset();
            e->hp = e->maxHp;
            e->shield = e->maxShield;
            e->hits.clear();
            e->tank->invuln = 0;
            e->tank->tethers.clear();
        };
        auto run = [&](int ticks) { for (int i = 0; i < ticks; i++) { place(); room.tick(); } };
        place();

        // spawn protection: nothing at all
        v->tank->invuln = 5;
        if (room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, a) || (v->st && v->st->count(room.tickNo))) env.fail("a spawn-protected tank takes no effect");
        fresh(v);

        // Poison goes through the shield, on a half-second beat that a stream of refreshes never moves
        room.applyFx(*v, ST_POISON, 4, 4.5f, 1, 0, 0, a);
        const float sh0 = v->shield;
        run(14);
        if (hitBy(*v, a->id) != 0) env.fail("damage over time waits a full beat");
        run(1);
        if (!near(hitBy(*v, a->id), 2) || v->shield != sh0) env.fail("Poison: 4 a second lands as 2 every half second, past a full shield");
        for (int i = 0; i < 45; i++) { room.applyFx(*v, ST_POISON, 4, 4.5f, 1, 0, 0, a); place(); room.tick(); }
        if (!near(hitBy(*v, a->id), 8) || v->st->pStacks != 1) { std::printf("  (%.2f)\n", hitBy(*v, a->id)); env.fail("a hit every tick refreshes Poison without resetting its beat (four beats in two seconds)"); }
        if (v->tank->lastHurt > room.tickNo - 60) env.fail("damage over time is not a hit for the shield and regeneration clocks");

        // a hybrid's cap of 1 is raised by a dedicated Poison class, and a weaker hit never takes stacks or time away
        fresh(v);
        room.applyFx(*v, ST_POISON, 3, 3, 1, 0, 0, a);   // Alchemist
        run(5);
        room.applyFx(*v, ST_POISON, 3, 3, 1, 0, 0, a);
        if (v->st->pStacks != 1) env.fail("a hybrid builds one Poison stack at most");
        room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, b);  // Venom
        run(5);
        room.applyFx(*v, ST_POISON, 4.5f, 10, 3, 0, 0, b);
        if (v->st->pStacks != 3 || v->st->pCap != 3) { std::printf("  (%d stacks, cap %d)\n", v->st->pStacks, v->st->pCap); env.fail("a Venom raises the cap a hybrid set and adds stacks"); }
        const int end = v->st->pEnd;
        run(5);
        room.applyFx(*v, ST_POISON, 3, 3, 1, 0, 0, a);
        if (v->st->pStacks != 3 || v->st->pEnd != end) env.fail("a hybrid's hit on three stacks only refreshes: no stacks lost, no time taken off");
        // one attacker adds at most one stack in FX_POISON_ICD ticks (pellets in the same tick)
        fresh(v);
        room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, b);
        room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, b);
        run(1);
        room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, b);
        const int beforeIcd = v->st->pStacks;
        run(FX_POISON_ICD);
        room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, b);
        if (beforeIcd != 1 || v->st->pStacks != 2) env.fail("pellets that land together add one Poison stack");

        // Burn: the shield first, one slot, the strongest kept with its owner
        fresh(v);
        room.applyFx(*v, ST_BURN, 10, 2, 1, 0, 0, a);
        run(15);
        if (!near(v->maxShield - v->shield, 5) || !near(hitBy(*v, a->id), 5)) env.fail("Burn: 10 a second takes 5 a beat, from the shield first");
        room.applyFx(*v, ST_BURN, 6, 2, 1, 0, 0, b);
        if (v->st->bDps != 10 || v->st->bBy != a->id) env.fail("a weaker Burn does not take the slot or the credit");
        room.applyFx(*v, ST_BURN, 20, 2, 1, 0, 0, b);
        if (v->st->bDps != 20 || v->st->bBy != b->id) env.fail("a stronger Burn takes the slot");

        // Frost: the strongest slow, which a weaker one cannot keep going; it slows movement by its share; a player's cap
        fresh(v);
        room.applyFx(*v, ST_ICE, 0.23f, 2, 1, 0, 0, a);
        const int iceEnd = v->st->iEnd;
        run(30);
        if (room.applyFx(*v, ST_ICE, 0.12f, 2, 1, 0, 0, b) || v->st->iEnd != iceEnd || v->st->iSlow != 0.23f) env.fail("a light Frost cannot extend a heavy one");
        {
            v->vel = {10, 0};
            const float x0 = v->pos.x;
            a->pos = {1000, 1000}; b->pos = {1000, 1500};
            room.tick();
            if (!near(v->pos.x - x0, 7.7f, 0.05f)) { std::printf("  (moved %.2f)\n", v->pos.x - x0); env.fail("Frost 23% takes 23% off how far a tank moves"); }
            place();
        }
        fresh(v);
        room.applyFx(*v, ST_ICE, 0.6f, 2, 1, 0, 0, a);
        if (!near(v->st->iSlow, FX_ICE_MAX)) env.fail("Frost never slows a player more than 30%");

        // Shock: turrets lose their targets; one Shock per 4.5 s per target, whoever shoots; the Smasher line keeps its acceleration
        fresh(v);
        env.become(room, cv, {"Flank Guard", "Auto-3"});
        run(20);
        bool locked = false;
        for (const TurretState& ts : v->tank->tur) locked = locked || ts.tgt != 0;
        if (!locked) env.fail("an Auto-3 finds a target (to test Shock on)");
        if (!room.applyFx(*v, ST_SHOCK, 0.1f, 1, 1, 0, 0, a)) env.fail("Shock lands");
        run(12);
        locked = false;
        for (const TurretState& ts : v->tank->tur) locked = locked || ts.tgt != 0;
        if (locked) env.fail("Shock: the auto-turrets drop their targets and find none while it lasts");
        if (room.applyFx(*v, ST_SHOCK, 0.1f, 1, 1, 0, 0, b)) env.fail("a second Shock while one is on is ignored");
        run(30);
        if (room.applyFx(*v, ST_SHOCK, 0.1f, 1, 1, 0, 0, b)) env.fail("Shock's cooldown is per target: a second attacker cannot chain it");
        run(int(FX_SHOCK_CD * TICK_RATE) - 41);
        if (!room.applyFx(*v, ST_SHOCK, 0.1f, 1, 1, 0, 0, b)) env.fail("Shock lands again once 4.5 s have passed");
        env.become(room, cz, {"Smasher"});
        fresh(z);
        room.applyFx(*z, ST_SHOCK, 0.15f, 1, 1, 0, 0, a);
        if (!z->st || z->st->sSlow != 0) env.fail("Shock leaves the Smasher line's Engine Acceleration alone");

        // Acid: every hit does more, and the extra is credited to whoever put the Acid there
        fresh(v);
        room.applyFx(*v, ST_ACID, 0.11f, 3.5f, 1, 0, 0, b);
        const float e0 = v->hp + v->shield;
        room.hurtFor(*v, 10, a);
        if (!near(e0 - (v->hp + v->shield), 11.1f) || !near(hitBy(*v, a->id), 10) || !near(hitBy(*v, b->id), 1.1f)) env.fail("Acid: 11% more damage, the 11% credited to the Acid's owner");
        room.applyFx(*v, ST_ACID, 0.5f, 3.5f, 1, 0, 0, b);
        if (!near(v->st->aAmp, FX_ACID_MAX)) env.fail("Acid adds 12% at most against a player");

        // the two-effect limit: a stronger effect takes the weakest one's place; a weaker one is refused
        fresh(v);
        const int disp = room.statFxDisplaced, refused = room.statFxRefused;
        room.applyFx(*v, ST_BURN, 9.5f, 2, 1, 0, 0, a);
        room.applyFx(*v, ST_LEECH, 5, 3, 1, 0, 0, a);
        room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, b);
        const bool step1 = v->st->active(ST_POISON, room.tickNo) && v->st->active(ST_BURN, room.tickNo) && !v->st->active(ST_LEECH, room.tickNo);
        const bool leechRefused = !room.applyFx(*v, ST_LEECH, 5, 3, 1, 0, 0, b);
        room.applyFx(*v, ST_SHOCK, 0.1f, 1, 1, 0, 0, b);
        const bool step2 = v->st->active(ST_SHOCK, room.tickNo) && v->st->active(ST_POISON, room.tickNo) && !v->st->active(ST_BURN, room.tickNo);
        if (!step1 || !leechRefused || !step2 || v->st->count(room.tickNo) != 2 || room.statFxDisplaced != disp + 2 || room.statFxRefused <= refused)
            env.fail("two effects at most: Poison displaces Leech, Shock displaces Burn, a new Leech is refused");

        // Leech: three tethers at most, one tether a victim, 7 health a second for the attacker in all, and the tether snaps out of range
        for (Entity* e : {a, v, x, y, z}) fresh(e);
        a->hp = a->maxHp * 0.3f;
        int tied = 0;
        for (Entity* e : {v, x, y}) tied += room.applyFx(*e, ST_LEECH, 20, 3, 1, 0, 0, a) ? 1 : 0;
        if (tied != 3 || room.applyFx(*z, ST_LEECH, 20, 3, 1, 0, 0, a) || a->tank->tethers.size() != 3) env.fail("an attacker holds three Leech tethers at most");
        if (room.applyFx(*v, ST_LEECH, 20, 3, 1, 0, 0, b)) env.fail("a victim has one tether: a second attacker of the same tier cannot take it");
        run(TICK_RATE);
        if (!near(a->tank->healed, FX_LEECH_HEAL_MAX, 0.05f)) { std::printf("  (healed %.2f)\n", a->tank->healed); env.fail("three tethers heal the attacker 7 a second, no more"); }
        room.tick();  // (place() would put it back)
        x->pos = {3500, 3500};
        room.tick();
        if (x->st && x->st->active(ST_LEECH, room.tickNo)) env.fail("a tether snaps when its victim gets too far away");
        place();

        // a new class sheds Frost and Shock but keeps Poison
        fresh(v);
        run(int(FX_SHOCK_CD * TICK_RATE) + 2);
        room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, a);
        room.applyFx(*v, ST_ICE, 0.2f, 2, 1, 0, 0, a);
        env.become(room, cv, {"Auto-5"});
        if (TANKS[size_t(v->tank->def)].name != "Auto-5" || v->st->active(ST_ICE, room.tickNo) || !v->st->active(ST_POISON, room.tickNo))
            env.fail("upgrading clears Frost and Shock, and keeps Poison");

        // a hidden tank is given away: damage over time keeps it at least faint, Frost leaves an outline
        v->tank->manual = true;  // (override: the Auto-5's turrets would keep hitting the Stalker, and a hit gives it away)
        env.become(room, cx, {"Sniper", "Assassin", "Stalker"});
        fresh(x);
        run(90);
        const float hidden = x->tank->alpha;
        room.applyFx(*x, ST_POISON, 4.5f, 4.5f, 3, 0, 0, a);
        run(2);
        const float withDot = x->tank->alpha;
        x->st.reset();
        run(90);
        room.applyFx(*x, ST_ICE, 0.2f, 2, 1, 0, 0, a);
        run(2);
        if (hidden > 0.02f || withDot < 0.35f || x->tank->alpha < 0.12f || x->tank->alpha > 0.2f) {
            std::printf("  (%.2f, %.2f, %.2f)\n", hidden, withDot, x->tank->alpha);
            env.fail("damage over time stops a Stalker fading past 35%, Frost past 12%");
        }

        // Catalyst: a Burn hit and a Frost hit from one tank set off one Thermal Shock, then not again for 3.5 s
        fresh(v);
        auto shot = [&](uint8_t fx, float pow, uint8_t flags) {
            Entity s;
            s.kind = K_BULLET; s.team = a->team; s.owner = a->id;
            s.fx = fx; s.fxPow = pow; s.fxDur = 2; s.fxFlags = flags;
            return s;
        };
        {
            const int th = room.statThermal;
            Entity burn = shot(ST_BURN, 9.5f, FX_COMBO), ice = shot(ST_ICE, 0.15f, FX_COMBO);
            room.applyStatus(*v, burn, a);
            const float before = v->hp + v->shield;
            room.applyStatus(*v, ice, a);
            const float burst = before - (v->hp + v->shield);
            Entity burn2 = shot(ST_BURN, 9.5f, FX_COMBO), ice2 = shot(ST_ICE, 0.15f, FX_COMBO);
            room.applyStatus(*v, burn2, a);
            room.applyStatus(*v, ice2, a);
            if (room.statThermal != th + 1 || !near(burst, FX_THERMAL)) { std::printf("  (%d bursts, %.1f)\n", room.statThermal - th, burst); env.fail("Catalyst: both barrels set off one Thermal Shock of 22, then it rests"); }
        }
        // Tesla: a Shock that lands jumps to the nearest other enemy
        for (Entity* e : {v, y}) fresh(e);
        {
            const int jumps = room.statJumps;
            Entity bolt = shot(ST_SHOCK, 0.1f, FX_CHAIN);
            bolt.fxDur = 1;
            room.applyStatus(*v, bolt, a);
            if (room.statJumps != jumps + 1 || !y->st || !y->st->active(ST_SHOCK, room.tickNo)) env.fail("Tesla: the Shock jumps to one more enemy close by");
        }

        // a kill by damage over time: the kill, the bounty on the leader, and the death screen go to whoever put it there
        run(int(FX_SHOCK_CD * TICK_RATE) + 2);
        fresh(v);
        v->tank->score = 5e6;
        run(TICK_RATE + 2);
        {
            const int kills = a->tank->kills, bounties = room.statBounties, dots = room.statDotKills;
            room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, a);
            v->hp = 1;
            v->shield = 0;
            run(FX_TICK + 1);
            if (!a) { env.fail("the poisoner is still there"); return env.bad; }
            if (cv.tankId != 0 || a->tank->kills != kills + 1 || room.statDotKills != dots + 1 || room.statBounties != bounties + 1 || !env.has(cv, "\"killer\":\"A\""))
                env.fail("a kill by Poison counts as the poisoner's, bounty and death screen included");
        }
        env.spawn(room, cv, "V");
        room.tick();
        v = env.tankOf(room, cv);
        if (!v) { env.fail("the victim comes back"); return env.bad; }
        place();

        // Wildfire: when a tank it set burning dies, the fire jumps to the nearest enemy
        fresh(v); fresh(y);
        {
            const int jumps = room.statJumps;
            room.applyFx(*v, ST_BURN, 9.5f, 2, 1, FX_SPREAD, 0, a);
            v->hp = 0;
            v->lastHitBy = a->id;
            v->lastHitTick = room.tickNo;
            room.tick();
            if (room.statJumps != jumps + 1 || !y->st || !y->st->active(ST_BURN, room.tickNo)) env.fail("Wildfire: the Burn jumps when its victim dies");
        }
        env.spawn(room, cv, "V");
        room.tick();
        v = env.tankOf(room, cv);
        if (!v) { env.fail("the victim comes back"); return env.bad; }
        place();
        fresh(v); fresh(y);
        {   // ...also when it is the Burn's own last beat that finishes it
            const int jumps = room.statJumps;
            room.applyFx(*v, ST_BURN, 9.5f, 2, 1, FX_SPREAD, 0, a);
            for (int t = 0; t < 3 * TICK_RATE && cv.tankId; t++) {
                if (v->st->bEnd - room.tickNo <= 3) { v->hp = 0.5f; v->shield = 0; }  // (three beats have landed, the fourth and last is to come)
                run(1);
            }
            if (cv.tankId || room.statJumps != jumps + 1) env.fail("Wildfire: the Burn jumps when its last beat destroys the victim");
        }
        env.spawn(room, cv, "V");
        room.tick();
        v = env.tankOf(room, cv);
        if (!v) { env.fail("the victim comes back"); return env.bad; }

        // the snapshot carries the status part when an effect comes, goes, or Poison gains a stack; not for a refresh
        fresh(v);
        run(3);
        room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, a);
        run(1);
        const uint32_t onAdd = snapTags(lastPacketA)[v->id];
        int quietRefreshes = 0;
        for (int i = 0; i < 6; i++) {
            run(FX_POISON_ICD + 1);
            room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 1, 0, 0, b);  // a hybrid's hit on a stack of one: a refresh
            run(1);
            const uint32_t tag = snapTags(lastPacketA)[v->id];
            quietRefreshes += (!(tag & 0x10) || (tag & 0x80)) ? 1 : 0;
        }
        run(FX_POISON_ICD + 1);  // (the refreshes were b's too: one stack a pellet window)
        room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, b);
        run(1);
        const uint32_t onStack = snapTags(lastPacketA)[v->id];
        if (!(onAdd & 0x10) || quietRefreshes != 6 || !(onStack & 0x10)) env.fail("the status part is sent when an effect comes or Poison gains a stack, not on a refresh");

        // Meteor: four burning sparks when the fireball dies
        env.become(room, ca, {"Alchemist", "Pyro", "Meteor"});
        {
            const int sparks = room.statSparks;
            env.input(room, ca, {600, 0}, 16);
            place();
            room.tick();
            env.input(room, ca, {600, 0}, 0);
            run(150);
            if (room.statSparks < sparks + 4) env.fail("Meteor: the fireball bursts into four sparks when it dies");
        }
    }

    // ---------------------------------------------------------------- computer-controlled targets resist
    {
        Room::mutationDefault = 0;
        Room room(M_SANDBOX, 52u);
        Room::mutationDefault = 100;
        room.setBots(0);
        env.wire(room);
        Client cp, cq;
        env.join(room, cp, "P");
        env.join(room, cq, "Q");
        room.tick();
        Entity* p = env.tankOf(room, cp);
        if (!p) { env.fail("a Sandbox player spawns"); return env.bad; }
        p->tank->invuln = 0;
        const std::vector<int> kinds = Room::bossDefs();
        auto summon = [&](const char* name) -> Entity* {
            const int def = tankIndex(name);
            for (size_t i = 0; i < kinds.size(); i++)
                if (kinds[i] == def) {
                    env.sand(room, cp, 2, uint32_t(i), 0, {700, 0});
                    room.tick();
                    for (Entity* e : room.ents)
                        if (!e->dead && e->kind == K_TANK && e->tank->def == def) return e;
                }
            return nullptr;
        };
        Entity* pal = summon("Paladin");
        Entity* eg = summon("Elite Gunner");
        Entity* sen = summon("Sentry");
        if (!pal || !eg || !sen) env.fail("the Sandbox summons a celestial, an elite and a Sentry");
        else {
            if (room.fxResist(*pal, ST_ICE) != 0.25f || room.fxResist(*eg, ST_ICE) != 0.5f || room.fxResist(*pal, ST_POISON) != 0.5f || room.fxResist(*eg, ST_POISON) != 0.75f)
                env.fail("celestials and elites resist by the table");
            room.applyFx(*pal, ST_ICE, 0.3f, 2, 1, 0, 0, p);
            room.applyFx(*eg, ST_ICE, 0.3f, 2, 1, 0, 0, p);
            if (!pal->st || !eg->st || !near(pal->st->iSlow, 0.075f) || !near(eg->st->iSlow, 0.15f)) env.fail("Frost on a celestial is a quarter, on an elite half and at most 15%");
            pal->hits.clear();
            room.applyFx(*pal, ST_POISON, 100, 3, 1, 0, 0, p);
            for (int i = 0; i <= FX_TICK; i++) room.tick();
            if (hitBy(*pal, p->id) > FX_BIG_DOT_CAP + 0.01f || hitBy(*pal, p->id) < FX_BIG_DOT_CAP - 0.01f) env.fail("a celestial takes at most 8 from one beat of damage over time");
            if (!TANKS[size_t(sen->tank->def)].minor) env.fail("Sentries are minor bosses");
        }
        // what a polygon is worth when Poison finishes it: a rare one is announced to everyone
        env.sand(room, cp, 1, F_SQUARE, MU_LEGENDARY << 3, {0, 300});
        room.tick();
        Entity* rare = nullptr;
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_FOOD && e->mut == MU_LEGENDARY) rare = e;
        if (!rare) env.fail("the Sandbox spawns a Legendary Square");
        else {
            room.applyFx(*rare, ST_POISON, 4.5f, 4.5f, 3, 0, 0, p);
            rare->hp = 0.5f;
            for (int i = 0; i <= FX_TICK; i++) room.tick();
            if (!env.has(cq, "P destroyed a Legendary Square")) env.fail("a rare polygon finished by Poison is announced as the poisoner's");
        }
        // the arena closers take nothing
        room.closeArena("");
        for (int i = 0; i < 5; i++) room.tick();
        bool closer = false;
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_TANK && e->tank->role == R_CLOSER) {
                closer = true;
                if (room.fxResist(*e, ST_POISON) != 0 || room.applyFx(*e, ST_ICE, 0.3f, 2, 1, 0, 0, p)) env.fail("arena closers are immune");
                break;
            }
        if (!closer) env.fail("arena closers arrive (to test them)");
    }
    // dominators: no Frost; and a Bastion's ring cuts damage over time from outside it to a tenth
    {
        Room room(M_DOM, 53u);
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        env.wire(room);
        Client cr;
        env.join(room, cr, "R");
        room.tick();
        Entity* r = env.tankOf(room, cr);
        Entity* bastion = nullptr;
        for (int i = 0; i < 4; i++)
            if (Entity* d = room.entity(room.domEnt(i)))
                if (TANKS[size_t(d->tank->def)].armourRing > 0) bastion = d;
        if (!r || !bastion) env.fail("a Domination arena with a Bastion");
        else {
            r->tank->invuln = 0;
            r->pos = bastion->pos + Vec2{TANKS[size_t(bastion->tank->def)].armourRing + 300, 0};
            if (room.applyFx(*bastion, ST_ICE, 0.3f, 2, 1, 0, 0, r)) env.fail("a dominator cannot be slowed");
            room.applyFx(*bastion, ST_POISON, 10, 3, 1, 0, 0, r);
            if (!bastion->st || !near(bastion->st->pDps[0], 10 * 0.2f * ARMOUR_FAR, 0.001f)) env.fail("Poison from outside a Bastion's ring: a fifth, then a tenth of that");
        }
    }
    // Capture the Flag: a carrier killed by Poison drops the flag where it fell
    {
        Room room(M_CTF, 54u);
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        env.wire(room);
        Client c0, c1;
        env.join(room, c0, "Red");
        env.join(room, c1, "Grn");
        room.tick();
        Entity *e0 = env.tankOf(room, c0), *e1 = env.tankOf(room, c1);
        if (!e0 || !e1 || c0.team == c1.team) env.fail("two Capture the Flag teams");
        else {
            const int their = 1 - c0.team;
            const Vec2 home = room.flagAt(their);
            for (int i = 0; i < 10; i++) { e0->tank->invuln = e1->tank->invuln = 0; e0->pos = home; e0->vel = {0, 0}; room.tick(); }
            e0->pos = home + Vec2{c0.team == 0 ? -300.f : 300.f, 0};
            room.tick();
            const Vec2 fell = e0->pos;
            room.applyFx(*e0, ST_POISON, 4.5f, 4.5f, 3, 0, 0, e1);
            e0->hp = 1;
            e0->shield = 0;
            for (int i = 0; i <= FX_TICK + 1; i++) {
                if (Entity* e = env.tankOf(room, c0)) { e->pos = fell; e->vel = {0, 0}; }
                room.tick();
            }
            if (c0.tankId != 0 || (room.flagAt(their) - fell).len() > 30 || (room.flagAt(their) - home).len() < 100 || !env.has(c1, "flag was dropped"))
                env.fail("a flag carrier killed by Poison drops the flag where it fell");
        }
    }
    // Battle Royale: nothing lands during the lobby
    {
        Room room(M_BR, 55u);
        room.setBots(0);
        env.wire(room);
        Client c0, c1;
        env.join(room, c0, "One");
        env.join(room, c1, "Two");
        room.tick();
        Entity *e0 = env.tankOf(room, c0), *e1 = env.tankOf(room, c1);
        if (e0 && e1) {
            e0->tank->invuln = e1->tank->invuln = 0;
            if (room.battleBegun() || room.applyFx(*e0, ST_POISON, 4.5f, 4.5f, 3, 0, 0, e1)) env.fail("no status effects in the Battle Royale lobby");
        }
    }

    // ---------------------------------------------------------------- measurements for balance
    // A full-damage Viper's single dart (impact and a first stack of its 5.5 s Poison) on a level-45 glass cannon;
    // one Pyro hit's Burn on a level-45 tank with full health and shield; Glacier's slow.
    {
        Room::mutationDefault = 0;
        Room room(M_FFA, 56u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        env.wire(room);
        Client cs, ct, cu;
        env.join(room, cs, "Shooter");
        env.join(room, ct, "Glass");
        env.join(room, cu, "Wall");
        room.tick();
        env.clearFood(room);
        Entity *s = env.tankOf(room, cs), *t = env.tankOf(room, ct), *u = env.tankOf(room, cu);
        if (!s || !t || !u) { env.fail("duellists spawn"); return env.bad; }
        env.spend(room, cu, S_HEALTH, 9);
        env.spend(room, cu, S_SHIELD, 9);
        env.become(room, cs, {"Alchemist", "Venom", "Viper"});
        env.spend(room, cs, S_BDMG, 9);
        env.spend(room, cs, S_BPEN, 9);
        env.spend(room, cs, S_BSPEED, 9);
        auto hold = [&]() {
            s->pos = {1000, 1000}; t->pos = {1500, 1000}; u->pos = {1000, 2200};
            for (Entity* e : {s, t, u}) { e->vel = {0, 0}; e->tank->invuln = 0; }
        };
        hold();
        t->hp = t->maxHp; t->shield = t->maxShield;
        const float glass = t->maxHp + t->maxShield;
        env.input(room, cs, {500, 0}, 16);
        room.tick();
        env.input(room, cs, {500, 0}, 0);
        for (int i = 0; i < 7 * TICK_RATE && ct.tankId; i++) { hold(); room.tick(); }
        const float viper = hitBy(*t, s->id);
        if (!ct.tankId) env.fail("one Viper dart (impact and Poison) does not destroy a level-45 glass cannon from full health");
        // one Pyro hit's Burn on the wall of health
        u->st.reset();
        u->hits.clear();
        room.applyFx(*u, ST_BURN, 9.5f, 2, 1, 0, 0, s);
        for (int i = 0; i < 3 * TICK_RATE; i++) { hold(); room.tick(); }
        const float burn = hitBy(*u, s->id), wall = u->maxHp + u->maxShield;
        std::printf("      balance: a Viper dart did %.0f of a glass cannon's %.0f (%.0f%%); one Burn %.0f of a full tank's %.0f (%.1f%%); Glacier slows 23%%, Whiteout 12%%\n",
                    viper, glass, 100 * viper / glass, burn, wall, 100 * burn / wall);
    }
    std::printf("status effects: %s (Poison through the shield on its own beat; a hybrid's cap raised by Venom; pellets; Burn's one slot; Frost that a weaker hit\n"
                "           cannot extend; Shock's cooldown per target; Acid's credit; two effects at most; Leech's three tethers and heal cap; a new class sheds\n"
                "           Frost and Shock; a hidden tank given away; Catalyst, Tesla, Wildfire, Meteor; bosses, dominators and closers resist; kills, bounty,\n"
                "           a rare polygon and a dropped flag by damage over time; the Battle Royale lobby; the snapshot's status part)\n", env.ok() ? "ok" : "FAILED");
    return env.bad;
}

static int testAssault() {
    TestEnv env("ASSAULT CHECK FAILED");
    auto destroy = [&](Room& room, uint32_t id, Entity* by) {
        Entity* b = env.entity(room, id);
        if (!b || !by) return;
        b->hits.push_back({by->id, b->maxHp, room.tickNo});
        b->lastHitBy = by->id;
        b->lastHitTick = room.tickNo;
        b->hp = 0;
        room.tick();
    };
    {
        Room room(M_ASSAULT, 97u);
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        env.wire(room);
        Client blu, grn;
        env.join(room, blu, "Blu");
        env.join(room, grn, "Grn");
        room.tick();
        Entity *eb = env.tankOf(room, blu), *eg = env.tankOf(room, grn);
        if (!eb || !eg || blu.team != 0 || grn.team != 1) { env.fail("an attacker (Blue) and a defender (Green)"); return env.bad; }
        Entity* sanct = env.entity(room, room.assaultSanct(0));
        if (room.gridCols() != 27 || room.assaultDoms() != 6 || !sanct || room.assaultSanct(1) || room.assaultHeld() != 6)
            env.fail("the D-Day map: six Green dominators and one sanctuary");
        int healers = 0;
        if (sanct)
            for (const TurretDef& td : TANKS[size_t(sanct->tank->def)].turrets)
                for (const GunDef& g : td.guns) healers += g.heal ? 1 : 0;
        if (!sanct || TANKS[size_t(sanct->tank->def)].name != "Assault Sanctuary" || healers != 3 || !sanct->tank->invincible)
            env.fail("the sanctuary is a Trapper Dominator with three healing turrets, shielded while its door is shut");
        if (eb->pos.y > 600 || room.groundAt(eg->pos) != 3 || !sanct || sanct->pos.y < room.H / 2)
            env.fail("Blue spawns along the top; Green round the sanctuary, in the bottom half");
        if (room.assaultLeft() < ASSAULT_TIME - 2) env.fail("Green's clock starts at ten minutes");
        // The door: a wall to Blue, a way through for Green.
        int doorX = -1, doorY = -1;
        for (int cy = 0; cy < room.gridRows() && doorX < 0; cy++)
            for (int cx = 0; cx < room.gridCols(); cx++)
                if (room.groundAt({(cx + 0.5f) * 200, (cy + 0.5f) * 200}) == 2 && room.groundAt({(cx - 0.5f) * 200, (cy + 0.5f) * 200}) == 2) { doorX = cx; doorY = cy; break; }
        if (doorX < 0) { env.fail("the sanctuary has a door"); return env.bad; }
        const float doorTop = doorY * 200.f, doorBottom = doorTop + 200;
        auto drive = [&](Client& c, Entity* e, Vec2 from, uint32_t keys) {
            e->pos = from;
            e->vel = {0, 0};
            for (int t = 0; t < 3 * TICK_RATE; t++) {
                e->hp = e->maxHp;
                e->tank->invuln = 0;
                env.input(room, c, {0, keys == 2 ? 300.f : -300.f}, keys);
                room.tick();
            }
            env.input(room, c, {0, 1}, 0);
        };
        drive(blu, eb, {(doorX + 0.5f) * 200, doorTop - 60}, 2);
        if (eb->pos.y > doorTop) env.fail("the shut door stops Blue");
        drive(grn, eg, {(doorX + 0.5f) * 200, doorBottom + 60}, 1);
        if (eg->pos.y > doorTop) env.fail("Green drives straight through its own door");
        // ...and to what looks through it: nothing of Blue's aims at a tank behind the shut door. (Checked again once it is open.)
        auto aimsThrough = [&]() {
            bool aims = false;
            env.become(room, blu, {"Flank Guard", "Auto-3", "Auto-5"});
            for (int t = 0; t < TICK_RATE; t++) {
                if (!env.tankOf(room, grn)) env.spawn(room, grn, "Grn");
                eb = env.tankOf(room, blu);
                eg = env.tankOf(room, grn);
                if (!eb || !eg) { env.fail("set-up: a tank on each side of the door"); return aims; }
                eb->pos = {(doorX + 0.5f) * 200, doorTop - 100};
                eg->pos = {(doorX + 0.5f) * 200, doorBottom + 100};
                eb->vel = eg->vel = {0, 0};
                eb->tank->invuln = 10;  // (the dominators round it leave it alone; its turrets still pick targets)
                eg->tank->invuln = 0;
                eg->hp = eg->maxHp;
                const uint32_t target = eg->id;
                room.tick();
                for (const TurretState& ts : eb->tank->tur) aims = aims || ts.tgt == target;
            }
            return aims;
        };
        if (aimsThrough()) env.fail("Blue's turrets do not aim at a tank behind the shut door");
        // Captures, and the clock.
        destroy(room, room.domEnt(0), eb);
        if (env.entity(room, room.domEnt(0))->team != 0 || room.assaultHeld() != 5 || room.assaultPaused()) env.fail("Blue captures a dominator");
        destroy(room, room.domEnt(0), eg);
        if (env.entity(room, room.domEnt(0))->team != 1 || room.assaultHeld() != 6) env.fail("Green wins a dominator back");
        {   // a capture takes nothing off Green's clock beyond the tick it happens in (it used to take one more)
            const int before = room.assaultClockTicks();
            destroy(room, room.domEnt(1), eb);  // (destroy ticks once)
            if (before - room.assaultClockTicks() != 1) env.fail("a capture takes no extra time off Green's clock");
            destroy(room, room.domEnt(1), eg);
        }
        for (int i = 0; i < 3; i++) destroy(room, room.domEnt(i), eb);
        const int left = room.assaultLeft();
        for (int t = 0; t < 3 * TICK_RATE; t++) room.tick();
        if (!room.assaultPaused() || room.assaultLeft() != left || !env.has(grn, "clock has stopped")) env.fail("Green's clock stands still while Blue holds half of the dominators");
        for (int i = 3; i < 6; i++) destroy(room, room.domEnt(i), eb);
        room.tick();
        sanct = env.entity(room, room.assaultSanct(0));
        if (!room.assaultDoorOpen(0) || !sanct || sanct->tank->invincible || !env.has(grn, "THE DOOR IS OPEN") || !env.has(blu, "\"t\":\"ground\""))
            env.fail("holding every dominator opens the door and takes the shield off the sanctuary");
        if (!aimsThrough()) env.fail("Blue's turrets aim through the open door");
        drive(blu, eb, {(doorX + 0.5f) * 200, doorTop - 60}, 2);
        if (eb->pos.y < doorBottom) env.fail("Blue drives through the open door");
        destroy(room, room.domEnt(5), eg);
        if (!room.assaultDoorOpen(0)) env.fail("the door stays open");
        destroy(room, room.assaultSanct(0), eb);
        if (!room.statWins || !env.has(grn, "BLUE HAS WON")) env.fail("destroying the sanctuary wins for Blue");
        for (Client* c : {&blu, &grn}) room.removeClient(c);
    }
    {   // Blue outnumbers Green; and Green wins when its clock runs out.
        Room::mutationDefault = 0;
        Room room(M_ASSAULT, 98u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client cs[5];
        int blue = 0;
        for (Client& c : cs) { env.join(room, c, "P"); blue += c.team == 0 ? 1 : 0; }
        if (blue != 3) env.fail("Blue gets more players than Green (three of five)");
        for (int t = 0; t < (ASSAULT_TIME + 2) * TICK_RATE && !room.statWins; t++) room.tick();
        if (room.statWins != 1 || !env.has(cs[0], "GREEN HAS WON")) env.fail("Green wins when its clock runs out");
        for (Client& c : cs) room.removeClient(&c);
    }
    {   // The clock stopped at exactly one minute: the warning is said once, not in every tick it stands still.
        Room::mutationDefault = 0;
        Room room(M_ASSAULT, 98u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        env.inbox.clear();  // (what the checks above were told)
        Client blu, grn;
        env.join(room, blu, "Blu");
        env.join(room, grn, "Grn");
        room.tick();
        for (int i = 0; i < 2; i++) destroy(room, room.domEnt(i), env.tankOf(room, blu));
        while (room.assaultClockTicks() > 60 * TICK_RATE) room.tick();
        if (!env.tankOf(room, blu)) env.spawn(room, blu, "Blu");
        destroy(room, room.domEnt(2), env.tankOf(room, blu));  // (the third of six: the clock stops)
        for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
        if (!room.assaultPaused() || room.assaultClockTicks() != 60 * TICK_RATE) env.fail("set-up: Green's clock stopped at exactly one minute");
        else if (env.occurrences(grn, "One minute left") != 1) env.fail("the one-minute warning is said once, also when the clock stops right there");
        for (Client* c : {&blu, &grn}) room.removeClient(c);
    }
    {   // Portal Assault: four parts, two fortresses, each with its own door and sanctuary.
        Room room(Variant(M_ASSAULT, false, true), 99u);
        room.setBots(0);
        room.bossEvery = 0;
        env.wire(room);
        Client blu, grn;
        env.join(room, blu, "Blu");
        env.join(room, grn, "Grn");
        room.tick();
        Entity *eb = env.tankOf(room, blu), *eg = env.tankOf(room, grn);
        if (!eb || !eg) { env.fail("Portal Assault: two tanks"); return env.bad; }
        Entity *s0 = env.entity(room, room.assaultSanct(0)), *s1 = env.entity(room, room.assaultSanct(1));
        if (room.gridCols() != PORTAL_CELLS || room.assaultDoms() != 6 || !s0 || !s1 || room.quadrantOf(s0->pos) < 2 || room.quadrantOf(s1->pos) < 2 ||
            room.quadrantOf(s0->pos) == room.quadrantOf(s1->pos) || room.quadrantOf(eb->pos) > 1)
            env.fail("Portal Assault: Blue in the top parts, a fortress with a sanctuary in each bottom part");
        // The dominators on one side open that side's door only.
        const int side = room.quadrantOf(s0->pos);
        for (int i = 0; i < 6; i++)
            if (Entity* d = env.entity(room, room.domEnt(i)); d && room.quadrantOf(d->pos) == side) destroy(room, d->id, eb);
        room.tick();
        if (!room.assaultDoorOpen(0) || room.assaultDoorOpen(1)) env.fail("Portal Assault: a fortress's dominators open its own door");
        destroy(room, room.assaultSanct(0), eb);
        if (room.statWins || !env.has(grn, "A sanctuary has fallen")) env.fail("Portal Assault: one sanctuary down, the game goes on");
        if (Entity* fallen = env.entity(room, room.assaultSanct(0)); fallen && (eb = env.tankOf(room, blu))) {  // nobody sits in a fallen sanctuary
            eb->pos = fallen->pos + Vec2{0, -(fallen->size + 150)};
            eb->vel = {0, 0};
            eb->tank->lastHurt = -100000;
            env.sendOp(room, blu, 6);
            room.tick();
            if (blu.inDom) env.fail("Portal Assault: nobody can sit in a fallen sanctuary");
            if (blu.inDom) env.sendOp(room, blu, 6);
        }
        for (int i = 0; i < 6; i++)
            if (Entity* d = env.entity(room, room.domEnt(i)); d && d->team == 1) destroy(room, d->id, eb);
        room.tick();
        destroy(room, room.assaultSanct(1), eb);
        if (!room.statWins || !env.has(grn, "BLUE HAS WON")) env.fail("Portal Assault: both sanctuaries down wins for Blue");
        for (Client* c : {&blu, &grn}) room.removeClient(c);
    }
    // No bot stays wedged at a dominator. A wall stands right behind most of them, and bots used to push into
    // the pocket between the two for minutes. At every dominator of both maps, for each team: a bot is put
    // against it on 16 sides in turn, and must have driven off within 20 seconds.
    int botsPlaced = 0;
    for (const bool portal : {false, true})
        for (int site = 0; site < 6; site++)
            for (int team = 0; team < 2; team++)
                for (int k = 0; k < 16; k++) {
                    Room room(Variant(M_ASSAULT, false, portal), 5u);
                    room.setBots(4);
                    room.bossEvery = 0;
                    TestEnv::mute(room);
                    for (int t = 0; t < 40; t++) room.tick();
                    env.clearFood(room);
                    Entity *dom = env.entity(room, room.domEnt(site)), *bot = nullptr;
                    for (Entity* e : room.ents) {
                        if (e->dead || e->kind != K_TANK) continue;
                        if (e->tank->role == R_DOM) e->team = team;  // (none of them shoots at the bot, nor it at them)
                        if (e->tank->bot && e->team == team && !bot) bot = e;
                    }
                    if (!dom || !bot) { env.fail("a dominator and a bot of each team"); continue; }
                    const uint32_t id = bot->id;
                    const Vec2 at = dom->pos + fromAngle(float(k) * PI / 8, dom->size + bot->size + 3);
                    bot->pos = at;
                    bot->vel = {0, 0};
                    botsPlaced++;
                    bool away = false;
                    for (int t = 0; t < 20 * TICK_RATE && !away; t++) {
                        room.tick();
                        bot = env.entity(room, id);
                        if (!bot) break;
                        bot->hp = bot->maxHp;
                        away = (bot->pos - at).len() > 120;
                    }
                    if (!away) {
                        char what[160];
                        std::snprintf(what, sizeof what, "%s: a %s bot gets away from the dominator at (%.0f, %.0f), side %d of 16",
                                      portal ? "Portal Assault" : "Assault", team ? "Green" : "Blue", dom->pos.x, dom->pos.y, k);
                        env.fail(what);
                    }
                }
    // No dominator can shoot another. A player in a Destroyer or Bastion Dominator (1,120 units) used to
    // be able to destroy a neighbouring one, of the other side, from the seat. For every pair of
    // dominators and sanctuaries within reach, on both maps: a player sits in one, as each kind that
    // reaches that far, and sweeps their aim across the other, shot after shot. Nothing else is in the
    // way (no polygons, the other dominators on the shooter's side), and the target is not shielded.
    int pairsChecked = 0;
    for (const bool portal : {false, true}) {
        Room probe(Variant(M_ASSAULT, false, portal), 5u);
        std::vector<Vec2> sites;
        for (int i = 0; i < probe.assaultDoms() + (portal ? 2 : 1); i++)
            if (Entity* d = env.entity(probe, probe.domEnt(i))) sites.push_back(d->pos);
        for (size_t si = 0; si < sites.size(); si++)
            for (size_t ti = 0; ti < sites.size(); ti++) {
                const float dist = (sites[ti] - sites[si]).len();
                if (si == ti || dist > 1400) continue;
                for (const char* kind : {"Destroyer Dominator", "Bastion Dominator"}) {
                    Room room(Variant(M_ASSAULT, false, portal), 5u);
                    room.setBots(0);
                    room.bossEvery = 0;
                    TestEnv::mute(room);
                    env.clearFood(room);
                    room.tick();
                    Entity *shooter = nullptr, *target = nullptr;
                    for (Entity* e : room.ents) {
                        if (e->dead || e->kind != K_TANK || e->tank->role != R_DOM) continue;
                        if ((e->pos - sites[si]).len2() < 1) shooter = e;
                        else if ((e->pos - sites[ti]).len2() < 1) target = e;
                        else e->team = 0;
                    }
                    if (!shooter || !target) { env.fail("the dominators of an Assault map are where they were"); continue; }
                    Client driver;
                    shooter->team = 0;
                    shooter->tank->def = tankIndex(kind);
                    shooter->tank->gunT.clear();
                    shooter->tank->tur.clear();
                    shooter->tank->invincible = false;
                    shooter->tank->client = &driver;
                    target->team = 1;
                    target->tank->def = tankIndex("Gunner Dominator");
                    target->tank->invincible = false;
                    target->maxHp = target->hp = 1e6f;
                    const float base = (target->pos - shooter->pos).angle(), half = std::asin(std::min(1.f, (target->size + 40) / dist));
                    const int steps = 31, per = int(18 * TANKS[size_t(shooter->tank->def)].guns[0].reload) + 2;
                    double dealt = 0;
                    for (int k = 0; k < steps + 8; k++)
                        for (int t = 0; t < per; t++) {
                            const float a = k < steps ? base - half + 2 * half * float(k) / float(steps - 1) : base;
                            shooter->angle = a;
                            shooter->tank->aim = fromAngle(a, dist);
                            shooter->tank->fire = k < steps;
                            target->hp = target->maxHp;
                            target->shield = 0;
                            room.tick();
                            dealt += target->maxHp - target->hp;
                        }
                    shooter->tank->client = nullptr;
                    pairsChecked++;
                    if (dealt > 0) {
                        char what[200];
                        std::snprintf(what, sizeof what, "%s: a player in a %s at (%.0f, %.0f) can hit the dominator at (%.0f, %.0f) (%.0f damage)",
                                      portal ? "Portal Assault" : "Assault", kind, sites[si].x, sites[si].y, sites[ti].x, sites[ti].y, dealt);
                        env.fail(what);
                    }
                }
            }
    }
    std::printf("assault: %s (the D-Day map: six dominators, a sanctuary with three healing turrets behind a door that stops Blue and lets Green through; "
                "captures both ways; the clock stands still while Blue holds half; every dominator opens the door; the sanctuary wins it for Blue, "
                "the clock for Green; Blue outnumbers Green; Portal Assault's two fortresses; no bot stays wedged at a dominator: %d tries; no dominator can shoot another: %d tries)\n",
                env.ok() ? "ok" : "FAILED", botsPlaced, pairsChecked);
    return env.bad;
}

// Rules that hold whatever else is going on: a game goes on until an admin's $close is due, a $ command acts on the
// player whose whole name was typed, a flag does not change sides with its carrier, a fallen sanctuary is the players'
// alone to knock down, no wall pushes anything off the map, and a bot does not stand in front of a polygon for ever.
static int testHouseRules() {
    TestEnv env;
    std::error_code ec;
    mod::setLogDir((testFolder("polyrift-selftest") / "logs").string());  // (staff commands are logged)
    mod::setQuiet(true);
    auto say = [](Room& room, Client& c, const std::string& text) { TestEnv::sendRaw(room, c, std::string(1, char(9)) + text); };
    auto later = [](Room& room, int seconds) { for (int t = 0; t < seconds * TICK_RATE; t++) room.tick(); };
    // --- $close SECONDS
    {
        Room room(M_RUSH, 1201u);
        env.wire(room);
        room.setBots(4);
        Client ad;
        env.join(room, ad, "Boss");
        ad.role = mod::R_ADMIN;
        room.tick();
        say(room, ad, "$close 30");
        later(room, 16);
        if (room.wave() < 1) env.fail("the waves go on until the arena closes");
        if (room.closing()) env.fail("$close 30 closes the arena after 30 seconds, not before");
        later(room, 16);
        if (!room.closing()) env.fail("$close 30 closes the arena after 30 seconds");
        room.removeClient(&ad);
        env.inbox.clear();
    }
    // --- names with spaces
    {
        Room room(M_FFA, 1202u);
        env.wire(room);
        room.setBots(0);
        Client ad, john, smith, pia, pia10;
        env.join(room, ad, "Boss");
        env.join(room, john, "John");
        env.join(room, smith, "John Smith");
        env.join(room, pia, "Pia");
        env.join(room, pia10, "Pia 10");
        ad.role = mod::R_ADMIN;
        ad.addr = "10.9.0.1";
        pia.addr = "10.9.0.2";
        pia10.addr = "10.9.0.3";
        room.tick();
        std::string gone, why;
        const auto keptKick = Room::kickClient;
        const auto keptAddr = Room::kickAddr;
        Room::kickClient = [&](Client& c) { gone = c.name; };
        Room::kickAddr = [&](const std::string& a) { gone = a; return 1; };
        auto expect = [&](const std::string& line, const std::string& who, const std::string& reason) {
            gone.clear();
            env.inbox.clear();
            for (int t = 0; t < 3 * TICK_RATE; t++) room.tick();  // (the chat allowance)
            say(room, ad, line);
            if (gone != who) env.fail(line + " acts on " + (who.empty() ? "nobody" : who) + ", not on " + (gone.empty() ? "nobody" : gone));
            if (!reason.empty() && !env.has(smith, reason) && !env.has(john, reason)) env.fail(line + " passes the reason on");
        };
        // (John for being "Smith", or John Smith? Nobody, until the asker says which.)
        for (const char* line : {"$kick John Smith", "$kick john smith being rude", "$kick John Sm", "$ban Pia 10"}) {
            expect(line, "", "");
            if (!env.has(ad, "could mean") || !env.has(ad, "#")) env.fail(std::string(line) + " asks which of two players is meant");
        }
        expect("$kick John being rude", "John", "Reason: being rude");
        expect("$kick \"John Smith\" spam", "John Smith", "Reason: spam");
        expect("$kick \"John\" Smith", "John", "Reason: Smith");
        expect("$kick \"John Smythe\"", "", "");
        expect("$kick #" + std::to_string(john.uid) + " spam", "John", "Reason: spam");
        expect("$ban \"Pia 10\" 5", "10.9.0.3", "");
        // (#4294967297 used to wrap round to #1, and #1abc and #-4294967295 were taken for #1 as well)
        const std::string n = std::to_string(john.uid);
        for (const std::string& wrong : {std::to_string((1ull << 32) + john.uid), n + "abc", "-" + std::to_string((1ull << 32) - john.uid), "+" + n, std::string(), std::string(40, '9')}) {
            expect("$kick #" + wrong, "", "");
            if (!env.has(ad, "Nobody here has the number")) env.fail("$kick #" + wrong + " says that nobody has that number");
        }
        // (a name in quotes is a name: a player called "#2" could have number 2 kicked in their place, and "me" was the asker)
        const std::string piaName = pia.name;
        pia.name = "#" + n;
        expect("$kick \"#" + n + "\"", pia.name, "");
        expect("$kick #" + n, "John", "");
        pia.name = "me";
        expect("$level \"me\" 7", "", "");
        if (!env.has(ad, "me is level 7 now")) env.fail("$level \"me\" sets the level of the player called me, not the asker's");
        pia.name = piaName;
        room.removeClient(&john);
        env.inbox.erase(&john);
        expect("$kick john smith being rude", "John Smith", "Reason: being rude");
        expect("$kick John Sm", "John Smith", "");
        if (Entity* e = room.entity(smith.tankId)) { e->tank->invuln = 0; e->hp = 0; }  // (a fresh tank, protected while it stands still)
        room.tick();
        TestEnv::spawn(room, smith, "John Smith");
        expect("$level John Smith 30", "", "");
        if (!room.entity(smith.tankId) || room.entity(smith.tankId)->tank->level != 30) env.fail("$level takes a name with a space");
        Room::kickClient = keptKick;
        Room::kickAddr = keptAddr;
        mod::clearBans();
        for (Client* c : {&ad, &smith, &pia, &pia10}) room.removeClient(c);
        env.inbox.clear();
    }
    // --- a player who is kicked or banned loses the tank: it does not wait for them to come back
    for (int banned = 0; banned < 2; banned++) {
        Room room(M_FFA, 1205u);
        env.wire(room);
        room.setBots(0);
        const std::string token = std::string(1, char(11)) + std::string(16, 'k');
        Client ad, troll, back;
        env.join(room, ad, "Boss");
        ad.role = mod::R_ADMIN;
        troll.addr = back.addr = "10.9.1.1";
        room.addClient(&troll);
        TestEnv::sendRaw(room, troll, token);
        TestEnv::spawn(room, troll, "Troll");
        room.tick();
        const uint32_t tank = troll.tankId;
        const auto keptKick = Room::kickClient;
        const auto keptAddr = Room::kickAddr;
        Room::kickClient = [&](Client& c) { room.removeClient(&c); };  // (the connection closes)
        Room::kickAddr = [&](const std::string&) { room.removeClient(&troll); return 1; };
        say(room, ad, banned ? "$ban Troll 5" : "$kick Troll");
        for (int t = 0; t < 5; t++) room.tick();
        if (room.entity(tank)) env.fail(std::string(banned ? "$ban" : "$kick") + " takes the player's tank out of the game");
        room.addClient(&back);
        TestEnv::sendRaw(room, back, token);
        if (back.tankId || back.keepScore > 0) env.fail(std::string("nothing waits for a player who was ") + (banned ? "banned" : "kicked"));
        Room::kickClient = keptKick;
        Room::kickAddr = keptAddr;
        mod::clearBans();
        room.removeClient(&back);
        room.removeClient(&ad);
        env.inbox.clear();
    }
    // --- chat: the tabs of one address share an allowance, and other addresses are not held back by it
    {
        Room room(M_FFA, 1206u);
        env.wire(room);
        room.setBots(0);
        room.chat = true;
        Client tabs[6], other;
        for (int i = 0; i < 6; i++) {
            tabs[i].addr = "10.9.2.1";
            env.join(room, tabs[i], "Tab" + std::to_string(i));
        }
        other.addr = "10.9.2.2";
        env.join(room, other, "Other");
        room.tick();
        env.inbox.clear();
        for (int s = 0; s < 40; s++) {
            for (int i = 0; i < 6; i++) {
                if (!room.entity(tabs[i].tankId)) TestEnv::spawn(room, tabs[i], "Tab" + std::to_string(i));
                say(room, tabs[i], "line " + std::to_string(s * 6 + i));
            }
            later(room, 1);
        }
        const int lines = env.occurrences(other, "\"t\":\"chat\"");
        if (lines > 45) env.fail("six tabs of one address do not say more than a tab and a bit (" + std::to_string(lines) + " lines in 40 seconds)");
        if (lines < 20) env.fail("the tabs of one address can still chat (" + std::to_string(lines) + " lines in 40 seconds)");
        env.inbox.clear();
        if (!room.entity(other.tankId)) TestEnv::spawn(room, other, "Other");
        say(room, other, "hello");
        if (env.occurrences(other, "\"t\":\"chat\"") != 1) env.fail("one address that chats too much does not keep another quiet");
        // Somebody else at the spammer's address: the tabs may use up what they share, but not everybody's own line.
        int heard = 0;
        for (int k = 0; k < 5; k++) {
            for (int t = 0; t < 16 * TICK_RATE; t++) {
                if (t % 5 == 0)
                    for (int i = 1; i < 6; i++) {
                        if (!room.entity(tabs[i].tankId)) TestEnv::spawn(room, tabs[i], "Tab" + std::to_string(i));
                        say(room, tabs[i], "spam " + std::to_string(k * 1000 + t) + std::to_string(i));
                    }
                room.tick();
            }
            if (!room.entity(tabs[0].tankId)) TestEnv::spawn(room, tabs[0], "Tab0");
            env.inbox.clear();
            say(room, tabs[0], "hello " + std::to_string(k));
            heard += env.has(other, "hello " + std::to_string(k)) ? 1 : 0;
        }
        if (heard != 5) env.fail("one person's tabs do not silence somebody else at the same address (" + std::to_string(heard) + " of 5 lines heard)");
        for (Client& c : tabs) room.removeClient(&c);
        room.removeClient(&other);
        env.inbox.clear();
    }
    // --- Boss Rush: tabs that do nothing neither keep bots out nor make the waves stronger, and the death screen is no place to stay
    {
        Room room(M_RUSH, 1207u);
        env.mute(room);
        room.setBots(12);
        room.idleTicks = 180 * TICK_RATE;
        Client tabs[4];
        for (Client& c : tabs) env.join(room, c, "Parked");
        for (Client& c : tabs)
            if (Entity* e = room.entity(c.tankId)) { e->tank->invuln = 0; e->hp = 0; }
        int most = 0;
        for (int t = 0; t < 100 * TICK_RATE; t++) {
            if (t % TICK_RATE == 0)
                for (Client& c : tabs) TestEnv::sendRaw(room, c, std::string("\x02\x00", 2));  // (a page that pretends to be busy)
            room.tick();
            int bots = 0;
            for (const Entity* e : room.ents) bots += !e->dead && e->kind == K_TANK && e->tank->bot ? 1 : 0;
            if (t < 10 * TICK_RATE) most = std::max(most, bots);
        }
        if (most != 12) env.fail("parked tabs keep no bot out of Boss Rush (" + std::to_string(most) + " of 12 bots)");
        for (Client& c : tabs)
            if (c.played) { env.fail("a tab that stays on the death screen is sent back to the start screen, whatever it sends"); break; }
        for (Client& c : tabs) room.removeClient(&c);
    }
    // --- the Sandbox's tools are not for use on each other
    {
        Room room(M_SANDBOX, 1208u);
        env.mute(room);
        room.setBots(0);
        Client host, guest;
        env.join(room, host, "Host");
        env.join(room, guest, "Guest");
        room.tick();
        TestEnv::sendRaw(room, host, std::string("\x0a\x03\x00\x00", 4) + std::string(8, char(0)));  // (no polygons)
        for (int tool = 0; tool < 4; tool++) {  // none, no damage, vanish, size
            Entity* a = room.entity(host.tankId);
            Entity* b = room.entity(guest.tankId);
            if (!a || !b) { env.fail("two players share the Sandbox"); break; }
            const char* const cmds[] = {"", "\x0a\x0f\x00\x00", "\x0a\x0e\x00\x00", "\x0a\x10\xfa\x00"};
            if (tool) TestEnv::sendRaw(room, guest, std::string(cmds[tool], 4) + std::string(8, char(0)));
            a->tank->invuln = b->tank->invuln = 0;
            a->hp = a->maxHp;
            a->shield = 0;
            a->pos = {2000, 2000};
            b->pos = {2020, 2000};
            a->vel = b->vel = {};
            for (int t = 0; t < 5; t++) room.tick();
            const bool hurt = a->hp < a->maxHp, shoved = (a->pos - Vec2{2000, 2000}).len() > 0.5f;
            if (tool == 0 && !hurt) env.fail("two players in the Sandbox can fight");
            if (tool && (hurt || shoved)) env.fail("a tank with the Sandbox's tools neither hurts nor shoves another player's (tool " + std::to_string(tool) + ")");
            if (tool) TestEnv::sendRaw(room, guest, std::string(tool == 3 ? "\x0a\x10\x64\x00" : cmds[tool], 4) + std::string(8, char(0)));  // (off again)
            later(room, 2);
        }
        room.removeClient(&guest);
        room.removeClient(&host);
    }
    // --- Domination: a dominator that changes hands does not go on fighting its new team with its old traps
    {
        Room room(M_DOM, 1209u);
        env.mute(room);
        room.setBots(0);
        room.bossEvery = 0;
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity* dom = nullptr;
        for (Entity* e : room.ents)
            if (e->kind == K_TANK && e->tank->role == R_DOM && e->tank->def == tankIndex("Trapper Dominator")) dom = e;
        if (!dom) env.fail("Domination has a Trapper Dominator");
        else {
            dom->team = 1 - ann.team;
            for (int t = 0; t < 5 * TICK_RATE; t++) room.tick();
            const int out = env.count(room, K_TRAP, dom);
            for (int k = 0; k < 2; k++) {  // contested first, then captured
                dom->lastHitTeam = ann.team;
                dom->lastHitTick = room.tickNo;
                dom->hp = 0;
                room.tick();
            }
            room.tick();
            int old = 0;
            for (Entity* e : room.ents) old += !e->dead && e->kind == K_TRAP && e->owner == dom->id && e->team != ann.team ? 1 : 0;
            if (dom->team != ann.team || out < 10 || old) env.fail("a captured dominator's old traps go with its old side (" + std::to_string(old) + " of " + std::to_string(out) + " still out)");
        }
        room.removeClient(&ann);
    }
    // --- a slot that goes on from the Sandbox to another mode leaves the host's choices behind
    {
        Room room(std::vector<Variant>{Variant(M_SANDBOX), Variant(M_FFA)}, 1210u);
        env.mute(room);
        Client ann;
        room.addClient(&ann);
        auto next = [&](Mode m) {  // close the arena until the slot plays this mode
            for (int t = 0; t < 60 * 60 * TICK_RATE && room.mode != m; t++) {
                if (!room.closing()) room.closeArena("");
                room.tick();
            }
        };
        next(M_SANDBOX);
        env.spawn(room, ann, "Ann");
        room.tick();
        env.sand(room, ann, 8, 0, 0, {0, 0});  // the bots' skill
        const int set = room.botLevel;
        next(M_FFA);
        if (room.mode != M_FFA || set == Room::botLevelDefault || room.botLevel != Room::botLevelDefault) env.fail("the bots' skill picked in the Sandbox stays in the Sandbox");
        room.removeClient(&ann);
    }
    // --- $team into a team nobody has been on: it is in the game from then on, and out of it once it is empty
    {
        Room room(M_TAG, 1211u);
        env.mute(room);
        room.setBots(0);
        room.bossEvery = 0;
        Client ann, bob, eve;
        ann.role = mod::R_ADMIN;
        env.join(room, ann, "Ann");
        env.join(room, bob, "Bob");
        room.tick();
        int fresh = 0;
        while (fresh == ann.team || fresh == bob.team) fresh++;
        env.sendRaw(room, ann, "\x09$team Bob " + std::to_string(fresh + 1));
        const bool moved = bob.team == fresh;
        env.sendRaw(room, ann, "\x09$team Bob " + std::to_string(ann.team + 1));
        env.join(room, eve, "Eve");
        if (!moved || bob.team != ann.team || eve.team == fresh) env.fail("in Tag nobody is dealt onto a team that has lost everyone, also when $team put them there");
        for (Client* c : {&ann, &bob, &eve}) room.removeClient(c);
    }
    // --- every staff command asks for its rank, and one about somebody who is not there does nothing
    {
        Room room(M_TDM2, 1214u);
        env.wire(room);
        room.setBots(0);
        Client ann, bob;
        env.join(room, ann, "Ann");
        env.join(room, bob, "Bob");
        room.tick();
        const auto keptKick = Room::kickClient;
        const auto keptAddr = Room::kickAddr;
        int gone = 0;
        Room::kickClient = [&](Client&) { gone++; };
        Room::kickAddr = [&](const std::string&) { gone++; return 1; };
        const int team = bob.team, level = room.entity(bob.tankId) ? room.entity(bob.tankId)->tank->level : 0;
        for (int rank : {0, int(mod::R_MODERATOR)}) {
            ann.role = uint8_t(rank);
            for (const char* line : {"$players", "$kick Bob", "$ban Bob 5", "$unban 10.1.1.1", "$bans", "$broadcast hi", "$permban Bob", "$close", "$level Bob 30", "$team Bob 1", "$team Bob 2"}) {
                const std::string cmd = std::string(line).substr(0, std::string(line).find(' '));
                const bool admins = cmd == "$permban" || cmd == "$close" || cmd == "$level" || cmd == "$team";
                if (rank && !admins) continue;  // (what a moderator may do is checked with the staff)
                later(room, 3);
                env.inbox.clear();
                say(room, ann, line);
                if (!env.has(ann, admins ? "is for admins" : "is for moderators")) env.fail(std::string(line) + " asks for its rank (" + (rank ? "a moderator" : "a player") + ")");
            }
        }
        if (gone || room.closing() || bob.team != team || !room.entity(bob.tankId) || room.entity(bob.tankId)->tank->level != level) env.fail("a staff command without the rank does nothing");
        ann.role = mod::R_ADMIN;
        for (const char* line : {"$kick Nobody", "$ban Nobody 5", "$permban Nobody", "$level Nobody 30", "$team Nobody 1"}) {
            later(room, 3);
            env.inbox.clear();
            say(room, ann, line);
            if (gone || !env.has(ann, "Nobody here is called")) env.fail(std::string(line) + " says that there is nobody of that name");
        }
        Room::kickClient = keptKick;
        Room::kickAddr = keptAddr;
        mod::clearBans();
        for (Client* c : {&ann, &bob}) room.removeClient(c);
        env.inbox.clear();
    }
    // --- the dominator key takes no seat of another team's, nor of nobody's
    {
        Room room(M_DOM, 1215u);
        env.mute(room);
        room.setBots(0);
        room.bossEvery = 0;
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity *e = room.entity(ann.tankId), *dom = room.entity(room.domEnt(0));
        if (!e || !dom) env.fail("set-up: a tank and a dominator");
        else
            for (int owner : {1 - ann.team, int(TEAM_FOOD), ann.team}) {
                dom->team = owner;
                e->pos = dom->pos + Vec2{dom->size + 80, 0};
                env.sendOp(room, ann, 6);
                if (ann.inDom != (owner == ann.team)) env.fail("the dominator key works for a dominator of one's own team only");
            }
        room.removeClient(&ann);
    }
    // --- King of the Hill: a tank that waits for its player does not hold the hill
    {
        Room room(M_KOTH, 1216u);
        env.wire(room);
        room.setBots(0);
        room.bossEvery = 0;
        Client ann, watcher;
        room.addClient(&watcher);
        env.join(room, ann, "Ann");
        env.sendRaw(room, ann, std::string(1, char(11)) + std::string(TOKEN_BYTES, 'h'));
        room.tick();
        env.clearFood(room);
        const uint32_t id = ann.tankId;
        const int team = ann.team;
        auto points = [&] {  // (from the last message about the hill)
            const size_t at = env.inbox[&watcher].rfind("\"koth\":{\"score\":[");
            int s[2] = {0, 0};
            if (at != std::string::npos) std::sscanf(env.inbox[&watcher].c_str() + at, "\"koth\":{\"score\":[%d,%d", &s[0], &s[1]);
            return s[team == 1];
        };
        int gained[2] = {0, 0};
        for (int k = 0; k < 2; k++) {
            if (k) room.removeClient(&ann);
            const int before = points();
            for (int t = 0; t < 5 * TICK_RATE; t++) {
                if (Entity* e = room.entity(id)) { e->pos = {room.W / 2, room.H / 2}; e->vel = {}; e->hp = e->maxHp; e->tank->invuln = 0; }
                room.tick();
            }
            gained[k] = points() - before;
        }
        if (gained[0] < 3 || !room.away()) env.fail("set-up: a tank on the hill, and then one that waits there");
        else if (gained[1] > 1) env.fail("a tank that waits for its player does not hold the hill (" + std::to_string(gained[1]) + " points in 5 seconds)");
        room.removeClient(&watcher);
        env.inbox.clear();
    }
    // --- $team: a tank changes sides with nothing on it, as in Tag (a Poison of its old enemies, its team-mates now, used to
    //     go on and get them the kill)
    {
        Room room(M_TDM2, 1213u);
        env.wire(room);
        room.setBots(0);
        room.bossEvery = 0;
        Client ann, bob;
        ann.role = mod::R_ADMIN;
        env.join(room, ann, "Ann");
        env.join(room, bob, "Bob");
        room.tick();
        env.clearFood(room);
        Entity *ea = room.entity(ann.tankId), *eb = room.entity(bob.tankId);
        if (!ea || !eb || ea->team == eb->team) env.fail("set-up: two enemies in 2 Teams");
        else {
            eb->tank->invuln = 0;
            room.hurtFor(*eb, eb->shield + eb->hp * 0.5f, ea);
            room.applyFx(*eb, ST_POISON, 40, 8, 1, 0, 0, ea);
            const bool poisoned = eb->st && eb->st->dot(room.tickNo);
            env.sendRaw(room, ann, "\x09$team Bob " + std::to_string(ea->team + 1));
            eb->hp = std::min(eb->hp, 5.f);
            later(room, 3);
            if (!poisoned || bob.team != ea->team) env.fail("set-up: a poisoned tank is moved to the team of whoever poisoned it");
            else if (!room.entity(bob.tankId) || room.statDotKills) env.fail("$team takes the effects of its old enemies off a tank");
            else {
                eb = room.entity(bob.tankId);
                const int kills = room.statKills;
                eb->tank->invuln = 0;
                eb->hp = 0;  // (the enemy's base, a crasher: nobody who may have the kill)
                room.tick();
                if (room.statKills != kills) env.fail("nobody gets a kill for a team-mate they had hit before $team made them one");
            }
        }
        for (Client* c : {&ann, &bob}) room.removeClient(c);
        env.inbox.clear();
    }
    // --- nothing is captured any more once the arena is closing
    for (Mode m : {M_SIEGE, M_ASSAULT}) {
        Room room(m, 1212u);
        env.wire(room);
        room.setBots(0);
        room.bossEvery = 0;
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        room.closeArena("");
        room.tick();
        Entity* dom = room.entity(room.domEnt(0));
        if (!dom) { env.fail("Siege and Assault have dominators"); continue; }
        const int before = room.statCaptures;
        dom->lastHitTeam = 0;
        dom->lastHitTick = room.tickNo;
        dom->hp = 0;
        room.tick();
        if (room.statCaptures != before || dom->team != 1 || dom->hp < dom->maxHp) env.fail("a dominator is not captured while the arena is closing (" + room.key + ")");
        room.removeClient(&ann);
        env.inbox.clear();
    }
    // --- names with nothing to see in them, and swear words in disguise
    for (const char* blank : {"\xE3\x85\xA4\xE3\x85\xA4", "\xE2\xA0\x80", "\xE2\x80\x83 \xE2\x80\x83", "\xE1\x85\x9F\xE1\x85\xA0", "\xEF\xB8\x8F", "\xF3\xA0\x81\x81", "\xEF\xBE\xA0", "\xD8\x9C", "\xE2\x80\xA8\xE2\x80\xA9", "\xF0\x9B\xB2\xA0"})
        if (!sanitizeName(blank).empty()) env.fail("a name made of characters that look blank is empty");
    for (const char* fine : {"\xE2\x9D\xA4\xEF\xB8\x8F Al", "\xED\x95\x9C\xEA\xB8\x80", "Zo\xC3\xAB"})
        if (sanitizeName(fine) != fine) env.fail("emoji, Korean and accents in a name stay as they are");
    for (const char* bad : {"s.h.i.t", "s h i t", "s-h-i-t!", "sh.it", "\xD1\x95hit", "\xD1\x95\xD2\xBB\xD1\x96\xD1\x82", "f.u.c.k.i.n.g", "you f.ucking", "\xEF\xBD\x93\xEF\xBD\x88\xEF\xBD\x89\xEF\xBD\x94", "sh\xC3\xADt", "s\xCC\xB6h\xCC\xB6i\xCC\xB6t\xCC\xB6"})
        if (mod::filter(bad) == bad) env.fail(std::string("the filter sees through a disguise (") + bad + ")");
    for (const char* fine : {"push it", "who're you", "who.really cares", "I wish it was", "a b c d", "this hits it", "Mishit", "\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82, \xD0\xBA\xD0\xB0\xD0\xBA \xD0\xB4\xD0\xB5\xD0\xBB\xD0\xB0?", "gg :) <3 xD", "s h", "re-start", "...", "10/10 - nice!"})
        if (mod::filter(fine) != fine) env.fail(std::string("the filter leaves an ordinary line alone (") + fine + " became " + mod::filter(fine) + ")");
    // --- $team and a flag carrier
    {
        Room room(M_CTF, 1203u);
        env.wire(room);
        room.setBots(0);
        Client ad;
        env.join(room, ad, "Boss");
        ad.role = mod::R_ADMIN;
        room.tick();
        Entity* e = room.entity(ad.tankId);
        const int other = 1 - e->team;
        e->tank->invuln = 0;
        e->pos = room.flagAt(other);
        room.tick();
        if (room.statFlagGrabs != 1) env.fail("a tank that touches the enemy flag takes it");
        const Vec2 stand = room.flagAt(other);
        later(room, 1);
        say(room, ad, "$team me " + std::to_string(other + 1));
        e = room.entity(ad.tankId);
        if (e->team != other || !env.has(ad, "flag was dropped")) env.fail("a tank moved to another team drops the flag it carries");
        e->tank->invuln = 100000;  // (it touches nothing on its way)
        e->pos = stand;
        for (int t = 0; t < 10; t++) room.tick();
        if (room.statFlagCaps) env.fail("a flag does not change sides with its carrier");
        room.removeClient(&ad);
        env.inbox.clear();
    }
    // --- walls: built on top of a tank, all round it and at the edge of the map
    {
        Room room(M_SANDBOX, 1204u);
        env.mute(room);
        room.setBots(0);
        Client c;
        env.join(room, c, "Mason");
        room.tick();
        TestEnv::sendRaw(room, c, std::string("\x0a\x03\x00\x00", 4) + std::string(8, char(0)));  // (no polygons)
        auto wall = [&](float x, float y) {
            const Entity* e = room.entity(c.tankId);
            const float dx = x - e->pos.x, dy = y - e->pos.y;
            std::string s("\x0a\x0d\x00\x00", 4);
            s.append(reinterpret_cast<const char*>(&dx), 4).append(reinterpret_cast<const char*>(&dy), 4);
            later(room, 1);
            TestEnv::sendRaw(room, c, s);
        };
        room.entity(c.tankId)->pos = {1100, 30};
        for (float x : {900.f, 1300.f}) wall(x, 100);
        wall(1100, 300);
        wall(1100, 100);  // on the tank itself: every side of it is a wall now, or the edge
        later(room, 1);
        const Entity* e = room.entity(c.tankId);
        const int cx = int(e->pos.x / room.gridCell()), cy = int(e->pos.y / room.gridCell());
        if (e->pos.x < 0 || e->pos.y < 0 || e->pos.x > room.W || e->pos.y > room.H) env.fail("a wall does not push a tank off the map");
        else if (room.gridWall(cx, cy)) env.fail("a wall built on a tank puts it on open ground");
        room.removeClient(&c);
    }
    // --- mazes: off the map there is no open ground either
    for (uint32_t seed = 0; seed < 4; seed++) {
        Room room(Variant(M_TDM2, true, seed % 2 == 1), 1210u + seed);
        env.mute(room);
        room.setBots(6);
        later(room, 1);
        const float cell = room.gridCell();
        const int n = room.gridCols(), m = room.gridRows();
        int tried = 0;
        for (int k = 0; k < n + m; k++) {  // a tank in every wall cell of the right and the bottom edge
            const int x = k < m ? n - 1 : k - m, y = k < m ? k : m - 1;
            if (!room.gridWall(x, y)) continue;
            Entity* tank = nullptr;
            for (Entity* e : room.ents)
                if (!e->dead && e->hp > 0 && e->kind == K_TANK && e->tank->role == R_PLAYER) tank = e;
            if (!tank) break;
            tank->pos = {std::min((x + 0.9f) * cell, room.W), std::min((y + 0.9f) * cell, room.H)};
            tank->hp = tank->maxHp;
            room.tick();
            room.tick();
            tried++;
            if (tank->pos.x > room.W || tank->pos.y > room.H || room.gridWall(int(tank->pos.x / cell), int(tank->pos.y / cell)))
                env.fail("a tank pushed into a wall at the edge comes out on the map (cell " + std::to_string(x) + "," + std::to_string(y) + ")");
        }
        if (!tried) env.fail("a maze has walls at its edge");
    }
    // A developer as the biggest class there is, at 300%: wider than a maze's corridors, and still never in a wall.
    {
        size_t biggest = 0;
        for (size_t i = 0; i < TANKS.size(); i++)
            if (TANKS[i].size > TANKS[biggest].size) biggest = i;
        int inside = 0, ticks = 0;
        for (uint32_t seed = 1; seed <= 12; seed++) {
            Room room(M_MAZE, seed);
            room.setBots(0);
            room.bossEvery = 0;
            TestEnv::mute(room);
            Client dev;
            room.addClient(&dev);
            dev.dev = true;
            env.spawn(room, dev, "Giant");
            room.tick();
            env.become(room, dev, {TANKS[biggest].name.c_str()});
            env.sand(room, dev, 16, 300 & 255, 300 >> 8, {0, 0});
            env.sand(room, dev, 15, 0, 0, {0, 0});
            for (int t = 0; t < 400; t++) {
                env.input(room, dev, {100, 0}, 1u << ((t / 30 * 7 + int(seed)) % 4));
                room.tick();
                const Entity* e = env.tankOf(room, dev);
                if (!e) break;
                ticks++;
                if (room.gridWall(int(e->pos.x / room.gridCell()), int(e->pos.y / room.gridCell()))) inside++;
            }
            room.removeClient(&dev);
        }
        if (inside || ticks < 4000) env.fail("a tank wider than the corridors is never inside a wall (" + std::to_string(inside) + " of " + std::to_string(ticks) + " ticks)");
    }
    std::filesystem::remove_all(testFolder("polyrift-selftest"), ec);
    mod::setLogDir("logs");
    mod::setQuiet(false);
    return env.bad;
}

// Things that go wrong when two events meet: a tank that is put somewhere else while its drones are out (or are being
// launched in that very tick), a player who leaves in the tick their tank is destroyed, a seat and the length of a life,
// walls beside resting polygons, and numbers past what a byte or an int holds.
static int testLooseEnds() {
    TestEnv env;
    std::error_code ec;
    mod::setLogDir((testFolder("polyrift-loose-ends") / "logs").string());  // ($team is logged)
    mod::setQuiet(true);
    auto idle = [](Room& room, int ticks) { for (int t = 0; t < ticks; t++) room.tick(); };
    auto strays = [&](Room& room, const Entity* tank) {  // its drones that are not in its part of a portal map
        int n = 0;
        for (const Entity* e : room.ents)
            if (!e->dead && e->hp > 0 && e->kind == K_DRONE && e->owner == tank->id && room.quadrantOf(e->pos) != room.quadrantOf(tank->pos)) n++;
        return n;
    };
    // --- portal versions: $team and the teleport tool take a tank's drones along, as a wormhole does
    {
        Room room(Variant(M_TDM2, false, true), 1301u);
        env.mute(room);
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        Client ann;
        env.join(room, ann, "Ann");
        ann.role = mod::R_ADMIN;
        ann.dev = true;
        room.tick();
        env.clearFood(room);
        env.become(room, ann, {"Overseer"});
        idle(room, 20 * TICK_RATE);
        Entity* e = env.tankOf(room, ann);
        if (!e || env.drones(room, e) < 4) env.fail("set-up: an Overseer with its drones in Portal 2 Teams");
        else {
            const int out = env.drones(room, e), team = 1 - e->team;
            env.sendRaw(room, ann, "\x09$team me " + std::to_string(team + 1));
            if (e->team != team) env.fail("set-up: $team moves the tank");
            idle(room, 2);
            if (strays(room, e) || env.drones(room, e) != out) env.fail("a tank that $team moves in a portal version keeps its drones beside it (" + std::to_string(strays(room, e)) + " left in another part)");
            const int before = room.quadrantOf(e->pos);  // (from one side of the wall between two parts to the other)
            const float side = e->pos.x > room.W / 2 ? 1.f : -1.f, y = room.H * (e->pos.y > room.H / 2 ? 0.75f : 0.25f);
            for (int t = 0; t < 8 * TICK_RATE; t++) { e->pos = {room.W / 2 + side * 500, y}; e->vel = {}; room.tick(); }
            const int gathered = strays(room, e);
            env.sand(room, ann, 10, 0, 0, {-side * 1000, 0});
            idle(room, 2);
            if (gathered || env.drones(room, e) != out || room.quadrantOf(e->pos) == before) env.fail("set-up: the teleport tool takes the tank to another part");
            else if (strays(room, e)) env.fail("the teleport tool takes a tank's drones along to another part (" + std::to_string(strays(room, e)) + " left behind)");
        }
        room.removeClient(&ann);
    }
    // --- $team between two ticks, just after a Necromancer was given its first drones: they change sides too
    {
        Room room(M_TDM2, 1302u);
        env.mute(room);
        room.setBots(0);
        room.startScore = levelScore(MAX_LEVEL);
        Client ann;
        env.join(room, ann, "Ann");
        ann.role = mod::R_ADMIN;
        ann.dev = true;
        room.tick();
        env.clearFood(room);
        env.become(room, ann, {"Necromancer"});
        const int team = 1 - ann.team;
        env.sendRaw(room, ann, "\x09$team me " + std::to_string(team + 1));
        room.tick();
        int given = 0, wrong = 0;
        for (const Entity* o : room.ents)
            if (!o->dead && o->kind == K_DRONE && o->owner == ann.tankId) { given++; wrong += o->team != team ? 1 : 0; }
        if (!given || ann.team != team) env.fail("set-up: a Necromancer moved to another team in the tick it got its drones");
        else if (wrong) env.fail("drones launched since the last tick change sides with their tank ($team)");
        room.removeClient(&ann);
    }
    // --- a shape turned into a drone in the very tick its tank goes through a wormhole
    {
        Room room(Variant(M_FFA, false, true), 1303u);
        env.mute(room);
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        Client ann;
        env.join(room, ann, "Ann");
        ann.dev = true;
        room.tick();
        env.become(room, ann, {"Necromancer"});
        Entity* e = env.tankOf(room, ann);
        const Room::Wormhole* in = nullptr;
        for (int t = 0; t < 60 * TICK_RATE && !in; t++) {
            room.tick();
            for (const Room::Wormhole& h : room.wormholes())
                if (h.open(room.tickNo + 1)) in = &h;
        }
        Entity* square = nullptr;
        for (Entity* o : room.ents)
            if (!o->dead && o->kind == K_FOOD && o->shape == F_SQUARE && o->tier == T_NORMAL && !o->crasher) square = o;
        e = env.tankOf(room, ann);
        if (!e || !in || !square) env.fail("set-up: a Necromancer, an open wormhole and a square");
        else {
            const int trips = room.statWarps, had = env.drones(room, e);
            e->tank->warpTick = -100000;
            e->pos = in->pos;
            e->vel = {};
            square->pos = in->pos + Vec2{90, 0};
            square->hp = 0;
            square->lastHitBy = e->id;
            room.tick();
            if (room.statWarps != trips + 1 || env.drones(room, e) != had + 1) env.fail("set-up: the shape becomes a drone in the tick of the trip");
            else if (strays(room, e)) env.fail("a drone made in the very tick its tank goes through a wormhole comes along");
        }
        room.removeClient(&ann);
    }
    // --- a tank destroyed since the last tick, and its player's page reloaded before the next: the score is not lost
    {
        Room room(M_FFA, 1304u);
        env.wire(room);
        room.setBots(0);
        room.bossEvery = 0;
        const std::string token = std::string(1, char(11)) + std::string(TOKEN_BYTES, 'z');
        Client ann, back;
        room.addClient(&ann);
        env.sendRaw(room, ann, token);
        env.spawn(room, ann, "Ann");
        room.tick();
        Entity* e = env.tankOf(room, ann);
        if (!e) env.fail("set-up: the tester spawns");
        else {
            e->tank->score = 3000;
            env.sendOp(room, ann, 7);  // self-destruct...
            const bool gone = e->hp <= 0;
            room.removeClient(&ann);  // ...and the tab closes at once
            for (const Entity* o : room.ents)
                if (o->kind == K_TANK && o->tank->client == &ann) env.fail("a tank does not point at a connection that is gone");
            idle(room, 3);
            room.addClient(&back);
            env.sendRaw(room, back, token);
            if (!gone) env.fail("set-up: the self-destruct key works while a tank is protected");
            else if (std::fabs(back.keepScore - 990) > 1) env.fail("a player who leaves in the tick their tank is destroyed keeps the score it carries over (" + std::to_string(int(back.keepScore)) + " of 990)");
            if (back.tankId || room.away()) env.fail("...but not the tank");
            room.removeClient(&back);
        }
        env.inbox.clear();
    }
    // ...nor does it have to wait for another reconnection when the other connection is there before the tank is cleared away:
    // a copy of the tab that takes over in that very tick, or a page that is back at once
    for (bool copy : {true, false}) {
        Room room(M_FFA, 1317u);
        env.wire(room);
        room.setBots(0);
        room.bossEvery = 0;
        const std::string token = std::string(1, char(11)) + std::string(TOKEN_BYTES, 'y');
        Client ann, tab, other;
        room.addClient(&ann);
        env.sendRaw(room, ann, token);
        env.spawn(room, ann, "Ann");
        room.addClient(&other);  // somebody else's tab, on the start screen
        env.sendRaw(room, other, std::string(1, char(11)) + std::string(TOKEN_BYTES, 'x'));
        room.tick();
        Entity* e = env.tankOf(room, ann);
        if (!e) { env.fail("set-up: the tester spawns"); break; }
        e->tank->score = 3000;
        env.sendOp(room, ann, 7);  // self-destruct...
        if (!copy) room.removeClient(&ann);
        room.addClient(&tab);
        env.sendRaw(room, tab, token);  // ...and the other connection comes before the next tick
        env.inbox.clear();
        idle(room, 2);
        if (std::fabs(tab.keepScore - 990) > 1) env.fail("whoever comes with the token in the tick the tank is destroyed gets its score (" + std::to_string(int(tab.keepScore)) + " of 990)");
        if (!env.has(tab, "\"t\":\"away\",\"keep\":990")) env.fail("...and is told");
        if (tab.tankId || other.keepScore > 0 || env.has(other, "\"t\":\"away\"") || (copy && ann.keepScore > 0)) env.fail("...but no tank, and nobody else gets anything");
        env.spawn(room, tab, "Ann");
        room.tick();
        if (const Entity* now = env.tankOf(room, tab); !now || std::fabs(now->tank->score - 990) > 1) env.fail("...and Play starts from it");
        room.removeClient(&tab);
        if (copy) room.removeClient(&ann);
        room.removeClient(&other);
        env.inbox.clear();
    }
    // --- a dominator's seat is part of the tank's life: the death screen's "Alive" does not start again after it
    {
        Room room(M_DOM, 1305u);
        env.wire(room);
        room.setBots(0);
        room.bossEvery = 0;
        Client ann;
        env.join(room, ann, "Ann");
        idle(room, 40 * TICK_RATE);
        Entity* e = env.tankOf(room, ann);
        Entity* dom = room.entity(room.domEnt(0));
        if (!e || !dom) env.fail("set-up: a tank and a dominator");
        else {
            dom->team = e->team;
            e->pos = dom->pos + Vec2{dom->size + 80, 0};
            env.sendOp(room, ann, 6);
            const bool sat = ann.inDom;
            idle(room, 5);
            env.sendOp(room, ann, 6);
            room.tick();
            e = env.tankOf(room, ann);
            if (!sat || ann.inDom || !e) env.fail("set-up: into the seat and out again");
            else {
                env.inbox.clear();
                e->hp = 0;
                room.tick();
                const std::string& in = env.inbox[&ann];
                const size_t at = in.find("\"time\":");
                if (at == std::string::npos || std::atoi(in.c_str() + at + 7) < 40) env.fail("the time a tank was alive goes on through a dominator's seat");
            }
        }
        room.removeClient(&ann);
        env.inbox.clear();
    }
    // --- a dominator's seat does not wipe who damaged the tank that is put away: whoever wore it down still gets their
    //     part and the assist, and leaving the game from the seat (no token) is no way out of the fight either
    for (int k = 0; k < 2; k++) {
        Room room(M_DOM, 1316u);
        env.wire(room);
        room.setBots(0);
        room.startScore = levelScore(MAX_LEVEL);
        room.bossEvery = 0;
        Client ann, foe[2];
        env.join(room, ann, "Ann");
        env.join(room, foe[0], "Bea");
        room.tick();
        Entity *e = env.tankOf(room, ann), *a = env.tankOf(room, foe[0]);
        Entity *dom = room.entity(room.domEnt(0)), *own = room.entity(room.domEnt(1));
        if (!e || !a || !dom || !own || a->team == e->team) env.fail("set-up: two enemies and two dominators");
        else {
            env.clearFood(room);
            dom->team = e->team;
            own->team = a->team;
            e->tank->invuln = 0;
            e->pos = dom->pos + Vec2{dom->size + 100, 0};
            a->pos = own->pos + Vec2{own->size + 100, 0};
            room.hurtFor(*e, (e->hp + e->shield) * 0.6f, a);
            e->tank->lastHurt = room.tickNo - 6 * TICK_RATE;  // (six seconds ago: the key works again, the fight is not forgotten)
            env.sendOp(room, ann, 6);
            const bool sat = ann.inDom;
            env.sendOp(room, foe[0], 6);  // (whoever did it takes a seat too, and comes back in a tank with another id)
            room.tick();
            env.sendOp(room, foe[0], 6);
            room.tick();
            if (k) {
                const int kills = room.statKills;
                room.removeClient(&ann);
                room.tick();
                if (!sat || !foe[0].tankId) env.fail("set-up: into the seat, and gone");
                else if (room.statKills != kills + 1) env.fail("a player who closes the tab in a dominator's seat, just after a fight, does not get out of it");
            } else {
                env.sendOp(room, ann, 6);
                env.join(room, foe[1], "Cid");
                foe[1].team = foe[0].team;
                room.tick();
                e = env.tankOf(room, ann);
                a = env.tankOf(room, foe[1]);
                if (!sat || !e || !a || foe[0].inDom) env.fail("set-up: into the seat and out again");
                else {
                    a->team = foe[0].team;
                    room.hurtFor(*e, (e->hp + e->shield) * 2, a);
                    env.inbox.clear();
                    room.tick();
                    if (ann.tankId || !env.has(foe[1], "You killed Ann's")) env.fail("set-up: destroyed after the seat");
                    else if (!env.has(foe[0], "You assisted in killing Ann's")) env.fail("whoever wore a tank down before its player took a dominator's seat still gets the assist");
                }
            }
        }
        if (!k) room.removeClient(&ann);
        for (Client& c : foe)
            if (c.room) room.removeClient(&c);
        env.inbox.clear();
    }
    // --- a boss worn down with one's own tank pays for that too when the player sits in a dominator, or has been in one, when it falls
    for (int k = 0; k < 2; k++) {
        Room room(M_DOM, 1309u);
        env.wire(room);
        room.setBots(0);
        room.startScore = levelScore(MAX_LEVEL);
        room.bossEvery = 0;
        Client ann;
        env.join(room, ann, "Ann");
        room.bossEvery = 60;  // (a boss comes at once)
        for (int t = 0; t < 20 * TICK_RATE && !room.statBosses; t++) room.tick();
        room.bossEvery = 0;
        Entity* boss = nullptr;
        for (Entity* o : room.ents)
            if (!o->dead && o->kind == K_TANK && o->tank->role == R_BOSS && !TANKS[size_t(o->tank->def)].minor) boss = o;
        Entity* e = env.tankOf(room, ann);
        Entity* dom = room.entity(room.domEnt(0));
        if (!e || !dom || !boss) { env.fail("set-up: a tank, a dominator and a boss"); room.removeClient(&ann); continue; }
        dom->team = e->team;
        e->pos = dom->pos + Vec2{dom->size + 100, 0};
        e->tank->invuln = 0;
        room.hurtFor(*boss, boss->maxHp * 0.7f, e);
        env.sendOp(room, ann, 6);
        const bool sat = ann.inDom;
        room.hurtFor(*boss, boss->maxHp * 0.1f, room.entity(ann.tankId));
        const int reward = boss->xp;
        double before = ann.domScore;
        if (k) {
            env.sendOp(room, ann, 6);
            before = room.entity(ann.tankId)->tank->score;
        }
        Entity* by = room.entity(ann.tankId);
        room.hurtFor(*boss, boss->maxHp, by);
        room.tick();
        by = room.entity(ann.tankId);
        const double paid = (k ? by->tank->score : ann.domScore) - before;
        // (what the dominator did is its driver's only while they sit there: a tenth is lost by leaving it)
        const double want = reward * (k ? 0.9 : 1.0);
        if (!sat || ann.inDom != (k == 0)) env.fail("set-up: the seat");
        else if (std::fabs(paid - want) > 0.01 * reward) env.fail(std::string("a boss pays for the damage done before its player took a seat, ") + (k ? "back in the tank" : "in the seat") + " (" + std::to_string(int(paid)) + " of " + std::to_string(int(want)) + ")");
        if (env.has(ann, "You assisted in killing")) env.fail("whoever destroys a boss from a seat is not told that they assisted as well");
        if (!k) {  // ...and a polygon destroyed from the seat is one of theirs on the death screen
            const int polys = ann.domPolys;
            Entity* f = nullptr;
            for (Entity* o : room.ents)
                if (!o->dead && o->hp > 0 && o->kind == K_FOOD) f = o;
            if (f) room.hurtFor(*f, f->hp + 1, by);
            room.tick();
            if (!f || ann.domPolys != polys + 1) env.fail("a polygon destroyed from a seat counts as the driver's");
        }
        room.removeClient(&ann);
        env.inbox.clear();
    }
    // --- a Necromancer that leaves a dominator's seat is given its first drones where the tank is, not at its base. (In a
    //     portal version that can be another part of the map: they could never come back, and still counted against its limit.)
    {
        Room room(Variant(M_DOM, false, true), 1307u);
        env.mute(room);
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        env.clearFood(room);
        env.become(room, ann, {"Director", "Underseer", "Necromancer"});
        for (int i = 0; i < 4; i++) {
            Entity* e = env.tankOf(room, ann);
            Entity* dom = room.entity(room.domEnt(i));
            if (!e || !dom) { env.fail("set-up: a Necromancer and a dominator in each part"); break; }
            dom->team = e->team;
            ann.domReadyTick = 0;  // (no wait between two seats here)
            e->pos = dom->pos + Vec2{dom->size + 100, 0};
            env.sendOp(room, ann, 6);
            const bool sat = ann.inDom;
            idle(room, 5);
            env.sendOp(room, ann, 6);
            room.tick();
            e = env.tankOf(room, ann);
            int out = 0, far = 0;
            for (const Entity* o : room.ents)
                if (e && !o->dead && o->kind == K_DRONE && o->owner == e->id) { out++; far += (o->pos - e->pos).len() > 200 ? 1 : 0; }
            if (!sat || !e || !out) env.fail("set-up: into the seat and out again, with starter drones");
            else if (far || strays(room, e)) env.fail("a Necromancer that leaves a dominator's seat has its first drones beside it (" + std::to_string(far) + " of " + std::to_string(out) + " far away)");
        }
        room.removeClient(&ann);
    }
    // --- an arena closer cannot die, so a tank that rams it is not spared: body damage used to cut what the closer does to next to nothing
    {
        float took[2] = {0, 0};
        for (int k = 0; k < 2; k++) {
            Room room(M_FFA, 1308u);
            env.mute(room);
            room.setBots(0);
            room.bossEvery = 0;
            room.startScore = levelScore(MAX_LEVEL);
            Client ann;
            env.join(room, ann, "Ann");
            room.tick();
            env.clearFood(room);
            if (k) {
                env.become(room, ann, {"Smasher", "Spike"});
                env.spend(room, ann, S_BODY, 10);
            }
            room.closeArena("");
            room.tick();
            Entity* e = env.tankOf(room, ann);
            Entity* closer = nullptr;
            for (Entity* o : room.ents)
                if (!o->dead && o->kind == K_TANK && o->tank->role == R_CLOSER) closer = o;
            if (!e || !closer) env.fail("set-up: a tank and an arena closer");
            else {
                e->tank->invuln = 0;
                closer->pos = e->pos + Vec2{40, 0};  // (what it fires in this tick starts beyond the tank)
                const float before = e->hp + e->shield;
                room.tick();
                took[k] = before - e->hp - e->shield;
                if (std::fabs(took[k] - closer->damage) > 2) env.fail(std::string(k ? "a Spike" : "a Basic") + " that touches an arena closer takes all of its damage (" + std::to_string(int(took[k])) + " of " + std::to_string(int(closer->damage)) + ")");
            }
            room.removeClient(&ann);
        }
    }
    // --- a wall built beside a resting polygon pushes out what reaches into it, and so does one that a new polygon reaches into
    {
        Room room(M_SANDBOX, 1306u);
        env.mute(room);
        room.setBots(0);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        env.sand(room, ann, 3, 0, 0, {0, 0});  // (no natural polygons)
        Entity* e = env.tankOf(room, ann);
        auto at = [&](Vec2 p) { return p - env.tankOf(room, ann)->pos; };
        auto inWall = [&]() {  // how far the deepest polygon reaches into the wall over x = 2000 to 2200, y = 2000 to 2200
            float deep = 0;
            for (const Entity* o : room.ents)
                if (!o->dead && o->kind == K_FOOD) {
                    const Vec2 near{clampf(o->pos.x, 2000, 2200), clampf(o->pos.y, 2000, 2200)};
                    deep = std::max(deep, o->size - (o->pos - near).len());
                }
            return deep;
        };
        if (!e) env.fail("set-up: the builder spawns");
        else {
            env.sand(room, ann, 1, F_PENTAGON, 2, at({1985, 2100}));  // an Alpha Pentagon whose middle is beside the cell
            idle(room, 5 * TICK_RATE);
            env.sand(room, ann, 13, 0, 0, at({2100, 2100}));
            idle(room, 2 * TICK_RATE);
            if (!room.gridCols() || !room.gridWall(10, 10) || !room.countKind(K_FOOD)) env.fail("set-up: a wall and a polygon beside it");
            else if (inWall() > 2) env.fail("a new wall pushes out a resting polygon that only reaches into it (" + std::to_string(int(inWall())) + " units inside)");
            env.sand(room, ann, 1, F_PENTAGON, 2, at({2100, 2215}));
            idle(room, 2 * TICK_RATE);
            if (inWall() > 2) env.fail("a polygon spawned beside a wall does not stay reaching into it (" + std::to_string(int(inWall())) + " units inside)");
            // --- more unspent skill points than a byte holds: the player is told 255, not what is left over 256
            e = env.tankOf(room, ann);
            if (e) {
                e->tank->skillPts = 300;
                const std::string packet = room.fullSnapshot(ann);
                ByteReader r((const uint8_t*)packet.data(), packet.size());
                r.u8(); r.u32(); r.u8(); r.f32(); r.f32(); r.f32(); r.u32(); r.u32(); r.u8(); r.f32();
                if (const uint32_t pts = r.u8(); pts != 255) env.fail("300 unspent skill points are shown as 255, not as " + std::to_string(pts));
            }
        }
        room.removeClient(&ann);
    }
    // --- a polygon wider than the way between two walls does not end up in the middle of one of them
    {
        Room room(M_SANDBOX, 1318u);
        env.mute(room);
        room.setBots(0);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        env.sand(room, ann, 3, 0, 0, {0, 0});  // (no natural polygons)
        Entity* e = env.tankOf(room, ann);
        if (e) e->pos = {1200, 1200};
        auto rel = [&](Vec2 p) { return p - (env.tankOf(room, ann) ? env.tankOf(room, ann)->pos : Vec2{}); };
        for (float y : {1900.f, 2300.f}) env.sand(room, ann, 13, 0, 0, rel({2100, y}));  // two walls, one cell between them
        env.sand(room, ann, 1, F_OCTAGON, 3, rel({2102, 2168}));
        idle(room, 3 * TICK_RATE);
        const Entity* big = nullptr;
        for (const Entity* o : room.ents)
            if (!o->dead && o->hp > 0 && o->kind == K_FOOD && o->size > 200) big = o;
        if (!big || !room.gridWall(10, 9) || !room.gridWall(10, 11)) env.fail("set-up: an Omega Octagon between two walls");
        else if (room.gridWall(int(big->pos.x / 200), int(big->pos.y / 200))) env.fail("a polygon wider than the way between two walls does not end up in one (" + std::to_string(int(big->pos.x)) + ", " + std::to_string(int(big->pos.y)) + ")");
        room.removeClient(&ann);
    }
    // --- Boss Rush in a maze: a bot keeps out of the reach of the guns in the bosses' corners, which is a circle. It used
    //     to be pushed out of a square round it, and into the corner of any corridor there, for the rest of the game.
    {
        int tried = 0, held = 0;
        for (uint32_t seed = 1; seed <= 400 && tried < 8; seed++) {
            Room probe(Variant(M_RUSH, true, false), seed);
            const float cell = probe.gridCell();
            Vec2 gun{-1, -1};
            for (const Entity* e : probe.ents)
                if (e->kind == K_TANK && e->tank->role == R_PROTECTOR && (gun.x < 0 || e->pos.len2() < gun.len2())) gun = e->pos;  // the top left corner's
            for (int cy = 1; cy < probe.gridRows() && tried < 8; cy++)
                for (int cx = 1; cx < probe.gridCols() && tried < 8; cx++) {
                    // a cell on the square's far diagonal, closed on the two sides away from the guns, with a way out of it
                    const Vec2 mid{(cx + 0.5f) * cell, (cy + 0.5f) * cell};
                    if (probe.gridWall(cx, cy) || !probe.gridWall(cx + 1, cy) || !probe.gridWall(cx, cy + 1) || (probe.gridWall(cx - 1, cy) && probe.gridWall(cx, cy - 1))) continue;
                    if (mid.x - gun.x < 700 || mid.y - gun.y < 700 || mid.x - gun.x > 1200 || mid.y - gun.y > 1200 || (mid - gun).len() < 1300) continue;
                    Room room(Variant(M_RUSH, true, false), seed);
                    env.mute(room);
                    room.setBots(2);
                    idle(room, 5 * TICK_RATE);
                    env.clearFood(room);
                    Entity* bot = nullptr;
                    for (Entity* e : room.ents)
                        if (!e->dead && e->kind == K_TANK && e->tank->bot) bot = e;
                    if (!bot) { env.fail("set-up: a bot in the maze Boss Rush"); continue; }
                    const uint32_t id = bot->id;
                    const Vec2 at = Vec2{(cx + 1) * cell, (cy + 1) * cell} - Vec2{bot->size, bot->size};
                    bot->pos = at;
                    bot->vel = {};
                    tried++;
                    bool away = false;
                    for (int t = 0; t < 15 * TICK_RATE && !away; t++) {
                        for (Entity* e : room.ents)  // (nothing to fight: it only wants to get somewhere)
                            if (!e->dead && ((e->kind == K_TANK && e->tank->role == R_BOSS) || e->kind == K_FOOD)) e->dead = true;
                        room.tick();
                        bot = env.entity(room, id);
                        if (!bot) break;
                        bot->hp = bot->maxHp;
                        away = (bot->pos - at).len() > 250;
                    }
                    held += away ? 0 : 1;
                }
        }
        if (tried < 5) env.fail("set-up: corners of the maze near the bosses' corner (" + std::to_string(tried) + ")");
        if (held) env.fail("a bot in the maze Boss Rush is not held in the corner of a corridor (" + std::to_string(held) + " of " + std::to_string(tried) + " times)");
    }
    // --- damage over time whose owner has gone: the last tank to hit the victim still gets the kill, as it does when a base or a
    //     crasher finishes one off, and a neutral dominator still goes to the team that wore it down
    {
        Room room(M_FFA, 1310u);
        env.mute(room);
        room.setBots(0);
        room.bossEvery = 0;
        Client pia, hal, vic;
        env.join(room, pia, "Pia");
        env.join(room, hal, "Hal");
        env.join(room, vic, "Vic");
        room.tick();
        env.clearFood(room);
        Entity *p = env.tankOf(room, pia), *h = env.tankOf(room, hal), *v = env.tankOf(room, vic);
        if (!p || !h || !v) env.fail("set-up: three tanks");
        else {
            p->pos = {1000, 1000}; h->pos = {4000, 1000}; v->pos = {4000, 4000};
            p->tank->invuln = h->tank->invuln = v->tank->invuln = 0;
            room.applyFx(*v, ST_POISON, 4.5f, 4.5f, 3, 0, 0, p);
            room.hurtFor(*v, 5, h);
            room.removeClient(&pia);  // (no token: the tank goes with it)
            v->hp = 1;
            v->shield = 0;
            const int before = h->tank->kills, dots = room.statDotKills;
            idle(room, FX_TICK + 1);
            if (vic.tankId || room.statDotKills != dots + 1) env.fail("set-up: the Poison of a tank that has gone destroys its victim");
            else if (h->tank->kills != before + 1) env.fail("a tank finished by the Poison of somebody who has gone is the kill of the last tank that hit it");
        }
        for (Client* c : {&pia, &hal, &vic})
            if (c->room) room.removeClient(c);
    }
    {
        Room room(M_DOM, 1311u);
        env.mute(room);
        room.setBots(0);
        room.bossEvery = 0;
        Client ann, bea;
        env.join(room, ann, "Ann");
        env.join(room, bea, "Bea");
        room.tick();
        Entity *a = env.tankOf(room, ann), *dom = room.entity(room.domEnt(0));
        if (!a || !dom) env.fail("set-up: a tank and a neutral dominator");
        else {
            room.applyFx(*dom, ST_BURN, 30, 3, 1, 0, 0, a);
            room.hurtFor(*dom, 5, a);
            const int team = ann.team;
            room.removeClient(&ann);
            dom->hp = 0.1f;
            dom->shield = 0;
            const int before = room.statCaptures;
            idle(room, FX_TICK + 1);
            if (room.statCaptures == before) env.fail("set-up: the Burn finishes the dominator");
            else if (dom->team != team) env.fail("a neutral dominator finished by the Burn of a tank that has gone is captured by the team that wore it down");
        }
        for (Client* c : {&ann, &bea})
            if (c->room) room.removeClient(c);
    }
    // --- what a tank left behind when its player took a seat (Poison on an enemy, a shot in the air, a trap) goes on counting as
    //     theirs, in the seat and back in the tank
    for (int k = 0; k < 4; k++) {  // 0: Poison, still in the seat; 1: a direct hit, still in the seat, and a base finishes it; 2: Poison, back in the tank; 3: a trap, back in the tank
        Room room(M_DOM, 1312u);
        env.wire(room);
        room.setBots(0);
        room.startScore = levelScore(MAX_LEVEL);
        room.bossEvery = 0;
        Client ann, vic;
        env.join(room, ann, "Ann");
        env.join(room, vic, "Vic");
        room.tick();
        env.clearFood(room);
        env.become(room, ann, {"Trapper"});
        Entity *a = env.tankOf(room, ann), *v = env.tankOf(room, vic), *dom = room.entity(room.domEnt(0));
        if (!a || !v || !dom || ann.team == vic.team) { env.fail("set-up: two enemies and a dominator"); continue; }
        dom->team = a->team;
        a->pos = dom->pos + Vec2{dom->size + 100, 0};
        const Vec2 away{room.W - dom->pos.x, room.H - dom->pos.y};
        a->tank->invuln = v->tank->invuln = 0;
        v->pos = away + Vec2{0, 700};
        Entity* trap = nullptr;
        if (k == 3) {
            env.input(room, ann, {300, 0}, 16);
            for (int t = 0; t < 40 && !trap; t++) {
                room.tick();
                for (Entity* o : room.ents)
                    if (!o->dead && o->kind == K_TRAP && o->owner == a->id) trap = o;
            }
            env.input(room, ann, {300, 0}, 0);
            if (!trap) env.fail("set-up: a trap");
        }
        if (k == 0 || k == 2) room.applyFx(*v, ST_POISON, 4.5f, 6, 3, 0, 0, a);
        if (k == 1) room.hurtFor(*v, 5, a);
        a->tank->lastHurt = -100000;
        env.sendOp(room, ann, 6);
        const bool sat = ann.inDom;
        room.tick();
        v = env.tankOf(room, vic);
        if (k >= 2) { env.sendOp(room, ann, 6); room.tick(); }
        const auto kills = [&]() { Entity* now = env.tankOf(room, ann); return ann.inDom ? ann.domKills : now ? now->tank->kills : -1; };
        const int before = kills();
        if (!sat || !v || ann.inDom != (k < 2)) { env.fail("set-up: into the seat"); continue; }
        v->hp = k == 1 ? 0.f : 0.5f;
        v->shield = 0;
        env.inbox.clear();
        for (int t = 0; t <= FX_TICK + 1 && vic.tankId; t++) {
            if (k == 3 && trap) {
                trap->vel = {};
                trap->pos = v->pos;
            }
            room.tick();
        }
        if (vic.tankId) env.fail("set-up: the victim is destroyed (" + std::to_string(k) + ")");
        else if (kills() != before + 1 || !env.has(vic, "\"killer\":\"Ann\""))
            env.fail(std::string("a kill by ") + (k == 1 ? "a hit" : k == 3 ? "a trap" : "Poison") + " from before the player took a seat is theirs, " + (k < 2 ? "in the seat" : "back in the tank"));
        for (Client* c : {&ann, &vic}) room.removeClient(c);
        env.inbox.clear();
    }
    // --- a rare polygon and Assault's sanctuary destroyed from a seat go out under the player's name, not the dominator's
    {
        Room room(M_ASSAULT, 1313u);
        env.wire(room);
        room.setBots(0);
        room.bossEvery = 0;
        Client blu, grn;
        env.join(room, blu, "Blu");
        env.join(room, grn, "Grn");
        room.tick();
        Entity *b = env.tankOf(room, blu), *dom = room.entity(room.domEnt(0)), *sanct = room.entity(room.assaultSanct(0));
        if (!b || !dom || !sanct || b->team != 0) env.fail("set-up: an attacker, a dominator and the sanctuary");
        else {
            for (int i = 0; i < room.assaultDoms(); i++) room.entity(room.domEnt(i))->team = 0;
            b->pos = dom->pos + Vec2{0, -(dom->size + 100)};
            b->vel = {};
            room.tick();
            env.sendOp(room, blu, 6);
            Entity *seat = room.entity(blu.tankId), *rare = nullptr;
            if (!blu.inDom || sanct->tank->invincible) env.fail("set-up: every dominator is Blue's, and a player sits in one");
            for (Entity* o : room.ents)
                if (!o->dead && o->hp > 0 && o->kind == K_FOOD) rare = o;
            if (rare) {
                rare->mut = MU_LEGENDARY;
                room.hurtFor(*rare, rare->hp + rare->shield + 1, seat);
                room.tick();
            }
            if (!rare || !env.has(grn, "Blu destroyed a")) env.fail("a rare polygon destroyed from a seat is announced as its driver's");
            const int before = blu.domBossKills;
            room.hurtFor(*sanct, 1e6f, seat);
            room.tick();
            if (blu.domBossKills != before + 1 || !env.has(grn, "Blu destroyed the last sanctuary")) env.fail("the sanctuary destroyed from a seat counts as its driver's");
        }
        for (Client* c : {&blu, &grn}) room.removeClient(c);
        env.inbox.clear();
    }
    // --- a shot that touches two targets at once puts its effect on each of them once, and a repair shot takes its half second off once
    {
        Room room(M_TDM2, 1314u);
        env.mute(room);
        room.setBots(0);
        room.startScore = levelScore(MAX_LEVEL);
        Client cs[4];
        for (Client& c : cs) env.join(room, c, "T");
        room.tick();
        Entity *foe[2] = {}, *pal[2] = {};
        for (Client& c : cs) {
            Entity* e = env.tankOf(room, c);
            if (!e) continue;
            e->tank->invuln = 0;
            Entity** of = e->team == 0 ? foe : pal;
            (of[0] ? of[1] : of[0]) = e;
        }
        if (!foe[1] || !pal[1]) env.fail("set-up: two tanks on each team");
        else {
            Entity dart;
            dart.kind = K_BULLET; dart.team = 1; dart.owner = pal[0]->id;
            dart.fx = ST_POISON; dart.fxPow = 4; dart.fxDur = 4; dart.fxCap = 3;
            for (int t = 0; t < 12; t++) {
                for (Entity* f : foe) room.applyStatus(*f, dart, pal[0]);
                room.tick();
            }
            if (!foe[0]->st || foe[0]->st->pStacks != 1 || !foe[1]->st || foe[1]->st->pStacks != 1)
                env.fail("a shot that touches two targets puts one Poison stack on each, not one more every time it comes back to them");
            // Healer: two poisoned friends in one repair shot.
            env.become(room, *pal[1]->tank->client, {"Healer"});
            pal[0]->pos = {3000, 3000};
            foe[0]->pos = {1000, 1000}; foe[1]->pos = {1000, 1400};
            Client* pc = pal[0]->tank->client;
            const int team = pal[0]->team;
            foe[0]->team = team;  // (a second friend)
            foe[0]->pos = {3000, 3042};
            pal[1]->pos = {2900, 3021};
            int before[2] = {0, 0}, k = 0;
            for (Entity* f : {pal[0], foe[0]}) {
                f->st.reset();
                room.applyFx(*f, ST_BURN, 2, 60, 1, 0, 0, foe[1]);
                f->hp = f->maxHp * 0.5f;
                f->vel = {};
                before[k++] = f->st->bEnd;
            }
            int shots = 0;
            env.input(room, *pal[1]->tank->client, {300, 0}, 16);
            room.tick();
            env.input(room, *pal[1]->tank->client, {300, 0}, 0);
            for (int t = 0; t < 60; t++) {
                pal[0]->pos = {3000, 3000}; foe[0]->pos = {3000, 3042}; pal[1]->pos = {2900, 3021};
                shots = std::max(shots, env.count(room, K_BULLET, pal[1]));
                room.tick();
            }
            const int took = std::max(before[0] - pal[0]->st->bEnd, before[1] - foe[0]->st->bEnd);
            if (!pc || shots < 1 || took < FX_TICK) env.fail("set-up: a repair shot takes time off a Burn (" + std::to_string(shots) + " shots, " + std::to_string(took) + " ticks)");
            else if (took > FX_TICK * shots) env.fail("one repair shot that touches two burning friends takes half a second off each, once (" + std::to_string(took) + " ticks)");
        }
        for (Client& c : cs) room.removeClient(&c);
    }
    // --- drones and satellites kept through an upgrade carry what the new class's own do
    for (const auto& [from, to, fx] : {std::make_tuple("Hurricane", "Blizzard", ST_ICE), std::make_tuple("Overseer", "Leech", ST_LEECH), std::make_tuple("Blizzard", "Whirlwind", ST_NONE)}) {
        Room room(M_SANDBOX, 1315u);
        env.mute(room);
        room.setBots(0);
        Client ann;
        env.join(room, ann, "Ann");
        env.sand(room, ann, 5, MAX_LEVEL, 0, {0, 0});
        env.become(room, ann, {from});
        idle(room, 12 * TICK_RATE);
        env.become(room, ann, {to});
        int kept = 0, wrong = 0;
        if (const Entity* e = env.tankOf(room, ann))
            for (const Entity* o : room.ents)
                if (!o->dead && o->hp > 0 && o->kind == K_DRONE && o->owner == e->id) { kept++; wrong += o->fx != fx ? 1 : 0; }
        if (kept < 3) env.fail(std::string("set-up: a ") + to + " with drones it had as " + from);
        else if (wrong) env.fail(std::string("the drones a ") + from + " takes along as a " + to + " carry the new class's effect (" + std::to_string(wrong) + " of " + std::to_string(kept) + " do not)");
        room.removeClient(&ann);
    }
    // --- a drone that is already destroyed when its tank changes class is not taken off the count twice
    {
        Room room(M_SANDBOX, 1316u);
        env.mute(room);
        room.setBots(0);
        Client ann;
        env.join(room, ann, "Ann");
        env.sand(room, ann, 5, MAX_LEVEL, 0, {0, 0});
        env.become(room, ann, {"Overseer"});
        idle(room, 40 * TICK_RATE);
        const Entity* e = env.tankOf(room, ann);
        const int had = e ? env.drones(room, e) : 0;
        int gone = 0;
        for (Entity* o : room.ents)
            if (e && gone < 3 && !o->dead && o->hp > 0 && o->kind == K_DRONE && o->owner == e->id) { o->hp = 0; gone++; }
        env.become(room, ann, {"Overlord"});  // before the tick that clears those three away
        int most = 0;
        for (int t = 0; t < 40 * TICK_RATE && e; t++) { room.tick(); most = std::max(most, env.drones(room, e)); }
        const int cap = TANKS[size_t(tankIndex("Overlord"))].maxDrones;
        if (had != 8 || gone != 3) env.fail("set-up: an Overseer with eight drones, three of them just destroyed");
        else if (most != cap || e->tank->drones != env.drones(room, e))
            env.fail("drones destroyed in the tick of a class change leave the count once (" + std::to_string(most) + " out at most, the limit is " + std::to_string(cap) + "; counted " + std::to_string(e->tank->drones) + ")");
        room.removeClient(&ann);
    }
    // --- traps laid before a class change count towards the new class's trap limit
    {
        Room room(M_SANDBOX, 1317u);
        env.mute(room);
        room.setBots(0);
        Client ann;
        env.join(room, ann, "Ann");
        env.sand(room, ann, 5, MAX_LEVEL, 0, {0, 0});
        env.become(room, ann, {"Tri-Trapper"});
        room.tick();
        Entity* e = env.tankOf(room, ann);
        auto lay = [&](int ticks) {
            int most = 0;
            for (int t = 0; t < ticks && e; t++) {
                e->pos = {2500, 2500};
                e->vel = {0, 0};
                e->hp = e->maxHp;  // (whatever wanders in from the map does not end the check)
                env.input(room, ann, {200, 0}, 16);
                room.tick();
                most = std::max(most, env.count(room, K_TRAP, e));
            }
            return most;
        };
        const int before = lay(8 * TICK_RATE);
        env.become(room, ann, {"Septa-Trapper"});
        const int cap = TANKS[size_t(tankIndex("Septa-Trapper"))].maxTraps, most = lay(12 * TICK_RATE);
        // ...and more of them than that: the oldest go at once, not when the next one is laid
        env.become(room, ann, {"Tri-Trapper"});
        room.tick();
        const int over = lay(14 * TICK_RATE);
        env.input(room, ann, {200, 0}, 0);
        env.become(room, ann, {"Septa-Trapper"});
        room.tick();
        const int left = e ? env.count(room, K_TRAP, e) : 0;
        if (!e || before < 10 || before > cap || e->tank->def != tankIndex("Septa-Trapper")) env.fail("set-up: a Tri-Trapper with traps out becomes a Septa-Trapper (" + std::to_string(before) + ")");
        else if (over <= cap || left > cap) env.fail("a class change leaves no more traps out than the new class may have (" + std::to_string(left) + " of " + std::to_string(over) + ", the limit is " + std::to_string(cap) + ")");
        else if (most > cap) env.fail("traps laid before a class change count towards the new class's limit (" + std::to_string(most) + " out, the limit is " + std::to_string(cap) + ")");
        room.removeClient(&ann);
    }
    // --- an arena that has been running for months: idle drones circle as smoothly as on the first day, and an angle never grows
    {
        auto jerk = [&](int start) {  // how much the speed of an idle drone changes in a tick, on average
            Room room(M_SANDBOX, 1318u);
            env.mute(room);
            room.setBots(0);
            room.tickNo = start;
            Client ann;
            env.join(room, ann, "Ann");
            env.sand(room, ann, 5, MAX_LEVEL, 0, {0, 0});
            env.clearFood(room);
            env.become(room, ann, {"Director"});
            room.tick();
            Entity* e = env.tankOf(room, ann);
            std::map<uint32_t, Vec2> last;
            double sum = 0;
            int n = 0;
            for (int t = 0; t < 700 && e; t++) {
                e->pos = {2500, 2500};
                e->vel = {0, 0};
                room.tick();
                if (t < 400) continue;
                for (const Entity* o : room.ents)
                    if (!o->dead && o->kind == K_DRONE && o->owner == e->id) {
                        auto it = last.find(o->id);
                        if (it != last.end()) { sum += (o->vel - it->second).len(); n++; }
                        last[o->id] = o->vel;
                    }
            }
            room.removeClient(&ann);
            return n > 500 ? sum / n : -1.0;
        };
        const double fresh = jerk(0), old = jerk(300000000);  // (that many ticks: about four months)
        if (fresh < 0 || old < 0) env.fail("set-up: a Director's idle drones");
        else if (old > fresh * 1.2) env.fail("idle drones circle smoothly after a long uptime (" + std::to_string(old) + " a tick, " + std::to_string(fresh) + " in a fresh arena)");

        Room room(M_FFA, 1319u);
        env.mute(room);
        room.setBots(0);
        Entity* f = nullptr;
        for (Entity* o : room.ents)
            if (!f && o->kind == K_FOOD && !o->crasher) f = o;
        if (f) {
            f->angle = PI - 0.05f;
            f->spin = 0.01f;
            for (int t = 0; t < 20; t++) room.tick();
            if (std::fabs(f->angle) > PI + 0.001f || std::fabs(wrapAngle(f->angle - (PI - 0.05f)) - 0.2f) > 0.01f) env.fail("a polygon turns by its spin and its angle stays within one turn (" + std::to_string(f->angle) + ")");
        } else env.fail("set-up: a polygon");
    }
    // --- a tank that is out of health is gone, whatever its player sends before the next tick: a class change a tick kept a closing arena from ever closing
    {
        Room room(M_SANDBOX, 1320u);
        env.mute(room);
        room.setBots(0);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        env.sand(room, ann, 7, 0, 0, {0, 0});  // no damage: the closers cannot touch it either
        const Entity* e = env.tankOf(room, ann);
        if (!e || !e->tank->invincible) env.fail("set-up: a tank that takes no damage in the Sandbox");
        room.closeArena("");
        int t = 0;
        for (; t < 90 * TICK_RATE && room.closing(); t++) {
            room.tick();
            env.become(room, ann, {"Basic"});
            env.sand(room, ann, 12, 0, 0, {0, 0});  // (the repair tool)
        }
        if (room.closing()) env.fail("an arena closes, whatever a player's tank changes into meanwhile");
        room.removeClient(&ann);
    }
    {
        Room room(M_SANDBOX, 1321u);
        env.mute(room);
        room.setBots(0);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        for (int k = 0; k < 2; k++) {
            if (!ann.tankId) env.spawn(room, ann, "Ann");
            room.tick();
            env.sendOp(room, ann, 7);  // self-destruct
            const Entity* e = env.tankOf(room, ann);
            if (!e || e->hp > 0) { env.fail("set-up: the self-destruct key"); break; }
            if (k) env.sand(room, ann, 12, 0, 0, {0, 0});
            else env.become(room, ann, {"Sniper"});
            room.tick();
            if (ann.tankId) env.fail(k ? "a destroyed tank cannot be repaired" : "a destroyed tank does not come back as another class");
        }
        room.removeClient(&ann);
    }
    // --- the death screen lasts as long as it should for a player who was only shooting (one key held) for a long time
    {
        Room room(M_FFA, 1322u);
        env.wire(room);
        room.setBots(0);
        room.bossEvery = 0;
        room.idleTicks = 180 * TICK_RATE;
        Client ann;
        env.join(room, ann, "Ann");
        for (int t = 0; t < 120 * TICK_RATE; t++) {
            env.input(room, ann, {100, float(t % 50)}, 16);
            if (Entity* e = env.tankOf(room, ann)) e->hp = e->maxHp;
            room.tick();
        }
        Entity* e = env.tankOf(room, ann);
        if (!e) env.fail("set-up: a tank that holds one key for two minutes");
        else {
            e->tank->invuln = 0;
            e->hp = 0;
            idle(room, 30 * TICK_RATE);
            if (ann.tankId || !ann.played) env.fail("the idle time of the death screen starts at the death");
            idle(room, 70 * TICK_RATE);
            if (ann.played) env.fail("...and ends a minute and a half after it");
        }
        room.removeClient(&ann);
        env.inbox.clear();
    }
    // --- a poisoned shot fired before its tank's player took a dominator's seat still poisons in that player's name
    {
        Room room(M_DOM, 1323u);
        env.wire(room);
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        Client ann, bea;
        env.join(room, ann, "Ann");
        env.join(room, bea, "Bea");
        ann.dev = true;
        room.tick();
        env.clearFood(room);
        env.become(room, ann, {"Venom"});
        ann.dev = false;
        Entity *ea = env.tankOf(room, ann), *eb = env.tankOf(room, bea);
        Entity* dom = room.entity(room.domEnt(0));
        Entity* shot = nullptr;
        if (ea && dom) {
            dom->team = ea->team;
            ea->pos = dom->pos + Vec2{dom->size + 100, 0};
            ea->tank->invuln = 0;
        }
        for (int t = 0; t < 3 * TICK_RATE && ea && !shot; t++) {
            env.input(room, ann, {300, 0}, 16);
            room.tick();
            for (Entity* o : room.ents)
                if (!o->dead && o->hp > 0 && o->kind == K_BULLET && o->owner == ea->id && o->fx == ST_POISON) shot = o;
        }
        if (!ea || !eb || !dom || !shot || ea->team == eb->team) env.fail("set-up: two teams, a dominator and a poisoned shot");
        else {
            env.sendOp(room, ann, 6);
            const bool sat = ann.inDom;
            eb->tank->invuln = 0;
            eb->pos = dom->pos + Vec2{0, 1500};
            eb->vel = shot->vel = {};
            shot->pos = eb->pos + Vec2{5, 0};
            const int kills = room.statKills;
            const double before = ann.domScore;
            for (int t = 0; t < 5 && !(eb->st && eb->st->pStacks); t++) room.tick();
            if (!sat || !eb->st || !eb->st->pStacks) env.fail("set-up: the shot poisons after its player took the seat");
            else {
                for (Entity* o : room.ents)
                    if (o->kind == K_BULLET) o->hp = 0;  // (only the poison is left)
                eb->hits.clear();
                eb->lastHitBy = 0;
                eb->lastHitTick = -100000;
                eb->hp = 0.01f;
                eb->shield = 0;
                idle(room, TICK_RATE);
                if (bea.tankId || room.statKills != kills + 1 || ann.domScore <= before) env.fail("a tank that dies of poison is credited to whoever fired it, in a dominator's seat too");
            }
        }
        for (Client* c : {&ann, &bea}) room.removeClient(c);
        env.inbox.clear();
    }
    // --- ...and a repair shot that was on its way heals in that player's name
    {
        Room room(M_DOM, 1325u);
        env.mute(room);
        room.setBots(0);
        room.bossEvery = 0;
        room.startScore = levelScore(MAX_LEVEL);
        Client ann, bea;
        env.join(room, ann, "Ann");
        env.join(room, bea, "Bea");
        ann.dev = true;
        room.tick();
        env.clearFood(room);
        env.become(room, ann, {"Medic"});
        ann.dev = false;
        Entity *ea = env.tankOf(room, ann), *eb = env.tankOf(room, bea);
        Entity* dom = room.entity(room.domEnt(0));
        Entity* shot = nullptr;
        if (ea && eb && dom) {
            dom->team = bea.team = eb->team = ea->team;
            ea->pos = dom->pos + Vec2{dom->size + 100, 0};
            ea->tank->invuln = 0;
        }
        for (int t = 0; t < 3 * TICK_RATE && ea && !shot; t++) {
            env.input(room, ann, {300, 0}, 16);
            room.tick();
            for (Entity* o : room.ents)
                if (!o->dead && o->hp > 0 && o->kind == K_BULLET && o->owner == ea->id && o->heal) shot = o;
        }
        if (!ea || !eb || !dom || !shot) env.fail("set-up: a dominator and a repair shot");
        else {
            env.sendOp(room, ann, 6);
            const bool sat = ann.inDom;
            eb->pos = dom->pos + Vec2{0, 1500};
            eb->vel = shot->vel = {};
            eb->hp = eb->maxHp * 0.3f;
            shot->pos = eb->pos + Vec2{5, 0};
            const double before = ann.domScore;
            const float hurt = eb->hp;
            idle(room, 2);
            if (!sat || eb->hp < hurt + 1) env.fail("set-up: the shot repairs after its player took the seat");
            else if (ann.domScore <= before) env.fail("a repair shot still scores for its player in a dominator's seat");
        }
        for (Client* c : {&ann, &bea}) room.removeClient(c);
    }
    // --- the remove tool and a bot taken off the list pay nobody, whoever had scratched them
    {
        Room room(M_SANDBOX, 1324u);
        env.wire(room);
        room.setBots(0);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        env.clearFood(room);
        for (int k = 0; k < 2; k++) {
            if (k) env.sand(room, ann, 6, 1, 0, {0, 0});
            else env.sand(room, ann, 2, 0, 0, {600, 0});
            Entity* e = nullptr;
            Entity* prey = nullptr;
            for (int t = 0; t < 3 * TICK_RATE && !prey; t++) {
                room.tick();
                for (Entity* o : room.ents)
                    if (!o->dead && o->hp > 0 && o->kind == K_TANK && (k ? o->tank->bot : o->tank->role == R_BOSS)) prey = o;
            }
            e = env.tankOf(room, ann);
            if (!e || !prey) { env.fail("set-up: a boss and a bot in the Sandbox"); break; }
            prey->tank->invuln = 0;
            prey->tank->score = 5000;
            prey->hits.clear();
            prey->hits.push_back({e->id, 5, room.tickNo});
            const uint32_t id = prey->id;
            const double before = e->tank->score;
            env.inbox.clear();
            if (k) env.sand(room, ann, 6, 0, 0, {0, 0});
            else env.sand(room, ann, 11, 0, 0, prey->pos - e->pos);
            room.tick();
            e = env.tankOf(room, ann);
            if (env.entity(room, id)) env.fail("set-up: it is removed");
            else if (!e || e->tank->score > before || env.has(ann, "You assisted")) env.fail(k ? "a bot that is taken away pays nobody" : "a boss that is removed pays nobody");
        }
        room.removeClient(&ann);
        env.inbox.clear();
    }
    std::filesystem::remove_all(testFolder("polyrift-loose-ends"), ec);
    mod::setLogDir("logs");
    mod::setQuiet(false);
    return env.bad;
}

// --- moderation, chat, satellites, polygons, operator tools, bosses and the bandwidth options ------
// Staff tokens and their roles, the $ commands (kick, bans, the address guard, broadcast, level, team,
// reports), the word filter, team chat; the Whirlwind line's satellites; the rarer polygons; the
// operator tools; Odin, the Riftwarden and shiny Sentries; --snapshot-rate, --quiet-polygons and the
// other new options. Reports and bans go to a folder of the system's temporary files, never the working one.
static int testStaffAndContent() {
    TestEnv env("STAFF AND CONTENT TEST FAILED");
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path tmp = testFolder("polyrift-selftest");
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);
    mod::setLogDir((tmp / "logs").string());
    mod::setBanFile((tmp / "bans.txt").string());
    mod::setQuiet(true);
    mod::clearBans();
    mod::clearTokens();
    mod::clearReportLimits();
    mod::setFilter(true);

    // ---- the word filter
    if (mod::filter("what the FUCK is this") != "what the **** is this") env.fail("the filter stars a swear word, capitals or not");
    if (mod::filter("a classic class assignment, Scunthorpe") != "a classic class assignment, Scunthorpe") env.fail("the filter leaves words that only contain one alone");
    if (mod::filter("sh1tty") != "******") env.fail("the filter sees through stand-in digits, and stars the whole word");
    for (const char* bad : {"fuuuuck", "shiiiit", "bullshit", "BULLSH1T", "pusssssy", "pussycats.fuck"})
        if (mod::filter(bad) == bad) env.fail(std::string("the filter finds letters held down and the usual compounds (") + bad + ")");
    for (const char* fine : {"a pussycat", "Pussycats!", "flame retardant", "shitake soup", "shiitake", "Shiite", "shhhh", "good, sooo good"})
        if (mod::filter(fine) != fine) env.fail(std::string("the filter leaves an ordinary word alone (") + fine + " became " + mod::filter(fine) + ")");
    // ---- staff tokens
    std::string err;
    if (mod::addToken("short", mod::R_MODERATOR, err) || mod::addToken("has space 123", mod::R_MODERATOR, err)) env.fail("a short or spaced staff token is refused");
    if (!mod::addToken("modtoken-12345", mod::R_MODERATOR, err) || !mod::addToken("admintoken-123", mod::R_ADMIN, err)) env.fail("staff tokens are taken");
    if (mod::roleFor("modtoken-12345") != mod::R_MODERATOR || mod::roleFor("admintoken-123") != mod::R_ADMIN || mod::roleFor("modtoken-1234") != mod::R_NONE)
        env.fail("a token gives its role, and nothing else does");

    // a role file: a # starts a comment at the beginning of a line or after a space, and may be part of a token
    {
        std::ofstream(tmp / "roles.txt", std::ios::trunc) << "# staff\nadmin key#Long-Token-99  # the owner\n";
        if (!mod::loadRoleFile((tmp / "roles.txt").string(), err) || mod::roleFor("key#Long-Token-99") != mod::R_ADMIN) env.fail("a token with a # in it is read whole from the role file");
        // a file saved with a byte order mark in front (Windows' Notepad and PowerShell can do that): the first line counts like any other
        const std::string mark = "\xEF\xBB\xBF";
        std::ofstream(tmp / "roles.txt", std::ios::trunc | std::ios::binary) << mark + "admin marked-token-1\r\nmoderator marked-token-2\r\n";
        if (!mod::loadRoleFile((tmp / "roles.txt").string(), err) || mod::roleFor("marked-token-1") != mod::R_ADMIN || mod::roleFor("marked-token-2") != mod::R_MODERATOR)
            env.fail("a role file with a byte order mark is read from its first line on");
        std::ofstream(tmp / "words.txt", std::ios::trunc | std::ios::binary) << mark + "flibberjib\r\nsnorkwump\r\n";
        if (!mod::loadWordFile((tmp / "words.txt").string(), err) || mod::filter("a flibberjib") != "a **********" || mod::filter("a snorkwump") != "a *********")
            env.fail("a word list with a byte order mark is read from its first word on");
        // IPv6 addresses written into the ban file by hand, in any spelling
        std::ofstream(tmp / "bans.txt", std::ios::trunc) << mark + "2001:db8:0:1::5 Six\n2001:DB8:0:2::/64\n::ffff:9.9.9.9 Mapped\n10.0.0.8\n";
        mod::loadBans(err);
        for (const char* visitor : {"2001:db8:0:1:aa::1", "2001:db8:0:2::7", "9.9.9.9", "10.0.0.8"})
            if (!mod::banned(net::normalizeAddress(visitor))) env.fail(std::string("a ban written by hand keeps its address out (") + visitor + ")");
        if (mod::banned(net::normalizeAddress("2001:db8:0:3::5"))) env.fail("a ban by hand is for its own network only");
        if (!mod::unban("2001:db8:0:1::5") || mod::banned(net::normalizeAddress("2001:db8:0:1::5"))) env.fail("$unban takes an IPv6 address as it was typed");
        mod::clearBans();
        fs::remove(tmp / "bans.txt", ec);
    }

    // ---- an arena with staff and players
    {
        Room room(M_TDM2, 71u);
        room.setBots(0);
        env.wire(room);
        std::vector<Client*> kicked;
        std::vector<std::string> kickedAddr;
        Room::kickClient = [&](Client& c) { kicked.push_back(&c); };
        Room::kickAddr = [&](const std::string& a) { kickedAddr.push_back(a); return 1; };
        Client mo, ad, p1, p2, twin;
        mo.addr = "10.0.0.1"; ad.addr = "10.0.0.2"; p1.addr = "10.0.0.3"; p2.addr = "10.0.0.4"; twin.addr = "10.0.0.1";
        env.join(room, mo, "Mod");
        env.join(room, ad, "Adm");
        env.join(room, p1, "Pia");
        env.join(room, p2, "Quill");
        env.join(room, twin, "Twin");
        room.tick();
        auto run = [&](int n) { for (int i = 0; i < n; i++) room.tick(); };
        auto say = [&](Client& c, const std::string& text, bool team = false) {  // (two seconds apart: chat's own limit)
            env.sendRaw(room, c, std::string(1, char(team ? 12 : 9)) + text);
            run(61);
        };
        env.sendRaw(room, mo, std::string(1, '\5') + "modtoken-12345");
        run(31);
        env.sendRaw(room, ad, std::string(1, '\5') + "admintoken-123");
        run(31);
        if (mo.role != mod::R_MODERATOR || ad.role != mod::R_ADMIN || !env.has(mo, "\"t\":\"role\",\"role\":\"moderator\"")) env.fail("a staff token typed into the code box signs its player in");
        if (mo.dev || ad.dev) env.fail("a staff token is not the developer code");
        {   // both in one tab, the developer code first: the token after it is looked at like any other
            Client both;
            both.addr = "10.0.0.7";
            room.devCode = "both-dev-code";
            room.addClient(&both);
            env.sendRaw(room, both, std::string(1, '\5') + "both-dev-code");
            Room::devClockShift += 2;
            env.inbox.clear();
            env.sendRaw(room, both, std::string(1, '\5') + "not-a-token-1");
            if (!both.dev || both.role != 0 || env.has(both, "\"ok\":0")) env.fail("a wrong token leaves a developer a developer, and nothing more");
            if (!env.has(both, "\"bad\":1")) env.fail("...and they are told that it was wrong, not that it was accepted");
            Room::devClockShift += 2;
            env.sendRaw(room, both, std::string(1, '\5') + "admintoken-123");
            if (!both.dev || both.role != mod::R_ADMIN || !env.has(both, "\"role\":\"admin\"")) env.fail("a developer can sign in as staff as well");
            both.role = 0;  // (a developer's guesses count: five wrong tokens lock the address out, for the right one too)
            for (int i = 0; i < 5; i++) {
                Room::devClockShift += 2;
                env.sendRaw(room, both, std::string(1, '\5') + "guess-number-" + std::to_string(i));
            }
            Room::devClockShift += 2;
            env.sendRaw(room, both, std::string(1, '\5') + "admintoken-123");
            if (both.role != 0 || !both.dev) env.fail("a developer who guesses staff tokens is locked out like anybody else");
            if (!env.has(both, "\"bad\":1,\"wait\":")) env.fail("...and is told how long");
            both.codesOk = false;
            Room::devGuardClear();
            Room::devClockShift += 2;
            env.sendRaw(room, both, std::string(1, '\5') + "admintoken-123");
            if (both.role != 0) env.fail("a page of another site gets no staff token looked at, a developer's neither");
            room.removeClient(&both);
            room.devCode.clear();
        }

        say(p1, "$kick Quill");
        if (!env.has(p1, "is for moderators") || !kicked.empty()) env.fail("a player cannot use a moderator's command");
        env.inbox.clear();
        say(p1, "$help");
        if (!env.has(p1, "$report") || env.has(p1, "$kick")) env.fail("$help lists what the player may use");
        say(ad, "$role");
        if (!env.has(ad, "You are an admin here.")) env.fail("$role tells an admin their role");
        // chat goes through the filter; a command is never shown to anyone
        env.inbox.clear();
        say(p1, "what the fuck");
        if (!env.has(p2, "what the ****") || env.has(p2, "fuck")) env.fail("chat is filtered");
        env.inbox.clear();
        say(p1, "what the shit");
        say(p1, "what the shit");
        if (env.occurrences(p2, "what the ****") != 1) env.fail("a line with a starred word counts as said already, like any other");
        env.inbox.clear();
        say(p1, "$help");
        if (env.has(p2, "$help")) env.fail("a $ command is not shown as chat");
        // team chat: the sender's team only
        env.inbox.clear();
        say(p1, "to my team", true);
        for (Client* c : {&mo, &ad, &p2, &twin}) {
            const bool mate = c->team == p1.team;
            if (env.has(*c, "to my team") != mate) env.fail("team chat reaches the sender's team, and only it");
        }
        if (!env.has(p1, "\"team\":1")) env.fail("a team line is marked as one");
        // a report: the last lines of chat, in a file of its own
        say(p1, "$report spam");
        bool reportFile = false;
        for (const auto& f : fs::directory_iterator(tmp / "logs", ec))
            if (f.path().filename().string().rfind("report-", 0) == 0) {
                std::ifstream in(f.path());
                const std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                reportFile = body.find("what the ****") != std::string::npos && body.find("Reason: spam") != std::string::npos;
            }
        if (!reportFile || !env.has(p1, "were saved")) env.fail("$report writes the arena's recent chat to a file");
        say(p1, "$report again");
        if (!env.has(p1, "Wait a minute")) env.fail("one report a minute");
        // moderators: kick, ban, the guard on their own address, unban; not a permanent ban
        env.inbox.clear();
        say(mo, "$kick Quill being rude");
        if (kicked.size() != 1 || kicked[0] != &p2 || !env.has(p2, "\"t\":\"kicked\"") || !env.has(p2, "being rude")) env.fail("$kick closes the player's connection and tells them why");
        say(mo, "$ban Twin");
        if (mod::banned("10.0.0.1") || !env.has(mo, "your own address")) env.fail("a moderator cannot ban their own address");
        say(mo, "$ban Pia 10");
        int left = 0;
        if (!mod::banned("10.0.0.3", &left) || left < 9 || left > 10 || kickedAddr != std::vector<std::string>{"10.0.0.3"}) env.fail("$ban bans the address for the minutes given and closes its connections");
        say(mo, "$permban Pia");
        if (!env.has(mo, "is for admins")) env.fail("a permanent ban is for admins");
        say(mo, "$unban 10.0.0.3");
        if (mod::banned("10.0.0.3")) env.fail("$unban lifts a ban");
        say(ad, "$permban Pia");
        if (!mod::banned("10.0.0.3", &left) || left != 0) env.fail("an admin's permanent ban");
        {
            std::ifstream in(tmp / "bans.txt");
            const std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (body.find("10.0.0.3 Pia") == std::string::npos) env.fail("a permanent ban is written to the ban file");
        }
        mod::clearBans();
        std::string err2;
        mod::loadBans(err2);
        if (!mod::banned("10.0.0.3")) env.fail("permanent bans are read back from the ban file");
        mod::clearBans();
        // a ban is by address: not when staff of the banner's rank or above play from that address too
        {
            Client mo2;
            mo2.addr = "10.0.0.4";  // Quill's address
            env.join(room, mo2, "Mona");
            mo2.role = mod::R_MODERATOR;
            run(2);
            kickedAddr.clear();
            env.inbox.clear();
            say(mo, "$ban Quill");
            if (mod::banned("10.0.0.4") || !kickedAddr.empty() || !env.has(mo, "staff of your rank or above")) env.fail("a ban would not shut out staff of the banner's rank who share the address");
            say(ad, "$ban Quill 5");
            if (!mod::banned("10.0.0.4")) env.fail("an admin may still ban an address a moderator plays from");
            mod::clearBans();
            room.removeClient(&mo2);
        }
        // the length of a ban: a whole number of minutes, or nothing for an hour
        env.inbox.clear();
        say(mo, "$ban Pia abc");
        if (mod::banned("10.0.0.3") || !env.has(mo, "Say how long")) env.fail("a ban length that is not a number is refused, not taken as one minute");
        say(mo, "$ban Pia 0");
        if (mod::banned("10.0.0.3")) env.fail("a ban of no minutes is refused");
        say(mo, "$ban Pia 30 for spamming");
        if (!mod::banned("10.0.0.3", &left) || left < 29 || left > 30) env.fail("a ban length may be followed by more words");
        mod::clearBans();
        say(mo, "$ban Pia 1");
        if (!env.has(p1, "for 1 minute.")) env.fail("a ban of one minute is one minute, not \"1 minutes\"");
        mod::clearBans();
        say(mo, "$ban Pia");
        if (!mod::banned("10.0.0.3", &left) || left < 59 || left > 60) env.fail("a ban without a length is for an hour");
        mod::clearBans();
        // a permanent ban read from the file without a name stays permanent when a temporary ban follows
        {
            std::ofstream(tmp / "bans.txt", std::ios::trunc) << "10.0.0.9\n";
            mod::loadBans(err2);
            mod::ban("10.0.0.9", 30, "Late");
            if (!mod::banned("10.0.0.9", &left) || left != 0) env.fail("a temporary ban does not shorten a permanent one read from the file");
            std::ifstream in(tmp / "bans.txt");
            const std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (body.find("10.0.0.9") == std::string::npos) env.fail("the permanent ban stays in the ban file");
            mod::clearBans();
        }
        {   // the owner's own text in the ban file stays, and so does an address added by hand while the server runs
            const std::string own = "# my list\n10.0.0.11 Bad  # spam, 3 May\n\n# schools\n10.0.0.12 Other\n";
            std::ofstream(tmp / "bans.txt", std::ios::trunc) << own;
            mod::clearBans();
            mod::loadBans(err2);
            mod::ban("10.0.0.13", 0, "New");
            std::ofstream(tmp / "bans.txt", std::ios::app) << "10.0.0.14 By hand\n";
            mod::unban("10.0.0.12");
            mod::ban("10.0.0.11", 0, "Worse");
            std::ifstream in(tmp / "bans.txt");
            const std::string now((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (now != "# my list\n10.0.0.11 Worse  # spam, 3 May\n\n# schools\n10.0.0.13 New\n10.0.0.14 By hand\n") env.fail("a change to the bans leaves the owner's own lines in the ban file:\n" + now);
            if (fs::exists(tmp / "bans.txt.new")) env.fail("nothing is left beside the ban file");
            in.close();
            fs::remove(tmp / "bans.txt", ec);
            mod::clearBans();
        }
        // admins: a level, a team
        say(ad, "$level Twin 30");
        Entity* te = env.tankOf(room, twin);
        if (!te || te->tank->level != 30) env.fail("$level sets a tank's level");
        say(ad, "$level Twin 4294967341");  // (2^32 + 45)
        if (!te || te->tank->level != 30) env.fail("$level refuses a number that only wraps round to a level");
        const int other = 1 - twin.team;
        say(ad, "$team Twin " + std::to_string(other + 1));
        te = env.tankOf(room, twin);
        if (!te || te->team != other || twin.team != other) env.fail("$team moves a tank to another team");
        say(mo, "$level Twin 45");
        if (!env.has(mo, "is for admins")) env.fail("$level is for admins");
        env.inbox.clear();
        say(mo, "$broadcast back in five");
        if (!env.has(p1, "ANNOUNCEMENT") || !env.has(ad, "back in five")) env.fail("$broadcast reaches everyone");
        {
            std::ifstream in(tmp / "logs" / "operators.log");
            const std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (body.find("kicked Quill") == std::string::npos || body.find("broadcast: back in five") == std::string::npos) env.fail("staff commands go into the operator log");
        }
        std::string wide;
        for (int i = 0; i < 65; i++) wide += "\xE3\x81\x82";  // (three bytes a letter)
        env.inbox.clear();
        say(mo, "$broadcast " + wide);
        if (!env.has(p1, wide)) env.fail("$broadcast sends the whole line in any alphabet");
        for (const char* slip : {"$close soon", "$close -5", "$close 5 minutes"}) {
            env.inbox.clear();
            say(ad, slip);
            if (room.closing() || !env.has(ad, "whole number")) env.fail(std::string("a slip of the keys does not close the arena (") + slip + ")");
        }
        say(ad, "$close 5");
        run(5 * TICK_RATE + 5);
        if (!room.closing()) env.fail("$close closes the arena after the seconds given");
        Room::kickClient = nullptr;
        Room::kickAddr = nullptr;
    }

    // ---- satellites, polygons and the operator tools, in the Sandbox
    {
        Room sb(M_SANDBOX, 72u);
        TestEnv::mute(sb);
        Client w;
        env.join(sb, w, "Whirl");
        sb.tick();
        env.become(sb, w, {"Whirlwind"});
        for (int i = 0; i < 300; i++) { env.input(sb, w, {300, 0}, 0); sb.tick(); }
        Entity* t = env.tankOf(sb, w);
        auto widest = [&](float& gap) {  // the widest gap between neighbours on any circle, as a share of an even spacing
            std::map<int, std::vector<float>> circles;
            for (Entity* e : sb.ents)
                if (!e->dead && e->hp > 0 && e->orbit > 0 && t && e->owner == t->id) circles[int(e->orbit * 10)].push_back(e->orbitPh);
            gap = 0;
            for (auto& c : circles) {
                std::sort(c.second.begin(), c.second.end());
                for (size_t i = 0; i < c.second.size(); i++) {
                    const float next = i + 1 < c.second.size() ? c.second[i + 1] : c.second[0] + TAU;
                    gap = std::max(gap, (next - c.second[i]) * float(c.second.size()) / TAU);
                }
            }
            return int(circles.size());
        };
        auto satellites = [&](float& meanDist) {
            int n = 0;
            meanDist = 0;
            for (Entity* e : sb.ents)
                if (!e->dead && e->hp > 0 && e->orbit > 0 && t && e->owner == t->id) { n++; meanDist += (e->pos - t->pos).len(); }
            if (n) meanDist /= float(n);
            return n;
        };
        float d0 = 0, d1 = 0;
        const int n0 = t ? satellites(d0) : 0;
        if (n0 != 6 || !t || std::fabs(d0 - 2.6f * t->size) > 0.25f * 2.6f * t->size) env.fail("a Whirlwind keeps six satellites on its circle (" + std::to_string(n0) + ")");
        for (int i = 0; i < 30; i++) { env.input(sb, w, {300, 0}, 16); sb.tick(); }
        t = env.tankOf(sb, w);
        satellites(d1);
        if (!(d1 > d0 * 1.4f)) env.fail("holding fire widens the satellites' circle");
        env.become(sb, w, {"Tornado"});
        sb.tick();
        t = env.tankOf(sb, w);
        float d2 = 0;
        if (satellites(d2) != 4) env.fail("upgrading keeps the satellites the new class may have");
        // they are spread evenly on their circles: launched while the tank turns, kept through an upgrade, or replaced after a loss
        for (const char* cls : {"Tornado", "Whirlwind", "Mega Tornado", "Hurricane", "Tempest", "Vortex"}) {
            env.become(sb, w, {cls});
            for (int round = 0; round < 2; round++) {
                for (int i = 0; i < 600; i++) { env.input(sb, w, fromAngle(float(i) * 0.03f) * 300, 0); sb.tick(); }
                t = env.tankOf(sb, w);
                float gap = 0, dist = 0;
                const int circles = widest(gap), n = t ? satellites(dist) : 0;
                if (!t || n != TANKS[size_t(t->tank->def)].maxDrones || gap > 1.1f || circles != (std::string(cls) == "Tempest" ? 2 : 1))
                    env.fail(std::string("the satellites of a ") + cls + " are spread evenly (" + std::to_string(n) + " of them, a gap " + std::to_string(gap) + " times too wide)");
                int k = 0;
                for (Entity* e : sb.ents)  // lose two of them
                    if (!e->dead && e->orbit > 0 && t && e->owner == t->id && k++ < 2) e->hp = 0;
            }
        }
        env.become(sb, w, {"Tornado"});
        sb.tick();
        // the rarer polygons never grow, not even the mutated ones (which grow twenty times as fast as others)
        for (Entity* e : sb.ents)
            if (!e->dead && e->kind == K_FOOD && !e->crasher) { e->shape = F_GEM; e->tier = T_NORMAL; e->mut = 1; e->age = 60 * TICK_RATE; }
        for (int i = 0; i < 60 * TICK_RATE; i++) sb.tick();
        for (Entity* e : sb.ents)
            if (!e->dead && e->kind == K_FOOD && e->shape == F_GEM && e->tier != T_NORMAL) { env.fail("a Gem stays the size it is"); break; }

        // every new polygon, spawned from the panel, under its own name
        for (int type = F_PLAIN; type < F_COUNT; type++) {
            env.sand(sb, w, 1, uint32_t(type), 0, {200, 0});
            for (int k = 0; k < 12; k++) sb.tick();  // (three panel commands a second at most)
            bool found = false;
            for (Entity* e : sb.ents)
                if (!e->dead && e->kind == K_FOOD && e->shape == type && e->sandBy) found = true;
            if (!found || std::string(foodName(type, 0, 0, false)) != FOODS[type].name) env.fail(std::string("the Sandbox spawns a ") + FOODS[type].name);
        }
        // the operator tools: size, a stat, teleport, a wall
        t = env.tankOf(sb, w);
        const float size0 = t ? t->size : 0;
        env.sand(sb, w, 16, 200, 0, {0, 0});
        for (int k = 0; k < 12; k++) sb.tick();
        t = env.tankOf(sb, w);
        if (!t || std::fabs(t->size - 2 * size0) > 1) env.fail("the size tool doubles the tank");
        env.sand(sb, w, 17, S_BDMG, 7, {0, 0});
        for (int k = 0; k < 12; k++) sb.tick();
        t = env.tankOf(sb, w);
        if (!t || t->tank->skills[S_BDMG] != 7) env.fail("the stat tool sets a stat's points");
        const Vec2 from = t ? t->pos : Vec2{};
        env.sand(sb, w, 10, 0, 0, {400, 300});
        for (int k = 0; k < 12; k++) sb.tick();
        t = env.tankOf(sb, w);
        if (!t || (t->pos - (from + Vec2{400, 300})).len() > 40) env.fail("the teleport tool moves the tank to the point");
        const Vec2 wallAt = t ? t->pos + Vec2{500, 0} : Vec2{};
        env.sand(sb, w, 13, 0, 0, {500, 0});
        for (int k = 0; k < 12; k++) sb.tick();
        const int cx = sb.gridCols() ? int(wallAt.x / sb.gridCell()) : -1, cy = sb.gridCols() ? int(wallAt.y / sb.gridCell()) : -1;
        if (!sb.gridCols() || !sb.gridWall(cx, cy)) env.fail("the wall tool puts up a wall on an open map");
        // a polygon spawned on the wall does not stay inside it, where nothing could reach it
        env.sand(sb, w, 1, F_PENTAGON, 0, {500, 0});
        for (int k = 0; k < 12; k++) sb.tick();
        const Entity* onWall = nullptr;
        for (const Entity* e : sb.ents)
            if (!e->dead && e->kind == K_FOOD && e->shape == F_PENTAGON && e->sandBy == w.uid) onWall = e;
        if (!onWall || (sb.gridCols() && sb.gridWall(int(onWall->pos.x / sb.gridCell()), int(onWall->pos.y / sb.gridCell())))) env.fail("a polygon spawned on a wall is pushed out of it");
        env.sand(sb, w, 13, 0, 0, {500, 0});
        for (int k = 0; k < 12; k++) sb.tick();
        if (sb.gridWall(cx, cy)) env.fail("the wall tool takes a wall down again");
        // when everybody has gone the Sandbox goes back to how it started, though not while a tank waits for its player
        env.sand(sb, w, 13, 0, 0, {500, 0});
        for (int k = 0; k < 12; k++) sb.tick();
        env.sand(sb, w, 3, 0, 0, {0, 0});
        for (int k = 0; k < 12; k++) sb.tick();
        env.sand(sb, w, 6, 1, 0, {0, 0});
        for (int k = 0; k < 12; k++) sb.tick();
        env.sand(sb, w, 8, 0, 0, {0, 0});
        for (int k = 0; k < 40; k++) sb.tick();
        auto count = [&](Kind kind) { int n = 0; for (Entity* e : sb.ents) n += !e->dead && e->kind == kind ? 1 : 0; return n; };
        auto bots = [&]() { int n = 0; for (Entity* e : sb.ents) n += !e->dead && e->tank && e->tank->bot ? 1 : 0; return n; };
        const int level = sb.botLevel;
        if (level == Room::botLevelDefault || count(K_FOOD) > 5 || !bots()) env.fail("set-up: a Sandbox with a bot and no polygons");
        sb.removeClient(&w);
        for (int k = 0; k < 10 * TICK_RATE; k++) sb.tick();
        if (sb.botLevel != level || !sb.gridWall(cx, cy) || !sb.awake()) env.fail("the Sandbox stays as it is for a moment after the last player");
        for (int k = 0; k < 30 * TICK_RATE; k++) sb.tick();
        if (sb.botLevel != Room::botLevelDefault || sb.gridCols() || count(K_FOOD) < 100 || bots()) env.fail("an empty Sandbox goes back to how it started");
        if (sb.awake()) env.fail("...and is frozen again after that");
    }
    // outside the Sandbox the tools are a developer's only
    {
        Room room(M_FFA, 73u);
        TestEnv::mute(room);
        Client pl, dv;
        env.join(room, pl, "Pl");
        env.join(room, dv, "Dv");
        room.devCode = "selftest";
        env.sendRaw(room, dv, std::string(1, '\5') + "selftest");
        for (int k = 0; k < 4; k++) room.tick();
        const float s1 = env.tankOf(room, pl) ? env.tankOf(room, pl)->size : 0, s2 = env.tankOf(room, dv) ? env.tankOf(room, dv)->size : 0;
        env.sand(room, pl, 16, 250, 0, {0, 0});
        env.sand(room, dv, 16, 250, 0, {0, 0});
        for (int k = 0; k < 4; k++) room.tick();
        if (!env.tankOf(room, pl) || env.tankOf(room, pl)->size != s1) env.fail("a player has no operator tools outside the Sandbox");
        if (!env.tankOf(room, dv) || !(env.tankOf(room, dv)->size > s2 * 2)) env.fail("a developer has the operator tools in any arena");
        // the size is sent in two bytes: 300% does not fit in one
        for (const auto& [percent, mul] : std::vector<std::pair<int, float>>{{275, 2.75f}, {300, 3.f}, {50, 0.5f}, {65535, 3.f}}) {
            env.sand(room, dv, 16, percent & 255, percent >> 8, {0, 0});
            if (!env.tankOf(room, dv) || std::fabs(env.tankOf(room, dv)->tank->sizeMul - mul) > 0.001f) env.fail("the size tool gives " + std::to_string(percent) + "% as asked");
        }
    }

    // ---- bosses: Odin and the Riftwarden exist and can be summoned; Sentries can be shiny
    {
        const std::vector<int> kinds = Room::bossDefs();
        if (std::find(kinds.begin(), kinds.end(), tankIndex("Odin")) == kinds.end() || std::find(kinds.begin(), kinds.end(), tankIndex("Riftwarden")) == kinds.end())
            env.fail("Odin and the Riftwarden are bosses");
        const double scale0 = Room::mutationDefault;
        Room::mutationDefault = 1e9;
        Room room(M_FFA, 74u);
        Room::mutationDefault = scale0;
        TestEnv::mute(room);
        room.bossEvery = 6000;
        Client c;
        env.join(room, c, "Shine");
        for (int k = 0; k < 20 * TICK_RATE + 30; k++) room.tick();
        bool shiny = false;
        for (Entity* e : room.ents)
            if (!e->dead && e->tank && e->tank->role == R_BOSS && e->color == C_SHINY && e->tank->name.rfind("Shiny ", 0) == 0) shiny = true;
        if (room.statShinySentries == 0 || !shiny) env.fail("a Sentry can be shiny");
    }

    // ---- --snapshot-rate: half as many snapshots while playing at 15 a second
    {
        const int every0 = Room::snapEvery;
        Room::snapEvery = 2;
        Room room(M_FFA, 75u);
        int got = 0;
        Client c;
        room.send = [&](Client& to, const std::string&, bool binary) { if (binary && &to == &c) got++; };
        env.join(room, c, "Rate");
        room.tick();
        got = 0;
        for (int k = 0; k < 300; k++) room.tick();
        Room::snapEvery = every0;
        if (got < 145 || got > 155) env.fail("--snapshot-rate 15 sends every other snapshot to a player (" + std::to_string(got) + " in 300 ticks)");
    }

    // ---- ...and at 10 a second the flash of a hit is still in the next snapshot, whichever tick the hit fell on
    {
        const int every0 = Room::snapEvery;
        Room::snapEvery = 3;
        Room room(M_FFA, 76u);
        room.setBots(0);
        room.bossEvery = 0;
        SnapView view;
        int got = 0;
        Client c;
        room.send = [&](Client& to, const std::string& d, bool binary) { if (binary && &to == &c && applySnapshot(d, view)) got++; };
        env.join(room, c, "Rate");
        room.tick();
        env.clearFood(room);
        for (int k = 0; k < 20; k++) room.tick();
        const auto untilSent = [&] { const int before = got; while (got == before) room.tick(); };  // (a snapshot has just gone out)
        int seen = 0;
        for (int phase = 1; phase < 3; phase++) {  // (a hit in the snapshot's own tick is in it anyway)
            for (int k = 0; k < 30; k++) room.tick();
            untilSent();
            for (int k = 0; k < phase; k++) room.tick();
            if (Entity* e = env.tankOf(room, c)) { e->tank->invuln = 0; e->hp = e->maxHp; room.hurtFor(*e, 1, nullptr); }
            untilSent();
            seen += (view.ents[c.tankId].flags & 4) ? 1 : 0;
        }
        Room::snapEvery = every0;
        room.removeClient(&c);
        if (seen != 2) env.fail("--snapshot-rate 10 shows every hit (" + std::to_string(seen) + " of 2)");
    }

    // ---- the new options
    {
        auto parse = [](std::vector<std::string> args, Options& o, std::string& e) {
            args.insert(args.begin(), "polyrift");
            std::vector<char*> argv;
            for (std::string& a : args) argv.push_back(&a[0]);
            argv.push_back(nullptr);
            o = Options();
            e.clear();
            return parseOptions(int(args.size()), argv.data(), o, e);
        };
        Options o;
        std::string e;
        if (parse({"--snapshot-rate", "15", "--quiet-polygons", "0", "--threads", "99", "--no-sleep"}, o, e) != ParseResult::Run || o.snapshotRate != 15 ||
            o.quietPolygons != 1 || o.threads != 12 || !o.noSleep)
            env.fail("--snapshot-rate, --quiet-polygons, --threads and --no-sleep are read and kept in range");
        if (parse({"--snapshot-rate", "nonsense"}, o, e) != ParseResult::Run || o.snapshotRate != 10) env.fail("a --snapshot-rate that is not a number is the lowest");
        if (parse({"--allow-origin", "https://a.example", "--allow-origin", "*"}, o, e) != ParseResult::Run ||
            o.allowOrigins != std::vector<std::string>{"https://a.example", "*"})
            env.fail("--allow-origin may be given more than once");
        if (parse({"--join-token", "has space"}, o, e) != ParseResult::Error || parse({"--join-token", "abc"}, o, e) != ParseResult::Error) env.fail("a bad --join-token is refused");
        if (parse({"--join-token", ""}, o, e) != ParseResult::Error || e.empty()) env.fail("an empty --join-token is refused: it would leave a private server open to everyone");
        if (parse({"--join-token", "good-token-1234"}, o, e) != ParseResult::Run || o.joinToken != "good-token-1234" || parse({}, o, e) != ParseResult::Run || !o.joinToken.empty())
            env.fail("a good --join-token is taken, and without the option the server is open");
        if (parse({"--mod-token", "a", "--admin-token", "b", "--word-filter", "off", "--log-dir", "x", "--ban-file", "y", "--role-file", "z"}, o, e) != ParseResult::Run ||
            o.modTokens.size() != 1 || o.adminTokens.size() != 1 || !o.noFilter || o.logDir != "x" || o.banFile != "y" || o.roleFile != "z")
            env.fail("the moderation options are read");
        std::string me;
        if (applyModeration(o, me)) env.fail("a staff token that is too short stops the server from starting");
        mod::clearTokens();
        // A file that is there but cannot be read (a folder, here) stops the server too; a ban file that is not there does not.
        const std::string folder = fs::temp_directory_path(ec).string();
        for (const char* option : {"--ban-file", "--role-file", "--word-filter"}) {
            me.clear();
            if (parse({option, folder}, o, e) != ParseResult::Run || applyModeration(o, me) || me.find("cannot read") == std::string::npos)
                env.fail(std::string("a file that cannot be read stops the server from starting, and it says so (") + option + ")");
        }
        if (parse({"--ban-file", (tmp / "none.txt").string()}, o, e) != ParseResult::Run || !applyModeration(o, me)) env.fail("a ban file that is not there yet means no bans");
        mod::setFilter(true);
    }

    mod::clearTokens();
    mod::clearBans();
    mod::setLogDir("logs");
    mod::setBanFile("bans.txt");
    mod::setQuiet(false);
    fs::remove_all(tmp, ec);
    std::printf("staff and content: %s (word filter; staff tokens; $help, $report, $kick, $ban, $permban, $unban, the ban file, a ban on one's own address,\n"
                "           or on staff's, ban lengths, a permanent ban kept, $level, $team, $broadcast, $close, the operator log; team chat;\n"
                "           satellites, wider on fire, kept on upgrade; the new polygons;\n"
                "           the operator tools in the Sandbox and for a developer; Odin, the Riftwarden, shiny Sentries; --snapshot-rate; the new options)\n",
                env.ok() ? "ok" : "FAILED");
    return env.bad;
}

// --- exploits and glitches in the newer features ----------------------------------------------------
// What a hostile or careless client can do with them: random and out-of-range packets for the code
// box, chat, team chat and the operator tools; the tools and $ commands without the rights; report
// spam; satellites against walls, enemy bases, wormholes and spawn protection; quiet polygons in every
// version of every mode; a vanished tank in the snapshots. Every arena is checked for sane numbers.
static int testExploits() {
    TestEnv env("EXPLOIT TEST FAILED");
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path tmp = testFolder("polyrift-exploits");
    fs::remove_all(tmp, ec);
    mod::setLogDir((tmp / "logs").string());
    mod::setBanFile((tmp / "bans.txt").string());
    mod::setQuiet(true);
    mod::clearBans();
    mod::clearTokens();
    mod::clearReportLimits();
    std::string err;
    mod::addToken("modtoken-12345", mod::R_MODERATOR, err);
    mod::addToken("admintoken-123", mod::R_ADMIN, err);
    int reportFiles = 0;
    auto countReports = [&]() {
        int n = 0;
        for (const auto& f : fs::directory_iterator(tmp / "logs", ec)) n += f.path().filename().string().rfind("report-", 0) == 0 ? 1 : 0;
        return n;
    };
    // Sane numbers everywhere: every tank's size, skills, position and level; no NaN.
    auto sane = [&](Room& room, const std::string& where) {
        for (Entity* e : room.ents) {
            if (e->dead) continue;
            if (!std::isfinite(e->pos.x) || !std::isfinite(e->pos.y) || !std::isfinite(e->vel.x) || !std::isfinite(e->size) || !std::isfinite(e->hp)) {
                env.fail(where + ": an entity has a number that is not a number");
                return;
            }
            if (e->kind != K_TANK || e->tank->role != R_PLAYER) continue;
            const TankData& t = *e->tank;
            if (t.sizeMul < 0.5f || t.sizeMul > 3.f || t.level < 1 || t.level > MAX_LEVEL) { env.fail(where + ": a tank's size or level is out of range"); return; }
            for (int i = 0; i < S_COUNT; i++)
                if (t.skills[i] < 0 || t.skills[i] > TANKS[t.def].statCap) { env.fail(where + ": a stat is out of range"); return; }
        }
    };

    // ---- 1. random packets for the code box, chat, team chat and the tools, from a player and a developer
    for (Mode m : {M_FFA, M_TDM2, M_SANDBOX, M_MAZE}) {
        Room room(m, 900u + uint32_t(m));
        room.devCode = "selftest-dev";
        TestEnv::mute(room);
        Client pl, dv;
        pl.addr = "10.1.0.1";
        dv.addr = "10.1.0.2";
        env.join(room, pl, "Pl");
        env.join(room, dv, "Dv");
        env.sendRaw(room, dv, std::string(1, '\5') + "selftest-dev");
        Rng rng(31 + uint32_t(m));
        for (int t = 0; t < 1500; t++) {
            Client& c = (t & 1) ? pl : dv;
            if (!c.tankId && t % 30 == 0) env.spawn(room, c, t & 1 ? "Pl" : "Dv");
            const int op = rng.chance(0.5f) ? 10 : rng.chance(0.5f) ? 12 : rng.chance(0.5f) ? 9 : 5;
            ByteWriter w;
            w.u8(uint32_t(op));
            if (op == 10) {  // a tool command, any arguments, any point (NaN and infinities included)
                w.u8(uint32_t(rng.irange(0, 20)));
                w.u8(uint32_t(rng.irange(0, 255)));
                w.u8(uint32_t(rng.irange(0, 255)));
                const float odd[] = {NAN, INFINITY, -INFINITY, 1e30f, -1e30f, 0};
                w.f32(rng.chance(0.1f) ? odd[rng.irange(0, 5)] : rng.range(-3000, 3000));
                w.f32(rng.chance(0.1f) ? odd[rng.irange(0, 5)] : rng.range(-3000, 3000));
            } else {
                const int len = rng.irange(0, 400);
                for (int k = 0; k < len; k++) w.u8(uint32_t(rng.chance(0.2f) ? '$' : rng.irange(0, 255)));
            }
            if (rng.chance(0.2f)) w.buf.resize(size_t(rng.irange(1, int(w.buf.size()))));  // cut short
            env.sendRaw(room, c, w.buf);
            room.tick();
            if (t % 100 == 0) sane(room, room.key + " under random packets");
        }
        // A player outside the Sandbox has no tools: size, stats, place, walls and visibility as they were.
        if (m != M_SANDBOX) {
            Entity* e = env.tankOf(room, pl);
            if (e && (e->tank->sizeMul != 1 || e->tank->vanish || e->tank->god)) env.fail(room.key + ": a player used an operator tool outside the Sandbox");
        }
        if (pl.role || pl.dev) env.fail(room.key + ": random codes gave a player a role or developer mode");
    }

    {   // a player alone in an open arena sends the wall tool: no grid, no wall
        Room room(M_FFA, 909u);
        TestEnv::mute(room);
        Client pl;
        env.join(room, pl, "Pl");
        for (int k = 0; k < 40; k++) { env.sand(room, pl, 13, 0, 0, {float(k * 37 % 600), 100}); room.tick(); }
        if (room.gridCols() != 0) env.fail("a player put a wall up on an open map outside the Sandbox");
    }

    // ---- 2. the Sandbox: what is the host's, and what can never be removed
    {
        Room sb(M_SANDBOX, 902u);
        TestEnv::mute(sb);
        Client host, guest;
        env.join(sb, host, "Host");
        env.join(sb, guest, "Guest");
        for (int k = 0; k < 40; k++) sb.tick();
        Entity* h = env.tankOf(sb, host);
        Entity* g = env.tankOf(sb, guest);
        if (h && g) {
            // the guest aims the remove tool at the host's tank, and puts up a wall
            const Vec2 at = h->pos - g->pos;
            env.sand(sb, guest, 11, 0, 0, at);
            env.sand(sb, guest, 13, 0, 0, {300, 0});
            for (int k = 0; k < 12; k++) sb.tick();
            if (!env.tankOf(sb, host) || sb.gridCols()) env.fail("a Sandbox guest removed a player's tank or built a wall");
            // the host cannot remove another player's tank either
            h = env.tankOf(sb, host);
            g = env.tankOf(sb, guest);
            if (h && g) env.sand(sb, host, 11, 0, 0, g->pos - h->pos);
            for (int k = 0; k < 12; k++) sb.tick();
            if (!env.tankOf(sb, guest)) env.fail("the remove tool took a player's tank");
            // a size or stat out of range is clamped
            env.sand(sb, guest, 16, 255, 0, {0, 0});
            for (int k = 0; k < 12; k++) sb.tick();
            env.sand(sb, guest, 16, 1, 0, {0, 0});
            for (int k = 0; k < 12; k++) sb.tick();
            env.sand(sb, guest, 17, 200, 200, {0, 0});
            env.sand(sb, guest, 17, S_BDMG, 200, {0, 0});
            for (int k = 0; k < 12; k++) sb.tick();
            sane(sb, "the Sandbox's tools with numbers out of range");
            // the teleport tool cannot leave the map
            env.sand(sb, guest, 10, 0, 0, {-1e9f, 1e9f});
            for (int k = 0; k < 12; k++) sb.tick();
            g = env.tankOf(sb, guest);
            if (g && (g->pos.x < 0 || g->pos.y < 0 || g->pos.x > sb.W || g->pos.y > sb.H)) env.fail("the teleport tool put a tank off the map");
        }
    }

    // ---- 3. staff commands: rank, limits, spam
    {
        Room room(M_TDM2, 903u);
        room.setBots(0);
        env.wire(room);
        std::vector<Client*> kicked;
        Room::kickClient = [&](Client& c) { kicked.push_back(&c); };
        Room::kickAddr = [&](const std::string&) { return 1; };
        Client mo, ad, p1, p2, p3;
        mo.addr = "10.2.0.1"; ad.addr = "10.2.0.2"; p1.addr = "10.2.0.3"; p2.addr = "10.2.0.3"; p3.addr = "10.2.0.4";
        env.join(room, mo, "Mod");
        env.join(room, ad, "Adm");
        env.join(room, p1, "Spam");
        env.join(room, p2, "Spam2");
        env.join(room, p3, "Other");
        auto run = [&](int n) { for (int i = 0; i < n; i++) room.tick(); };
        auto say = [&](Client& c, const std::string& text) { env.sendRaw(room, c, std::string(1, '\x9') + text); run(61); };
        env.sendRaw(room, mo, std::string(1, '\5') + "modtoken-12345");
        run(31);
        env.sendRaw(room, ad, std::string(1, '\5') + "admintoken-123");
        run(31);
        say(mo, "$kick Adm");
        if (!kicked.empty()) env.fail("a moderator kicked an admin");
        say(mo, "$ban Other 99999999");
        int left = 0;
        if (!mod::banned("10.2.0.4", &left) || left > 24 * 60) env.fail("a moderator's ban is a day at most");
        mod::clearBans();
        env.inbox[&ad].clear();
        say(ad, "$ban Other -5");
        if (mod::banned("10.2.0.4", &left) || !env.has(ad, "Say how long")) env.fail("a ban for a negative time is refused (never a permanent one)");
        mod::clearBans();
        // commands are held to chat's pace: twenty at once get at most three through
        env.inbox[&mo].clear();
        for (int i = 0; i < 20; i++) env.sendRaw(room, mo, std::string(1, '\x9') + "$role");
        if (env.occurrences(mo, "You are a moderator") > 3) env.fail("staff commands are not rate-limited");
        run(200);
        // report spam: two tabs from one address, each reporting as fast as it may, for five minutes
        reportFiles = countReports();
        for (int i = 0; i < 300 * TICK_RATE / 61; i++) {
            env.sendRaw(room, p1, std::string(1, '\x9') + "$report spam " + std::to_string(i));
            env.sendRaw(room, p2, std::string(1, '\x9') + "$report spam " + std::to_string(i));
            run(61);
        }
        const int made = countReports() - reportFiles;
        if (made > 3) env.fail("one address filled the disk with reports (" + std::to_string(made) + " in five minutes)");
        // names: the filter, and what a $ or a quote in a name does to a command or the JSON
        Client q;
        q.addr = "10.2.0.9";
        env.join(room, q, "Sh1t\"$kick");
        run(3);
        if (q.name.find("Sh1t") != std::string::npos) env.fail("a name goes through the filter");
        Room::kickClient = nullptr;
        Room::kickAddr = nullptr;
    }

    // ---- 4. satellites: spawn protection, walls, an enemy base, a wormhole
    auto levelUp = [&](Room& room, Client& c) {  // hold the level-up key until level 45 (free levels)
        for (int k = 0; k < 100; k++) { env.input(room, c, {300, 0}, 64); room.tick(); }
    };
    {
        // spawn-protected: its satellites hurt nothing
        Room room(M_FFA, 904u);
        TestEnv::mute(room);
        room.setBots(0);
        Client w, v;
        env.join(room, w, "Whirl");
        env.join(room, v, "Victim");
        for (int k = 0; k < 2; k++) room.tick();
        Entity* wt = env.tankOf(room, w);
        if (wt) wt->tank->invuln = 1 << 20;  // (it stays spawn-protected while it levels up)
        levelUp(room, w);
        env.become(room, w, {"Whirlwind"});
        wt = env.tankOf(room, w);
        if (!wt || TANKS[size_t(wt->tank->def)].name != "Whirlwind") env.fail("set-up: the tank became a Whirlwind");
        Entity* vt = env.tankOf(room, v);
        if (wt && vt) {
            vt->pos = wt->pos + Vec2{60, 0};
            vt->tank->invuln = 0;
            vt->tank->stirred = true;
            const float hp0 = vt->hp;
            const uint32_t vid = vt->id;
            for (int k = 0; k < 120 && vt; k++) {
                env.input(room, w, {300, 0}, 0);
                vt->pos = wt->pos + Vec2{60, 0};
                room.tick();
                vt = env.entity(room, vid);
            }
            wt = env.tankOf(room, w);
            if (!wt || !vt || (wt->tank->invuln > 0 && vt->hp < hp0)) env.fail("a spawn-protected tank's satellites did damage");
            // once it has fired, its satellites hurt an enemy on their circle
            wt->tank->invuln = 0;
            wt->tank->stirred = true;
            const float hp1 = vt->hp;
            const uint32_t victim = vt->id;
            bool hurt = false;
            for (int k = 0; k < 90 && !hurt; k++) {
                env.input(room, w, {300, 0}, 0);
                wt = env.tankOf(room, w);
                vt = env.entity(room, victim);  // (looked up afresh: the satellites may destroy it)
                if (!wt || !vt || vt->hp <= 0) { hurt = vt == nullptr || vt->hp <= 0; break; }
                vt->pos = wt->pos + Vec2{2.6f * wt->size, 0};
                vt->vel = {};
                vt->tank->lastHurt = room.tickNo;  // (no regeneration in between)
                room.tick();
                vt = env.entity(room, victim);
                hurt = !vt || vt->hp < hp1 * 0.9f;
            }
            if (!hurt) env.fail("satellites hurt an enemy on their circle");
        }
    }
    {
        // a maze: the satellites stay on the open side of the walls (they never pass through one)
        Room room(M_MAZE, 905u);
        TestEnv::mute(room);
        room.setBots(0);
        Client w;
        env.join(room, w, "Whirl");
        room.tick();
        levelUp(room, w);
        env.become(room, w, {"Whirlwind", "Tornado", "Mega Tornado"});
        if (!env.tankOf(room, w) || TANKS[size_t(env.tankOf(room, w)->tank->def)].name != "Mega Tornado") env.fail("set-up: a Mega Tornado in the maze");
        int inWall = 0, satTicks = 0;
        for (int k = 0; k < 900; k++) {
            env.input(room, w, {300, 0}, uint32_t(k / 90 % 16) | (k % 200 < 100 ? 16u : 32u));
            room.tick();
            Entity* t = env.tankOf(room, w);
            if (!t) { if (k % 60 == 0) env.spawn(room, w, "Whirl"); continue; }
            for (Entity* e : room.ents)
                if (!e->dead && e->orbit > 0 && e->owner == t->id) {
                    satTicks++;
                    const int cx = int(e->pos.x / room.gridCell()), cy = int(e->pos.y / room.gridCell());
                    if (room.gridWall(cx, cy) && !room.spotOpen(e->pos, 1)) inWall++;
                }
        }
        if (inWall > 5) env.fail("satellites go through maze walls (" + std::to_string(inWall) + " ticks inside one)");
        if (satTicks < 1000) env.fail("set-up: the maze tank had satellites out");
        sane(room, "satellites in a maze");
    }
    {
        // a portal map: the satellites go through a wormhole with their tank, and never sit in another part
        Room room(Variant(M_FFA, false, true), 906u);
        TestEnv::mute(room);
        room.setBots(0);
        Client w;
        env.join(room, w, "Whirl");
        room.tick();
        levelUp(room, w);
        env.become(room, w, {"Whirlwind", "Hurricane", "Tempest"});
        int strays = 0, warps0 = room.statWarps;
        for (int k = 0; k < 3000 && room.statWarps == warps0; k++) {
            Entity* t = env.tankOf(room, w);
            if (!t) { if (k % 60 == 0) env.spawn(room, w, "Whirl"); room.tick(); continue; }
            Vec2 goal = t->pos;
            for (const auto& h : room.wormholes())
                if (h.open(room.tickNo) && room.quadrantOf(h.pos) == room.quadrantOf(t->pos)) goal = h.pos;
            const Vec2 d = goal - t->pos;
            const uint32_t keys = (d.y < -20 ? 1u : 0u) | (d.y > 20 ? 2u : 0u) | (d.x < -20 ? 4u : 0u) | (d.x > 20 ? 8u : 0u);
            env.input(room, w, {300, 0}, keys);
            room.tick();
        }
        if (room.statWarps == warps0) env.fail("the satellite tank found no wormhole to go through");
        for (int k = 0; k < 90; k++) {
            env.input(room, w, {300, 0}, 0);
            room.tick();
        }
        Entity* t = env.tankOf(room, w);
        int sats = 0;
        for (Entity* e : room.ents)
            if (t && !e->dead && e->orbit > 0 && e->owner == t->id) {
                sats++;
                if (room.quadrantOf(e->pos) != room.quadrantOf(t->pos)) strays++;
            }
        if (sats < 5) env.fail("set-up: the Tempest had its satellites after the wormhole (" + std::to_string(sats) + ")");
        if (strays) env.fail("satellites were left behind in another part of a portal map (" + std::to_string(strays) + ")");
    }

    // ---- 5. vanish: an enemy is not sent the tank, a team-mate is
    {
        Room room(M_TDM2, 907u);
        room.setBots(0);
        room.devCode = "selftest-dev";
        std::map<Client*, std::string> last;
        room.send = [&](Client& c, const std::string& d, bool binary) { if (binary) last[&c] = d; };
        Client dv, foe;
        env.join(room, dv, "Dv");
        env.join(room, foe, "Foe");
        env.sendRaw(room, dv, std::string(1, '\5') + "selftest-dev");
        room.tick();
        Entity* d = env.tankOf(room, dv);
        Entity* f = env.tankOf(room, foe);
        if (d && f && d->team != f->team) {
            f->pos = d->pos + Vec2{200, 0};
            env.sand(room, dv, 14, 0, 0, {0, 0});
            const uint32_t did = d->id;
            for (int k = 0; k < 5 && d && f; k++) {
                f->pos = d->pos + Vec2{200, 0};
                room.tick();
                d = env.tankOf(room, dv);
                f = env.tankOf(room, foe);
            }
            if (!d || d->id != did) env.fail("vanish: set-up");
            else if (snapTags(last[&foe]).count(d->id)) env.fail("a vanished tank is still sent to an enemy");
            bool seen = false;
            for (int k = 0; k < 20 && d && f; k++) {  // polygons bump into it, one after the other
                for (Entity* e : room.ents)
                    if (!e->dead && e->kind == K_FOOD) { e->pos = d->pos; break; }
                d->tank->invuln = 0;
                d->hp = d->maxHp;
                f->pos = d->pos + Vec2{200, 0};
                room.tick();
                d = env.tankOf(room, dv);
                f = env.tankOf(room, foe);
                seen = seen || (d && snapTags(last[&foe]).count(d->id));
            }
            if (!d || d->hp >= d->maxHp || seen) env.fail("a vanished tank stays hidden when something hits it");
            if (d && !snapTags(last[&dv]).count(d->id)) env.fail("a vanished tank disappears for its own player");
        } else {
            env.fail("vanish: the two tanks were not set up on opposite teams");
        }
    }

    // ---- 6. quiet polygons in every version of every mode: what the client builds is what is there
    {
        int compared = 0, mismatches = 0, unreadable = 0;
        for (const auto& slot : parseSlots(DEFAULT_SLOTS))
            for (const Variant& v : slot) {
                Room room(v, 908u + uint32_t(v.mode) * 17u + (v.maze ? 3u : 0u) + (v.portal ? 5u : 0u));
                std::string packet;
                Client c;
                room.send = [&](Client& to, const std::string& d, bool binary) { if (binary && &to == &c) packet = d; };
                room.addClient(&c);
                SnapView view;
                Rng rng(77);
                for (int t = 0; t < 700; t++) {
                    if (!c.tankId && t % 45 == 10) env.spawn(room, c, "Q");
                    if (t % 9 == 0) env.input(room, c, {rng.range(-400, 400), rng.range(-400, 400)}, uint32_t(rng.irange(0, 15)) | 16u | 64u);
                    if (t == 350) room.closeArena("");
                    packet.clear();
                    room.tick();
                    if (packet.empty()) continue;
                    if (!applySnapshot(packet, view)) { unreadable++; break; }
                    SnapView truth;
                    applySnapshot(room.fullSnapshot(c), truth);
                    compared++;
                    bool same = truth.head == view.head && truth.ents.size() == view.ents.size();
                    for (auto a = truth.ents.begin(), b = view.ents.begin(); same && a != truth.ents.end(); ++a, ++b)
                        same = a->first == b->first && a->second.same(b->second, b->second.keptSeq == view.seq);
                    if (!same) { mismatches++; break; }
                }
            }
        if (unreadable || mismatches) env.fail("quiet polygons: " + std::to_string(unreadable) + " versions sent a snapshot the client could not read, " +
                                               std::to_string(mismatches) + " left the client with something that is not there");
        if (compared < 1000) env.fail("quiet polygons: too few snapshots compared");
    }

    mod::clearTokens();
    mod::clearBans();
    mod::setLogDir("logs");
    mod::setBanFile("bans.txt");
    mod::setQuiet(false);
    fs::remove_all(tmp, ec);
    std::printf("exploits: %s (random packets for the code box, chat, team chat and the tools as a player and a developer; the tools and the remove\n"
                "           tool's limits; staff rank, ban limits, command pace, report spam, a name with a $ and a quote; satellites and spawn\n"
                "           protection, maze walls, wormholes; vanish in the snapshots; quiet polygons in all 46 versions)\n",
                env.ok() ? "ok" : "FAILED");
    return env.bad;
}

// Free score pays nothing to farm, a hidden tank is not given away by the bounty marker or the
// camera, and a name two players share is no target for a staff command.
static int testHardening() {
    TestEnv env("HARDENING TEST FAILED");
    Room::devGuardClear();
    Room::devQuiet = true;
    // A kill landed by `killer` on `victim`, as if it had shot the victim down: what the killer was paid.
    auto shootDown = [](Room& room, Client& victim, Client& killer) {
        Entity* v = TestEnv::tankOf(room, victim);
        Entity* k = TestEnv::tankOf(room, killer);
        if (!v || !k) return -1.0;
        const double before = k->tank->score;
        v->tank->invuln = 0;
        v->hits.clear();
        v->hits.push_back({k->id, v->maxHp, room.tickNo});
        v->lastHitBy = k->id;
        v->lastHitTeam = k->team;
        v->lastHitTick = room.tickNo;
        v->hp = 0;
        room.tick();
        return k->tank->score - before;
    };
    int farmRounds = 0;
    double farmed = 0, paid = 0;
    // --- a second tab that levels up for free, shot down by the first, again and again
    {
        Room room(M_FFA, 811u);
        room.setBots(0);
        room.bossEvery = 0;
        TestEnv::mute(room);
        Client main, alt, dev;
        main.addr = alt.addr = "10.8.0.1";
        dev.addr = "10.8.0.2";
        env.join(room, main, "Main");
        env.join(room, alt, "Alt");
        room.tick();
        env.clearFood(room);
        bool levelled = true, keptSplit = true;
        for (int round = 0; round < 3; round++) {
            if (!alt.tankId) {
                env.spawn(room, alt, "Alt");
                room.tick();
                const Entity* again = env.tankOf(room, alt);
                keptSplit = keptSplit && again && again->tank->score > 0 && std::abs(again->tank->freeScore - again->tank->score) < 1;
            }
            for (int t = 0; t < 120; t++) {
                env.input(room, alt, {100, 0}, 64 | 1);  // the level-up key, and a step to end the spawn protection
                room.tick();
            }
            const Entity* ea = env.tankOf(room, alt);
            levelled = levelled && ea && ea->tank->level == MAX_LEVEL && std::abs(ea->tank->freeScore - ea->tank->score) < 1 &&
                       Room::earnedScore(*ea->tank) < 1;
            farmed += shootDown(room, alt, main);
            farmRounds++;
        }
        if (!levelled) env.fail("the level-up key's levels are free score, and so is what a free tank carries into its next life");
        if (!keptSplit) env.fail("a tank that carries free score over starts its next life with it still free");
        if (farmed < 0 || farmed > farmRounds * 20.0 + 1) env.fail("shooting down a tank whose score is all free pays the least reward (20), not half its score");
        // Score earned the ordinary way is paid as before: half of it, up to 12,000.
        env.spawn(room, alt, "Alt");
        room.tick();
        if (Entity* ea = env.tankOf(room, alt)) {
            for (int t = 0; t < 120; t++) {
                env.input(room, alt, {100, 0}, 64 | 1);
                room.tick();
            }
            ea->tank->score += 10000;  // (earned: not counted in freeScore)
            const double free = ea->tank->freeScore, total = ea->tank->score;
            paid = shootDown(room, alt, main);
            if (std::abs(paid - 5000) > 1) env.fail("an earned score is paid as before: half of it");
            const double wantFree = std::min(std::floor(total * 0.33), levelScore(30)) * free / total;
            if (std::abs(alt.keepScore - std::min(std::floor(total * 0.33), levelScore(30))) > 1 || std::abs(alt.keepFree - wantFree) > 1)
                env.fail("what a tank carries over keeps the share of it that was free");
        }
        // A developer's level 45 and a level that is set are free too.
        room.devCode = "hardening-dev-code";
        room.addClient(&dev);
        TestEnv::sendRaw(room, dev, std::string(1, char(5)) + "hardening-dev-code");
        env.spawn(room, dev, "Dev");
        room.tick();
        const Entity* ed = env.tankOf(room, dev);
        if (!dev.dev || !ed || Room::earnedScore(*ed->tank) > 1) env.fail("a developer's level 45 is free score");
        for (Client* c : {&main, &alt, &dev}) room.removeClient(c);
    }
    {   // the Sandbox's level and $level set a level: free
        Room box(M_SANDBOX, 812u);
        TestEnv::mute(box);
        Client s;
        env.join(box, s, "Setter");
        box.tick();
        TestEnv::sand(box, s, 5, 30, 0, {0, 0});
        const Entity* es = env.tankOf(box, s);
        if (!es || es->tank->level != 30 || Room::earnedScore(*es->tank) > 1) env.fail("a level set in the Sandbox is free score");
        box.removeClient(&s);
    }
    // --- the bounty goes by earned score, and its marker gives no hidden tank away
    bool noFreeLeader = false, earnedLeader = false, fadedHidden = false, vanishedHidden = false, seenAgain = false, cameraHeld = false;
    {
        Room::mutationDefault = 0;
        Room room(M_FFA, 813u);
        Room::mutationDefault = 100;
        room.setBots(0);
        room.bossEvery = 0;
        room.devCode = "hardening-dev-code";
        env.wire(room);
        Client a, b, d;
        a.addr = "10.8.1.1";
        b.addr = "10.8.1.2";
        d.addr = "10.8.1.3";
        env.join(room, a, "Ann");
        env.join(room, b, "Bea");
        room.addClient(&d);
        TestEnv::sendRaw(room, d, std::string(1, char(5)) + "hardening-dev-code");
        env.spawn(room, d, "Shade");
        room.tick();
        env.clearFood(room);
        for (int t = 0; t < 140; t++) {  // Ann and Bea level up for free: lots of score, none earned
            env.input(room, a, {100, 0}, 64 | 1);
            env.input(room, b, {100, 0}, 64 | 1);
            room.tick();
        }
        auto lastLead = [&](Client& who) {
            const std::string& in = env.inbox[&who];
            const size_t at = in.rfind("\"lead\":[");
            return at == std::string::npos ? std::string() : in.substr(at + 8, in.find(']', at) - at - 8);
        };
        env.inbox.clear();
        for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
        noFreeLeader = lastLead(a).empty();
        Entity* ed = env.tankOf(room, d);
        if (ed) {
            ed->tank->score += 12000;  // earned
            TestEnv::upgrade(room, d, tankIndex("Stalker"));
            ed->pos = {1200, 1200};
            ed->vel = {};
            ed->tank->invuln = 0;
            env.inbox.clear();
            env.input(room, d, {100, 0}, 0);  // still, not firing: it fades
            for (int t = 0; t < 3 * TICK_RATE; t++) room.tick();
            const std::string faded = lastLead(a);
            earnedLeader = !faded.empty() && faded.find("," + std::to_string(ed->id) + ",") != std::string::npos;
            fadedHidden = ed->tank->alpha < 0.02f && faded.rfind("-1,-1,", 0) == 0;
            // It shoots: seen again, marked again.
            env.inbox.clear();
            env.input(room, d, {100, 0}, 16);
            for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
            const std::string seen = lastLead(a);
            seenAgain = !seen.empty() && seen.rfind("-1,", 0) != 0;
            // Vanish (a developer's tool): hidden however it moves and shoots.
            TestEnv::sand(room, d, 14, 0, 0, {0, 0});
            env.inbox.clear();
            for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
            vanishedHidden = lastLead(a).rfind("-1,-1,", 0) == 0;
            // Bea is shot down by the vanished tank: her camera must not follow it (its place is in every snapshot's header).
            Entity* eb = env.tankOf(room, b);
            if (eb) {
                eb->tank->invuln = 0;
                eb->hits.clear();
                eb->hits.push_back({ed->id, eb->maxHp, room.tickNo});
                eb->lastHitBy = ed->id;
                eb->lastHitTeam = ed->team;
                eb->lastHitTick = room.tickNo;
                eb->hp = 0;
                const Vec2 far = {4000, 4000};
                eb->pos = far;
                room.tick();
                for (int t = 0; t < 30; t++) room.tick();
                cameraHeld = b.tankId == 0 && b.spectate != ed->id && (b.cam - ed->pos).len() > 1000;
            }
        }
        for (Client* c : {&a, &b, &d}) room.removeClient(c);
    }
    if (!noFreeLeader) env.fail("score that cost nothing makes nobody the leader: no bounty on free levels");
    if (!earnedLeader) env.fail("the leader is the tank that earned the most");
    if (!fadedHidden) env.fail("an invisible leader's bounty marker gives no place (-1, -1)");
    if (!seenAgain) env.fail("a leader that shows itself is marked again");
    if (!vanishedHidden) env.fail("a vanished leader's bounty marker gives no place");
    if (!cameraHeld) env.fail("the camera of a tank's victim does not follow it while it is hidden");
    // --- a name two players share is no target: staff are asked for the number
    bool asked = false, spared = false, byNumber = false;
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path tmp = testFolder("polyrift-hardening");
        mod::setLogDir((tmp / "logs").string());
        mod::setQuiet(true);
        Room room(M_FFA, 814u);
        room.setBots(0);
        env.wire(room);
        Client staff, bob1, bob2;
        staff.addr = "10.8.2.1";
        bob1.addr = "10.8.2.2";
        bob2.addr = "10.8.2.3";
        env.join(room, bob1, "Bob");
        env.join(room, bob2, "bob");
        env.join(room, staff, "Mod");
        staff.role = mod::R_MODERATOR;
        room.tick();
        TestEnv::sendRaw(room, staff, std::string(1, char(9)) + "$kick Bob");
        asked = env.has(staff, "2 players are called Bob (#" + std::to_string(bob1.uid) + ", #" + std::to_string(bob2.uid) + ")");
        spared = !env.has(bob1, "\"t\":\"kicked\"") && !env.has(bob2, "\"t\":\"kicked\"");
        for (int t = 0; t < 3 * TICK_RATE; t++) room.tick();  // (the chat allowance refills)
        TestEnv::sendRaw(room, staff, std::string(1, char(9)) + "$kick #" + std::to_string(bob2.uid));
        byNumber = env.has(bob2, "\"t\":\"kicked\"") && !env.has(bob1, "\"t\":\"kicked\"");
        for (Client* c : {&staff, &bob1, &bob2}) room.removeClient(c);
        fs::remove_all(tmp, ec);
    }
    if (!asked || !spared) env.fail("$kick with a name two players share acts on nobody and lists their numbers");
    if (!byNumber) env.fail("...and $kick #number then acts on the one meant");
    Room::devGuardClear();
    Room::devQuiet = false;
    if (env.ok())
        std::printf("hardening: ok (%d free tanks shot down paid %.0f, an earned 10000 paid %.0f; free score carried over stays free; a developer's "
                    "and a set level are free; the bounty by earned score; no place for an invisible or vanished leader; a victim's "
                    "camera does not follow a hidden tank; a name two players share is no target)\n",
                    farmRounds, farmed, paid);
    return env.bad;
}

// --- fair ends ---------------------------------------------------------------------------------------
// Two tanks (or two Motherships) that destroy each other in the same tick, a Tag game that runs out of time with the biggest teams level, the
// bounty while the arena closes, a Siege respawn wave into a full arena, Acid whose owner has taken a seat, and Play after
// a lost Boss Rush.
static int testFairEnds() {
    TestEnv env("FAIR ENDS TEST FAILED");
    auto quiet = [](Room& room) { room.setBots(0); room.bossEvery = 0; };
    // --- both tanks fall in the same tick: both kills count, whichever of the two is cleared away first
    for (Mode m : {M_TAG, M_FFA}) {
        Room room(m, 1901u);
        env.wire(room);
        quiet(room);
        Client ann, bea;
        env.join(room, ann, "Ann");
        env.join(room, bea, "Bea");
        room.tick();
        TestEnv::clearFood(room);
        Entity *a = env.tankOf(room, ann), *b = env.tankOf(room, bea);
        if (!a || !b || a->team == b->team) { env.fail("set-up: two tanks that are not on one team"); return env.bad; }
        const int ta = ann.team, tb = bea.team;
        for (Entity* e : {a, b}) { e->tank->invuln = 0; e->tank->score = 6000; }
        room.hurtFor(*a, 1e6f, b);
        room.hurtFor(*b, 1e6f, a);
        const int kills = room.statKills;
        env.inbox.clear();
        room.tick();
        if (room.statKills != kills + 2) env.fail("two tanks that destroy each other in one tick both get the kill");
        if (!env.has(ann, "\"killer\":\"Bea\"") || !env.has(bea, "\"killer\":\"Ann\"")) env.fail("...and both death screens name the other one");
        if (m == M_TAG && (ann.team != tb || bea.team != ta)) env.fail("...and in Tag both change sides");
        // Each carries over a third of its own score and of what the other one paid (half of 6,000 earned, and more for the second).
        if (ann.keepScore < 2970 - 1 || bea.keepScore < 2970 - 1) env.fail("...and the reward counts towards what both carry over");
        for (int t = 0; t < 5; t++) room.tick();
        room.removeClient(&ann);
        room.removeClient(&bea);
    }
    // --- Tag: time is up. The biggest team wins; with two teams level at the top nobody does
    for (bool level : {true, false}) {
        env.inbox.clear();
        Room room(M_TAG, 1902u);
        env.wire(room);
        quiet(room);
        room.closeEvery = 5 * TICK_RATE;
        Client c[5];
        const int players = level ? 4 : 5;  // four players make one tank on every team, a fifth makes one team bigger
        for (int i = 0; i < players; i++) env.join(room, c[i], "P" + std::to_string(i));
        for (int t = 0; t < 6 * TICK_RATE; t++) room.tick();
        if (room.statWins != 1) env.fail("a Tag game is over when its time is up");
        if (level && (!env.has(c[0], "\"text\":\"DRAW\"") || env.has(c[0], "HAS WON"))) env.fail("Tag: with the biggest teams level when time is up it is a draw");
        if (!level && (env.has(c[0], "DRAW") || !env.has(c[0], "BLUE HAS WON THE GAME!") || c[4].team != 0)) env.fail("Tag: the biggest team wins when time is up");
        for (int i = 0; i < players; i++) room.removeClient(&c[i]);
    }
    // --- Mothership: the one that falls loses; both in the same tick make a draw
    for (int fall : {0, 1, 2}) {  // Blue's, Green's, both
        env.inbox.clear();
        Room room(M_MOTHER, 1907u);
        env.wire(room);
        quiet(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_TANK && e->tank->role == R_MOTHER && (fall == 2 || e->team == fall)) e->hp = 0;
        room.tick();
        const char* const want = fall == 0 ? "GREEN HAS WON THE GAME!" : fall == 1 ? "BLUE HAS WON THE GAME!" : "DRAW";
        if (room.statWins != 1 || !env.has(ann, std::string("\"text\":\"") + want) || (fall == 2 && env.has(ann, "HAS WON"))) env.fail(std::string("a destroyed Mothership decides the game (") + want + ")");
        room.removeClient(&ann);
    }
    // --- the bounty: none is shown or paid once the arena is closing
    {
        env.inbox.clear();
        Room room(M_FFA, 1903u);
        env.wire(room);
        quiet(room);
        Client c[3];
        for (Client& x : c) env.join(room, x, "P");
        room.tick();
        if (Entity* e = env.tankOf(room, c[0])) e->tank->score = 20000;
        for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
        if (!env.has(c[1], "\"lead\":")) env.fail("set-up: there is a leader with a bounty");
        room.closeArena("");
        env.inbox.clear();
        for (int t = 0; t < TICK_RATE + 1; t++) room.tick();
        if (env.has(c[1], "\"lead\":")) env.fail("a closing arena has no bounty on anybody");
        Entity *lead = env.tankOf(room, c[0]), *by = env.tankOf(room, c[1]);
        if (!lead || !by) env.fail("set-up: the leader is still there");
        else {
            lead->tank->invuln = 0;
            room.hurtFor(*lead, 1e6f, by);
            room.tick();
            if (room.statBounties != 0) env.fail("a closing arena pays no bounty");
        }
        for (Client& x : c) room.removeClient(&x);
    }
    // ...nor from the moment the game is decided
    {
        Room room(M_MOTHER, 1904u);
        env.wire(room);
        quiet(room);
        Client c[3];
        for (Client& x : c) env.join(room, x, "P");
        room.tick();
        Client& foe = c[1].team != c[0].team ? c[1] : c[2];
        if (Entity* e = env.tankOf(room, c[0])) e->tank->score = 20000;
        for (int t = 0; t < 2 * TICK_RATE || room.tickNo % TICK_RATE != 1; t++) room.tick();
        for (Entity* e : room.ents)
            if (e->kind == K_TANK && e->tank->role == R_MOTHER && e->team == foe.team) e->hp = 0;
        room.tick();
        Entity *lead = env.tankOf(room, c[0]), *by = env.tankOf(room, foe);
        if (!lead || !by || room.statWins != 1) env.fail("set-up: a Mothership has fallen, and the leader is still there");
        else {
            lead->tank->invuln = 0;
            room.hurtFor(*lead, 1e6f, by);
            room.tick();
            if (room.statBounties != 0) env.fail("a game that is decided pays no bounty");
        }
        for (Client& x : c) room.removeClient(&x);
    }
    // --- Siege respawn waves: the wave comes, but the arena has filled up meanwhile. The player is told
    {
        env.inbox.clear();
        Room room(M_SIEGE, 1904u);
        env.wire(room);
        quiet(room);
        room.siegeWave = 8;
        Client ann, bob, cal;
        env.join(room, ann, "Ann");
        env.join(room, bob, "Bob");
        for (int t = 0; t < 5; t++) room.tick();
        Client& blue = ann.team == 0 ? ann : bob;
        if (Entity* e = env.tankOf(room, blue)) { e->tank->invuln = 0; e->hp = 0; }
        room.tick();
        env.spawn(room, blue, "Blue");
        if (blue.tankId || !blue.waveWait) env.fail("set-up: an attacker waits for the wave");
        room.maxPlayers = 1;
        for (int t = 0; t < 9 * TICK_RATE; t++) room.tick();
        if (blue.tankId || blue.waveWait) env.fail("set-up: the wave has come and there is no room");
        if (!env.has(blue, "{\"t\":\"full\"}")) env.fail("an attacker the wave has no room for is told that the arena is full");
        room.removeClient(&ann);
        room.removeClient(&bob);
    }
    // --- Acid goes on earning for a player who has taken a dominator's seat since
    {
        env.inbox.clear();
        Room room(M_DOM, 1905u);
        env.wire(room);
        quiet(room);
        Client ann, bob, cal;
        env.join(room, ann, "Ann");
        env.join(room, bob, "Bob");
        env.join(room, cal, "Cal");
        room.tick();
        Entity *a = env.tankOf(room, ann), *b = env.tankOf(room, bob), *c = env.tankOf(room, cal), *dom = room.entity(room.domEnt(0));
        if (!a || !b || !c || !dom || a->team == b->team || c->team != a->team) { env.fail("set-up: two against one, and a dominator"); return env.bad; }
        dom->team = a->team;
        a->pos = dom->pos + Vec2{dom->size + 80, 0};
        b->tank->invuln = 0;
        const uint32_t was = a->id;
        room.applyFx(*b, ST_ACID, 0.11f, 3.5f, 1, 0, 0, a);
        env.sendOp(room, ann, 6);
        if (!ann.inDom) env.fail("set-up: Ann takes the seat");
        b->hits.clear();
        room.hurtFor(*b, 10, c);
        if (hitBy(*b, was) < 1) env.fail("the extra damage of Acid is its owner's from a seat too");
        for (Client* x : {&ann, &bob, &cal}) room.removeClient(x);
    }
    // --- Boss Rush: from the last sanctuary's fall to the new game nobody comes in, the seconds after the defeat included
    {
        env.inbox.clear();
        Room room(M_RUSH, 1906u);
        env.wire(room);
        quiet(room);
        Client ann;
        room.addClient(&ann);
        for (int t = 0; t < 14 * TICK_RATE && room.wave() < 1; t++) room.tick();
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_TANK && e->tank->role == R_SANCT) e->hp = 0;
        for (int t = 0; t < 40 * TICK_RATE && !env.has(ann, "DEFEAT"); t++) room.tick();
        if (!env.has(ann, "DEFEAT") || room.closing()) env.fail("set-up: the defeat is announced, and the arena is not closed yet");
        env.spawn(room, ann, "Ann");
        if (ann.tankId || !env.has(ann, "{\"t\":\"closed\"}")) env.fail("nobody spawns in a Boss Rush that has been lost");
        room.removeClient(&ann);
    }
    // --- polygons at rest: one that grows, or comes with a group, does not stay inside a wall or another polygon
    {
        const double odds = Room::mutationDefault;
        Room::mutationDefault = 20000;  // mutated polygons grow twenty times as fast
        for (Mode m : {M_FFA, M_MAZE}) {
            Room room(m, 1908u);
            quiet(room);
            env.mute(room);
            Client ann;
            room.addClient(&ann);
            for (int t = 0; t < 240 * TICK_RATE; t++) room.tick();
            std::map<uint32_t, Vec2> was;
            for (Entity* e : room.ents)
                if (!e->dead && e->kind == K_FOOD && !e->crasher) was[e->id] = e->pos;
            for (int t = 0; t < TICK_RATE; t++) room.tick();
            std::vector<Entity*> still;  // the ones that have not moved for a second
            for (Entity* e : room.ents) {
                const auto it = was.find(e->id);
                if (!e->dead && it != was.end() && (e->pos - it->second).len2() == 0) still.push_back(e);
            }
            int inWall = 0, inside = 0;
            for (size_t i = 0; i < still.size(); i++) {
                const Entity& a = *still[i];
                bool reaches = false;  // (its rim, not its square: a round one may rest against a corner)
                for (int k = 0; k < 32; k++) {
                    const Vec2 p = a.pos + fromAngle(k * TAU / 32) * (a.size - 2);
                    reaches |= !room.spotOpen({std::clamp(p.x, 0.f, room.W), std::clamp(p.y, 0.f, room.H)}, 0);  // (it may hang over the edge of the map)
                }
                inWall += reaches ? 1 : 0;
                for (size_t j = i + 1; j < still.size(); j++)
                    if ((a.pos - still[j]->pos).len() < a.size + still[j]->size - 2) inside++;
            }
            if (room.statEvolved < 20 || still.size() < 20) env.fail("set-up: polygons have grown, and most of them are at rest");
            if (inWall || inside) env.fail("no polygon rests in a wall or in another polygon (" + room.key + ": " + std::to_string(inWall) + " and " + std::to_string(inside) + ")");
            room.removeClient(&ann);
        }
        Room::mutationDefault = odds;
        // ...nor do two that the Sandbox panel puts on the same spot
        Room room(M_SANDBOX, 1909u);
        quiet(room);
        env.mute(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        TestEnv::clearFood(room);
        if (Entity* a = env.tankOf(room, ann)) a->pos = {600, 600};
        for (int i = 0; i < 2; i++) {
            env.sand(room, ann, 1, F_PENTAGON, 0, {900, 900});  // (from the tank: at 1500, 1500)
            for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
        }
        std::vector<Entity*> two;
        for (Entity* e : room.ents)
            if (!e->dead && e->kind == K_FOOD && e->shape == F_PENTAGON && (e->pos - Vec2{1500, 1500}).len() < 300) two.push_back(e);
        if (two.size() != 2) env.fail("set-up: the Sandbox panel puts down two pentagons");
        else if ((two[0]->pos - two[1]->pos).len() < two[0]->size + two[1]->size - 2) env.fail("two polygons put on the same spot of the Sandbox do not stay inside each other");
        room.removeClient(&ann);
    }
    if (env.ok()) std::printf("fair ends: ok (two tanks that destroy each other in one tick, a draw in Tag and in Mothership, no bounty while the arena closes, a Siege wave into a full arena,\n"
                              "           Acid from a dominator's seat, Play after a lost Boss Rush, polygons at rest clear of walls and of each other)\n");
    return env.bad;
}

// --- plain rules -------------------------------------------------------------------------------------
// Rules that were played by but never checked on their own: winning Domination and Battle Royale, the place on the death
// screen, a dropped flag's way home, the enemy base, a Healer and itself; and what a fallen sanctuary had fired.
static int testPlainRules() {
    TestEnv env("PLAIN RULES TEST FAILED");
    auto quiet = [](Room& room) { room.setBots(0); room.bossEvery = 0; };
    auto noFood = [](Room& room) {  // (a crasher must not decide a test)
        for (Entity* e : room.ents)
            if (e->kind == K_FOOD) e->dead = true;
    };
    // --- Domination: whoever holds all four dominators has won, and not before the fourth
    for (Mode m : {M_DOM, M_MAZEDOM}) {
        env.inbox.clear();
        Room room(m, 2001u);
        env.wire(room);
        quiet(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        for (int i = 0; i < 4; i++) {
            Entity* dom = env.entity(room, room.domEnt(i));
            Entity* a = env.tankOf(room, ann);
            if (!dom || !a || dom->team != TEAM_FOOD) { env.fail("set-up: a tank and four neutral dominators"); break; }
            room.hurtFor(*dom, 1e6f, a);
            room.tick();
            if (dom->team != ann.team) env.fail("a neutral dominator goes to the team that finished it");
            if ((room.statWins > 0) != (i == 3)) env.fail("Domination is won with all four dominators, not with " + std::to_string(i + 1));
        }
        if (!env.has(ann, "HAS WON THE GAME")) env.fail("...and everybody is told");
        for (int t = 0; t < 7 * TICK_RATE; t++) room.tick();
        if (!room.closing()) env.fail("...and the arena closes");
        room.removeClient(&ann);
    }
    // --- Battle Royale: the place each tank got, and the last one alive wins
    {
        env.inbox.clear();
        Room room(M_BR, 2002u);
        env.wire(room);
        quiet(room);
        Client c[4];
        for (int i = 0; i < 4; i++) env.join(room, c[i], "P" + std::to_string(i + 1));
        for (int t = 0; t < 90 * TICK_RATE && !room.battleBegun(); t++) {
            noFood(room);
            room.tick();
        }
        for (int i = 0; i < 3; i++) {
            Entity *e = env.tankOf(room, c[i]), *last = env.tankOf(room, c[3]);
            if (!room.battleBegun() || !e || !last) { env.fail("set-up: a battle of four"); break; }
            if (room.statWins) env.fail("a battle goes on while two tanks are left");
            e->tank->invuln = 0;
            room.hurtFor(*e, 1e6f, last);
            room.tick();
            const std::string place = "You placed " + std::to_string(4 - i) + " of 4";
            if (!env.has(c[i], place)) env.fail("the death screen of a battle gives the place (" + place + ")");
        }
        room.tick();
        if (room.statWins != 1 || !env.has(c[0], "P4 WINS THE BATTLE ROYALE")) env.fail("the last tank alive wins the Battle Royale");
        for (Client& x : c) room.removeClient(&x);
    }
    // --- Capture the Flag: a dropped flag lies there for CTF_RETURN seconds, then goes home by itself
    {
        Room room(M_CTF, 2003u);
        env.wire(room);
        quiet(room);
        Client ann, ben;
        env.join(room, ann, "Ann");
        env.join(room, ben, "Ben");
        room.tick();
        Entity *a = env.tankOf(room, ann), *b = env.tankOf(room, ben);
        if (!a || !b || a->team == b->team) { env.fail("set-up: one tank on each side"); return env.bad; }
        const Vec2 home = room.flagAt(b->team), lies{room.W / 2, room.H / 2};
        a->tank->invuln = b->tank->invuln = 0;
        b->pos = {room.W / 2, 60};
        a->pos = home;
        a->vel = {};
        room.tick();
        noFood(room);
        a->pos = lies;
        a->vel = {};
        room.tick();
        a->hp = 0;
        for (int t = 0; t < (CTF_RETURN - 1) * TICK_RATE; t++) room.tick();
        if ((room.flagAt(b->team) - lies).len() > 60) env.fail("a dropped flag lies where its carrier fell");
        for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
        if ((room.flagAt(b->team) - home).len() > 1) env.fail("a dropped flag goes home by itself after " + std::to_string(CTF_RETURN) + " seconds");
        room.removeClient(&ann);
        room.removeClient(&ben);
    }
    // --- an enemy base burns whoever comes in, its own team it does not
    for (bool enemy : {true, false}) {
        env.inbox.clear();
        Room room(M_TDM2, 2004u);
        env.wire(room);
        quiet(room);
        Client ann;
        env.join(room, ann, "Ann");
        room.tick();
        Entity* a = env.tankOf(room, ann);
        if (!a) { env.fail("set-up: a tank"); return env.bad; }
        const Vec2 own = a->pos;  // (it spawns in its base, and the other one is its mirror image)
        for (Entity* e : room.ents)  // the fire alone, without the base's guard
            if (e->kind == K_TANK && e->tank->role == R_PROTECTOR) e->dead = true;
        for (int t = 0; t < 4 * TICK_RATE && (a = env.tankOf(room, ann)); t++) {
            noFood(room);
            a->tank->invuln = 0;
            a->pos = enemy ? Vec2{room.W - own.x, own.y} : own;
            a->vel = {};
            room.tick();
        }
        if ((a == nullptr) != enemy) env.fail(enemy ? "the enemy base destroys a tank that stays in it" : "a tank is safe in its own base");
        if (enemy && !env.has(ann, "\"killer\":\"the enemy base\"")) env.fail("...and the death screen says so");
        room.removeClient(&ann);
    }
    // --- a Healer's shots repair its team-mates, never itself
    {
        Room room(M_TDM2, 2005u);
        room.startScore = levelScore(30);
        env.mute(room);
        quiet(room);
        Client c[3];
        for (int i = 0; i < 3; i++) env.join(room, c[i], "H" + std::to_string(i));
        room.tick();
        noFood(room);
        Entity *healer = env.tankOf(room, c[0]), *pal = nullptr;
        for (int i = 1; i < 3; i++)
            if (Entity* e = env.tankOf(room, c[i]); e && healer && e->team == healer->team) pal = e;
        if (!pal) { env.fail("set-up: two tanks of one team"); return env.bad; }
        env.become(room, *healer->tank->client, {"Healer"});
        for (Entity* e : {healer, pal}) {
            e->tank->invuln = 0;
            e->hp = e->maxHp * 0.3f;
            e->tank->lastHurt = room.tickNo + 1000;  // (no repair of their own meanwhile)
        }
        healer->pos = {room.W / 2, room.H / 2};
        pal->pos = healer->pos + Vec2{200, 0};
        const float was = healer->hp, palWas = pal->hp;
        env.input(room, *healer->tank->client, {300, 0}, 16);
        for (int t = 0; t < 2 * TICK_RATE; t++) room.tick();
        const float palNow = pal->hp;
        pal->pos = {room.W / 2, 60};
        int touched = 0;
        for (int t = 0; t < 2 * TICK_RATE; t++) {  // (its shots fly away from it: these are put back on it)
            for (Entity* e : room.ents)
                if (!e->dead && e->kind == K_BULLET && e->owner == healer->id) { e->pos = healer->pos; touched++; }
            room.tick();
        }
        const float own = healer->maxHp * 0.0075f * 4.1f;  // (what any tank mends by itself in that time, at most)
        if (touched < 10) env.fail("set-up: a Healer's shots on the Healer");
        if (palNow < palWas + pal->maxHp * 0.1f) env.fail("a Healer's shots repair a team-mate");
        if (healer->hp > was + own) env.fail("a Healer's own shots do not repair it");
        for (Client& x : c) room.removeClient(&x);
    }
    // --- Boss Rush: what a sanctuary fired for the players goes when it falls, as with a captured dominator
    {
        Room room(M_RUSH, 2006u);
        env.mute(room);
        quiet(room);
        room.tick();
        Entity *s = nullptr, *other = nullptr;
        for (Entity* e : room.ents)
            if (e->kind == K_TANK && e->tank->role == R_SANCT) (s ? other : s) = e;
        if (!s || !other) { env.fail("set-up: the sanctuaries"); return env.bad; }
        for (int t = 0; t < 20 * TICK_RATE && room.wave() == 0; t++) room.tick();
        for (int t = 0; t < 5 * TICK_RATE; t++) {  // (it lays traps only while an enemy is near: one boss of the first wave beside each)
            Entity* by[2] = {s, other};
            int n = 0;
            for (Entity* e : room.ents)
                if (e->kind == K_TANK && e->tank->role == R_BOSS && n < 2) {
                    e->hp = e->maxHp;
                    e->pos = by[n]->pos + Vec2{260, 0};
                    e->vel = {};
                    by[n]->hp = by[n]->maxHp;
                    n++;
                }
            room.tick();
        }
        const int out = env.count(room, K_TRAP, s), kept = env.count(room, K_TRAP, other);
        s->hp = 0;
        room.tick();
        room.tick();
        const int left = env.count(room, K_TRAP, s) + env.count(room, K_BULLET, s);
        if (s->team != TEAM_FOOD || out < 3 || kept < 3) env.fail("set-up: a sanctuary with traps out falls (" + std::to_string(out) + ", " + std::to_string(kept) + ")");
        else if (left) env.fail("what a sanctuary had fired goes when it falls (" + std::to_string(left) + " of " + std::to_string(out) + " still out)");
        else if (env.count(room, K_TRAP, other) < 3) env.fail("...and only that: the other sanctuaries keep theirs");
    }
    if (env.ok()) std::printf("plain rules: ok (all four dominators win, the last tank wins a battle and the others are told their place, a dropped flag goes home, an enemy base burns,\n"
                              "             a Healer does not heal itself, a fallen sanctuary's traps and shots go with it)\n");
    return env.bad;
}

int selfTest(int ticks, int startLevel) {
    // The scripted players of these checks stand still for minutes at a time. Idle players are
    // only removed in the check written for that (testSandboxAndIdle), which switches it on for its arena.
    Room::idleDefault = 0;
    int bad = checkTree();
    bad += rulesTest();
    {   // the rules added with the newer modes, a group at a time
        int modes = 0;
        modes += testCoreAndDrones();
        modes += testDominationAndBots();
        modes += testArenaModes();
        modes += testSiege();
        modes += testMothershipBrEndless();
        modes += testBossWaves();
        modes += testHouseRules();
        modes += testLooseEnds();
        modes += testSandboxAndIdle();
        std::printf("new rules: %s (regeneration, shield, trap limit, kept drones, starter drones, bounty, the Bastion's ring, bot builds and dodging, Tag, King of the Hill,\n"
                    "           Capture the Flag, Siege, Mothership, Battle Royale, Endless Boss Rush, the Polygon Kings and the boss waves, Sandbox, the dominator key,\n"
                    "           the Sandbox host, idle players,\n"
                    "           a tag kept through a reload, the Sandbox host's switches and shares, kills from a seat)\n", modes ? "FAILED" : "ok");
        bad += modes;
    }
    bad += rotationTest(ticks);
    bad += snapshotTest();
    bad += testMalformedInput();
    bad += netSelfTest();
    bad += testCommandLine();
    bad += testEndings();
    bad += protectionTest();
    bad += devCodeTest();
    bad += boardAndMoveTest();
    bad += testKeepTank();
    bad += testDroneRepel();
    bad += testVersions(std::max(400, ticks / 3));
    bad += testPortals();
    bad += testAssault();
    bad += testStatus();
    bad += testStaffAndContent();
    bad += testExploits();
    bad += testHardening();
    bad += testFairEnds();
    bad += testPlainRules();
    const Mode modes[] = {M_FFA, M_MAZE, M_TDM2, M_TDM4, M_DOM, M_MAZEDOM, M_RUSH, M_SANDBOX, M_TAG, M_BR, M_MOTHER, M_KOTH, M_SIEGE, M_CTF, M_ENDLESS, M_ASSAULT};
    for (int i = 0; i < int(sizeof(modes) / sizeof(modes[0])); i++) {
        Room::mutationDefault = (i % 2) ? 20000 : 100;  // every other mode is full of mutated polygons
        Room room(modes[i], 1234u + uint32_t(i));
        room.startScore = levelScore(startLevel);
        room.bossEvery = std::max(200, ticks / 4);  // make sure bosses show up during the test
        room.devCode = "selftest";
        size_t bytes = 0, packets = 0;
        room.send = [&](Client&, const std::string& d, bool) { bytes += d.size(); packets++; };
        Client c;
        room.addClient(&c);
        Rng rng(99);
        auto t0 = std::chrono::steady_clock::now();
        for (int t = 0; t < ticks; t++) {
            // A fake player that respawns, wanders, shoots and spends upgrades at random.
            if (c.tankId == 0 && t % 60 == 0) {
                const uint8_t spawn[] = {0, 'T', 'e', 's', 't', 'e', 'r'};
                room.onMessage(c, spawn, sizeof(spawn));
            }
            if (t % 15 == 0) {
                ByteWriter w;
                w.u8(1);
                w.u8(uint32_t(rng.irange(0, 15)) | 16 | 64);  // moving, firing, level-up key held
                w.f32(rng.range(-400, 400));
                w.f32(rng.range(-400, 400));
                room.onMessage(c, (const uint8_t*)w.buf.data(), w.buf.size());
                const uint8_t skill[] = {2, uint8_t(rng.irange(0, 9))};
                room.onMessage(c, skill, 2);
                ByteWriter u;
                u.u8(3);
                u.u16(uint32_t(rng.irange(0, int(TANKS.size()) - 1)));
                room.onMessage(c, (const uint8_t*)u.buf.data(), u.buf.size());
            }
            if (t == ticks * 2 / 5) room.closeArena("");  // exercise the arena closers and the restart
            if (t % 240 == 120) {  // the "control a dominator" key (only does something in Domination)
                const uint8_t h[] = {6};
                room.onMessage(c, h, 1);
            }
            room.tick();
        }
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const size_t bytesPlayed = bytes;
        // Developer mode: a wrong code must be refused, the right one must let the player drive every
        // class in the game, the computer-controlled ones included.
        {
            const uint8_t wrong[] = {5, 'n', 'o'};
            room.onMessage(c, wrong, sizeof(wrong));
            if (c.dev) { std::printf("DEVELOPER CODE CHECK FAILED\n"); bad++; }
            Room::devClockShift += 2;  // one connection may send one code a second
            const uint8_t right[] = {5, 's', 'e', 'l', 'f', 't', 'e', 's', 't'};
            room.onMessage(c, right, sizeof(right));
            if (!c.dev) { std::printf("DEVELOPER CODE NOT ACCEPTED\n"); bad++; }
            size_t driven = 0;
            for (size_t d = 0; d < TANKS.size() && c.dev; d++) {
                bool became = false;
                for (int k = 0; k < 12; k++) {
                    if (c.tankId == 0) {
                        const uint8_t spawn[] = {0, 'D', 'e', 'v'};
                        room.onMessage(c, spawn, sizeof(spawn));
                    }
                    if (k == 1) {
                        ByteWriter u;
                        u.u8(3);
                        u.u16(uint32_t(d));
                        room.onMessage(c, (const uint8_t*)u.buf.data(), u.buf.size());
                        const Entity* me = TestEnv::tankOf(room, c);
                        became = me && me->tank->def == int(d);
                        ByteWriter w;
                        w.u8(1);
                        w.u8(16 | 8);
                        w.f32(300);
                        w.f32(40);
                        room.onMessage(c, (const uint8_t*)w.buf.data(), w.buf.size());
                    }
                    room.tick();
                }
                driven += became ? 1 : 0;  // (counted when the tank really is that class, not for every try)
            }
            std::printf("      developer mode drove %zu classes\n", driven);
        }
        // Nothing may be left on a team of its own: every entity is on a player team or on Team Polygon.
        for (Entity* e : room.ents)
            if (!e->dead && e->team < 0 && e->team != TEAM_FOOD) {
                std::printf("ENTITY ON A STRAY TEAM %d (kind %d)\n", e->team, int(e->kind));
                bad++;
                break;
            }
        std::printf("%s\n      %.3f ms/tick, %.1f KB/s to one client\n", room.summary().c_str(), ms / ticks,
                    double(bytesPlayed) / 1024.0 / (double(ticks) / TICK_RATE));
        room.removeClient(&c);
    }
    {   // In the arenas above the developer is destroyed now and then, and misses a class or two. Here nothing can hurt them.
        Room room(M_SANDBOX, 1234u);
        room.setBots(0);
        room.devCode = "selftest";
        room.send = [](Client&, const std::string&, bool) {};
        Client c;
        room.addClient(&c);
        const uint8_t spawn[] = {0, 'D', 'e', 'v'}, code[] = {5, 's', 'e', 'l', 'f', 't', 'e', 's', 't'};
        room.onMessage(c, spawn, sizeof(spawn));
        Room::devClockShift += 2;
        room.onMessage(c, code, sizeof(code));
        for (size_t d = 0; d < TANKS.size(); d++) {
            if (Entity* me = TestEnv::tankOf(room, c)) me->tank->invuln = 100000;
            ByteWriter u;
            u.u8(3);
            u.u16(uint32_t(d));
            room.onMessage(c, (const uint8_t*)u.buf.data(), u.buf.size());
            room.tick();
            const Entity* me = TestEnv::tankOf(room, c);
            if (!me || me->tank->def != int(d)) { std::printf("DEVELOPER CLASS CHECK FAILED: a developer can be every class (not %s)\n", TANKS[d].name.c_str()); bad++; break; }
        }
        room.removeClient(&c);
    }
    return bad ? 1 : 0;
}

// --sim MODE MINUTES: bots only, no network, as fast as the machine goes. Prints every result as
// it happens, then the usual summary and a kill / death table by class. For balance work.
int simulate(const std::string& modeName, int minutes, uint32_t seed, int bots, int freeLevel, int bossMinutes) {
    Variant m;
    if (!parseVariant(modeName, m)) {
        std::fprintf(stderr, "unknown mode \"%s\"\n", modeName.c_str());
        return 1;
    }
    Room room(m, seed);
    room.freeLevel = freeLevel;
    room.bossEvery = bossMinutes * 60 * TICK_RATE;
    if (bots >= 0) room.setBots(bots);
    int now = 0, games = 0;
    auto field = [](const std::string& d, const char* key) {
        size_t a = d.find(std::string("\"") + key + "\":\"");
        if (a == std::string::npos) return std::string();
        a += std::strlen(key) + 4;
        size_t b = d.find('"', a);
        return d.substr(a, b == std::string::npos ? b : b - a);
    };
    room.send = [&](Client&, const std::string& d, bool binary) {
        if (binary || d.find("\"t\":\"banner\"") == std::string::npos) return;
        std::printf("%3d:%02d  %s | %s\n", now / TICK_RATE / 60, now / TICK_RATE % 60, field(d, "text").c_str(), field(d, "sub").c_str());
        if (d.find("NEW GAME") != std::string::npos) games++;
    };
    Client watcher;  // somebody has to be connected for the arena to run
    room.addClient(&watcher);
    std::vector<int> kills(TANKS.size(), 0), deaths(TANKS.size(), 0);
    auto t0 = std::chrono::steady_clock::now();
    for (now = 0; now < minutes * 60 * TICK_RATE; now++) room.tick();
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("%s\n      %d games finished in %d simulated minutes (%.1f s of computing, %.3f ms a tick)\n", room.summary().c_str(), games, minutes,
                ms / 1000, ms / std::max(1, now));
    if (room.statClassKills.size() == TANKS.size()) { kills = room.statClassKills; deaths = room.statClassDeaths; }
    std::vector<size_t> order;
    for (size_t i = 0; i < TANKS.size(); i++)
        if (kills[i] + deaths[i] > 0) order.push_back(i);
    auto kd = [&](size_t i) { return double(kills[i]) / std::max(1, deaths[i]); };
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return kd(a) > kd(b); });
    std::printf("      class                  kills deaths   K/D\n");
    for (size_t i : order) std::printf("      %-22s %5d %6d %5.2f\n", TANKS[i].name.c_str(), kills[i], deaths[i], kd(i));
    room.removeClient(&watcher);
    return 0;
}
