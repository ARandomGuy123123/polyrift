// One Room = one running arena (a game mode with its own map, entities, bots and players).
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "defs.hpp"
#include "util.hpp"

enum Mode {
    M_FFA, M_MAZE, M_TDM2, M_TDM4, M_DOM, M_RUSH, M_MAZEDOM,
    M_SANDBOX,  // free levels, any class, spawn shapes and bosses
    M_TAG,      // four teams; a tank that is destroyed joins the team that destroyed it
    M_BR,       // Battle Royale: no respawns, a shrinking safe circle, the last tank alive wins
    M_MOTHER,   // Mothership: each team protects one big drone tank
    M_KOTH,     // King of the Hill: hold the middle of the map to score
    M_SIEGE,    // Siege: Blue must break through Green's gates and take the Citadel before the clock runs out
    M_CTF,      // Capture the Flag, two teams
    M_ENDLESS,  // Boss Rush without a last wave
    M_ASSAULT,  // Assault: Blue attacks Green's five bases on an open map and must destroy the main one; Green must hold four for eight minutes
    M_COUNT
};
// What a slot plays in one game: a set of rules (Mode), on an open map or in a maze, with or without
// wormholes. "Portal Maze 2 Teams" is {M_TDM2, maze, portal}. (M_MAZE and M_MAZEDOM are the maze
// versions of FFA and Domination and have been modes of their own from the start; Room::configure
// treats {M_FFA, maze} as M_MAZE and {M_DOM, maze} as M_MAZEDOM.) Siege and the Sandbox come in one
// version only.
struct Variant {
    Mode mode = M_FFA;
    bool maze = false, portal = false;
    Variant() = default;
    Variant(Mode m, bool mz = false, bool pt = false) : mode(m), maze(mz), portal(pt) {}
    bool operator==(const Variant& o) const { return mode == o.mode && maze == o.maze && portal == o.portal; }
    bool operator!=(const Variant& o) const { return !(*this == o); }
};
constexpr int RUSH_WAVES = 20;
// --- numbers of the newer modes (all times in seconds)
constexpr int BR_LOBBY = 40;          // Battle Royale: time to level up before the battle (tanks cannot hurt each other yet)
constexpr int BR_SHRINK = 240;        // ...and how long the safe circle takes to close completely
constexpr int KOTH_GOAL = 150;        // King of the Hill: points to win (one point a second while a team holds the hill alone)
constexpr float KOTH_RADIUS = 430;
constexpr int SIEGE_TIME = 4 * 60;    // Siege: the attackers' clock at the start...
constexpr int SIEGE_BONUS = 150;      // ...what each captured gate adds to it...
constexpr int SIEGE_CAP = 5 * 60;     // ...and the most it shows right after a capture (add first, then cap)
constexpr int SIEGE_GRACE = 5;        // overtime ends after this long without the attackers damaging the objective
constexpr int SIEGE_WAVE = 0;         // attackers that die respawn together every this many seconds (0 = off: each respawns alone)
constexpr float SIEGE_GATE_SIZE = 100;   // a gate dominator plugs the gap in its wall (a cell is 200 across)...
constexpr float SIEGE_TAKEN_SIZE = 30;   // ...and shrinks to this when the attackers take it
constexpr float SIEGE_FOCUS = 400;       // attacker bots count the dominator under attack as this much nearer than it is when they pick a target
constexpr float SIEGE_LEASH = 1200;      // defender bots do not chase farther than this from the dominator they are defending
constexpr int SIEGE_GATE_TRAPS = 12;     // most traps a gate's Trapper Dominator has out at once, so it cannot wall up its own gap
constexpr float SIEGE_REGEN = 0.00015f;  // part of its health a Siege dominator mends every tick (other dominators: 0.0012)...
constexpr int SIEGE_REGEN_DELAY = 150;   // ...once it has gone this many ticks without damage
constexpr int CTF_GOAL = 3;           // Capture the Flag: captures to win
constexpr int CTF_TIME = 15 * 60;     // ...or the higher score when this runs out (a tie plays on until the next capture)
constexpr int CTF_RETURN = 20;        // a dropped flag goes home by itself after this long
constexpr int MOTHER_TIME = 15 * 60;  // Mothership: if both are still alive by then, the healthier one wins
constexpr float MOTHER_LEASH = 850;   // ...and how far it may go from where it started, whoever drives it (the computer or a player)
// The dominator key (H): a player sits in one of their team's dominators, or drives its Mothership.
constexpr float SEAT_RANGE = 700;     // ...only from this close to it (centre to centre)
constexpr int SEAT_COOLDOWN = 10;     // ...not again within this long of leaving one
constexpr int SEAT_TURN = 60;         // ...and a team-mate who asks takes an occupied seat over once its driver has had it this long
constexpr int SAND_SAY = 5;           // Sandbox: one player's commands are announced to everyone at most once in this long (otherwise only to that player)
constexpr int SAND_BOSSES = 6, SAND_BOTS = 12;  // Sandbox: bosses and bots out at once, shared between the players there
constexpr int SAND_POLYGONS = 700;    // Sandbox: polygons on the map at once; with several players, the ones they spawn are shared out too
constexpr int SAND_EMPTY = 30;        // Sandbox: with nobody playing for this long, it goes back to how it started
constexpr int SAND_SWITCH = 10;       // Sandbox: the host's switches for everybody (clear the map, bot skill) work once in this long
constexpr int TAG_REMEMBER = 5 * 60;  // Tag: a player who leaves and comes back within this long is put back on the team they left
constexpr int IDLE_WARN = 30;         // idle players (Room::idleTicks): they are warned this long before they are sent back to the start screen
// Keep the tank (session.cpp, Room::holdTank). A browser tab sends a random token as soon as it
// connects (packet 11). When that tab closes, reloads or loses its connection, the tank is not
// removed at once: it waits, still and open to damage, for the same tab to come back to this arena.
constexpr int HOLD_TANK = 60;          // ...this long, then it is removed as before
constexpr int HOLD_SCORE = 5 * 60;     // the score a player carries over (keepScore) is kept for their token this long
constexpr size_t TOKEN_BYTES = 16;     // a token is exactly this many bytes
constexpr size_t HELD_MAX = 256;       // records an arena keeps at most (the oldest score-only one goes first)
constexpr float ARMOUR_FAR = 0.1f;    // a ringed dominator (TankDef::armourRing, the Bastion): the part of the damage that gets through from outside its ring
// Portal versions (portal.cpp): the map is four mirror-image parts with a wall between them from edge
// to edge, and wormholes are the only way from one part to another. They open in linked pairs at
// random places, stay open a while, close, and open again somewhere else.
constexpr int PORTAL_CELLS = 29;      // a portal map is this many cells of 200 across (the middle row and column are the wall)
constexpr float PORTAL_CELL = 200;
constexpr float WH_RADIUS = 72;       // how big a wormhole is (a tank whose centre is inside it goes through)
constexpr int WH_OPENING = 2;         // seconds it takes to open (and to close): it cannot be used meanwhile
constexpr int WH_OPEN_MIN = 20, WH_OPEN_MAX = 32;  // seconds it stays open
constexpr int WH_EVERY_MIN = 12, WH_EVERY_MAX = 20;  // seconds between one set opening and the next
constexpr int WH_SETS = 2;            // sets open at once at most (a set is four wormholes: two linked pairs)
constexpr float WH_COOLDOWN = 2.5f;   // seconds before a tank that came through can go through again
// Assault (assault.cpp), as D-Day in arras: Blue comes from the top of a hand-drawn map, Green holds
// a fortress in the bottom half with dominators and a sanctuary behind a door. Taking all the
// dominators opens the door; destroying the sanctuary wins for Blue. Green wins when its clock runs
// out; the clock stands still while Blue holds at least half of the dominators.
constexpr int ASSAULT_TIME = 10 * 60;
constexpr float ASSAULT_SANCT_HP = 4500, ASSAULT_DOM_HP = 2200;
constexpr float WAVE_FREQ = 0.22f;    // Desmos-style bullets: how fast they swing from side to side (radians per tick)
enum Kind : uint8_t { K_TANK = 0, K_BULLET = 1, K_TRAP = 2, K_DRONE = 3, K_FOOD = 4 };

