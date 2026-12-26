// Data definitions: tank classes (guns, upgrade tree), food polygons, colours.
// Everything about a tank class lives in defs_tanks.cpp (playable) or defs_bosses.cpp (computer-
// controlled), so adding a class is one block of data.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "util.hpp"

// Status effects (status.cpp: Room::applyStatus and Room::statusLogic). A gun whose GunDef::fx is
// set gives what it fires one of these: it lands on enemy tanks, polygons and drones it damages.
// 0 means none, so the numbers start at 1.
enum StatusId : uint8_t { ST_NONE = 0, ST_POISON = 1, ST_BURN, ST_ICE, ST_SHOCK, ST_ACID, ST_LEECH, ST_LAST = ST_LEECH };
// GunDef::fxFlags
enum FxFlag : uint8_t {
    FX_CHAIN = 1,     // Tesla: a Shock that lands jumps to one more enemy nearby
    FX_SPREAD = 2,    // Wildfire: when a tank or polygon it set burning dies, the Burn jumps to the nearest enemy
    FX_COMBO = 4,     // Catalyst: a Burn hit and a Frost hit from the same tank set off a Thermal Shock
    FX_AURA = 8,      // a trap that pulses its effect on everything near it instead of on what touches it (Miasma)
};

enum GunType : uint8_t {
    G_BULLET = 0, G_TRAP = 1, G_DRONE = 2, G_BLOCK = 3, G_SWARM = 4,
    G_DECOR = 5,   // drawn but never fires
    G_MINION = 6,  // spawns small tanks that shoot for you (Spawner, Factory)
    G_ORBIT = 7    // satellites that circle the tank (Whirlwind line); drawn without a barrel
};

// Geometry is in units of the tank's radius, angles in radians.
struct GunDef {
    float ang = 0;       // direction relative to the tank's facing
    float len = 1.9f;    // distance from tank centre to muzzle
    float w = 0.84f;     // barrel width at the base
    float asp = 1;       // muzzle width / base width (>1 flares out)
    float ox = 0;        // sideways offset
    float delay = 0;     // firing phase, 0..1 of the reload cycle
    float reload = 1;    // multiplier on the base reload time
    GunType type = G_BULLET;
    float speed = 1, dmg = 1, hp = 1;  // projectile stat multipliers
    float spread = 0.05f;              // random aim error (radians, total)
    float recoil = 1;
    float bsize = 1;                   // projectile size multiplier
    float life = 1;                    // projectile lifetime multiplier
    float wave = 0;      // bullets weave sideways (Desmos family); the sign picks which side they start towards
    int sub = -1;        // index into SUBS: the projectile carries guns of its own (missiles, pillboxes)
    bool indep = false;  // drones that ignore the cursor and hunt on their own
    bool armed = false;  // drones with a small gun of their own
    bool boom = false;   // blocks that curve back towards the tank (Boomer)
    bool heal = false;   // bullets that repair team-mates they touch (Healer, Sanctuary)
    float leash = 0;     // the projectile vanishes this far from where it was fired (0 = no limit)
    float knock = 0;     // shoves the tank it hits this hard, then is used up (Base Protector)
    bool merge = false;  // blocks that fuse with the same tank's other blocks when they touch (Assembler)
    uint8_t dshape = 0;  // drones: body drawn for them (0 = by class, 4 = square, 5 = pentagon, 6 = egg)
    bool alt = false;    // a secondary gun: fires on alt-fire (right-click or Shift), not with the main guns or autofire
    // Status effect carried by what this gun fires (StatusId; 0 = none). fxPow is its strength: damage a
    // second for Poison (a stack), Burn and Leech; the share of speed taken for Frost; the share added to
    // the reload for Shock; the share added to incoming damage for Acid. fxDur is in seconds.
    uint8_t fx = ST_NONE;
    float fxPow = 0, fxDur = 0;
    uint8_t fxCap = 1;   // Poison: stacks this gun can build up to (1 on hybrids, 3 on the dedicated Poison classes)
    uint8_t fxFlags = 0; // FxFlag
    float fxCd = 0;      // Shock: seconds before the same target can be shocked again (0 = the usual 4.5)
    float orbit = 0;     // G_ORBIT: radius of the satellites' circle, in tank radii (fire widens it, alt-fire narrows it)
    float orbitSpin = 0.06f;  // G_ORBIT: radians a tick the satellites turn round the tank
};

