// The little language the class lists are written in (defs_tanks.cpp and defs_bosses.cpp): a gun
// builder, turrets, reusable gun templates, and add(), which appends a class to TANKS. Only those
// two files include this.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "defs.hpp"
#include "util.hpp"

namespace defbuild {

// Fluent gun builder so the class lists read like a table.
struct GB {
    GunDef g;
    GB(float deg, float len, float w) {
        g.ang = deg * PI / 180.0f;
        g.len = len;
        g.w = w;
    }
    GB& ox(float v) { g.ox = v; return *this; }
    GB& asp(float v) { g.asp = v; return *this; }
    GB& delay(float v) { g.delay = v; return *this; }
    GB& reload(float v) { g.reload = v; return *this; }
    GB& stats(float speed, float dmg, float hp) { g.speed = speed; g.dmg = dmg; g.hp = hp; return *this; }
    GB& spread(float v) { g.spread = v; return *this; }
    GB& recoil(float v) { g.recoil = v; return *this; }
    GB& type(GunType t) { g.type = t; return *this; }
    GB& bsize(float v) { g.bsize = v; return *this; }
    GB& life(float v) { g.life = v; return *this; }
    GB& wave(float v) { g.wave = v; return *this; }
    GB& sub(int v) { g.sub = v; return *this; }
    GB& indep() { g.indep = true; return *this; }
    GB& armed() { g.armed = true; return *this; }
    GB& boom() { g.boom = true; return *this; }
    GB& heal() { g.heal = true; return *this; }
    GB& leash(float v) { g.leash = v; return *this; }
    GB& knock(float v) { g.knock = v; return *this; }
    GB& merge() { g.merge = true; return *this; }
    GB& dshape(int v) { g.dshape = uint8_t(v); return *this; }
    GB& alt() { g.alt = true; return *this; }
    // a status effect: what, how strong (see GunDef::fxPow), for how many seconds, and Poison's stack cap
    GB& fx(StatusId id, float pow, float dur, int cap = 1) { g.fx = id; g.fxPow = pow; g.fxDur = dur; g.fxCap = uint8_t(cap); return *this; }
    GB& fxFlag(uint8_t f) { g.fxFlags = uint8_t(g.fxFlags | f); return *this; }
    GB& fxCd(float s) { g.fxCd = s; return *this; }
    // satellites (G_ORBIT): the radius of their circle in tank radii, and how fast they go round
    GB& orbit(float radius, float spin = 0.06f) { g.type = G_ORBIT; g.orbit = radius; g.orbitSpin = spin; return *this; }
};

using Guns = std::vector<GB>;
inline Guns operator+(Guns a, const Guns& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
inline TankDef make(const std::string& name, int tier, const Guns& guns) {
    TankDef t;
    t.name = name;
    t.tier = tier;
    t.minLevel = tier * 15;
    for (const GB& b : guns) t.guns.push_back(b.g);
    return t;
}

inline TurretDef turret(float deg, float dist, float size, float arcDeg, const Guns& guns) {
    TurretDef t;
    t.ang = deg * PI / 180.0f;
    t.dist = dist;
    t.size = size;
    t.arc = arcDeg * PI / 180.0f;
    for (const GB& b : guns) t.guns.push_back(b.g);
    return t;
}

// Reusable gun templates -------------------------------------------------
inline GB basicGun(float deg = 0) { return GB(deg, 1.9f, 0.84f); }
inline GB twinGun(float deg, float ox, float delay) {
    return GB(deg, 1.9f, 0.8f).ox(ox).delay(delay).stats(1, 0.75f, 0.9f).recoil(0.5f);
}
inline Guns twin(float deg = 0) { return {twinGun(deg, 0.5f, 0), twinGun(deg, -0.5f, 0.5f)}; }
inline Guns tripleShot(float deg = 0, float centreDmg = 0.75f) {  // centreDmg: damage of the middle barrel
    return {GB(deg + 26, 1.75f, 0.8f).delay(0.5f).stats(1, 0.75f, 0.9f).recoil(0.4f),
            GB(deg - 26, 1.75f, 0.8f).delay(0.5f).stats(1, 0.75f, 0.9f).recoil(0.4f),
            GB(deg, 1.9f, 0.8f).stats(1, centreDmg, 0.9f).recoil(0.4f)};
}
inline GB thinGun(float ox, float len, float delay) {
    return GB(0, len, 0.38f).ox(ox).delay(delay).stats(1.15f, 0.5f, 0.8f).recoil(0.2f).spread(0.08f);
}
inline Guns gunner() {
    return {thinGun(0.76f, 1.4f, 0.5f), thinGun(-0.76f, 1.4f, 0.75f), thinGun(0.36f, 1.8f, 0), thinGun(-0.36f, 1.8f, 0.25f)};
}
inline GB mgGun(float deg = 0) {
    return GB(deg, 1.8f, 0.84f).asp(1.7f).reload(0.5f).stats(1, 0.7f, 0.9f).spread(0.45f).recoil(0.7f);
}
inline GB sniperGun() { return GB(0, 2.4f, 0.84f).reload(1.5f).stats(1.5f, 1.1f, 1.5f).spread(0.01f).life(1.3f); }
inline GB assassinGun() { return GB(0, 2.8f, 0.84f).reload(2).stats(1.9f, 1.5f, 2.0f).spread(0.005f).life(1.4f).recoil(1.5f); }
inline Guns hunter(float ox = 0, float reload = 1.6f, float delay = 0) {  // delay: where in the reload cycle the pair fires
    return {GB(0, 2.4f, 0.62f).ox(ox).delay(delay).reload(reload).stats(1.6f, 0.9f, 1.2f).spread(0.01f).life(1.2f).recoil(0.6f),
            GB(0, 2.1f, 0.95f).ox(ox).delay(delay + 0.2f).reload(reload).stats(1.6f, 1.0f, 1.3f).spread(0.01f).life(1.2f).recoil(0.6f)};
}
inline Guns minigun() {
    return {GB(0, 2.2f, 0.62f).reload(0.75f).stats(1.3f, 0.45f, 0.9f).recoil(0.3f),
            GB(0, 2.0f, 0.62f).delay(0.33f).reload(0.75f).stats(1.3f, 0.45f, 0.9f).recoil(0.3f),
            GB(0, 1.8f, 0.62f).delay(0.66f).reload(0.75f).stats(1.3f, 0.45f, 0.9f).recoil(0.3f)};
}
inline Guns rifle() {  // a wide sleeve with a long thin barrel through it
    return {GB(0, 2.0f, 1.05f).type(G_DECOR),
            GB(0, 2.5f, 0.66f).reload(1.3f).stats(1.6f, 1.0f, 1.4f).spread(0.01f).life(1.25f).recoil(0.8f)};
}
inline Guns sprayer() {
    return {GB(0, 2.15f, 0.6f).reload(0.5f).stats(1.1f, 0.4f, 0.7f).spread(0.2f).recoil(0.3f),
            GB(0, 1.8f, 0.84f).asp(1.7f).delay(0.5f).reload(0.5f).stats(1, 0.7f, 0.9f).spread(0.5f).recoil(0.6f)};
}
inline GB pounder(float deg = 0) { return GB(deg, 2.0f, 1.1f).reload(2).stats(0.9f, 1.5f, 1.8f).recoil(2.5f).spread(0.03f); }
inline GB destroyer(float deg = 0) { return GB(deg, 2.0f, 1.4f).reload(3.2f).stats(0.8f, 2.0f, 3.0f).recoil(6).spread(0.02f); }
inline Guns artillerySides() {
    return {GB(-7, 1.6f, 0.36f).ox(-0.55f).delay(0.5f).stats(1.1f, 0.35f, 0.5f).recoil(0.1f),
            GB(7, 1.6f, 0.36f).ox(0.55f).delay(0.75f).stats(1.1f, 0.35f, 0.5f).recoil(0.1f)};
}
inline GB trapGun(float deg, float delay = 0) {
    return GB(deg, 1.6f, 0.8f).type(G_TRAP).delay(delay).reload(1.5f).stats(1, 0.8f, 4).bsize(1.3f).recoil(0.6f);
}
inline GB blockGun(float deg = 0) {
    return GB(deg, 1.7f, 1.1f).type(G_BLOCK).reload(3).stats(1.1f, 1.0f, 9).bsize(1.25f).life(1.5f).recoil(1.5f);
}
inline GB droneGun(float deg, float reload) {
    return GB(deg, 1.5f, 0.9f).asp(1.5f).type(G_DRONE).reload(reload).stats(0.75f, 0.7f, 2.5f).bsize(1.2f).recoil(0);
}
inline GB sideDrone(float deg) {  // small launcher for drones that think for themselves (Hybrid, Overtrapper...)
    return GB(deg, 1.35f, 0.8f).asp(1.5f).type(G_DRONE).reload(4).stats(0.75f, 0.6f, 2.0f).bsize(1.2f).recoil(0).indep();
}
inline GB swarmGun(float deg, float ox, float delay) {
    return GB(deg, 1.55f, 0.55f).asp(1.3f).ox(ox).type(G_SWARM).delay(delay).reload(1.4f)
        .stats(0.85f, 0.7f, 1.0f).bsize(1.3f).life(1.2f).recoil(0.2f);
}
inline GB necroGun(float deg) {  // never fires: squares it destroys become its drones
    return GB(deg, 1.45f, 0.95f).asp(1.45f).type(G_DRONE).stats(0.8f, 0.55f, 1.6f).recoil(0);
}
inline GB minionGun(float reload) {
    return GB(0, 1.75f, 1.2f).type(G_MINION).reload(reload).stats(0.7f, 0.5f, 5.0f).bsize(1.0f).recoil(0);
}
// Satellites (Whirlwind line): one launcher keeps the tank's satellites topped up to TankDef::maxDrones.
// They circle the tank and damage what they touch; fire widens the circle, alt-fire draws it in.
inline GB satellite(float radius = 2.6f, float spin = 0.06f) {
    return GB(0, 0.6f, 0.7f).reload(1.2f).stats(1.0f, 1.2f, 6.0f).bsize(0.75f).recoil(0).orbit(radius, spin);
}
inline GB thruster(float deg, float delay = 0) {  // rear guns that mostly exist for the recoil
    return GB(deg, 1.6f, 0.84f).delay(delay).reload(0.5f).stats(1, 0.25f, 0.5f).life(0.45f).recoil(2.6f).spread(0.2f);
}
inline Guns thrusters() { return {thruster(150), thruster(210, 0.5f)}; }
// The "bird" classes (Falcon, Eagle, Vulture, Phoenix): the thrusters are the main weapon, and the
// front barrel is a secondary gun that only fires on alt-fire, as in arras.
inline Guns bird(Guns front, const Guns& rear = thrusters()) {
    for (GB& b : front)
        if (b.g.type != G_DECOR) b.g.alt = true;
    return front + rear;
}
inline GB launcher(int sub) {
    return GB(0, 1.85f, 1.15f).reload(2.6f).stats(0.72f, 1.4f, 2.4f).recoil(2.2f).spread(0.02f).life(1.35f).sub(sub);
}
inline GB waveGun(float deg, float amp) { return GB(deg, 1.9f, 0.8f).stats(1, 0.9f, 1.0f).wave(amp).spread(0.02f); }
inline GB autoGun() { return GB(0, 2.1f, 0.9f).reload(1.25f).stats(1.15f, 0.5f, 0.85f).recoil(0); }
inline TurretDef autoTurret(float deg = 0, float dist = 0, float size = 0.46f, float arcDeg = 180) {
    return turret(deg, dist, size, arcDeg, {autoGun()});
}

// Append a class to TANKS. A class's index is its place in the list, so the order classes are
// added in matters (buildTankDefs adds the playable ones first, then the rest). The class's thrust,
// wave and style are filled in by classify() once every class is built (the end of buildTankDefs).
inline TankDef& add(TankDef t) {
    for (const GunDef& g : t.guns) t.altFire = t.altFire || g.alt;
    TANKS.push_back(std::move(t));
    return TANKS.back();
}

// The guns carried by projectiles (SUBS) that computer-controlled classes carry too. buildTankDefs
// creates every one of them before any class, so each keeps its place in SUBS.
struct ComputerSubs { int skimmer, twister, rocket, pillbox, sparks; };

// Every class that is not in the upgrade tree: dominators, protectors, closers, crashers, bosses,
// the newer modes' tanks and the developer-only ones (defs_bosses.cpp). Runs after the playable ones.
void addComputerTanks(const ComputerSubs& subs);
}  // namespace defbuild