// Team Polygon: the one team for everything that belongs to no player team. The shapes, the
// bosses, uncaptured (neutral) dominators, fallen (neutral) sanctuaries and the arena closers that
// end a round are all on it, so none of them fight each other or break shapes, and what they fire
// passes through the others unharmed. They only fight the players. There is no separate "neutral"
// team: an entity is on a player team (0 and up) or on Team Polygon.
constexpr int TEAM_FOOD = -2;
constexpr int TEAM_BOSS = TEAM_FOOD;
constexpr int TICK_RATE = 30;
constexpr int COMBAT_LOG_TICKS = 10 * TICK_RATE;  // the last hit on a tank counts as its kill for this long (also when its player leaves: Room::removeClient)
constexpr int MAX_LEVEL = 45;
constexpr int MAX_SKILL = 9;
// Spawn protection: three seconds for everyone, and for as long as the tank neither moves nor
// fires, up to twenty. Firing ends it at once. Self-destruct only works while it lasts.
constexpr int SPAWN_PROTECT = 3 * TICK_RATE, SPAWN_PROTECT_STILL = 20 * TICK_RATE;
constexpr float BULLET_SPEED = 10;  // units per tick, before gun and skill multipliers
// Bump this (and PROTO in public/net.js) whenever the binary packet layout changes, so browsers
// holding an old copy of the client reload themselves instead of misreading packets.
constexpr int PROTOCOL_VERSION = 14;
constexpr int HELP_WINDOW = 60;     // Boss Rush: a player who has hit or healed nothing for this many seconds is not counted as one of the team
constexpr float CHAT_SHARE = 6;     // chat: one address may say this many lines in a row, however many tabs it has open...
constexpr int CHAT_SHARE_TICKS = 2 * TICK_RATE;  // ...and then one in this many ticks...
constexpr int CHAT_OWN_TICKS = 15 * TICK_RATE;   // ...but whoever has said nothing for this long can always say a line, whatever the others there have used up
constexpr size_t CHAT_MAX_CHARS = 80;  // longest chat line, in characters
// The binary snapshot (Room::writeSnapshot in proto.cpp, onUpdate in public/net.js). Positions travel
// as 16-bit numbers: (x + SNAP_POS_BIAS) * SNAP_POS_SCALE, so an eighth of a unit apart, from 512
// units outside the map's top-left corner to x = 7679 (the largest map is 5600 across, and bullets
// live up to 120 beyond the edge). Angles are a 65536th of a turn.
constexpr float SNAP_POS_BIAS = 512, SNAP_POS_SCALE = 8;
constexpr int SNAP_REFRESH = 150;  // an object the client already has is still sent in full once in this many snapshots
constexpr float LEAD_SHOW_ALPHA = 0.5f;  // the bounty marker gives the leader's place only while it is at least this visible (and not vanished)
constexpr int SNAP_MENU_EVERY = 3; // a client that is still on the start screen gets one snapshot in this many ticks
// Quiet polygons (protocol 12). A polygon that has not moved, been hit or changed since a client was last
// sent it is tagged quiet (tag bit 0x08) and may then be left out of up to Room::quietEvery - 1 snapshots
// in a row: the client keeps it, still turning, until it is sent again or named in the snapshot's list of
// objects that are gone. Polygons are most of what is on screen, and most of them sit still.
constexpr int QUIET_AFTER = 30;    // ticks since a polygon was last hit before it can be quiet
constexpr int CHAT_LOG_SECONDS = 10 * 60;  // the chat a report covers (Room::chatLog_)

struct Client;

// ------------------------------------------------------------------ status effects
// Six effects that elemental guns give what they hit (GunDef::fx). The rules live in status.cpp
// (Room::applyStatus, Room::statusLogic); the numbers below are the ones every class shares.
constexpr int FX_TICK = 15;           // damage over time lands every half second, on a beat of its own
constexpr int FX_MAX_ACTIVE = 2;      // at most two effects on one target; a stronger one displaces the weakest
constexpr float FX_SHOCK_CD = 4.5f;   // seconds before the same target can be shocked again (per target, whoever shoots)
constexpr float FX_NPC_SHOCK_CD = 6;  // ...on a dominator, a sanctuary or a big boss (they only lose their turrets' targets)
constexpr float FX_BOSS_SHOCK_CD = 5.5f;  // ...a player shocked by a boss (Tempest Core)
constexpr float FX_ICE_MAX = 0.30f;   // the most Frost can slow a player's tank
constexpr float FX_ICE_BOSS_MAX = 0.16f;  // ...when a boss slows a player (Rime Sovereign): dodging must stay possible
constexpr float FX_ICE_DRONE_MAX = 0.15f; // ...a drone or minion
constexpr float FX_ICE_FLAG_MAX = 0.12f;  // ...a flag carrier (already 15% slower): together never below 75% speed
constexpr float FX_ACID_MAX = 0.12f, FX_ACID_BOSS_MAX = 0.08f;  // Acid: extra damage taken, players / computer-controlled
constexpr float FX_LEECH_HEAL = 0.5f;     // Leech: the attacker gets back this part of what its tethers drain...
constexpr float FX_LEECH_HEAL_MAX = 7;    // ...but never more than this many health a second, all its tethers together
constexpr int FX_LEECH_TETHERS = 3;       // ...and it holds at most this many tethers (one victim has at most one)
constexpr float FX_LEECH_RANGE = 900;     // a tether breaks when the victim gets this far from its attacker
constexpr float FX_BIG_DOT_CAP = 8;       // a big boss takes at most this much from one damage-over-time beat
constexpr int FX_POISON_ICD = 4;          // ticks: one attacker adds at most one Poison stack in this long (pellets)
constexpr float FX_THERMAL = 22;          // Catalyst: the Thermal Shock burst...
constexpr int FX_THERMAL_WINDOW = 3 * TICK_RATE;  // ...needs a Burn hit and a Frost hit from one tank this close together...
constexpr int FX_THERMAL_CD = int(3.5f * TICK_RATE);  // ...and comes at most this often on one target
constexpr float FX_AURA_RADIUS = 105;     // a toxic trap's cloud reaches this far beyond its edge
// What is on one target. Timers are ticks (Room::tickNo). Each kind keeps who put it there, so a
// kill by damage over time is credited to them (and a weak refresh never takes the credit).
struct Effects {
    // Poison: stacks, each with its owner and strength; one clock for all of them
    int pStacks = 0, pCap = 1, pEnd = 0, pNext = 0;
    uint32_t pBy[3] = {0, 0, 0};
    float pDps[3] = {0, 0, 0};
    uint32_t pLastBy = 0;
    int pLastTick = -1000;
    // Burn
    float bDps = 0;
    int bEnd = 0, bNext = 0;
    uint32_t bBy = 0;
    bool bSpread = false;
    // Frost
    float iSlow = 0;
    int iEnd = 0;
    uint32_t iBy = 0;
    // Shock
    float sSlow = 0;
    int sEnd = 0, sReady = 0;  // sReady: no new Shock before this tick
    uint32_t sBy = 0;
    // Acid
    float aAmp = 0;
    int aEnd = 0;
    uint32_t aBy = 0;
    // Leech: the tether
    uint32_t lBy = 0;
    float lDps = 0, lHeal = 1;  // lHeal: part of the usual heal the attacker gets from this victim
    int lEnd = 0, lNext = 0, lTier = 0;
    // Catalyst: the two halves of a Thermal Shock, and when the next one may go off
    uint32_t cBy = 0;
    int cBurn = -100000, cIce = -100000, cReady = 0;
    bool active(int st, int tick) const {
        switch (st) {
            case ST_POISON: return pStacks > 0 && tick < pEnd;
            case ST_BURN: return bDps > 0 && tick < bEnd;
            case ST_ICE: return iSlow > 0 && tick < iEnd;
            case ST_SHOCK: return tick < sEnd;
            case ST_ACID: return aAmp > 0 && tick < aEnd;
            case ST_LEECH: return lBy != 0 && tick < lEnd;
            default: return false;
        }
    }
    bool dot(int tick) const { return active(ST_POISON, tick) || active(ST_BURN, tick) || active(ST_LEECH, tick); }
    int count(int tick) const {
        int n = 0;
        for (int st = ST_POISON; st <= ST_LAST; st++) n += active(st, tick) ? 1 : 0;
        return n;
    }
    void clear(int st) {
        switch (st) {
            case ST_POISON: pStacks = 0; pEnd = 0; for (int i = 0; i < 3; i++) { pBy[i] = 0; pDps[i] = 0; } break;
            case ST_BURN: bDps = 0; bEnd = 0; bBy = 0; bSpread = false; break;
            case ST_ICE: iSlow = 0; iEnd = 0; iBy = 0; break;
            case ST_SHOCK: sSlow = 0; sEnd = 0; sBy = 0; break;  // (the cooldown stays)
            case ST_ACID: aAmp = 0; aEnd = 0; aBy = 0; break;
            case ST_LEECH: lBy = 0; lDps = 0; lEnd = 0; break;
            default: break;
        }
    }
    // Their owner's tank has a new id (Room::releaseDominator): what it put here goes on being its own.
    void handOn(uint32_t from, uint32_t to) {
        for (uint32_t* by : {&pBy[0], &pBy[1], &pBy[2], &pLastBy, &bBy, &iBy, &sBy, &aBy, &cBy})
            if (*by == from) *by = to;
    }
    // What the clients are told (proto.cpp): bit st-1 for each effect on, and Poison's stacks less one in bits 6-7.
    uint32_t mask(int tick) const {
        uint32_t m = 0;
        for (int st = ST_POISON; st <= ST_LAST; st++)
            if (active(st, tick)) m |= 1u << (st - 1);
        if (m & 1u) m |= uint32_t(std::clamp(pStacks, 1, 3) - 1) << 6;
        return m;
    }
};

