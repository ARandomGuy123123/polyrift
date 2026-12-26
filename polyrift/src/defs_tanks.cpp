// The 175 playable classes, the guns their projectiles carry, and the upgrade tree that links them.
// buildTankDefs() also calls addComputerTanks() (defs_bosses.cpp) between the classes and the tree.
#include <cstdio>
#include <initializer_list>

#include "defs.hpp"
#include "defs_build.hpp"

using namespace defbuild;

namespace {

int addSub(const Guns& guns, float spin, float accel, bool aim, int delay) {
    SubDef s;
    for (const GB& b : guns) s.guns.push_back(b.g);
    s.spin = spin;
    s.accel = accel;
    s.aim = aim;
    s.delay = delay;
    SUBS.push_back(s);
    return int(SUBS.size()) - 1;
}

void link(const std::string& from, std::initializer_list<const char*> to) {
    int f = tankIndex(from);
    if (f < 0) std::fprintf(stderr, "defs: unknown class '%s'\n", from.c_str());
    for (const char* n : to) {
        int i = tankIndex(n);
        if (i < 0) std::fprintf(stderr, "defs: unknown upgrade '%s' for '%s'\n", n, from.c_str());
        if (f >= 0 && i >= 0) TANKS[f].upgrades.push_back(i);
    }
}
}  // namespace

// What the bots need to know about a class, worked out from its guns: whether firing pushes it
// forwards (rear thrusters), whether its forward barrels weave, and which skill build suits it.
static void classify(TankDef& t) {
    float thrust = 0, waveSum = 0, firstWave = 0, fastest = 99;
    int waves = 0, barrels = 0;
    bool heal = false, heavy = false;
    for (const GunDef& g : t.guns) {
        if (g.type == G_DECOR) continue;
        if (g.heal) heal = true;
        if (g.type != G_BULLET) continue;
        barrels++;
        fastest = std::min(fastest, g.reload);
        if (!g.alt) thrust -= std::cos(g.ang) * g.recoil / std::max(0.2f, g.reload);
        if (std::fabs(wrapAngle(g.ang)) < 0.3f) {
            if (g.wave != 0) {
                if (!waves) firstWave = g.wave;
                waves++;
                waveSum += g.wave;
            }
            if (g.reload >= 1.8f && g.dmg >= 1.3f) heavy = true;
        }
    }
    t.thrust = thrust;
    t.wave = waves ? firstWave : 0;
    t.waveSym = waves > 1 && std::fabs(waveSum) < 0.05f;
    if (t.ai == AI_RAMMER) t.style = BS_RAMMER;
    else if (heal) t.style = BS_HEALER;
    else if (t.ai == AI_DRONES || t.maxDrones >= 5) t.style = BS_DRONES;
    else if (t.ai == AI_TRAPPER) t.style = BS_TRAPPER;
    else if (thrust > 3) t.style = BS_BRAWLER;
    else if (t.ai == AI_SNIPER) t.style = BS_SNIPER;
    else if (heavy) t.style = BS_HEAVY;
    else if (barrels >= 4 || fastest <= 0.75f) t.style = BS_SPRAY;
    else t.style = BS_BALANCED;
}

