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
#include <string>
#include <utility>
#include <vector>

#include "room.hpp"
#include "tests.hpp"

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
    for (int t = 0; t < ticks * 30 && rounds < 40; t++) {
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
        ev->tank->score += 30000;  // Vic is far ahead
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
        const double bounty = std::floor((levelScore(MAX_LEVEL) + 30000) * 0.25);  // a quarter of the leader's score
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
        room.removeClient(&ann);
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
    const double pool = std::max(20.0, std::min(ev->tank->score, 24000.0) * 0.5);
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
                "       secondary guns, chat, well-formed text)\n", env.ok() ? "ok" : "FAILED");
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
    bool same(const SnapEnt& o) const {
        return kind == o.kind && shape == o.shape && color == o.color && x == o.x && y == o.y && angle == o.angle && hp == o.hp &&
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
        e.seq = v.seq;
    }
    if (!r.ok || r.left() != 0) return false;
    for (auto it = v.ents.begin(); it != v.ents.end();)  // an object that is not in the snapshot is forgotten
        it = it->second.seq == v.seq ? std::next(it) : v.ents.erase(it);
    return true;
}
}  // namespace

static int snapshotTest() {
    TestEnv env("SNAPSHOT TEST FAILED");
    size_t sentBytes = 0, fullBytes = 0;
    int shorts = 0, fulls = 0, compared = 0;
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
                for (auto a = truth.ents.begin(), b = who.second->ents.begin(); same && a != truth.ents.end(); ++a, ++b)
                    same = a->first == b->first && a->second.same(b->second);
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
    if (env.ok() && (shorts < 20 * fulls || sentBytes * 4 > fullBytes * 3)) env.fail("nearly every record is short, and the stream is well under its all-full size");
    std::printf("snapshots: %s (%d compared in 7 modes; %d short and %d full records; %.0f%% of the bytes of sending every record in full)\n",
                env.ok() ? "ok" : "FAILED", compared, shorts, fulls, fullBytes ? 100.0 * double(sentBytes) / double(fullBytes) : 0.0);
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
        for (int op = 12; op <= 255; op++)  // (11, the tab's token, is checked in testKeepTank)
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
        for (Client* c : {&ann, &menu, &bob, &eve, &quo}) room.removeClient(c);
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
    for (Client* c : {&off, &ann, &ann2, &bea, &cal, &dee, &late, &owner}) room.removeClient(c);
    Room::devGuardClear();
    Room::devClockShift = 0;
    Room::devQuiet = false;
    if (env.ok()) std::printf("developer code: ok (off without a code; five wrong codes lock out one address and nobody else; one code a second; "
                          "the next lock-out is twice as long; 6000 guessing addresses do not keep the owner out)\n");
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
    std::printf("keep the tank: %s (%d reload, a copy of the tab does not share the tank, %d removed after %d s, score kept after a removal, "
                "a destruction and the start screen, a dominator let go, the player limit, a new game, Tag, tokens of the wrong length, "
                "%d tank over its address's limit not kept)\n",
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
        Room hill(Variant(M_KOTH, false, true), 95u);
        TestEnv::mute(hill);
        Client k;
        hill.addClient(&k);
        std::set<int> parts;
        for (int t = 0; t < 200 * TICK_RATE; t++) {
            hill.tick();
            parts.insert(hill.quadrantOf(hill.hill()));
        }
        if (parts.size() < 3 || parts.count(-1)) env.fail("in Portal King of the Hill the hill moves from part to part");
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
                "the clock for Green; Blue outnumbers Green; Portal Assault's two fortresses; no dominator can shoot another: %d tries)\n",
                env.ok() ? "ok" : "FAILED", pairsChecked);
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
        modes += testSandboxAndIdle();
        std::printf("new rules: %s (regeneration, shield, trap limit, kept drones, starter drones, bounty, the Bastion's ring, bot builds and dodging, Tag, King of the Hill,\n"
                    "           Capture the Flag, Siege, Mothership, Battle Royale, Endless Boss Rush, Sandbox, the dominator key, the Sandbox host, idle players,\n"
                    "           a tag kept through a reload, the Sandbox host's switches and shares)\n", modes ? "FAILED" : "ok");
        bad += modes;
    }
    bad += rotationTest(ticks);
    bad += snapshotTest();
    bad += testMalformedInput();
    bad += netSelfTest();
    bad += testCommandLine();
    bad += protectionTest();
    bad += devCodeTest();
    bad += testKeepTank();
    bad += testDroneRepel();
    bad += testVersions(std::max(400, ticks / 3));
    bad += testPortals();
    bad += testAssault();
    bad += testStatus();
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
                        ByteWriter w;
                        w.u8(1);
                        w.u8(16 | 8);
                        w.f32(300);
                        w.f32(40);
                        room.onMessage(c, (const uint8_t*)w.buf.data(), w.buf.size());
                    }
                    room.tick();
                }
                driven++;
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