struct BotBrain {
    uint32_t target = 0;
    bool targetIsFood = false;
    Vec2 goal;
    int goalTimer = 0;
    float strafe = 1;
    int strafeTimer = 0;
    int offset = 0;       // de-synchronises thinking between bots
    float aimNoise = 0;
    int weights[S_COUNT] = {0};  // skill build preference (easy bots: loose weights; others: the points of a preset build)
    uint8_t level = 1;    // difficulty: 0 easy, 1 normal, 2 hard
    int goalDef = -1;     // the level-45 class this bot is working towards (-1 = whatever comes)
    int build = -1;       // index into BOT_BUILDS (ai.cpp), -1 = not chosen yet
    Vec2 dodge;           // sidestep away from an incoming shot...
    int dodgeUntil = 0;   // ...until this tick
    // Farming: a polygon that does not get any weaker for FARM_PATIENCE cannot be reached or hit from here.
    uint32_t farmId = 0;  // the polygon it is working on, and what health that had when last looked at
    float farmHp = 0;
    double farmScore = 0;
    int farmTick = 0;     // when farming last got it anywhere
    int farmRest = 0;     // it leaves polygons alone until this tick
};

// Who drives a tank. Everything except R_PLAYER is computer-controlled scenery with its own rules.
enum Role : uint8_t { R_PLAYER = 0, R_DOM, R_PROTECTOR, R_CLOSER, R_BOSS, R_SANCT, R_MOTHER };

struct TurretState {
    float ang = 0;         // world angle
    uint32_t tgt = 0;
    std::vector<float> t;  // per-gun cooldown in ticks
};

// Extra state carried only by tanks (players, bots, dominators and the other computer-controlled tanks).
struct TankData {
    std::string name;
    Client* client = nullptr;
    bool bot = false;
    int slot = -1;  // bot slot index
    int def = 0;
    double score = 0;
    // The part of `score` that cost nothing: free levels (the level-up key), --start-level, the
    // developer's level 45, the Sandbox's and $level's levels. Destroying the tank pays only for the
    // rest (Room::earnedScore), so a second tab that levels up for free and is shot down is worth
    // nothing to farm. It travels with the score a tank carries over to its next life.
    double freeScore = 0;
    int level = 1;
    int skills[S_COUNT] = {0};
    int skillPts = 0;
    std::vector<float> gunT;  // per-gun cooldown in ticks
    bool wasFiring = false, wasAlt = false;  // was firing last tick: main guns, secondary guns
    Vec2 move;                // desired movement direction
    Vec2 aim{1, 0};           // aim point relative to the tank
    bool fire = false, alt = false;
    int invuln = 0;           // spawn protection ticks
    bool stirred = false;     // has moved or fired since spawning (a tank that has not keeps its protection longer)
    int lastHurt = -100000;
    int drones = 0;
    int kills = 0, assists = 0, bossKills = 0, polys = 0;  // this life: shown on the kill bar and the death screen
    int spawnTick = 0;
    int dom = -1;             // dominator index, -1 for ordinary tanks
    uint8_t role = R_PLAYER;
    bool invincible = false;  // base protectors and arena closers
    float accel = 0;          // movement of computer-controlled tanks
    float alpha = 1;          // 0 = invisible (Stalker, Landmine...)
    bool lvlKey = false;      // the level-up key is held
    bool manual = false;      // override: auto-turrets and drones stop acting on their own
    bool reverse = false;     // "reverse tank": the body faces away from the cursor
    int warpTick = -100000;   // Portal versions: when this tank last came through a wormhole
    bool zooming = false;     // alt-fire zoom (hunter classes): direction is fixed when the key goes down
    Vec2 zoomDir;
    float zoomAmt = 0;        // 0..1, eases in and out
    std::vector<uint32_t> traps;  // classes with a trap limit: the traps this tank has out, oldest first
    bool god = false;         // Sandbox: the player has switched damage off for this tank
    float sizeMul = 1;        // Sandbox and developer tools: the tank drawn and simulated this much bigger (Room::refresh)
    bool vanish = false;      // Sandbox and developer tools: fully invisible to the other teams
    std::vector<TurretState> tur;
    BotBrain ai;
    // Leech: the tethers this tank holds, and how much it has healed from them in the current second
    std::vector<uint32_t> tethers;
    int healSec = -1;
    float healed = 0;
};

struct Entity {
    uint32_t id = 0;
    Kind kind = K_FOOD;
    uint8_t shape = 0;  // food type, or polygon sides for traps/drones
    uint8_t color = 0;
    int team = 0;
    Vec2 pos, vel;
    float angle = 0, spin = 0;
    float size = 10;
    float hp = 1, maxHp = 1, shield = 0, maxShield = 0;
    float damage = 1;      // contact damage per tick against bodies
    float projDamage = 1;  // contact damage per tick against projectiles
    float resist = 1;      // multiplier on incoming damage
    float mass = 1, pushf = 1, damp = 0.9f;
    int life = -1;         // ticks left, -1 = forever
    uint32_t owner = 0;    // tank that fired this
    uint32_t lastHitBy = 0;
    int lastHitTeam = TEAM_FOOD;
    int lastHitTick = -100000;
    const char* cause = nullptr;  // non-tank cause of the last damage
    int hitTick = -1000;
    int xp = 0;            // food: score it is worth; bosses: the reward shared between whoever damaged them
    // Who has damaged this tank or polygon, and how much. Score is shared out by damage dealt,
    // and whoever helped without landing the last hit gets an assist.
    struct Hit { uint32_t by; float dmg; int tick; };
    std::vector<Hit> hits;
    uint8_t tier = 0;      // food: T_NORMAL .. T_OMEGA (crashers: 0 small, 1 large)
    uint8_t mut = 0;       // food: Mutation
    bool crasher = false;  // food that hunts tanks
    bool merge = false;    // blocks that fuse with their owner's other blocks (Assembler)
    bool ghost = false;    // arena closers and their shots: maze walls and team bases do not stop them
    bool dead = false;
    bool nest = false;     // food that belongs to the central nest
    uint32_t sandBy = 0;   // food: the Sandbox player (Client::uid) who spawned it with the panel, 0 = it grew by itself
    bool counted = false;  // drone that counts against its owner's limit
    float maxSpeed = 0;    // drones
    uint32_t tgt = 0;      // drones: current auto-target
    bool indep = false;    // drones: ignore the owner's cursor
    uint8_t arm = 0;       // drones: 1 = minion gun, 2 = light gun
    float gunT = 0;        // drones: cooldown of that gun
    int sub = -1;          // projectiles: index into SUBS (guns carried by the projectile)
    float subT[4] = {0, 0, 0, 0};
    bool boom = false;     // blocks that fly back towards their tank
    bool heal = false;     // bullets that repair team-mates
    float leash = 0;       // vanishes this far from `from`
    Vec2 from;             // where it was fired
    float knock = 0;       // shove given to the tank it hits
    float orbit = 0;       // satellites (G_ORBIT): radius of their circle in units (0 = not a satellite)...
    float orbitSpin = 0, orbitPh = 0;  // ...how fast they go round, and where on the circle this one is
    float wave = 0;        // bullets: sideways weave speed
    Vec2 wperp;            // bullets: weave axis
    // Status effects. A projectile (or drone) carries its gun's: what it puts on what it hits.
    uint8_t fx = ST_NONE, fxCap = 1, fxFlags = 0;
    float fxPow = 0, fxDur = 0, fxCd = 0;
    // The last things it put its effect on, and when: once per target, or once a beat for drones. (More than one is
    // remembered, or a shot that touches two targets would take turns between them, tick after tick.)
    struct FxHit { uint32_t id = 0; int tick = 0; };
    FxHit fxHits[4];
    uint8_t fxHitNext = 0;
    bool fxFirst(uint32_t target, int now, int again = 1 << 30) {  // not on this target yet (not in the last `again` ticks): it counts from now on
        for (FxHit& h : fxHits)
            if (h.id == target) {
                if (now - h.tick < again) return false;
                h.tick = now;
                return true;
            }
        fxHits[fxHitNext++ % 4] = {target, now};
        return true;
    }
    std::unique_ptr<Effects> st;  // what is on this entity (null: nothing has ever been)
    int age = 0;           // ticks since creation
    int gx0 = 0, gy0 = 0;  // spatial grid origin cell (for pair de-duplication)
    std::unique_ptr<TankData> tank;
};