void buildTankDefs() {
    TANKS.clear();
    SUBS.clear();
    auto sniperLike = [](TankDef& t, float fov) -> TankDef& { t.fov = fov; t.ai = AI_SNIPER; return t; };
    auto droneLike = [](TankDef& t, int cap, float fov) -> TankDef& { t.maxDrones = cap; t.fov = fov; t.ai = AI_DRONES; return t; };
    // "Auto-" classes: an existing class with an auto-turret on top.
    auto autoOf = [&](const std::string& name, const std::string& base) -> TankDef& {
        TankDef t = TANKS[size_t(tankIndex(base))];
        t.name = name;
        t.tier = 3;
        t.minLevel = 45;
        t.upgrades.clear();
        t.turrets.push_back(autoTurret());
        return add(t);
    };

    // The Smasher line has no bullets to improve: five stats, each of which takes 10 points, and
    // the Reload stat is its Engine Acceleration.
    auto smasherStats = [](TankDef& t) {
        t.statCap = 10;
        t.statMask = (1 << S_BODY) | (1 << S_HEALTH) | (1 << S_RELOAD) | (1 << S_REGEN) | (1 << S_SHIELD);
        t.engine = true;
    };

    const int TRAP_CAP = 45;  // most traps a Hexa-Trapper or Septa-Trapper can have out at once

    // ------------------------------------------------------------ guns carried by projectiles
    const int SUB_MISSILE = addSub({GB(180, 1.5f, 0.7f).reload(0.35f).stats(0.9f, 0.3f, 0.4f).life(0.4f).spread(0.3f)}, 0, 0, false, 6);
    const int SUB_SKIMMER = addSub({GB(150, 1.5f, 0.6f).reload(0.4f).stats(1, 0.35f, 0.5f).life(0.5f).spread(0.15f),
                                    GB(210, 1.5f, 0.6f).delay(0.5f).reload(0.4f).stats(1, 0.35f, 0.5f).life(0.5f).spread(0.15f)}, 0, 0, false, 6);
    const int SUB_TWISTER = addSub({GB(0, 1.5f, 0.6f).reload(0.3f).stats(1, 0.35f, 0.5f).life(0.5f),
                                    GB(180, 1.5f, 0.6f).reload(0.3f).stats(1, 0.35f, 0.5f).life(0.5f)}, 0.26f, 0, false, 6);
    const int SUB_HIVE = addSub({GB(0, 1.35f, 0.7f).asp(1.3f).type(G_SWARM).reload(0.8f).stats(0.8f, 0.55f, 0.7f).life(0.9f).bsize(1.3f),
                                 GB(120, 1.35f, 0.7f).asp(1.3f).type(G_SWARM).delay(0.33f).reload(0.8f).stats(0.8f, 0.55f, 0.7f).life(0.9f).bsize(1.3f),
                                 GB(240, 1.35f, 0.7f).asp(1.3f).type(G_SWARM).delay(0.66f).reload(0.8f).stats(0.8f, 0.55f, 0.7f).life(0.9f).bsize(1.3f)}, 0.05f, 0, false, 8);
    const int SUB_ROCKET = addSub({GB(180, 1.55f, 0.9f).asp(1.5f).reload(0.25f).stats(0.7f, 0.2f, 0.3f).life(0.3f).spread(0.5f)}, 0, 0.16f, false, 8);
    const int SUB_SNAKE = addSub({GB(180, 1.5f, 0.6f).reload(0.2f).stats(0.8f, 0.25f, 0.3f).life(0.35f).spread(0.6f)}, 0, 0.07f, false, 4);
    const int SUB_PILLBOX = addSub({GB(0, 1.5f, 0.6f).reload(1.1f).stats(1.1f, 0.45f, 0.7f)}, 0, 0, true, 25);
    // Surgeon: a block whose little turret repairs the most badly hurt team-mate in reach
    const int SUB_MEDBOX = addSub({GB(0, 1.5f, 0.6f).reload(0.9f).stats(1.2f, 0.5f, 1.0f).heal()}, 0, 0, true, 25);
    // The Launcher line's own missiles (Skimmer, Twister, Rocketeer; the Swarmer's hive is above).
    // They hit harder than the ones above, which the bosses carry and which stay as they were.
    // New entries go at the end: a block can only carry one of the first 15 (see sendUpdates).
    const int SUB_SKIMMER_P = addSub({GB(150, 1.5f, 0.6f).reload(0.35f).stats(1, 0.5f, 0.7f).life(0.5f).spread(0.15f),
                                      GB(210, 1.5f, 0.6f).delay(0.5f).reload(0.35f).stats(1, 0.5f, 0.7f).life(0.5f).spread(0.15f)}, 0, 0, false, 6);
    const int SUB_TWISTER_P = addSub({GB(0, 1.5f, 0.6f).reload(0.28f).stats(1, 0.5f, 0.7f).life(0.5f),
                                      GB(180, 1.5f, 0.6f).reload(0.28f).stats(1, 0.5f, 0.7f).life(0.5f)}, 0.26f, 0, false, 6);
    const int SUB_ROCKET_P = addSub({GB(180, 1.55f, 0.9f).asp(1.5f).reload(0.25f).stats(0.7f, 0.32f, 0.45f).life(0.3f).spread(0.5f)}, 0, 0.16f, false, 8);
    // Meteor: four burning sparks that fly out, all at once, when the fireball dies (SubDef::onDeath).
    const int SUB_SPARKS = addSub({GB(0, 0.9f, 0.55f).stats(1.1f, 0.4f, 0.6f).life(0.5f).spread(0.2f).fx(ST_BURN, 12.5f, 2),
                                   GB(90, 0.9f, 0.55f).stats(1.1f, 0.4f, 0.6f).life(0.5f).spread(0.2f).fx(ST_BURN, 12.5f, 2),
                                   GB(180, 0.9f, 0.55f).stats(1.1f, 0.4f, 0.6f).life(0.5f).spread(0.2f).fx(ST_BURN, 12.5f, 2),
                                   GB(270, 0.9f, 0.55f).stats(1.1f, 0.4f, 0.6f).life(0.5f).spread(0.2f).fx(ST_BURN, 12.5f, 2)}, 0, 0, false, 0);
    SUBS[size_t(SUB_SPARKS)].onDeath = true;

    // ------------------------------------------------------------ tier 0
    add(make("Basic", 0, {basicGun()}));

    // ------------------------------------------------------------ tier 1 (level 15)
    add(make("Twin", 1, twin()));
    sniperLike(add(make("Sniper", 1, {sniperGun()})), 1.2f);
    add(make("Machine Gun", 1, {mgGun()}));
    add(make("Flank Guard", 1, {basicGun(), GB(180, 1.6f, 0.84f)}));
    droneLike(add(make("Director", 1, {droneGun(0, 3)})), 5, 1.1f);
    add(make("Pounder", 1, {pounder()}));
    add(make("Trapper", 1, {trapGun(0)})).ai = AI_TRAPPER;
    add(make("Desmos", 1,
        {GB(38, 1.15f, 0.5f).type(G_DECOR), GB(-38, 1.15f, 0.5f).type(G_DECOR), waveGun(0, 0.8f)}));

    // ------------------------------------------------------------ tier 2 (level 30)
    add(make("Double Twin", 2, twin() + twin(180)));
    add(make("Triple Shot", 2, tripleShot()));
    add(make("Gunner", 2, gunner()));
    add(make("Hexa Tank", 2,
        {GB(0, 1.9f, 0.8f).stats(1, 0.9f, 1), GB(120, 1.9f, 0.8f).stats(1, 0.9f, 1), GB(240, 1.9f, 0.8f).stats(1, 0.9f, 1),
         GB(60, 1.9f, 0.8f).delay(0.5f).stats(1, 0.9f, 1), GB(180, 1.9f, 0.8f).delay(0.5f).stats(1, 0.9f, 1),
         GB(300, 1.9f, 0.8f).delay(0.5f).stats(1, 0.9f, 1)}));
    add(make("Helix", 2,
        {GB(0, 1.9f, 0.6f).ox(0.34f).stats(1, 0.7f, 0.9f).wave(-0.85f).spread(0.02f).recoil(0.5f),
         GB(0, 1.9f, 0.6f).ox(-0.34f).stats(1, 0.7f, 0.9f).wave(0.85f).spread(0.02f).recoil(0.5f)}));
    add(make("Volute", 2,
        {GB(38, 1.2f, 0.6f).type(G_DECOR), GB(-38, 1.2f, 0.6f).type(G_DECOR),
         GB(0, 2.0f, 1.1f).reload(1.8f).stats(0.9f, 1.4f, 1.7f).wave(0.7f).recoil(2.2f).spread(0.02f)}));
    sniperLike(add(make("Assassin", 2, {assassinGun()})), 1.35f);
    sniperLike(add(make("Hunter", 2, hunter())), 1.25f).zoom = 600;
    add(make("Minigun", 2, minigun()));
    sniperLike(add(make("Rifle", 2, rifle())), 1.22f);
    add(make("Artillery", 2, artillerySides() + Guns{pounder()}));
    add(make("Sprayer", 2, sprayer()));
    add(make("Tri-Angle", 2, Guns{basicGun().recoil(0.3f)} + thrusters()));
    {
        TankDef& t = add(make("Auto-3", 2, {}));
        for (int i = 0; i < 3; i++) t.turrets.push_back(autoTurret(i * 120.0f, 0.86f, 0.44f, 105));
    }
    add(make("Trap Guard", 2, {basicGun(), trapGun(180)}));
    add(make("Tri-Trapper", 2, {trapGun(0).life(0.8f), trapGun(120).life(0.8f), trapGun(240).life(0.8f)})).ai = AI_TRAPPER;
    droneLike(add(make("Overseer", 2, {droneGun(90, 3), droneGun(270, 3)})), 8, 1.1f);
    {
        TankDef& t = add(make("Cruiser", 2, {swarmGun(0, 0.42f, 0), swarmGun(0, -0.42f, 0.5f)}));
        t.fov = 1.15f;
        t.ai = AI_DRONES;
    }
    {
        TankDef& t = add(make("Underseer", 2, {necroGun(90), necroGun(270)}));
        droneLike(t, 8, 1.1f);
        t.shape = SH_SQUARE;
        t.necro = 1 << F_SQUARE;
    }
    droneLike(add(make("Spawner", 2, {GB(0, 1.45f, 1.45f).type(G_DECOR), minionGun(5)})), 3, 1.1f);
    add(make("Destroyer", 2, {destroyer()}));
    add(make("Builder", 2, {blockGun()})).ai = AI_TRAPPER;
    add(make("Launcher", 2, {GB(0, 1.5f, 1.4f).type(G_DECOR), launcher(SUB_MISSILE)}));
    {
        TankDef& t = add(make("Smasher", 2, {}));
        t.shape = SH_HEX;
        t.body = 1.8f;
        t.hp = 1.4f;
        t.speed = 1.2f;
        t.fov = 1.05f;
        t.ai = AI_RAMMER;
        smasherStats(t);
    }

    {   // its bullets repair team-mates instead of hurting them (they still sting enemies a little)
        TankDef& t = add(make("Healer", 2,
            {GB(0, 1.25f, 1.25f).asp(0.8f).type(G_DECOR),
             GB(0, 1.8f, 0.9f).reload(0.8f).stats(1.2f, 0.55f, 1.3f).spread(0.04f).recoil(0.5f).heal()}));
        t.fov = 1.1f;
        t.hp = 1.15f;
    }

    // ------------------------------------------------------------ tier 3 (level 45)
    // --- twin branch
    add(make("Triple Twin", 3, twin() + twin(120) + twin(240)));
    add(make("Hewn Double", 3,
        twin() + twin(180) + Guns{GB(28, 1.7f, 0.8f).delay(0.25f).stats(1, 0.7f, 0.9f).recoil(0.4f),
                                  GB(-28, 1.7f, 0.8f).delay(0.75f).stats(1, 0.7f, 0.9f).recoil(0.4f)}));
    autoOf("Auto-Double", "Double Twin");
    add(make("Bent Double", 3, tripleShot(0, 0.9f) + tripleShot(180, 0.9f)));  // the middle barrel of each fan hits harder
    add(make("Penta Shot", 3,  // the three barrels that point forwards hit harder than a Triple Shot's
        {GB(46, 1.6f, 0.8f).delay(0.66f).stats(1, 0.75f, 0.9f).recoil(0.3f),
         GB(-46, 1.6f, 0.8f).delay(0.66f).stats(1, 0.75f, 0.9f).recoil(0.3f),
         GB(23, 1.8f, 0.8f).delay(0.33f).stats(1, 0.85f, 0.9f).recoil(0.3f),
         GB(-23, 1.8f, 0.8f).delay(0.33f).stats(1, 0.85f, 0.9f).recoil(0.3f),
         GB(0, 2.0f, 0.8f).stats(1, 0.9f, 0.9f).recoil(0.3f)}));
    {
        Guns g;
        for (int i = 5; i >= 1; i--)
            for (int s = -1; s <= 1; s += 2)
                g.push_back(GB(s * i * 15.0f, 1.85f - i * 0.11f, 0.36f).delay(i * 0.16f).stats(1.05f, 0.36f, 0.5f).recoil(0.1f).spread(0.04f));
        g.push_back(GB(0, 1.95f, 0.86f).stats(1, 1.05f, 1.0f).recoil(0.6f));
        add(make("Spreadshot", 3, g));
    }
    add(make("Bent Hybrid", 3, tripleShot() + Guns{sideDrone(180)})).maxDrones = 3;
    add(make("Triplet", 3,
        {GB(0, 1.7f, 0.74f).ox(0.52f).delay(0.5f).stats(1.05f, 0.7f, 0.9f).recoil(0.35f),
         GB(0, 1.7f, 0.74f).ox(-0.52f).delay(0.5f).stats(1.05f, 0.7f, 0.9f).recoil(0.35f),
         GB(0, 2.0f, 0.74f).stats(1.05f, 0.7f, 0.9f).recoil(0.35f)}));
    // --- gunner branch
    autoOf("Auto-Gunner", "Gunner");
    add(make("Nailgun", 3,
        {thinGun(0.42f, 1.75f, 0.33f).reload(0.7f), thinGun(-0.42f, 1.75f, 0.66f).reload(0.7f), thinGun(0, 2.0f, 0).reload(0.7f),
         GB(0, 1.25f, 1.2f).type(G_DECOR)}));
    add(make("Machine Gunner", 3,
        {GB(0, 1.5f, 1.0f).asp(1.6f).type(G_DECOR),
         thinGun(0.6f, 1.55f, 0.6f).spread(0.3f).reload(0.7f), thinGun(-0.6f, 1.55f, 0.8f).spread(0.3f).reload(0.7f),
         thinGun(0.3f, 1.8f, 0.2f).spread(0.3f).reload(0.7f), thinGun(-0.3f, 1.8f, 0.4f).spread(0.3f).reload(0.7f),
         thinGun(0, 2.0f, 0).spread(0.3f).reload(0.7f)}));
    add(make("Overgunner", 3, gunner() + Guns{sideDrone(125), sideDrone(235)})).maxDrones = 4;
    add(make("Gunner Trapper", 3,
        // two barrels that fire faster and harder than a Gunner's, so it keeps most of a Gunner's forward fire
        {thinGun(0.3f, 1.85f, 0).reload(0.65f).stats(1.15f, 0.55f, 0.85f), thinGun(-0.3f, 1.85f, 0.5f).reload(0.65f).stats(1.15f, 0.55f, 0.85f),
         GB(180, 1.5f, 1.2f).type(G_TRAP).reload(2).stats(1, 1.0f, 6).bsize(1.15f).recoil(0.8f)}));
    {
        Guns g;
        for (int i = 0; i < 12; i++)
            g.push_back(GB(i * 30.0f, i % 2 ? 1.45f : 1.7f, 0.38f).delay((i % 4) * 0.25f).stats(1.1f, 0.65f, 0.8f).recoil(0).spread(0.06f));
        add(make("Cyclone", 3, g));
    }
    add(make("Battery", 3,
        {thinGun(0.82f, 1.3f, 0.66f), thinGun(-0.82f, 1.3f, 0.83f), thinGun(0.5f, 1.6f, 0.33f),
         thinGun(-0.5f, 1.6f, 0.5f), thinGun(0.18f, 1.9f, 0), thinGun(-0.18f, 1.9f, 0.16f)}));
    // --- hexa / desmos branches
    {
        Guns g;
        for (int i = 0; i < 8; i++) g.push_back(GB(i * 45.0f, 1.9f, 0.8f).delay((i % 2) * 0.5f).stats(1, 0.9f, 1));
        add(make("Octo Tank", 3, g));
    }
    add(make("Triplex", 3,
        {GB(0, 1.75f, 0.6f).ox(0.4f).delay(0.5f).stats(1, 0.65f, 0.9f).wave(-0.95f).spread(0.02f).recoil(0.4f),
         GB(0, 1.75f, 0.6f).ox(-0.4f).delay(0.5f).stats(1, 0.65f, 0.9f).wave(0.95f).spread(0.02f).recoil(0.4f),
         GB(0, 2.0f, 0.66f).stats(1.05f, 0.75f, 0.9f).spread(0.02f).recoil(0.4f)}));
    add(make("Quadruplex", 3,
        // barrels at 0 / 90 / 180 / 270 degrees, so one of them fires where the tank aims
        {waveGun(0, 0.8f).stats(1, 0.75f, 0.9f), waveGun(90, -0.8f).stats(1, 0.75f, 0.9f).delay(0.5f),
         waveGun(180, 0.8f).stats(1, 0.75f, 0.9f), waveGun(270, -0.8f).stats(1, 0.75f, 0.9f).delay(0.5f)}));
    add(make("Sidewinder", 3,
        {GB(0, 1.3f, 1.45f).asp(0.7f).type(G_DECOR),
         GB(0, 2.0f, 1.0f).reload(2.0f).stats(0.5f, 1.5f, 2.6f).recoil(2.2f).spread(0.02f).life(1.5f).wave(0.35f).sub(SUB_SNAKE)}));
    // --- sniper branch
    sniperLike(add(make("Ranger", 3,
        {GB(0, 1.3f, 1.3f).asp(0.6f).type(G_DECOR),
         GB(0, 3.0f, 0.84f).reload(2).stats(2.1f, 1.7f, 2.3f).spread(0.004f).life(1.5f).recoil(1.5f)})), 1.5f);
    sniperLike(add(make("Falcon", 3,
        bird({assassinGun().recoil(0.8f)}, Guns{thruster(180, 0.5f)} + thrusters()))), 1.3f);
    {
        TankDef& t = add(make("Stalker", 3,
            {GB(0, 2.8f, 0.95f).asp(0.6f).reload(2).stats(1.9f, 1.5f, 2.0f).spread(0.005f).life(1.4f).recoil(1.5f)}));
        sniperLike(t, 1.35f);
        t.invis = 0.03f;
    }
    sniperLike(autoOf("Auto-Assassin", "Assassin"), 1.35f);
    add(make("Single", 3,
        {GB(0, 1.25f, 1.25f).type(G_DECOR), GB(0, 2.0f, 0.86f).reload(1.1f).stats(1.15f, 1.5f, 1.6f).spread(0.02f).recoil(1.2f)}));
    sniperLike(add(make("Predator", 3,
        {GB(0, 2.5f, 0.56f).reload(1.9f).stats(1.6f, 0.9f, 1.2f).spread(0.01f).life(1.2f).recoil(0.5f),
         GB(0, 2.25f, 0.82f).delay(0.15f).reload(1.9f).stats(1.6f, 1.0f, 1.3f).spread(0.01f).life(1.2f).recoil(0.5f),
         GB(0, 2.0f, 1.08f).delay(0.3f).reload(1.9f).stats(1.6f, 1.1f, 1.4f).spread(0.01f).life(1.2f).recoil(0.5f)})), 1.3f).zoom = 900;
    sniperLike(add(make("X-Hunter", 3,
        {GB(0, 1.2f, 1.3f).type(G_DECOR),
         GB(0, 2.5f, 0.62f).reload(1.6f).stats(1.75f, 0.95f, 1.3f).spread(0.008f).life(1.25f).recoil(0.6f),
         GB(0, 2.2f, 0.95f).delay(0.2f).reload(1.6f).stats(1.75f, 1.05f, 1.4f).spread(0.008f).life(1.25f).recoil(0.6f)})), 1.35f).zoom = 750;
    sniperLike(add(make("Poacher", 3, hunter(0, 1.75f) + Guns{trapGun(180)})), 1.25f).zoom = 600;
    sniperLike(add(make("Ordnance", 3, artillerySides() + hunter())), 1.25f).zoom = 600;
    // The two pairs take turns (the second fires half a cycle after the first) and reload 1.3 times slower than a Hunter's.
    sniperLike(add(make("Dual", 3, hunter(0.36f, 2.08f, 0) + hunter(-0.36f, 2.08f, 0.5f))), 1.25f).zoom = 600;
    // --- minigun branch
    {
        Guns g;
        for (int i = 0; i < 5; i++)
            g.push_back(GB(0, 2.5f - i * 0.2f, 0.62f).delay(i * 0.2f).reload(0.8f).stats(1.4f, 0.4f, 0.9f).recoil(0.25f));
        add(make("Streamliner", 3, g));
    }
    add(make("Crop Duster", 3,
        minigun() + Guns{GB(180, 1.6f, 0.7f).asp(1.5f).reload(0.4f).stats(0.9f, 0.4f, 0.7f).spread(0.5f).recoil(0.5f)}));
    {
        Guns g;
        for (int i = 0; i < 3; i++)
            g.push_back(GB(0, 2.1f - i * 0.25f, 0.6f).type(G_TRAP).delay(i * 0.33f).reload(1.0f).stats(1.25f, 0.5f, 2.2f).bsize(1.1f).life(0.5f).recoil(0.3f));
        add(make("Barricade", 3, g)).ai = AI_TRAPPER;
    }
    add(make("Vulture", 3, bird(minigun())));
    // --- rifle branch
    sniperLike(add(make("Musket", 3,
        {GB(0, 1.9f, 1.2f).type(G_DECOR),
         GB(0, 2.4f, 0.5f).ox(0.27f).reload(1.3f).stats(1.6f, 0.75f, 1.2f).spread(0.01f).life(1.25f).recoil(0.5f),
         GB(0, 2.4f, 0.5f).ox(-0.27f).delay(0.5f).reload(1.3f).stats(1.6f, 0.75f, 1.2f).spread(0.01f).life(1.25f).recoil(0.5f)})), 1.22f);
    sniperLike(add(make("Crossbow", 3,
        Guns{GB(32, 1.5f, 0.3f).delay(0.5f).reload(1.3f).stats(1.3f, 0.3f, 0.6f).recoil(0.1f),
             GB(-32, 1.5f, 0.3f).delay(0.5f).reload(1.3f).stats(1.3f, 0.3f, 0.6f).recoil(0.1f),
             GB(16, 1.8f, 0.3f).delay(0.25f).reload(1.3f).stats(1.3f, 0.3f, 0.6f).recoil(0.1f),
             GB(-16, 1.8f, 0.3f).delay(0.25f).reload(1.3f).stats(1.3f, 0.3f, 0.6f).recoil(0.1f)} + rifle())), 1.22f);
    sniperLike(add(make("Armsman", 3, rifle() + Guns{trapGun(180)})), 1.22f);
    // --- artillery / sprayer branches
    add(make("Mortar", 3,
        {GB(-10, 1.35f, 0.36f).ox(-0.8f).delay(0.5f).stats(1.1f, 0.35f, 0.5f).recoil(0.1f),
         GB(10, 1.35f, 0.36f).ox(0.8f).delay(0.625f).stats(1.1f, 0.35f, 0.5f).recoil(0.1f),
         GB(-7, 1.6f, 0.36f).ox(-0.55f).delay(0.75f).stats(1.1f, 0.35f, 0.5f).recoil(0.1f),
         GB(7, 1.6f, 0.36f).ox(0.55f).delay(0.875f).stats(1.1f, 0.35f, 0.5f).recoil(0.1f),
         GB(0, 2.0f, 1.1f).reload(2).stats(0.9f, 1.6f, 1.9f).recoil(2.5f).spread(0.03f)}));
    add(make("Beekeeper", 3,
        {GB(-7, 1.55f, 0.45f).asp(1.3f).ox(-0.6f).type(G_SWARM).delay(0.5f).reload(1.3f).stats(0.85f, 0.5f, 0.8f).bsize(1.3f).life(1.1f).recoil(0.1f),
         GB(7, 1.55f, 0.45f).asp(1.3f).ox(0.6f).type(G_SWARM).delay(0.75f).reload(1.3f).stats(0.85f, 0.5f, 0.8f).bsize(1.3f).life(1.1f).recoil(0.1f),
         pounder()}));
    add(make("Field Gun", 3, artillerySides() + Guns{GB(0, 1.5f, 1.4f).type(G_DECOR), launcher(SUB_MISSILE)}));
    add(make("Redistributor", 3,
        {GB(0, 2.4f, 0.5f).reload(0.5f).stats(1.2f, 0.35f, 0.7f).spread(0.12f).recoil(0.25f),
         GB(0, 2.1f, 0.66f).delay(0.33f).reload(0.5f).stats(1.1f, 0.4f, 0.7f).spread(0.25f).recoil(0.3f),
         GB(0, 1.8f, 0.84f).asp(1.7f).delay(0.66f).reload(0.5f).stats(1, 0.65f, 0.9f).spread(0.5f).recoil(0.6f)}));
    add(make("Phoenix", 3, bird(sprayer())));
    add(make("Atomizer", 3,
        sprayer() + Guns{GB(0, 1.35f, 1.0f).asp(1.9f).delay(0.25f).reload(0.4f).stats(0.9f, 0.3f, 0.5f).spread(0.8f).life(0.6f).recoil(0.3f)}));
    add(make("Focal", 3,
        {GB(0, 2.2f, 0.7f).asp(0.7f).reload(0.55f).stats(1.3f, 0.6f, 0.9f).spread(0.06f).recoil(0.4f),
         mgGun().delay(0.5f)}));
    // --- tri-angle branch
    add(make("Booster", 3,
        {basicGun().recoil(0.3f), thruster(135, 0.5f), thruster(225, 0.5f), thruster(150), thruster(210)}));
    add(make("Fighter", 3,
        Guns{basicGun().recoil(0.3f), GB(90, 1.7f, 0.84f).stats(1, 0.8f, 0.9f).recoil(0.2f),
             GB(-90, 1.7f, 0.84f).delay(0.5f).stats(1, 0.8f, 0.9f).recoil(0.2f)} + thrusters()));
    add(make("Bomber", 3, Guns{basicGun().recoil(0.3f), trapGun(180)} + thrusters()));
    autoOf("Auto-Tri-Angle", "Tri-Angle");
    {
        TankDef& t = add(make("Surfer", 3,
            Guns{basicGun().recoil(0.3f), swarmGun(90, 0, 0), swarmGun(270, 0, 0.5f)} + thrusters()));
        t.fov = 1.1f;
    }
    add(make("Eagle", 3, bird({pounder().recoil(1.2f)})));
    // --- auto branch
    {
        TankDef& t = add(make("Auto-5", 3, {}));
        for (int i = 0; i < 5; i++) t.turrets.push_back(turret(i * 72.0f, 0.88f, 0.4f, 150, {autoGun().reload(1.0f)}));
    }
    {
        TankDef& t = add(make("Mega-3", 3, {}));
        for (int i = 0; i < 3; i++)
            t.turrets.push_back(turret(i * 120.0f, 0.82f, 0.52f, 125, {GB(0, 1.9f, 1.05f).reload(1.85f).stats(0.95f, 1.2f, 1.7f).recoil(0)}));
    }
    {
        TankDef& t = add(make("Auto-4", 3, {}));
        for (int i = 0; i < 4; i++)
            t.turrets.push_back(turret(45 + i * 90.0f, 0.86f, 0.44f, 140,
                {GB(0, 2.1f, 0.55f).ox(0.36f).reload(0.9f).stats(1.15f, 0.36f, 0.7f).recoil(0),
                 GB(0, 2.1f, 0.55f).ox(-0.36f).delay(0.5f).reload(0.9f).stats(1.15f, 0.36f, 0.7f).recoil(0)}));
    }
    {
        TankDef& t = add(make("Banshee", 3, {droneGun(60, 3.4f), droneGun(180, 3.4f), droneGun(300, 3.4f)}));
        for (int i = 0; i < 3; i++) t.turrets.push_back(autoTurret(i * 120.0f, 0.86f, 0.4f, 85));
        droneLike(t, 6, 1.1f);
    }
    // --- trapper branches
    sniperLike(add(make("Bushwhacker", 3, {sniperGun(), trapGun(180)})), 1.2f);
    add(make("Bulwark", 3, twin() + Guns{trapGun(180).ox(0.5f), trapGun(180, 0.5f).ox(-0.5f)}));
    add(make("Conqueror", 3, {destroyer(), blockGun(180)}));
    {
        TankDef& t = add(make("Fortress", 3,
            {swarmGun(0, 0, 0), swarmGun(120, 0, 0.33f), swarmGun(240, 0, 0.66f),
             trapGun(60).life(0.7f), trapGun(180).life(0.7f), trapGun(300).life(0.7f)}));
        t.fov = 1.1f;
        t.ai = AI_TRAPPER;
    }
    {
        Guns g;
        for (int i = 0; i < 6; i++) g.push_back(trapGun(i * 60.0f, (i % 2) * 0.5f).life(0.6f));
        TankDef& t = add(make("Hexa-Trapper", 3, g));
        t.ai = AI_TRAPPER;
        t.maxTraps = TRAP_CAP;  // the oldest trap vanishes when one more is laid
    }
    {
        Guns g;
        for (int i = 0; i < 7; i++) g.push_back(trapGun(i * 360.0f / 7, (i * 4 % 7) / 7.0f).life(0.55f));
        TankDef& t = add(make("Septa-Trapper", 3, g));
        t.ai = AI_TRAPPER;
        t.maxTraps = TRAP_CAP;
    }
    {
        TankDef& t = add(make("Architect", 3, {}));
        for (int i = 0; i < 3; i++)
            t.turrets.push_back(turret(i * 120.0f, 0.8f, 0.52f, 110,
                {GB(0, 1.8f, 1.0f).type(G_TRAP).reload(1.8f).stats(1.3f, 0.9f, 5.5f).bsize(1.25f).life(0.8f).recoil(0)}));
        t.ai = AI_TRAPPER;
    }
    // --- director branches
    droneLike(add(make("Overlord", 3, {droneGun(0, 2.6f), droneGun(90, 2.6f), droneGun(180, 2.6f), droneGun(270, 2.6f)})), 8, 1.15f);
    droneLike(add(make("Overtrapper", 3, {trapGun(0).reload(1.35f).stats(1.15f, 0.85f, 5), sideDrone(125), sideDrone(235)})), 4, 1.1f).ai = AI_TRAPPER;
    droneLike(autoOf("Auto-Overseer", "Overseer"), 8, 1.1f);
    droneLike(add(make("Overdrive", 3,
        {GB(90, 0.7f, 0.5f).type(G_DECOR), droneGun(90, 3.2f).armed(), droneGun(270, 3.2f).armed()})), 6, 1.1f);
    droneLike(add(make("Commander", 3,
        {droneGun(0, 3.2f), droneGun(120, 3.2f), droneGun(240, 3.2f),
         swarmGun(60, 0, 0), swarmGun(180, 0, 0.33f), swarmGun(300, 0, 0.66f)})), 6, 1.15f);
    {
        TankDef& t = add(make("Carrier", 3, {swarmGun(22, 0.3f, 0.33f), swarmGun(-22, -0.3f, 0.66f), swarmGun(0, 0, 0)}));
        t.fov = 1.2f;
        t.ai = AI_DRONES;
    }
    {
        TankDef& t = add(make("Battleship", 3,
            {swarmGun(90, 0.36f, 0), swarmGun(90, -0.36f, 0.5f).indep(), swarmGun(270, 0.36f, 0.25f).indep(), swarmGun(270, -0.36f, 0.75f)}));
        t.fov = 1.15f;
        t.ai = AI_DRONES;
    }
    {
        TankDef& t = autoOf("Auto-Cruiser", "Cruiser");
        t.fov = 1.15f;
        t.ai = AI_DRONES;
    }
    {
        TankDef& t = add(make("Necromancer", 3, {necroGun(0), necroGun(90), necroGun(180), necroGun(270)}));
        droneLike(t, 14, 1.15f);
        t.shape = SH_SQUARE;
        t.necro = 1 << F_SQUARE;
        t.starter = 4;  // it has no launcher, so it starts with a few square drones
    }
    {
        TankDef& t = add(make("Maleficitor", 3, {necroGun(0).stats(1.0f, 0.45f, 1.1f)}));
        droneLike(t, 16, 1.15f);
        t.shape = SH_SQUARE;
        t.necro = 1 << F_SQUARE;
        t.invis = 0.02f;
        t.starter = 4;
    }
    {
        TankDef& t = add(make("Infestor", 3, {necroGun(45), necroGun(135), necroGun(225), necroGun(315)}));
        droneLike(t, 10, 1.15f);
        t.shape = SH_SQUARE;
        t.necro = (1 << F_SQUARE) | (1 << F_TRIANGLE);
        t.starter = 3;
    }
    droneLike(add(make("Factory", 3, {GB(0, 1.3f, 1.7f).type(G_DECOR), minionGun(4).stats(0.7f, 0.65f, 6.5f).bsize(1.05f)})), 6, 1.15f);
    droneLike(autoOf("Auto-Spawner", "Spawner"), 3, 1.1f);
    {   // Director at level 45: the same eight drones, and it fades from sight when it holds still
        TankDef& t = add(make("Manager", 3, {droneGun(0, 2.4f)}));
        droneLike(t, 8, 1.15f);
        t.invis = 0.03f;
    }
    // Director at level 45: one huge drone that hits like a truck
    droneLike(add(make("Big Cheese", 3,
        {GB(0, 1.65f, 1.5f).asp(1.25f).type(G_DRONE).reload(9).stats(0.7f, 2.6f, 16).bsize(1.55f).recoil(0)})), 1, 1.15f);
    // --- pounder branches
    add(make("Annihilator", 3, {GB(0, 2.0f, 1.9f).reload(3.4f).stats(0.8f, 2.4f, 4.0f).recoil(9).spread(0.02f)}));
    add(make("Hybrid", 3, {destroyer(), sideDrone(180)})).maxDrones = 2;
    add(make("Constructor", 3,
        {GB(0, 1.7f, 1.5f).type(G_BLOCK).reload(4).stats(1.1f, 1.3f, 16).bsize(1.25f).life(1.5f).recoil(2.5f)})).ai = AI_TRAPPER;
    autoOf("Auto-Builder", "Builder").ai = AI_TRAPPER;
    add(make("Engineer", 3,
        {GB(0, 1.25f, 1.45f).type(G_DECOR),
         GB(0, 1.7f, 1.1f).type(G_BLOCK).reload(4.2f).stats(1.1f, 0.9f, 8).bsize(1.3f).life(1.3f).recoil(1.5f).sub(SUB_PILLBOX)})).ai = AI_TRAPPER;
    add(make("Assembler", 3,  // blocks that touch each other fuse into one bigger, tougher block
        {GB(0, 1.3f, 1.4f).asp(0.8f).type(G_DECOR),
         GB(0, 1.7f, 1.0f).type(G_BLOCK).reload(2.4f).stats(1.1f, 0.85f, 7).bsize(1.15f).life(1.5f).recoil(1.2f).merge()})).ai = AI_TRAPPER;
    add(make("Boomer", 3,
        {GB(0, 1.25f, 0.8f).asp(1.6f).type(G_DECOR),
         GB(0, 1.8f, 1.0f).type(G_BLOCK).reload(2.2f).stats(1.5f, 1.1f, 7).bsize(1.2f).life(0.7f).recoil(1.2f).boom()})).ai = AI_TRAPPER;
    add(make("Skimmer", 3, {GB(0, 1.45f, 1.6f).asp(0.8f).type(G_DECOR), launcher(SUB_SKIMMER_P)}));
    add(make("Twister", 3, {GB(0, 1.45f, 1.5f).asp(1.25f).type(G_DECOR), launcher(SUB_TWISTER_P).stats(0.78f, 1.3f, 2.2f)}));
    add(make("Swarmer", 3, {GB(0, 1.4f, 1.5f).type(G_DECOR), GB(0, 2.05f, 0.8f).type(G_DECOR), launcher(SUB_HIVE).stats(0.6f, 1.2f, 2.6f).reload(3.2f)}));
    add(make("Rocketeer", 3, {GB(0, 1.4f, 1.5f).asp(0.75f).type(G_DECOR), launcher(SUB_ROCKET_P).stats(0.35f, 1.7f, 2.6f).life(1.5f)}));
    // --- healer branch
    {   // long barrel: faster, farther-flying repair shots and a wider view
        TankDef& t = add(make("Medic", 3,
            {GB(0, 1.25f, 1.25f).asp(0.8f).type(G_DECOR),
             GB(0, 2.3f, 0.9f).reload(1.1f).stats(1.6f, 0.8f, 1.6f).spread(0.02f).life(1.3f).recoil(0.6f).heal()}));
        t.fov = 1.3f;
        t.hp = 1.15f;
        t.ai = AI_SNIPER;
    }
    {   // a Healer with Tri-Angle thrusters, to reach the wounded quickly
        TankDef& t = add(make("Ambulance", 3,
            Guns{GB(0, 1.25f, 1.25f).asp(0.8f).type(G_DECOR),
                 GB(0, 1.8f, 0.9f).reload(0.8f).stats(1.2f, 0.55f, 1.3f).spread(0.04f).recoil(0.3f).heal()} + thrusters()));
        t.fov = 1.1f;
        t.hp = 1.15f;
    }
    {   // lays blocks that carry a repair turret
        TankDef& t = add(make("Surgeon", 3,
            {GB(0, 1.25f, 1.45f).type(G_DECOR),
             GB(0, 1.7f, 1.1f).type(G_BLOCK).reload(4.0f).stats(1.1f, 0.7f, 8).bsize(1.3f).life(1.3f).recoil(1.5f).sub(SUB_MEDBOX).heal()}));
        t.fov = 1.1f;
        t.hp = 1.15f;
        t.ai = AI_TRAPPER;
    }
    {   // three repair barrels in a fan
        TankDef& t = add(make("Paramedic", 3,
            {GB(0, 1.25f, 1.25f).asp(0.8f).type(G_DECOR),
             GB(26, 1.65f, 0.85f).delay(0.5f).reload(0.9f).stats(1.2f, 0.5f, 1.2f).spread(0.04f).recoil(0.3f).heal(),
             GB(-26, 1.65f, 0.85f).delay(0.5f).reload(0.9f).stats(1.2f, 0.5f, 1.2f).spread(0.04f).recoil(0.3f).heal(),
             GB(0, 1.8f, 0.85f).reload(0.9f).stats(1.2f, 0.5f, 1.2f).spread(0.04f).recoil(0.3f).heal()}));
        t.fov = 1.1f;
        t.hp = 1.15f;
    }
    // --- smasher branch
    {
        TankDef& t = add(make("Mega Smasher", 3, {}));
        t.shape = SH_MEGA;
        t.body = 2.1f;
        t.hp = 1.8f;
        t.speed = 1.15f;
        t.fov = 1.1f;
        t.ai = AI_RAMMER;
        smasherStats(t);
    }
    {
        TankDef& t = add(make("Spike", 3, {}));
        t.shape = SH_SPIKE;
        t.body = 2.7f;
        t.hp = 1.3f;
        t.speed = 1.25f;
        t.fov = 1.05f;
        t.ai = AI_RAMMER;
        smasherStats(t);
    }
    {
        TankDef& t = add(make("Auto-Smasher", 3, {}));
        t.shape = SH_HEX;
        t.body = 1.8f;
        t.hp = 1.5f;
        t.speed = 1.2f;
        t.fov = 1.05f;
        t.ai = AI_RAMMER;
        // No bullet stats to spend on in this line, so the turret's gun is a fixed, stronger one.
        t.turrets.push_back(turret(0, 0, 0.5f, 180, {autoGun().stats(1.25f, 1.0f, 1.3f)}));
        smasherStats(t);
    }
    {
        TankDef& t = add(make("Landmine", 3, {}));
        t.shape = SH_LAND;
        t.body = 2.0f;
        t.hp = 1.5f;
        t.speed = 1.2f;
        t.fov = 1.05f;
        t.ai = AI_RAMMER;
        t.invis = 0.035f;
        smasherStats(t);
    }

    // ------------------------------------------------------------ the elemental line (status effects: status.cpp)
    // Alchemist (from Basic at level 15) and its four elements at level 30. Damage over time is flat,
    // so these classes hit a little softer than their plain cousins: the effect is the rest of the damage.
    // Strengths (GunDef::fxPow): Poison and Burn in damage a second (Poison per stack), Frost and Shock
    // as a share of speed or reload, Acid as a share of extra damage taken, Leech in damage a second.
    // (Burn started at 9.5 a second; in --sim the Burn classes fell behind, so it is 12.5, as the design allows, not longer.)
    const float PSN = 4.5f, PSN_T = 4.5f, BRN = 12.5f, BRN_T = 2, ICE_T = 2, SHK = 0.10f, SHK_T = 1, ACD = 0.11f, ACD_T = 3.5f, LCH = 5, LCH_T = 3;
    const int ELEMENT_TRAPS = 14;  // Miasma: toxic traps out at once
    add(make("Alchemist", 1, {basicGun().stats(1, 0.85f, 1).fx(ST_POISON, 3, 3.0f, 1)}));
    add(make("Venom", 2, {GB(0, 1.9f, 0.84f).reload(0.8f).stats(1, 0.7f, 0.95f).fx(ST_POISON, PSN, PSN_T, 3)}));
    add(make("Cryo", 2, {GB(0, 1.95f, 0.84f).stats(1.15f, 0.95f, 1).fx(ST_ICE, 0.15f, ICE_T)}));
    add(make("Pyro", 2, {GB(0, 1.75f, 1.0f).asp(1.25f).stats(0.95f, 0.9f, 1.05f).spread(0.08f).fx(ST_BURN, BRN, BRN_T)}));
    add(make("Volt", 2, {GB(0, 2.1f, 0.7f).stats(1.5f, 0.9f, 1).life(1.1f).spread(0.02f).fx(ST_SHOCK, SHK, SHK_T)}));
    // --- Poison (from Venom)
    add(make("Plague", 3,  // two rapid barrels that spray: keeps three stacks going on a crowd
        {GB(0, 1.85f, 0.62f).ox(0.42f).reload(0.55f).stats(1, 0.45f, 0.8f).spread(0.14f).recoil(0.3f).fx(ST_POISON, PSN, PSN_T, 3),
         GB(0, 1.85f, 0.62f).ox(-0.42f).delay(0.5f).reload(0.55f).stats(1, 0.45f, 0.8f).spread(0.14f).recoil(0.3f).fx(ST_POISON, PSN, PSN_T, 3)}));
    sniperLike(add(make("Viper", 3,  // a long-range dart: less impact than an Assassin's, a long Poison for whoever runs
        {GB(0, 2.8f, 0.7f).reload(2).stats(1.9f, 0.9f, 2.4f).spread(0.005f).life(1.4f).recoil(1.2f).fx(ST_POISON, 5, 5.5f, 3)})), 1.35f);
    {
        TankDef& t = add(make("Miasma", 3,  // toxic traps: a small cloud round each one poisons whoever comes close
            {trapGun(0).reload(1.05f).stats(1.35f, 1.6f, 5).fx(ST_POISON, 6.0f, 3.0f, 1).fxFlag(FX_AURA),
         trapGun(90, 0.25f).reload(1.05f).stats(1.35f, 1.6f, 5).life(0.8f).fx(ST_POISON, 6.0f, 3.0f, 1).fxFlag(FX_AURA),
         trapGun(180, 0.5f).reload(1.05f).stats(1.35f, 1.6f, 5).life(0.8f).fx(ST_POISON, 6.0f, 3.0f, 1).fxFlag(FX_AURA),
         trapGun(270, 0.75f).reload(1.05f).stats(1.35f, 1.6f, 5).life(0.8f).fx(ST_POISON, 6.0f, 3.0f, 1).fxFlag(FX_AURA)}));
        t.ai = AI_TRAPPER;
        t.maxTraps = ELEMENT_TRAPS;
    }
    add(make("Blight", 3,  // Acid: everyone else's shots hit harder (a support class)
        {twinGun(0, 0.5f, 0).stats(1.1f, 0.7f, 1.0f).fx(ST_ACID, ACD, ACD_T), twinGun(0, -0.5f, 0.5f).stats(1.1f, 0.7f, 1.0f).fx(ST_ACID, ACD, ACD_T)}));
    // --- Frost (from Cryo)
    add(make("Glacier", 3,  // a heavy frost orb: wide, shoves hard, slows hard, fires slowly
        {GB(0, 2.0f, 1.3f).reload(2.4f).stats(0.85f, 1.6f, 2.4f).bsize(1.25f).recoil(2.8f).spread(0.02f).fx(ST_ICE, 0.23f, ICE_T)}));
    {
        Guns g;  // a wide fan of light shards: a light slow that keeps rammers and drones off
        for (int i = -3; i <= 3; i++)
            g.push_back(GB(i * 15.0f, 1.75f - std::abs(i) * 0.08f, 0.42f).delay(std::abs(i) * 0.15f).reload(0.85f).stats(1.05f, std::abs(i) <= 1 ? 0.6f : 0.42f, 0.65f).spread(0.05f).recoil(0.12f).fx(ST_ICE, 0.12f, ICE_T));
        add(make("Whiteout", 3, g));
    }
    sniperLike(add(make("Permafrost", 3,  // a long-range needle with a long slow
        {GB(0, 2.6f, 0.6f).reload(1.6f).stats(1.8f, 1.0f, 1.4f).spread(0.005f).life(1.4f).recoil(1.0f).fx(ST_ICE, 0.23f, 2.5f)})), 1.35f);
    {
        TankDef& t = add(make("Rime", 3, {GB(0, 1.9f, 0.84f).stats(1.1f, 0.95f, 1).fx(ST_ICE, 0.15f, ICE_T)}));
        // its turret picks its own targets, never the cursor's, and goes for an enemy that is not slowed yet
        TurretDef tu = turret(0, 0, 0.5f, 180, {autoGun().stats(1.2f, 0.75f, 0.95f).fx(ST_ICE, 0.15f, ICE_T)});
        tu.indep = tu.unslowed = true;
        t.turrets.push_back(tu);
    }
    // --- Burn (from Pyro)
    add(make("Inferno", 3,  // a flamethrower: short range, wide spread, keeps everything in front of it burning
        {GB(0, 1.6f, 0.9f).asp(1.9f).reload(0.35f).stats(0.9f, 0.56f, 0.9f).spread(0.45f).life(0.6f).recoil(0.4f).fx(ST_BURN, BRN, BRN_T),
         GB(0, 1.25f, 1.3f).asp(0.85f).type(G_DECOR)}));
    // six burning drones that hit a little softer than an Overseer's: the Burn finishes the job
    droneLike(add(make("Cinder", 3,
        {droneGun(90, 3).stats(0.75f, 0.6f, 2.5f).fx(ST_BURN, BRN, BRN_T), droneGun(270, 3).stats(0.75f, 0.6f, 2.5f).fx(ST_BURN, BRN, BRN_T)})), 6, 1.1f);
    add(make("Meteor", 3,  // a slow fireball, a Destroyer's shell less a sixth, that bursts into four burning sparks
        {GB(0, 2.0f, 1.5f).reload(3.4f).stats(0.75f, 1.65f, 3.0f).bsize(1.1f).recoil(6).spread(0.02f).fx(ST_BURN, BRN, BRN_T).sub(SUB_SPARKS)}));
    add(make("Wildfire", 3,  // when something it set burning dies, the fire jumps to the nearest enemy
        {GB(0, 1.9f, 0.7f).ox(0.42f).reload(0.95f).stats(1, 0.75f, 0.95f).recoil(0.4f).fx(ST_BURN, BRN, BRN_T).fxFlag(FX_SPREAD),
         GB(0, 1.9f, 0.7f).ox(-0.42f).delay(0.5f).reload(0.95f).stats(1, 0.75f, 0.95f).recoil(0.4f).fx(ST_BURN, BRN, BRN_T).fxFlag(FX_SPREAD)}));
    // --- Shock (from Volt)
    add(make("Tesla", 3,  // short-range rapid bolts; a Shock that lands jumps to one more enemy nearby
        {GB(0, 1.6f, 0.8f).asp(1.3f).reload(0.42f).stats(1.3f, 0.72f, 0.9f).life(0.75f).spread(0.1f).recoil(0.3f).fx(ST_SHOCK, SHK, SHK_T).fxFlag(FX_CHAIN)}));
    sniperLike(add(make("Railvolt", 3,  // a fast electric slug: long-range turret jammer
        {GB(0, 2.7f, 0.55f).reload(1.8f).stats(2.3f, 1.3f, 1.8f).spread(0.003f).life(1.3f).recoil(1.4f).fx(ST_SHOCK, 0.15f, SHK_T)})), 1.35f);
    add(make("Static", 3,  // a Tri-Angle body with a Shock gun in front: hit and run
        Guns{GB(0, 1.9f, 0.8f).stats(1.3f, 1.0f, 1.1f).recoil(0.3f).fx(ST_SHOCK, SHK, SHK_T)} + thrusters()));
    {
        Guns g = gunner();  // four small barrels, fast; weak against other bullets, so it cannot bully a spammer
        for (GB& b : g) b.reload(0.8f).stats(1.15f, 0.55f, 0.72f).fx(ST_SHOCK, SHK, SHK_T);
        add(make("Dynamo", 3, g));
    }
    // --- hybrids, with two parents each (the upgrade tree below)
    droneLike(add(make("Leech", 3,  // slow siphon drones: each holds a tether that drains its victim and heals the tank
        {droneGun(90, 3).stats(0.7f, 0.65f, 2.6f).fx(ST_LEECH, LCH, LCH_T), droneGun(270, 3).stats(0.7f, 0.65f, 2.6f).fx(ST_LEECH, LCH, LCH_T)})), 6, 1.1f);
    add(make("Catalyst", 3,  // one Burn barrel, one Frost barrel: hit with both to set off a Thermal Shock
        {twinGun(0, 0.5f, 0).fx(ST_BURN, BRN, BRN_T).fxFlag(FX_COMBO), twinGun(0, -0.5f, 0.5f).fx(ST_ICE, 0.15f, ICE_T).fxFlag(FX_COMBO)}));
    {
        TankDef& t = add(make("Toxin-Guard", 3,  // a Venom cannon in front, toxic traps behind to keep rammers off
            {GB(0, 1.95f, 0.9f).reload(0.85f).stats(1, 0.85f, 1.05f).fx(ST_POISON, PSN, PSN_T, 3), trapGun(180).fx(ST_POISON, 4.5f, 3.0f, 1).fxFlag(FX_AURA)}));
        t.maxTraps = 9;
    }

    // ------------------------------------------------------------ the Whirlwind line: satellites (G_ORBIT)
    // The satellites circle the tank and damage whatever they touch. Holding fire widens their circle,
    // alt-fire draws it in. They count like drones (TankDef::maxDrones) and the launcher keeps them topped up.
    auto whirl = [&](const std::string& name, int tier, const Guns& guns, int satellites) -> TankDef& {
        TankDef& t = add(make(name, tier, guns));
        t.maxDrones = satellites;
        t.fov = 1.05f + 0.03f * float(tier);
        t.speed = 1.12f;  // (a close-range class, like the Smasher line: it has to catch what it fights)
        return t;
    };
    whirl("Whirlwind", 1, {satellite()}, 6);
    whirl("Tornado", 2, {satellite(2.9f, 0.05f).bsize(1.25f).stats(0.9f, 1.6f, 9.0f)}, 4);  // fewer, bigger satellites
    whirl("Hurricane", 2, {satellite(2.7f, 0.075f).bsize(0.6f).stats(1.1f, 0.8f, 4.0f).reload(0.85f)}, 10);  // a swarm of small ones
    whirl("Typhoon", 2, {satellite(), GB(0, 1.8f, 0.8f).stats(1, 0.75f, 0.9f).recoil(0.5f)}, 6);  // and a gun in front
    whirl("Whirl Guard", 2, {satellite(), trapGun(180)}, 6).ai = AI_TRAPPER;  // and traps behind
    whirl("Vortex", 3, {satellite(2.2f, 0.12f).bsize(1.1f).stats(1.0f, 1.4f, 8.0f)}, 6).hp = 1.15f;  // close and fast
    whirl("Mega Tornado", 3, {satellite(3.1f, 0.04f).bsize(1.7f).stats(0.85f, 2.2f, 14.0f).reload(1.8f)}, 3);
    whirl("Tempest", 3,  // two circles going opposite ways
        {satellite(2.2f, 0.08f).bsize(0.6f).stats(1.1f, 0.7f, 4.0f).reload(0.9f),
         satellite(3.4f, -0.05f).bsize(0.6f).stats(1.1f, 0.7f, 4.0f).reload(0.9f).delay(0.5f)}, 14);
    whirl("Blizzard", 3, {satellite(2.7f, 0.075f).bsize(0.62f).stats(1.1f, 0.7f, 4.0f).reload(0.85f).fx(ST_ICE, 0.12f, 2)}, 10);  // frost satellites
    {
        Guns g{satellite()};
        for (int i = 0; i < 6; i++) g.push_back(GB(i * 60.0f, 1.8f, 0.7f).delay((i % 2) * 0.5f).stats(1, 0.7f, 0.85f).recoil(0.3f));
        whirl("Hexa Whirl", 3, g, 6);
    }
    {
        TankDef& t = whirl("Whirl-3", 3, {satellite(2.9f)}, 6);
        for (int i = 0; i < 3; i++) t.turrets.push_back(autoTurret(i * 120.0f, 0.86f, 0.4f, 105));
    }

    // ------------------------------------------------------------ more of the main tree (level 45)
    sniperLike(add(make("Marksman", 3,  // Rifle: a longer, harder-hitting rifle shot
        {GB(0, 2.0f, 1.15f).type(G_DECOR), GB(0, 2.75f, 0.6f).reload(1.6f).stats(1.9f, 1.35f, 1.8f).spread(0.005f).life(1.4f).recoil(1.0f)})), 1.3f);
    sniperLike(add(make("Deadeye", 3,  // Assassin: the longest shot in the game, and a long look along it
        {GB(0, 3.2f, 0.8f).reload(2.4f).stats(2.2f, 1.8f, 2.4f).spread(0.003f).life(1.6f).recoil(1.8f)})), 1.45f).zoom = 700;
    sniperLike(add(make("Nimrod", 3,  // Hunter: a slower hunter pair with two needles beside it
        hunter(0, 1.75f) + Guns{GB(14, 2.0f, 0.36f).delay(0.5f).reload(1.75f).stats(1.6f, 0.5f, 0.8f).spread(0.01f).life(1.2f).recoil(0.2f),
                                GB(-14, 2.0f, 0.36f).delay(0.5f).reload(1.75f).stats(1.6f, 0.5f, 0.8f).spread(0.01f).life(1.2f).recoil(0.2f)})), 1.4f).zoom = 1000;
    {
        Guns g{GB(0, 1.35f, 1.3f).type(G_DECOR)};  // Minigun: a cylinder of six that empties in a burst, then reloads
        for (int i = 0; i < 6; i++) g.push_back(GB(0, 2.1f, 0.62f).delay(i * 0.07f).reload(1.9f).stats(1.4f, 0.75f, 1.0f).spread(0.06f).recoil(0.35f));
        add(make("Revolver", 3, g));
    }
    {
        Guns g{GB(0, 1.5f, 1.35f).asp(1.3f).type(G_DECOR)};  // Sprayer: a spread of pellets round one heavy slug
        for (int i = 0; i < 7; i++) g.push_back(GB(0, 1.9f, 0.5f).reload(2.4f).stats(1.1f, 0.55f, 0.8f).spread(0.55f).life(0.7f).recoil(0.4f));
        g.push_back(GB(0, 1.9f, 0.8f).reload(2.4f).stats(1.0f, 1.2f, 1.5f).spread(0.04f).recoil(1.0f));
        add(make("Shotgun", 3, g));
    }
    add(make("Coil", 3,  // Helix: a pair of fast, tight weaves
        {GB(0, 1.4f, 1.0f).type(G_DECOR),
         GB(0, 2.2f, 0.6f).stats(1.5f, 0.8f, 1.0f).wave(0.6f).spread(0.02f).recoil(0.4f),
         GB(0, 2.2f, 0.6f).delay(0.5f).stats(1.5f, 0.8f, 1.0f).wave(-0.6f).spread(0.02f).recoil(0.4f)}));
    add(make("Fork", 3,  // Triple Shot: two prongs straight ahead and two at a slight angle
        {GB(0, 2.0f, 0.6f).ox(0.45f).stats(1.05f, 0.7f, 0.9f).recoil(0.3f), GB(0, 2.0f, 0.6f).ox(-0.45f).delay(0.5f).stats(1.05f, 0.7f, 0.9f).recoil(0.3f),
         GB(12, 1.7f, 0.6f).delay(0.25f).stats(1.05f, 0.7f, 0.9f).recoil(0.3f), GB(-12, 1.7f, 0.6f).delay(0.75f).stats(1.05f, 0.7f, 0.9f).recoil(0.3f)}));
    add(make("Duplicator", 3,  // Double Twin: four barrels in front, two behind
        Guns{twinGun(0, 0.9f, 0), twinGun(0, 0.32f, 0.25f), twinGun(0, -0.32f, 0.5f), twinGun(0, -0.9f, 0.75f)} + twin(180)));
    add(make("Munition", 3,  // Artillery: a shell that fires a rocket's exhaust behind it as it flies
        artillerySides() + Guns{GB(0, 1.45f, 1.45f).type(G_DECOR), GB(0, 2.1f, 1.0f).reload(2.2f).stats(0.85f, 1.6f, 2.2f).recoil(2).spread(0.02f).life(1.3f).sub(SUB_ROCKET_P)}));
    droneLike(add(make("Prophet", 3,  // Overseer: four hatches of heavy pentagon drones
        {droneGun(45, 3.8f).dshape(5).stats(0.65f, 0.75f, 2.9f), droneGun(135, 3.8f).dshape(5).stats(0.65f, 0.75f, 2.9f),
         droneGun(225, 3.8f).dshape(5).stats(0.65f, 0.75f, 2.9f), droneGun(315, 3.8f).dshape(5).stats(0.65f, 0.75f, 2.9f)})), 6, 1.15f);
    add(make("Riptide", 3,  // Volute: a heavy weave in front, two light ones behind
        {GB(38, 1.2f, 0.6f).type(G_DECOR), GB(-38, 1.2f, 0.6f).type(G_DECOR),
         GB(0, 2.1f, 1.2f).reload(1.9f).stats(0.95f, 1.5f, 1.9f).wave(0.9f).recoil(2.2f).spread(0.02f),
         GB(160, 1.6f, 0.6f).delay(0.5f).stats(1, 0.5f, 0.7f).wave(0.6f).recoil(0.2f), GB(200, 1.6f, 0.6f).delay(0.5f).stats(1, 0.5f, 0.7f).wave(-0.6f).recoil(0.2f)}));
    add(make("Thunderbolt", 3,  // Destroyer: a shell nearly as heavy, twice as fast
        {GB(0, 1.3f, 1.5f).asp(0.75f).type(G_DECOR), GB(0, 2.3f, 1.1f).reload(2.8f).stats(1.9f, 1.9f, 2.6f).recoil(4).spread(0.01f).life(1.2f)}));

    // ------------------------------------------------------------ computer-controlled classes
    addComputerTanks({SUB_SKIMMER, SUB_TWISTER, SUB_ROCKET, SUB_PILLBOX, SUB_SPARKS});  // defs_bosses.cpp

    // ------------------------------------------------------------ upgrade tree
    link("Basic", {"Twin", "Sniper", "Machine Gun", "Flank Guard", "Director", "Pounder", "Trapper", "Desmos", "Alchemist", "Smasher", "Healer", "Whirlwind"});
    link("Twin", {"Double Twin", "Triple Shot", "Gunner", "Hexa Tank", "Helix", "Musket", "Bulwark"});  // the last two at level 45
    link("Sniper", {"Assassin", "Hunter", "Minigun", "Rifle"});
    link("Machine Gun", {"Artillery", "Minigun", "Gunner", "Sprayer"});
    link("Flank Guard", {"Hexa Tank", "Tri-Angle", "Auto-3", "Trap Guard", "Tri-Trapper"});
    link("Director", {"Overseer", "Cruiser", "Underseer", "Spawner", "Manager", "Big Cheese"});  // the last two at level 45
    link("Pounder", {"Destroyer", "Builder", "Artillery", "Launcher", "Volute"});
    link("Trapper", {"Builder", "Tri-Trapper", "Trap Guard"});
    link("Desmos", {"Volute", "Helix"});
    link("Double Twin", {"Triple Twin", "Hewn Double", "Auto-Double", "Bent Double", "Duplicator"});
    link("Triple Shot", {"Penta Shot", "Spreadshot", "Bent Hybrid", "Bent Double", "Triplet", "Fork"});
    link("Gunner", {"Auto-Gunner", "Nailgun", "Machine Gunner", "Overgunner", "Gunner Trapper", "Cyclone", "Battery"});
    link("Hexa Tank", {"Octo Tank", "Cyclone", "Hexa-Trapper"});
    link("Helix", {"Triplex", "Quadruplex", "Coil"});
    link("Volute", {"Sidewinder", "Riptide"});
    link("Assassin", {"Ranger", "Falcon", "Stalker", "Auto-Assassin", "Single", "Deadeye"});
    link("Hunter", {"Predator", "X-Hunter", "Poacher", "Ordnance", "Dual", "Nimrod"});
    link("Minigun", {"Streamliner", "Crop Duster", "Barricade", "Vulture", "Revolver"});
    link("Rifle", {"Musket", "Crossbow", "Armsman", "Marksman"});
    link("Artillery", {"Mortar", "Ordnance", "Beekeeper", "Field Gun", "Munition"});
    link("Sprayer", {"Redistributor", "Phoenix", "Atomizer", "Focal", "Shotgun"});
    link("Tri-Angle", {"Fighter", "Booster", "Falcon", "Bomber", "Auto-Tri-Angle", "Surfer", "Eagle", "Phoenix", "Vulture"});
    link("Auto-3", {"Auto-5", "Mega-3", "Auto-4", "Banshee"});
    link("Trap Guard", {"Bushwhacker", "Gunner Trapper", "Bomber", "Conqueror", "Bulwark", "Toxin-Guard"});
    link("Tri-Trapper", {"Fortress", "Hexa-Trapper", "Septa-Trapper", "Architect"});
    link("Overseer", {"Overlord", "Overtrapper", "Overgunner", "Banshee", "Auto-Overseer", "Overdrive", "Commander", "Leech", "Prophet"});
    link("Cruiser", {"Carrier", "Battleship", "Fortress", "Auto-Cruiser", "Commander"});
    link("Underseer", {"Necromancer", "Maleficitor", "Infestor"});
    link("Spawner", {"Factory", "Auto-Spawner"});
    link("Destroyer", {"Conqueror", "Annihilator", "Hybrid", "Constructor", "Thunderbolt"});
    link("Builder", {"Constructor", "Auto-Builder", "Engineer", "Boomer", "Architect", "Conqueror", "Assembler"});
    link("Launcher", {"Skimmer", "Twister", "Swarmer", "Sidewinder", "Field Gun", "Rocketeer"});
    link("Smasher", {"Mega Smasher", "Spike", "Auto-Smasher", "Landmine"});
    link("Healer", {"Medic", "Ambulance", "Surgeon", "Paramedic"});
    link("Alchemist", {"Venom", "Cryo", "Pyro", "Volt"});
    link("Venom", {"Plague", "Viper", "Miasma", "Blight", "Leech", "Toxin-Guard"});
    link("Cryo", {"Glacier", "Whiteout", "Permafrost", "Rime", "Catalyst"});
    link("Pyro", {"Inferno", "Cinder", "Meteor", "Wildfire", "Catalyst"});
    link("Volt", {"Tesla", "Railvolt", "Static", "Dynamo"});
    link("Whirlwind", {"Tornado", "Hurricane", "Typhoon", "Whirl Guard"});
    link("Tornado", {"Vortex", "Mega Tornado"});
    link("Hurricane", {"Tempest", "Blizzard"});
    link("Typhoon", {"Hexa Whirl", "Whirl-3"});
    link("Whirl Guard", {"Whirl-3"});

    for (TankDef& t : TANKS) classify(t);
}