// An auto-turret mounted on a tank: it picks its own targets and fires by itself.
struct TurretDef {
    float ang = 0;       // where it is mounted: direction relative to the tank's facing...
    float dist = 0;      // ...and distance from the centre, in tank radii (0 = on top)
    float size = 0.5f;   // turret radius in tank radii; its guns are measured in turret radii
    float arc = PI;      // how far it can turn away from its mount direction (PI = all the way round)
    float range = 620;
    bool indep = false;     // never follows the cursor, even while fire is held (Rime)
    bool unslowed = false;  // prefers the nearest enemy that is not already slowed by Frost (Rime)
    std::vector<GunDef> guns;
};

// Guns carried by a projectile.
struct SubDef {
    std::vector<GunDef> guns;  // at most 4, measured in projectile radii
    float spin = 0;            // radians per tick (Twister)
    float accel = 0;           // forward push per tick (rockets)
    bool aim = false;          // turn towards the nearest enemy and only fire at it (pillbox)
    int delay = 6;             // ticks after launch before the guns start
    bool onDeath = false;      // the guns fire once, all together, when the projectile dies instead (Meteor's sparks)
};

enum BodyShape : uint8_t {
    SH_CIRCLE = 0, SH_TRI = 3, SH_SQUARE = 4, SH_PENT = 5,  // 3/4/5: the body itself is a polygon
    SH_HEX = 6, SH_MEGA = 7, SH_LAND = 8, SH_SPIKE = 12, SH_DOM = 20, SH_FORT = 21,  // 21: a round body on a dark octagon that turns with it (Anti-Tank Machine Gun)
    SH_NONA = 9, SH_HENDECA = 11,  // the body is a 9- or 11-sided polygon (celestials, the eternals)
    // More polygon bodies for bosses. 6, 7 and 8 above are smasher rings, so these are offset by 20.
    SH_BODY6 = 26, SH_BODY7 = 27, SH_BODY8 = 28
};
// How hard status effects bite on a computer-controlled class (Room::fxResist in status.cpp).
enum NpcClass : uint8_t { NC_AUTO = 0, NC_ELITE, NC_BIG };
enum AiStyle : uint8_t { AI_NORMAL, AI_SNIPER, AI_RAMMER, AI_DRONES, AI_TRAPPER, AI_SPIN };
// How a class is played. Worked out for every class when it is registered (classify() in defs_tanks.cpp);
// bots use it to choose their skill build (BOT_BUILDS in ai.cpp).
enum BotStyle : uint8_t {
    BS_BALANCED, BS_GLASS, BS_SNIPER, BS_SPRAY, BS_DRONES, BS_TRAPPER, BS_RAMMER, BS_HEAVY, BS_BRAWLER, BS_HEALER, BS_COUNT
};

struct TankDef {
    std::string name;
    int tier = 0;
    int minLevel = 0;
    std::vector<GunDef> guns;
    std::vector<TurretDef> turrets;
    std::vector<int> upgrades;
    uint8_t shape = SH_CIRCLE;
    float speed = 1, hp = 1, fov = 1, body = 1, size = 1;
    int maxDrones = 0;
    uint8_t necro = 0;    // bit mask of food types this class turns into drones when it destroys them
    float invis = 0;      // fades out by this much per tick while standing still and not firing
    bool godmode = false; // cannot be damaged when a developer drives it (protector, closer)
    float reach = 820;    // dominators: how far they can see a target
    float armourRing = 0; // dominators: damage from a tank that is farther away than this is cut to ARMOUR_FAR (0 = no such armour)
    float aimTurn = 0;    // dominators: the most its barrel turns in a tick, in radians, whoever aims it (0 = the usual: 0.12 for the computer, at once for a player)
    float zoom = 0;       // holding alt-fire slides the camera this far towards where the tank is aiming
    bool altFire = false; // has a secondary gun (GunDef::alt); worked out when the class is registered
    bool hidden = false;  // not part of the upgrade tree (dominators, protectors, closers, bosses)
    AiStyle ai = AI_NORMAL;
    // Skill points: how many each stat takes and which stats the class has at all (bit i = Skill i).
    // The Smasher line has five stats that go up to 10, and its Reload stat is "Engine Acceleration".
    int statCap = 9;
    uint16_t statMask = 0x3ff;
    bool engine = false;
    float spin = 0.025f;  // bosses that spin instead of aiming: radians per tick
    int maxTraps = 0;     // at most this many traps or blocks out at once; the oldest goes when another is laid (0 = no limit)
    int starter = 0;      // drones a tank is given the moment it becomes this class (Necromancer line)
    // Worked out when the class is registered, for the bots:
    float thrust = 0;     // how hard its main guns push it forwards when fired (rear thrusters: Tri-Angle line)
    float wave = 0;       // weave of its forward barrels (Desmos line), 0 = bullets fly straight
    bool waveSym = false; // the forward barrels weave to both sides (Helix, Triplex)
    uint8_t style = BS_BALANCED;  // BotStyle
    uint8_t npc = 0;      // NpcClass: how status effects treat a computer-controlled class (0 = by its role)
    bool minor = false;   // a small boss (Sentries): no announcement when it dies, no boss kill, no slot on the minimap
    int crashers = 0;     // a boss that keeps this many crashers round it (Blight Matriarch, Legionary Crasher)
    bool charge = false;  // a boss that closes right in, as rammers do, while it fights in its own style (Legionary Crasher)
    uint8_t look = 0;     // drawn like that polygon instead of a flat body (FoodDef::look; the Polygon Kings)
};