// A connected browser. Owned by main.cpp; rooms only keep pointers.
const int DEV_CODE_MIN = 8;   // a developer code shorter than this is refused when the server starts
const int DEV_CODE_MAX = 64;  // and so is a longer one than this (the start screen's box holds no more)

struct Client {
    void* conn = nullptr;
    std::string addr;       // the address it connected from (set by the host; empty = unknown). Tag uses it to recognise a player who reloads the page
    class Room* room = nullptr;
    std::string name;
    uint32_t tankId = 0;
    int team = -1;
    Vec2 cam;
    float fov = 2000;
    double keepScore = 0;   // score carried over to the next life
    double keepFree = 0;    // ...the part of it that cost nothing (TankData::freeScore)
    uint32_t spectate = 0;
    bool played = false;    // has spawned at least once (menu spectators don't count as players)
    int playedTick = 0;     // ...and since when (the Sandbox's host is who has played longest: Room::sandHost)
    bool dev = false;       // entered the developer code: spawns as Developer and may pick any class
    int devTries = 0;       // wrong codes sent on this connection
    double devNext = 0;     // the earliest moment (developer-code clock, seconds) this connection may send another code
    bool codesOk = true;    // developer codes and staff tokens are looked at (false: the page is not known to be this server's own, net::Conn::foreignPage)
    // Controlling a dominator: the player's own tank is put away and comes back when they let go.
    bool inDom = false;
    double domScore = 0;
    double domFree = 0;     // the part of domScore the tank had for free (TankData::freeScore)
    int domDef = 0, domPts = 0;
    int domSkills[S_COUNT] = {0};
    int domKills = 0, domAssists = 0, domBossKills = 0, domPolys = 0;  // the kill bar and the polygons destroyed; those made from the seat are added here
    uint32_t domTank = 0;       // the tank that was put away: what it had damaged still pays its player (Room::damageShares)
    int domSpawn = 0;           // when the tank's life began (TankData::spawnTick): the seat is part of it
    // The tank comes back as it left: same place, same health and shield (as parts of the maximum),
    // no spawn protection. So the key is neither a repair nor a trip home.
    float domHp = 1, domShield = 1;
    Vec2 domPos;
    int domHurtAgo = 100000;    // how long before it was put away the tank was last damaged
    std::vector<Entity::Hit> domHits;  // ...by whom, and who hit it last (Entity::hits, lastHitBy): the seat does not wipe that
    uint32_t domHitBy = 0;
    int domHitTeam = TEAM_FOOD, domHitTick = -100000;
    int domSince = 0;           // the tick the player took the seat (a team-mate may take over after SEAT_TURN)
    int domReadyTick = 0;       // the key does nothing before this tick (SEAT_COOLDOWN after leaving a seat)
    int leashWarnTick = -100000;  // Mothership: when its driver was last told it can go no farther
    uint32_t uid = 0;           // this client's number in its arena, never used twice (a pointer can be)
    // Idle players: the tick of the last thing the player did (a keep-alive or an input that repeats
    // the one before is not doing something), the keys of the last input, and whether they were warned.
    int lastActTick = 0;
    uint32_t lastInput = 0xffffffffu;
    bool idleWarned = false;
    int sandSayTick = -100000;  // Sandbox: when one of this player's commands was last announced to everyone
    // Snapshots (proto.cpp). What the last one sent to this client held, in the order sent: an
    // object the client already has from it goes out in short form (where it is, not what it is).
    struct Seen {
        uint32_t id; uint32_t score; uint64_t sig; uint32_t st = 0, tether = 0;  // st, tether: its status effects as last sent
        uint16_t qx = 0, qy = 0;  // quiet polygons: where it was last sent (quantised) and its health...
        uint8_t qhp = 0;
        bool quiet = false;       // ...whether that record was tagged quiet...
        uint8_t omit = 0;         // ...and how many snapshots in a row have left it out since
    };
    std::vector<Seen> seen;
    uint32_t snapSeq = 0;   // snapshots sent so far
    int snapQuiet = 1 << 20;  // ticks since the last one (a client on the start screen is not sent every tick)
    int waveAt = 0;         // Siege with respawn waves: an attacker that died comes back at this tick...
    bool waveWait = false;  // ...and has already asked to
    float sandTokens = 6;   // Sandbox: allowance for spawn commands, refilled over time
    int sandTick = 0;
    // Chat: a small allowance that refills over time, and the last line said (repeats are refused).
    bool removed = false;   // kicked or banned: nothing of theirs is kept (Room::holdTank)
    int helpTick = -100000; // when their tank last hit or healed something (Room::helping)
    float chatTokens = 3;
    int chatOwnTick = 0;    // when this connection last said a line (or joined): CHAT_OWN_TICKS
    int chatTick = 0, chatWarnTick = -100000, lastChatTick = -100000;
    std::string lastChat;
    // Keep the tank: this tab's secret, TOKEN_BYTES random bytes (packet 11). Empty: the tab sent
    // none (an old page, or the self-test), and the tank goes when the connection does, as before.
    std::string token;
    int backTeam = -1;  // Tag: the team this player's tank was on when it was destroyed while they were away (-1 = none)
    // Moderation (moderation.cpp): 0 a player, 1 a moderator, 2 an admin, given by a staff token typed
    // into the start screen's code box (packet 5). It lasts as long as the connection.
    uint8_t role = 0;
    int reportTick = -100000;   // when this player last sent a chat report ($report)
};

class Room {
public:
    Room(Mode mode, uint32_t seed);                  // an arena that always plays one mode
    Room(Variant v, uint32_t seed);                  // ...or one version of a mode
    Room(std::vector<Mode> options, uint32_t seed);  // a slot: every new game picks one of these modes at random...
    Room(std::vector<Variant> options, uint32_t seed);  // ...or one of these versions
    ~Room();
    Room(const Room&) = delete;             // every Room is in allRooms(): a copy would not be
    Room& operator=(const Room&) = delete;

    // Set by the host: deliver a packet to a client.
    std::function<void(Client&, const std::string&, bool binary)> send;

    void addClient(Client* c);
    void removeClient(Client* c);
    void onMessage(Client& c, const uint8_t* data, size_t n);
    void tick();
    void announce(const std::string& text) { sendMsg(nullptr, text); }
    void setBots(int n);        // how many bots fill the arena when it is empty (call before the first tick)
    int players() const;        // clients with a live tank, and tanks waiting for their player (away())
    bool helping(const Client& c) const;  // counts as one of the team (Boss Rush: only while it does something for it)
    int away() const;           // tanks waiting for their player to come back (Room::holdTank)
    bool awake() const { return !clients.empty() || away() > 0 || sandUsed_; }  // has to be ticked (an arena with nobody in it is frozen)
    int maxPlayers = 40;        // spawn requests beyond this are refused
    // Score a tank earned: all of it but what it had for free (TankData::freeScore). Kills and bounties pay from this.
    static double earnedScore(const TankData& t) { return std::max(0.0, t.score - t.freeScore); }
    static double keptFree(const TankData& t, double keep) {  // the free part of what a tank carries over
        return t.score > 0 ? keep * std::clamp(t.freeScore / t.score, 0.0, 1.0) : 0;
    }

    int freeLevel = MAX_LEVEL;  // holding the level-up key raises a tank to this level for free (0 = off)
    std::string devCode;        // code that unlocks the Developer tank (empty = nobody can)
    // Guessing protection for that code, shared by every arena (see the top of session.cpp). Wrong codes
    // are counted per address. The self-test moves the guard's clock with devClockShift (seconds).
    static inline double devClockShift = 0;
    static inline bool devQuiet = false;  // the self-test sets it: no line in the server's log for a lock-out
    static size_t devGuardCount();   // addresses the guard currently remembers
    static void devGuardClear();     // forget them all
    int bossEvery = 6 * 60 * TICK_RATE;  // ticks between boss visits (0 = no bosses)
    int closeEvery = 0;         // close and restart the arena after this many ticks (0 = never)
    // Multiplier on the mutation odds in defs.cpp (0 = no mutated polygons). Set mutationDefault before
    // creating a Room so that the polygons it starts with already follow it.
    static inline double mutationDefault = 100;
    double mutationScale = mutationDefault;
    // Chat between players (--no-chat turns it off). Like mutationDefault, set chatDefault before creating a Room.
    static inline bool chatDefault = true;
    bool chat = chatDefault;
    // How well the bots play: 0 easy, 1 normal, 2 hard, 3 mixed (every bot rolls its own). --bot-level sets the default.
    static inline int botLevelDefault = 1;
    int botLevel = botLevelDefault;
    // Idle players. A player who does nothing for this many seconds (--idle-seconds; 0 = never) is
    // sent back to the start screen: the tank is removed, the place on the team and among the bots
    // is given up. A player on the death screen gets half as long. Like chatDefault, set idleDefault
    // before creating a Room.
    static inline int idleDefault = 180;
    int idleTicks = idleDefault * TICK_RATE;
    // Keep the tank, and the abuse it allowed: tanks one address may have in the whole server, in
    // play and waiting for their player together (main.cpp sets it to --max-per-ip; 0 = no limit).
    // A tab that closes while its address is at the limit does not leave a waiting tank behind: its
    // tank goes with its connection, as every tank did before tokens. Without this, one address could
    // open a tab, spawn, close it and repeat, and fill every arena with waiting tanks in seconds,
    // because --max-per-ip only counts connections that are open.
    static inline int tanksPerAddr = 0;
    static int tanksFrom(const std::string& addr, const Client* except);  // ...counted over every arena
    int statHoldRefused = 0;  // tanks not kept because their address was at the limit
    int siegeWave = SIEGE_WAVE;  // Siege: seconds between the attackers' respawn waves (0 = no waves)
    // Bandwidth and CPU (--snapshot-rate, --quiet-polygons, --no-sleep; set before the first tick).
    static inline int snapEvery = 1;      // a playing client gets one snapshot in this many ticks (30 a second at 1)
    static inline int quietEvery = 3;     // a quiet polygon is sent at least once in this many snapshots (1 = every time)
    static inline bool entitySleep = true;  // polygons that sit still skip movement and collisions with each other
    // The global leaderboard: the best players of every arena, as the JSON list the lb message carries.
    // main.cpp rebuilds it once a second between ticks (Room::buildGlobalBoard), so arenas that tick on
    // threads of their own only ever read it.
    static inline std::string globalBoard = "[]";
    static std::string buildGlobalBoard();
    // Moderation (moderation.cpp). Set by the host: close a client's connection, or every connection
    // from an address. Commands come from onMessage, on the network's thread.
    static inline std::function<void(Client&)> kickClient;
    static inline std::function<int(const std::string&)> kickAddr;
    void staffNotice(const std::string& text) { sendMsg(nullptr, text); }  // a broadcast ($broadcast)
    bool asleep(const Entity& e) const;  // a polygon that sits still (entity sleep)
    void closeArena(const std::string& reason);  // send in the arena closers, then start a fresh round
    static std::vector<int> bossDefs();           // the class index of every boss (Sandbox offers them in its panel)
    float waveAimFix(const Entity& e, float dist) const;  // bots: angle to aim off by so a weaving bullet (Desmos line) arrives on target
    bool closing() const { return closeTick_ >= 0; }
    // The snapshot this client would get if nothing were left out: every object in full. The
    // self-test decodes it beside the real stream to prove that the short form loses nothing.
    std::string fullSnapshot(const Client& c) const { return writeSnapshot(c, true, nullptr); }

    Mode mode = M_FFA;          // the rules of the game being played
    bool maze = false;          // ...on a maze map (M_MAZE and M_MAZEDOM always are; Siege's map is its own)
    bool portal = false;        // ...with wormholes
    std::vector<Variant> options;  // what this slot may turn into when a game ends
    std::string baseKey;        // the rules' own key ("2tdm" for "portalmaze2tdm"): the client describes the mode by it
    std::string slot;           // name of the slot (the WebSocket path); set by the host
    std::string key, title;     // current mode
    bool domMode() const { return mode == M_DOM || mode == M_MAZEDOM; }   // classic Domination rules
    bool rushMode() const { return mode == M_RUSH || mode == M_ENDLESS; }  // sanctuaries and boss waves
    // Modes with no ending of their own: only these are restarted by the --arena-minutes timer.
    bool narrowMap() const { return maze || mode == M_SIEGE || mode == M_ASSAULT; }  // corridors one cell wide: smaller polygons
    bool openEnded() const { return mode == M_FFA || mode == M_MAZE || mode == M_TDM2 || mode == M_TDM4 || mode == M_TAG; }
    bool bountyMode() const { return !rushMode() && mode != M_SANDBOX && !(mode == M_BR && !brBegun_); }
    float W = 5000, H = 5000;
    int tickNo = 0;
    double startScore = 0;  // everyone spawns with at least this much score (--start-level)
    std::vector<Client*> clients;
    std::vector<Entity*> ents;

    // Stats helpers used by the self-test.
    int statKills = 0, statCaptures = 0, statRounds = 0, statBosses = 0, statBossKills = 0, statWins = 0;
    int statChats = 0;
    int statAssists = 0, statMutations = 0, statEvolved = 0, statCrashers = 0, statMerges = 0, statGroups = 0;
    int statDeaths = 0, statCrasherDeaths = 0;
    int statBounties = 0, statTagged = 0, statFlagCaps = 0, statFlagGrabs = 0, statDodges = 0, statTrapCaps = 0;
    // status effects: applied, displaced by the two-effect limit, kills by damage over time, Thermal Shocks, jumps (Wildfire, Tesla), tethers
    int statFx[ST_LAST + 1] = {0};
    int statFxDisplaced = 0, statFxRefused = 0, statDotKills = 0, statThermal = 0, statJumps = 0, statTethers = 0, statSparks = 0;
    int statSentries = 0;  // Sentries that came to the nest
    int statShinySentries = 0;  // ...and how many of all the Sentries were shiny
    int statFoodGroups = 0;        // polygon groups spawned (Room::spawnFood)
    int statIdle = 0, statHandovers = 0;  // players sent back to the start screen for being idle; seats taken over from a team-mate
    int statHeld = 0, statResumed = 0, statTakenOver = 0;  // tanks kept for a player who left; tanks a returning tab got back; tanks another tab took over
    std::vector<int> statClassKills, statClassDeaths;  // per class index: tanks destroyed by it, and times it was destroyed by a tank
    int bestWave() const { return bestWave_; }
    int wave() const { return wave_; }
    bool battleBegun() const { return brBegun_; }
    int countKind(Kind k) const;
    std::string summary() const;
    // The map grid and the state of a Siege, read by the self-test.
    int gridCols() const { return cols_; }
    int gridRows() const { return rows_; }
    float gridCell() const { return cell_; }
    bool gridWall(int cx, int cy) const { return wallAt(cx, cy); }
    int siegeZoneAt(Vec2 p) const;  // how many gates lie between a point and the attackers' start (-1 = a wall, or off the map)
    int siegeTaken() const { return siegeTaken_; }
    int siegeLeft() const { return std::max(0, (siegeEnd_ - tickNo) / TICK_RATE); }  // seconds on the clock
    bool siegeOvertime() const { return siegeOver_; }
    // Portal versions, read by the self-test: the wormholes, and how many tanks went through.
    struct Wormhole {
        uint32_t id = 0, twin = 0;  // the wormhole a tank comes out of
        Vec2 pos;
        int born = 0, openAt = 0, closeAt = 0, goneAt = 0;  // ticks: it opens, is open, closes, and is gone
        uint8_t hue = 0, phase = 255;  // the colour its pair is drawn in; the phase last sent to the clients
        bool open(int tick) const { return tick >= openAt && tick < closeAt; }
    };
    const std::vector<Wormhole>& wormholes() const { return holes_; }
    int statWarps = 0, statHoleSets = 0;
    bool spotOpen(Vec2 p, float r) const { return openSpot(p, r); }
    std::vector<std::pair<Vec2, float>> objectiveSpots() const;  // what a maze keeps clear of walls, and wormholes keep away from
    int assaultHeld() const;    // Assault: dominators Green holds
    int assaultDoms() const { return int(assaultDoms_.size()); }
    int assaultLeft() const { return std::max(0, assaultClock_ / TICK_RATE); }  // ...seconds on its clock
    bool assaultPaused() const { return assaultPaused_; }
    int assaultClockTicks() const { return assaultClock_; }
    bool assaultDoorOpen(int group) const { return group >= 0 && group < int(assaultOpen_.size()) && assaultOpen_[size_t(group)]; }
    uint32_t assaultSanct(int group) const { return group >= 0 && group < int(assaultSancts_.size()) ? assaultSancts_[size_t(group)] : 0; }
    int groundAt(Vec2 p) const;  // Assault: what the map has drawn there (see the G_ values in assault.cpp); -1 off the map
    int quadrantOf(Vec2 p) const;  // Portal versions: which part of the map (0 top left, 1 top right, 2 bottom left, 3 bottom right), -1 the wall between
    Vec2 zoneCentre(Vec2 p) const;  // Battle Royale: the middle of the safe circle (in a portal version, of the one in p's part)
    Vec2 hill() const { return hill_; }
    bool safeAt(Vec2 p) const { return inZone(p); }  // Battle Royale: inside the safe circle (read by the self-test)
    Vec2 flagAt(int team) const { return team >= 0 && team < int(flags_.size()) ? flags_[size_t(team)].pos : Vec2{}; }  // Capture the Flag
    uint32_t domEnt(int i) const { return i >= 0 && i < int(doms_.size()) ? doms_[size_t(i)].ent : 0; }  // a dominator by its number

private:
    struct Base {
        float x, y, w, h;
        int team;
        float reach = 0;  // how far from its middle its protector's guns carry (0: none)
        bool nearGuns(Vec2 p) const { return reach > 0 && (p - Vec2{x + w / 2, y + h / 2}).len2() < (reach + 250) * (reach + 250); }
    };
    struct Dom { Vec2 pos; uint32_t ent = 0; };
    // Capture the Flag: a flag is mode state, not an entity. It rides on its carrier, lies where the
    // carrier died, or stands at home.
    struct Flag { Vec2 home, pos; int team = 0; uint32_t carrier = 0; bool atHome = true; int dropTick = 0; };
    struct BotSlot { std::string name; int team = -1; uint32_t ent = 0; int respawnAt = 0; double keep = 0, keepFree = 0; uint32_t by = 0; };  // by: Sandbox, the player (Client::uid) who added it