struct FoodDef {
    const char* name;
    uint8_t sides;  // 0 = circle
    float size, hp, dmg;
    int xp;
    uint8_t color;
    uint8_t look = 0;  // how the client draws it: 0 a flat polygon, 1 gem, 2 jewel, 3 cube, 4 tesseract, 5 present
};

// Every polygon comes in four sizes...
enum FoodTier : uint8_t { T_NORMAL, T_BETA, T_ALPHA, T_OMEGA, T_COUNT };
struct TierDef {
    const char* prefix;  // "" for the normal size
    float size, hp, dmg, xp;  // multipliers on the FoodDef
};
// ...and, very rarely, as a mutation: tougher, worth far more, and drawn differently.
enum Mutation : uint8_t { MU_NONE, MU_SHINY, MU_LEGENDARY, MU_SHADOW, MU_RAINBOW, MU_TRANS, MU_POLY, MU_COUNT };
struct MutationDef {
    const char* prefix;
    uint8_t color;    // 255 = keep the polygon's own colour
    float hp, xp;     // multipliers
    double oneIn;     // chance of 1 in this many polygons, before the server's --mutations scale
};
constexpr int FOOD_XP_CAP = 5000000;

// Colour indices shared with the client.
enum Color : uint8_t {
    C_BLUE = 0, C_GREEN = 1, C_RED = 2, C_PURPLE = 3,
    C_SQUARE = 4, C_TRIANGLE = 5, C_PENTAGON = 6, C_WALL = 7, C_EGG = 8, C_NEUTRAL = 9,
    C_ELITE = 10, C_CLOSER = 11, C_FINAL = 12,
    C_HEXAGON = 13, C_SHINY = 14, C_LEGENDARY = 15, C_SHADOW = 16,
    C_RAINBOW = 17, C_TRANS = 18, C_POLY = 19,  // drawn specially by the client (cycling, striped, 3D)
    C_ROGUE = 20,
    // the elements, for the bosses that use them and the barrels of the elemental classes
    C_POISON = 21, C_FIRE = 22, C_FROST = 23, C_VOLT = 24, C_ACID = 25, C_BLOOD = 26, C_COUNT = 27
};

enum Skill {
    S_BODY, S_HEALTH, S_BSPEED, S_BHEALTH, S_BPEN, S_BDMG, S_RELOAD, S_MOVE, S_REGEN, S_SHIELD, S_COUNT
};
extern const char* const SKILL_NAMES[S_COUNT];

enum FoodType {
    F_EGG, F_SQUARE, F_TRIANGLE, F_PENTAGON, F_HEXAGON,
    // rarer shapes (Room::spawnFood rolls them now and then; they do not grow into one another)
    F_HEPTAGON, F_OCTAGON, F_NONAGON, F_GEM, F_JEWEL, F_CUBE, F_TESSERACT, F_PRESENT, F_COUNT
};
constexpr int KING_TIERS = 5;  // every polygon has a Polygon King in this many tiers (defs_bosses.cpp, BOSS_KINDS)
constexpr int F_PLAIN = F_HEXAGON + 1;  // the five shapes that make up most of the map come first
extern const FoodDef FOODS[F_COUNT];
extern const TierDef TIERS[T_COUNT];
extern const MutationDef MUTATIONS[MU_COUNT];
// "Shiny Beta Pentagon", "Crasher"... The pointer stays valid for the life of the program.
const char* foodName(int type, int tier, int mut, bool crasher);

extern std::vector<TankDef> TANKS;
extern std::vector<SubDef> SUBS;
void buildTankDefs();
int tankIndex(const std::string& name);  // -1 if unknown