    // --- the arena itself (room.cpp)
    void configure(Variant v);  // map size, teams, maze and bot list for a mode
    void populate();         // dominators, sanctuaries, protectors, shapes
    void makeBots(int n);
    void resetArena(bool sameMode = false);  // sameMode: do not pick the slot's next mode
    Entity* create(Kind k);
    Entity* get(uint32_t id) const;
    void flushPending();
    void sweep();
    void modeLogic();

    // --- the newer modes (modes.cpp)
    void win(const std::string& text, const std::string& sub, int color);  // announce a result; the arena then closes
    void bountyLogic();        // once a second: who is the leader, and what are they worth
    std::vector<int> teamMembers() const;  // Tag: tanks, waiting bots and dead players on each team
    void tagLogic();
    void tagConvert(Entity& victim, Entity& killer);
    void brLogic();
    bool inZone(Vec2 p, float margin = 0) const;  // Battle Royale: inside the safe circle?
    void setupMotherships();
    void motherThink(Entity& e);
    Vec2 motherLeash(Entity& e, Vec2 mv);  // a player's steering, cut off at MOTHER_LEASH from the Mothership's post
    void motherLogic();
    void kothLogic();
    void setupSiege();
    void siegeLogic();
    void siegeCapture(Entity& dom, Entity* killer);
    Vec2 siegePost(int team);                  // bots: somewhere to stand by the current objective
    bool siegeShut(int cell, int team) const;  // is this cell a gate that still stops tanks of `team`?
    bool siegeBarred(const Entity& e, Vec2 to) const;  // is there a shut gate between this body and that point?
    int siegeNextWave() const;                 // the tick of the attackers' next respawn wave
    void setupFlags();
    void ctfLogic();
    void sendHome(Flag& f);
    const Flag* carriedBy(uint32_t tank) const;

    // --- Portal versions (portal.cpp)
    std::vector<Wormhole> holes_;
    int nextHoleTick_ = 0;
    uint32_t nextHoleId_ = 1;
    void portalLogic();               // every tick: open and close wormholes, and send tanks through
    bool openHoleSet();               // four wormholes in two linked pairs, placed symmetrically
    bool holeSpotOk(Vec2 p) const;
    void warp(Entity& e, const Wormhole& from, const Wormhole& to);
    void bringDrones(const Entity& e, Vec2 from);  // a tank was put somewhere else: its drones come along
    void portalWalls();               // the wall between the four parts (and nothing else, on an open map)
    Vec2 routeStep(const Entity& e, Vec2 to);
    // bots: the way towards a point, through a wormhole when it is in another part
    bool holesSeen_ = false;          // this game's first wormholes have been announced
    int holeKind_ = 0;                // which parts the next set links: across, side to side, or top to bottom (they take turns)
    int hillMoveTick_ = 0;            // King of the Hill, portal versions: the hill moves to another part now and then
    // --- Assault (assault.cpp)
    std::vector<uint8_t> ground_;     // per cell: what the hand-drawn map put there (G_ values); empty in every other mode
    std::vector<Vec2> assaultDomSpots_, assaultSanctSpots_, assaultGreenSpawn_;
    std::vector<int> assaultDomGroup_;  // ...each dominator's sanctuary (the nearest)
    std::vector<uint32_t> assaultDoms_, assaultSancts_;  // the entities
    std::vector<uint8_t> assaultOpen_, assaultFallen_;   // per sanctuary: its door is open; it has been destroyed
    int assaultClock_ = 0;            // ticks left on Green's clock (it stands still while Blue holds half the dominators)
    bool assaultPaused_ = false;
    std::string assaultMapName_;
    void generateAssaultMap();
    void setupAssault();
    void assaultLogic();
    void assaultCheck(bool tick);
    void assaultCapture(Entity& dom, Entity* killer);
    void openDoors(int group);
    Vec2 assaultSpawnPoint(int team);
    bool doorShut(int cx, int cy, int team) const;  // a closed sanctuary door: a wall to Blue, a way through for Green
    // Positions the newer modes set up, needed before they exist (generateMaze keeps them clear).
    Vec2 sanctSpot(int i) const;
    Vec2 hillSpot(int quadrant) const;
    Vec2 motherSpot(int team) const;
    Vec2 flagHome(int team) const;

    // --- maps, walls and teams (map.cpp)
    void generateMaze();
    void generateSiegeMap();  // Siege: a fixed map drawn by hand (walls, gates, bases, spawn zones)
    Vec2 siegeSpawnPoint(int team);  // where a tank of this team comes back: it follows the front
    Vec2 domSpot(int i) const;
    void setupTeams();
    void setupDominators();
    void setupProtectors();
    int smallestTeam() const;
    bool wallAt(int cx, int cy) const;
    bool openSpot(Vec2 p, float r) const;
    bool resolveWalls(Entity& e);
    Vec2 nearestOpen(Vec2 p, float size, int team) const;
    bool crossesParts(const Entity& e) const;  // Portal versions: may it pass the wall between the parts? (bosses and their drones)
    bool los(Vec2 a, Vec2 b, int team) const;

    // --- simulation (combat.cpp)
    void buildGrid();
    template <class F> void query(Vec2 p, float r, F&& fn);
    void thinkTank(Entity& e);
    void thinkDrone(Entity& e);
    void updateGuns(Entity& e);
    void fireGun(Entity& e, int gi);
    void updateTurrets(Entity& e);
    void thinkProjectile(Entity& e);
    Entity* launch(Entity& from, Entity* tank, const GunDef& g, Vec2 origin, float ang, float scale);
    std::vector<Entity*> satellitesOn(uint32_t owner, float orbit);         // Whirlwind line: a tank's satellites on one circle
    float orbitPlace(const Entity& tank, const GunDef& g, float ang);       // ...where on it a new one goes
    void orbitDeal(const TankDef& d, std::vector<Entity*>& kept);           // ...and where the ones kept through a class change go
    bool targetable(const Entity& x, int team) const;
    uint32_t pickTarget(Vec2 from, int team, float range, float dir, float arc, bool foodToo);
    uint32_t pickAlly(const Entity& self, Vec2 from, float range, float dir, float arc);  // most hurt team-mate nearby
    void collide();
    void collidePair(Entity& a, Entity& b);
    void hurt(Entity& e, float amount, Entity* src, const char* cause);
    void creditHit(Entity& e, uint32_t by, float dealt);  // remember who did how much (score is shared by damage)
    // --- status effects (status.cpp)
public:
    // Put `what`'s effect on `v`. `what` is the projectile, drone or trap that carries it; `by` is the
    // tank behind it. False if nothing changed (immune, spawn-protected, refused by the two-effect limit,
    // on cooldown). Public so that the self-test can set up exact situations.
    bool applyStatus(Entity& v, Entity& what, Entity* by);
    // The same, from bare numbers. `owner`: whose it is when `by` is null because that tank is put away (its player sits in a dominator: Room::fighter).
    bool applyFx(Entity& v, uint8_t fx, float pow, float dur, int cap, uint8_t flags, float cd, Entity* by, uint32_t owner = 0);
    float fxResist(const Entity& v, int st) const;  // how much of an effect reaches this target (0 = immune)
    Entity* entity(uint32_t id) const { return get(id); }
    void hurtFor(Entity& e, float amount, Entity* src) { hurt(e, amount, src, nullptr); }  // the self-test: one direct hit
    void breakTethers(uint32_t id);  // every Leech tether held by this tank or on this entity breaks (a wormhole, a death)
private:
    void statusLogic();           // every tick: damage over time, tethers, auras, and effects running out
    void dotHurt(Entity& v, float dmg, uint32_t by, bool shieldFirst, const char* cause);
    void onFxDeath(Entity& e);    // Wildfire's jump and Meteor's sparks, when what carried them dies
    void fireOnDeath(Entity& p);
    void integrate();
    void reap();

    // --- spawning, levels, score, polygons and populations (spawning.cpp)
    Entity* spawnNpc(const char* def, Role role, int team, uint8_t color, Vec2 pos, float size, float hp);
    std::vector<uint32_t> nestSentries_;  // Sentries guarding the nest (FFA)
    void spawnSentry();
    void shinySentry(Entity& e);  // now and then a Sentry is shiny (rush.cpp)
    // `free`: the part of `score` that cost nothing (TankData::freeScore). A start below --start-level is
    // raised to it, and what that adds is free too.
    Entity* spawnTank(const std::string& name, int team, double score, Client* c, int slot, double free = 0);
    void spawnPlayer(Client& c);  // put a client's tank into the arena (its name and team are already set)
    Vec2 spawnPoint(int team);
    Vec2 randomOpenPoint(float r);
    void refresh(Entity& e);
    void setDef(Entity& e, int def);
    void giveStarters(Entity& e);  // Necromancer line: top up to the class's starter drones
    void setLevel(Entity& e, int level);  // Sandbox: put a tank at a level, skill points handed back
    void addScore(Entity& e, double s);
    void addFreeScore(Entity& e, double s);  // score that cost nothing: counted in TankData::freeScore too
    std::vector<int> upgradeOptions(const TankData& t) const;
    void spawnFood(bool nest);
    void setFood(Entity& e, int type, int tier, int mut, bool crasher);  // (re)apply a polygon's stats
    void evolveFood();   // once a second: a few polygons grow into the next shape or size
    struct Share { Entity* tank; float frac; };
    Entity* fighter(uint32_t id) const;  // the tank with this id, or the seat its player has taken since (it is put away meanwhile)
    Entity* foe(uint32_t id) const;      // fighter, or a tank destroyed in this very tick: two tanks can destroy each other
    std::vector<Share> damageShares(const Entity& e, int window) const;  // living players and their part of the damage
    void onTankDeath(Entity& e);
    void manageFood();
    void manageBots();

    // --- bosses, Boss Rush and Endless Boss Rush (rush.cpp)
    void spawnBoss();
    Entity* makeBoss(const char* kind, Vec2 pos, float hpScale);
    std::string bossLabel(const Entity& e) const;  // "Vexa the Elite Gunner", or just "Paladin"
    void setupSanctuaries();
    void rushLogic();   // Boss Rush: waves, victory, defeat
    void spawnWave();
    void rushWave(int players);     // Boss Rush: different bosses every game
    void endlessWave(int players);  // Endless, waves 1 to 20: the big ones on fixed waves
    void randomWave(int players);   // Endless, wave 21 and on: anything goes
    std::vector<const char*> waveGuests();  // now and then somebody comes uninvited
    Entity* waveBoss(const char* kind, float hpScale);  // one boss of the wave, in the next corner
    void waveEscorts(const std::vector<const char*>& kinds, int count, float hpScale, int players);  // the lesser bosses of a wave
    int sanctuariesAlive() const;  // sanctuaries the players currently hold
    bool sanctuaryHeld(const Dom& d) const;

    // --- Sandbox (sandbox.cpp)
    void sandboxCommand(Client& c, ByteReader& r);
    bool toolCommand(Client& c, Entity& e, uint32_t cmd, uint32_t a, uint32_t b, Vec2 at);  // the operator tools (Sandbox panel, Developer tank)
    void sendWalls();              // the map's walls changed (the wall tool): every client gets them again
    void repairTank(Entity& e);    // full health and shield

    // --- chat and moderation (moderation.cpp)
    void chatLine(Client& c, Entity* e, const std::string& raw, bool team);  // packets 9 and 12
    void staffCommand(Client& c, const std::string& line);  // a chat line that starts with $
    bool splitWho(const std::string& text, std::string& who, std::string& tail, Client& asker);  // a command's player, and what follows
    Client* findClient(const std::string& who, Client& asker);  // by #number or name; tells the asker why not
    struct ChatRec { int tick; std::string when, name, addr, text; uint32_t uid; bool team; };
    std::vector<ChatRec> chatLog_;  // the last CHAT_LOG_SECONDS of this arena's chat, for reports
    Client* sandHost();            // Sandbox: the player who may use the commands that change the arena for everyone
    void sandSay(Client& c, const std::string& everyone, const std::string& self);  // announce a command, or (too soon after the last) tell only its player
    void sandPrune();              // forget bosses that are gone
    void sandLeft();               // once a second: put the Sandbox back to how it started when its players have gone

    // --- clients and their packets (session.cpp; addClient, removeClient and onMessage are public)
    Client* clientByUid(uint32_t uid) const;
    void toggleDominator(Client& c);   // the "control a dominator" key (also drives the Mothership)
    void releaseDominator(Client& c);  // give the dominator back to the computer and respawn the player's tank
    void idleLogic();              // once a second: warn idle players, then send them back to the start screen
    void dropIdle(Client& c);
    // Keep the tank. A record per player who left: their tank (while it waits) or the score they carry over.
    struct Held {
        std::string token;
        uint32_t tank = 0;    // the tank waiting for its player; 0 = gone (removed, or destroyed while they were away)
        int until = 0;        // tick: the tank is removed then; once it is gone, the record is forgotten then
        double keep = 0;      // score carried over to the next life (when there is no tank)
        double keepFree = 0;  // ...the part of it that cost nothing (TankData::freeScore)
        std::string name, addr, fate;  // fate: what became of the tank, told to the player when they come back
        int team = -1;
        uint32_t uid = 0;     // the player's Client::uid: the Sandbox knows what is theirs by it
        int playedTick = 0;   // Client::playedTick
        bool dev = false;
    };
    std::vector<Held> held_;
    // The player's tab has gone (or another tab took over): keep their tank, or their score. True if a
    // tank was kept. `handover`: another tab with the same token takes the tank at once (Room::takeOver),
    // so nothing is left waiting and Room::tanksPerAddr does not apply.
    bool holdTank(Client& c, bool handover = false);
    void resumeTank(Client& c);    // a tab sent its token: give back the tank or the score kept for it
    void takeOver(Client& o);      // another tab came with o's token: o's tank goes to it, o goes back to the start screen
    void forgetHeld(const std::string& token, const std::string& addr);  // what is kept for a token, or for an address, goes
    void holdLogic();              // every tick: remove tanks whose player did not come back in time, forget old records
    Held* heldByTank(uint32_t id);
    bool heldTank(uint32_t id) const;  // is this tank waiting for its player?

    // --- AI (ai.cpp)
    void botThink(Entity& e);
    void domThink(Entity& e);
    void protectorThink(Entity& e);
    void closerThink(Entity& e);
    void bossThink(Entity& e);
    void crasherThink(Entity& e);
    void botSpend(Entity& e);
    void botPlan(Entity& e);      // choose a difficulty, a class to aim for and a skill build
    int botUpgrade(const TankData& t, const std::vector<int>& opts);  // which of the offered classes to take
    bool botDodge(Entity& e, Vec2& mv);  // sidestep an incoming shot
    bool reaches(int from, int to) const;  // can class `from` upgrade (in any number of steps) into `to`?
    Vec2 pathStep(Vec2 from, Vec2 to, float radius, int team, bool crossParts = false);
    bool keptApart(const Entity& a, const Entity& b) const;  // Sandbox: two players, one of them with an unfair tool switched on
    Vec2 marchStep(const Entity& e, Vec2 to);  // a boss's way: straight over the walls, if it can float
    Vec2 pickGoal(Entity& e);
    float bulletSpeedOf(const Entity& e) const;

    // --- protocol (proto.cpp)
    void sendInit(Client& c);
    void sendUpdates();
    std::string writeSnapshot(const Client& c, bool allFull, std::vector<Client::Seen>* sent) const;
    void sendBoards();
    void sendMsg(Client* c, const std::string& text);  // nullptr = everyone
    void sendBanner(const std::string& text, const std::string& sub, int color);  // big centred announcement
    void sendChat(const Entity& from, const std::string& name, const std::string& text, bool team = false);  // a player's line, to everyone in the arena (team: its team only)
    uint8_t colorFor(const Entity& e, int viewerTeam) const;
    // A tank so faded (or vanished: alpha 0) that a client looking from `viewTeam` is not sent it at all.
    // Nothing else may give its place away to that client either: not the camera, not the bounty marker.
    static bool hiddenFrom(const Entity& e, int viewTeam) { return e.tank && (e.tank->vanish || e.tank->alpha < 0.02f) && e.team != viewTeam; }
    static uint8_t teamColor(int team);
    static const char* teamName(int team);

    static std::vector<Room*>& allRooms();  // every arena that exists (for Room::tanksFrom)

    Rng rng_;
    std::vector<Entity*> pending_;
    std::unordered_map<uint32_t, Entity*> byId_;
    uint32_t nextId_ = 1;
    struct ChatShare { float tokens; int tick; };
    std::map<std::string, ChatShare> chatShare_;  // chat: what each address may still say (all of its tabs together)

    // maze
    int cols_ = 0, rows_ = 0;
    float cell_ = 200;
    std::vector<uint8_t> walls_;
    std::string mazeStyle_;  // name of the wall layout rolled for this game

    // teams / domination
    int teamCount_ = 0;
    std::vector<Base> bases_;
    std::vector<Dom> doms_;
    std::vector<Dom> sancts_;           // Boss Rush sanctuaries
    std::vector<uint32_t> waveBosses_;  // Boss Rush: bosses of the current wave
    int wave_ = 0, waveNextTick_ = -1;
    int allLostTick_ = -1;  // Boss Rush: when the last sanctuary fell (-1 = at least one stands)

    // bosses and arena closing
    std::vector<uint32_t> bossEnts_;  // the bosses visiting right now (one, two or three arrive together)
    std::vector<int> bossBag_;        // shuffled list the next visitors are drawn from, so every boss turns up
    int nextBossTick_ = 0, bossSpawnTick_ = 0, nextBossCount_ = 1;
    bool bossWarned_ = false;
    std::vector<const char*> rushCel_, rushTerr_;  // Endless: this game's order of celestials and terrestrials
    std::vector<int> rushSpecial_;        // Boss Rush: the waves of this game that bring a special boss...
    std::vector<const char*> rushSeen_;   // ...and the special bosses that have been in it
    int waveTurn_ = 0;                    // the corner the next boss of a wave arrives in
    int closeAt_ = -1;      // a win was announced: close the arena at this tick
    int staffCloseAt_ = -1; // $close SECONDS: close it at this tick. The game goes on until then
    int closeTick_ = -1;    // when the closers arrived (-1 = arena open)
    int reopenTick_ = -1;   // when the fresh round starts
    int openedTick_ = 0;

    // --- state of the newer modes
    bool noBases_ = false;      // a team mode without bases (Tag, Mothership)
    uint32_t leaderId_ = 0;     // bounty: the tank with the highest earned score...
    double leaderBounty_ = 0;   // ...and the extra score for destroying it
    bool tagSeen_[4] = {false, false, false, false};  // Tag: teams that have had a member (an emptied team is out)
    bool brBegun_ = false;      // Battle Royale: the battle is on (no more spawns)
    int brStartTick_ = -1;      // when it begins (-1 = nobody has joined yet)
    bool brWaiting_ = false;    // the countdown is over, but there are not two tanks to fight yet
    int brBeganTick_ = 0, brStarters_ = 0;
    Vec2 brCentre_;
    float brRadius_ = 1e9f, brRadius0_ = 1e9f;
    uint32_t brClosers_[4] = {0, 0, 0, 0};
    std::vector<Dom> mothers_;  // Mothership: one per team, in team order
    Vec2 hill_;                 // King of the Hill
    int hillScore_[4] = {0, 0, 0, 0}, hillOwner_ = -1;  // owner: a team, -1 nobody, -2 contested
    int siegeEnd_ = 0, siegeTaken_ = 0;  // Siege: the tick the attackers' time runs out; dominators taken
    bool siegeOver_ = false;             // ...overtime: the clock is at zero and the game lasts while Blue keeps hitting the objective
    int siegeHitTick_ = -100000;         // ...when Blue last damaged the objective
    std::vector<Vec2> siegeSpots_;       // ...where the dominators stand, in the order they fall: the gates, then the Citadel
    std::vector<int> siegeGateCells_;    // ...the cell each gate plugs
    std::vector<uint8_t> siegeZone_;     // ...per cell: gates between it and the attackers' start (255 = wall); a gate's own cell counts as beyond it
    std::vector<std::vector<int>> siegeSpawn_[2];  // ...per team and zone: the cells its tanks respawn in
    std::vector<Flag> flags_;   // Capture the Flag
    int ctfScore_[2] = {0, 0}, ctfEnd_ = 0;
    bool ctfOvertime_ = false;
    int bestWave_ = 0;          // Endless Boss Rush: the furthest wave reached since the server started
    int sandBots_ = 0;          // Sandbox: bots asked for with the panel
    bool sandUsed_ = false;     // Sandbox: something may have been changed with the panel since it started
    int sandSeenTick_ = 0;      // ...and when somebody was last playing there
    int sandSwitchTick_ = -100000, sandSkillTick_ = -100000;  // Sandbox: when the host last cleared or restored the map, and last changed the bots' skill
    // Tag: who left the game on which team, and when. A tagged player who reloads the page is put
    // back on the team that tagged them instead of being dealt a new one.
    struct TagLeft { std::string addr; int team; int tick; };
    std::vector<TagLeft> tagLeft_;
    void tagRemember(const Client& c);  // note the team of a player who is leaving a Tag game
    int tagRecall(const Client& c);     // the team to put a returning player back on, or -1
    uint32_t sandHostUid_ = 0;  // Sandbox: the host (Client::uid), 0 = nobody is playing
    std::unordered_map<uint32_t, uint32_t> sandBossBy_;  // Sandbox: boss entity -> the player (Client::uid) who summoned it
    uint32_t nextClientUid_ = 1;

    // population
    std::vector<BotSlot> bots_;
    int botOverride_ = -1;  // bot count chosen by the host (-1 = each mode's own default)
    int foodCount_ = 0, nestCount_ = 0;
    int foodTarget_ = 300, nestTarget_ = 0;
    int ffaTeamSeq_ = 1000;

    // spatial hash
    float gcell_ = 120;
    int gcols_ = 0, grows_ = 0;
    std::vector<std::vector<Entity*>> grid_;
    std::vector<int> bfs_;  // scratch for pathfinding
    bool keepsClear_ = false;  // Boss Rush in a maze: the way pathStep found last keeps away from the bosses' corner guns wherever it can
};

// Visit every live entity whose circle touches the circle (p, r). Uses the grid built at tick start.
template <class F>
void Room::query(Vec2 p, float r, F&& fn) {
    int x0 = std::clamp(int(std::floor((p.x - r) / gcell_)), 0, gcols_ - 1);
    int x1 = std::clamp(int(std::floor((p.x + r) / gcell_)), 0, gcols_ - 1);
    int y0 = std::clamp(int(std::floor((p.y - r) / gcell_)), 0, grows_ - 1);
    int y1 = std::clamp(int(std::floor((p.y + r) / gcell_)), 0, grows_ - 1);
    for (int cy = y0; cy <= y1; cy++)
        for (int cx = x0; cx <= x1; cx++)
            for (Entity* e : grid_[size_t(cy) * gcols_ + cx]) {
                if (e->dead || e->hp <= 0) continue;
                if (std::max(e->gx0, x0) != cx || std::max(e->gy0, y0) != cy) continue;  // big entities: visit once
                float rr = r + e->size;
                if ((e->pos - p).len2() <= rr * rr) fn(*e);
            }
}

double levelScore(int level);  // total score needed to reach a level
