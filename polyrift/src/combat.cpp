// The simulation: the spatial grid, tank, projectile and drone ticks, guns and auto-turrets,
// collisions, damage, movement and reaping the dead.
#include "room.hpp"

#include <initializer_list>

namespace {
const float BASE_ACCEL = 0.55f;   // units / tick^2
const float BULLET_DMG = 4;       // contact damage per tick
const float BULLET_HP = 6;
const int BULLET_LIFE = 60;       // ticks
const float BASE_RELOAD = 18;     // ticks between shots
const float RECOIL = 0.8f;
// Health and shield of player tanks coming back (see the end of Room::thinkTank).
const float REGEN_RATE = 0.00025f;    // part of max health regained every tick, before the Regeneration stat
const float REGEN_REST = 3;           // ...times this after ten seconds without damage
const int SHIELD_DELAY = 90;          // ticks without damage before the shield starts to refill...
const int SHIELD_DELAY_STEP = 4;      // ...less this many per point of Shield Regeneration
const float SHIELD_RATE = 0.005f;     // part of the shield refilled every tick...
const float SHIELD_RATE_STEP = 0.001f;  // ...plus this per point of Shield Regeneration
}  // namespace

// Everything is hit as a circle. The corners of a triangle reach half as far again (TRI_TIP, as render.js draws
// them), and on a boss that is a lot of body for a shot to fly through: for shots, drones and traps its tips count too.
static const float TRI_TIP = 1.5f;
static bool triangleBoss(const Entity& e) {
    return e.kind == K_TANK && e.tank && e.tank->role == R_BOSS && TANKS[size_t(e.tank->def)].shape == SH_TRI;
}
// How far a triangle's body reaches in direction `dir`, and never less than its circle.
static float triangleReach(const Entity& e, float dir) {
    const float third = TAU / 3, off = std::fabs(std::remainder(dir - e.angle, third));  // away from the nearest corner
    return e.size * std::max(1.f, TRI_TIP * 0.5f / std::cos(third / 2 - off));
}

void Room::buildGrid() {
    for (auto& c : grid_) c.clear();
    for (Entity* e : ents) {
        if (e->dead) continue;
        const float r = triangleBoss(*e) ? e->size * TRI_TIP : e->size;
        int x0 = std::clamp(int(std::floor((e->pos.x - r) / gcell_)), 0, gcols_ - 1);
        int x1 = std::clamp(int(std::floor((e->pos.x + r) / gcell_)), 0, gcols_ - 1);
        int y0 = std::clamp(int(std::floor((e->pos.y - r) / gcell_)), 0, grows_ - 1);
        int y1 = std::clamp(int(std::floor((e->pos.y + r) / gcell_)), 0, grows_ - 1);
        e->gx0 = x0;
        e->gy0 = y0;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) grid_[size_t(y) * gcols_ + x].push_back(e);
    }
}

// Does this class send its drones or minions where the player points? (Some classes' drones go
// their own way and take no orders.)
static bool steersDrones(const TankDef& d) {
    for (const GunDef& g : d.guns)
        if ((g.type == G_DRONE || g.type == G_MINION) && !g.indep) return true;
    return false;
}

void Room::thinkTank(Entity& e) {
    TankData& t = *e.tank;
    int since = tickNo - t.lastHurt;
    bool slowAim = false;  // the facing was already set below, and may not jump to the cursor
    if (t.role != R_PLAYER) {
        switch (t.role) {
            case R_DOM:
                if (mode == M_SIEGE && e.team == 0) {  // Siege: a dominator the attackers took is out of the fight for good
                    t.fire = t.alt = false;
                    return;
                }
                if (mode == M_ASSAULT && e.team == 0 && t.invincible) {  // Assault: a fallen sanctuary is a weaponless dominator
                    t.fire = t.alt = false;
                    return;
                }
                if (t.client) {  // a player has taken control: they aim and fire, it still cannot move
                    if (const float turn = TANKS[t.def].aimTurn; turn > 0) {  // (a slow barrel is as slow for a player as for the computer)
                        if (t.aim.len2() > 1) e.angle = wrapAngle(e.angle + clampf(wrapAngle(t.aim.angle() - e.angle), -turn, turn));
                        slowAim = true;
                    } else if (t.aim.len2() > 1) e.angle = t.aim.angle();
                    if (TANKS[t.def].ai == AI_TRAPPER) t.fire = true;  // the trapper never stops
                } else {
                    domThink(e);
                }
                break;
            case R_SANCT:  // spins and lays traps like a trapper dominator; a fallen (yellow) one does nothing
                if (e.team == 0) domThink(e);
                else t.fire = false;
                break;
            case R_PROTECTOR: protectorThink(e); break;
            case R_CLOSER: closerThink(e); break;
            case R_MOTHER:
                if (t.client) {  // a player drives it: they steer, aim and command the drones
                    if (t.aim.len2() > 1) e.angle = t.aim.angle();
                } else {
                    motherThink(e);
                }
                break;
            default: bossThink(e); break;
        }
        // A boss with a fade of its own (Amun) drifts back to half-there after being hit.
        if (t.role == R_BOSS && TANKS[size_t(t.def)].invis > 0) t.alpha = std::max(0.45f, t.alpha - TANKS[size_t(t.def)].invis);
        if (t.accel > 0) {
            Vec2 mv = t.move;
            if (mv.len2() > 1) mv = mv.norm();
            // A player drives the Mothership no farther from its post than the computer does: one
            // player must not be able to take the whole team's Mothership to the enemy.
            if (t.role == R_MOTHER && t.client) mv = motherLeash(e, mv);
            e.vel += mv * t.accel;
        }
        if (t.role == R_SANCT && e.team != 0) return;  // fallen sanctuary: no traps, no healing, no repair
        updateGuns(e);
        updateTurrets(e);
        // (Siege dominators mend more slowly than the others: the attackers are on a clock.)
        // (So do Assault's bases: the attackers are on a clock there too.)
        const bool slowMend = mode == M_SIEGE || mode == M_ASSAULT;
        // Damage over time does not count as a hit for these clocks, but while it runs they mend at half speed.
        const float mend = (e.st && e.st->dot(tickNo)) ? 0.5f : 1.f;
        if (t.role == R_DOM && since > (slowMend ? SIEGE_REGEN_DELAY : 150))
            e.hp = std::min(e.maxHp, e.hp + e.maxHp * (slowMend ? SIEGE_REGEN : 0.0012f) * mend);
        if (t.role == R_BOSS && since > 450) e.hp = std::min(e.maxHp, e.hp + e.maxHp * 0.0003f * mend);
        if (t.role == R_SANCT && since > 300) e.hp = std::min(e.maxHp, e.hp + e.maxHp * 0.0004f * mend);
        // (A Mothership never mends by itself: only its team's Healers can repair it.)
        return;
    }
    if (t.bot) botThink(e);
    // Level-up key: free levels up to the server's limit (Sandbox: always to the top).
    const int freeCap = mode == M_SANDBOX ? MAX_LEVEL : freeLevel;
    if (t.lvlKey && t.level < freeCap && tickNo % 2 == 0) addFreeScore(e, levelScore(t.level + 1) - t.score);
    if (t.invuln > 0) {
        // Firing ends the protection. So does ordering drones about with the second button: for a
        // class that steers its drones, that button is a weapon too. (Zooming with it is not.)
        const TankDef& pd = TANKS[t.def];
        const bool fired = (t.fire || ((pd.altFire || steersDrones(pd)) && t.alt)) && tickNo - t.spawnTick > 10;  // (the click on Play does not count)
        if (fired || t.move.len2() > 0.01f) t.stirred = true;
        t.invuln--;
        if (fired) t.invuln = 0;
        // A tank that has not moved or fired yet stays protected past the three seconds, so its
        // player has time to look around (and to self-destruct for another spawn) before committing.
        else if (t.invuln == 0 && !t.stirred && tickNo - t.spawnTick < SPAWN_PROTECT_STILL) t.invuln = 1;
    }
    const TankDef& d = TANKS[t.def];
    // "Reverse tank" turns the body to face away from the cursor; everything else still follows the cursor.
    if (t.aim.len2() > 1 && !slowAim) e.angle = t.reverse ? wrapAngle(t.aim.angle() + PI) : t.aim.angle();
    Vec2 mv = t.move;
    if (mv.len2() > 1) mv = mv.norm();
    // The Smasher line has Engine Acceleration (its Reload slot) in place of Movement Speed.
    float drive = d.engine ? 1 + 0.05f * t.skills[S_RELOAD] : 1 + 0.06f * t.skills[S_MOVE];
    float accel = BASE_ACCEL * d.speed * drive * (1 - 0.004f * (t.level - 1));
    if (carriedBy(e.id)) accel *= 0.85f;  // a flag is heavy
    e.vel += mv * accel;
    if (d.zoom > 0 && t.alt) {  // hunter classes: alt-fire slides the view towards where the tank was aiming
        if (!t.zooming) {
            t.zooming = true;
            t.zoomDir = t.aim.norm();
        }
        t.zoomAmt = std::min(1.f, t.zoomAmt + 0.1f);
    } else {
        t.zooming = false;
        t.zoomAmt = std::max(0.f, t.zoomAmt - 0.14f);
    }
    if (d.invis > 0) {  // fade out while standing still and holding fire
        bool active = t.fire || (d.altFire && t.alt) || mv.len2() > 0.01f || t.invuln > 0;
        t.alpha = active ? std::min(1.f, t.alpha + 0.12f) : std::max(0.f, t.alpha - d.invis);
    } else {
        t.alpha = 1;
    }
    if (t.vanish) t.alpha = 0;  // the operator tools' vanish: nobody else is sent this tank (proto.cpp)
    updateGuns(e);
    updateTurrets(e);

    // The shield comes back after a pause without damage; health trickles back, faster when left
    // alone for ten seconds. With Shield Regeneration at 9 the shield starts to refill after 1.8
    // seconds and takes about 2.4 more; health returns at about 4% a second, 12% when left alone.
    // Damage over time (Poison, Burn, Leech) is not a hit for these clocks: it does not start them
    // again. While it runs, the shield waits and so does the faster rest regeneration; Poison
    // stops the rest regeneration at once. When it ends, both go on from the last real hit.
    int regen = t.skills[S_REGEN];
    const bool dot = e.st && e.st->dot(tickNo);
    if (!dot && since > SHIELD_DELAY - SHIELD_DELAY_STEP * regen && e.shield < e.maxShield)
        e.shield = std::min(e.maxShield, e.shield + e.maxShield * (SHIELD_RATE + SHIELD_RATE_STEP * regen));
    float rate = REGEN_RATE * (1 + 0.5f * regen);
    if (since > 300 && !dot) rate *= REGEN_REST;
    if (e.hp < e.maxHp) e.hp = std::min(e.maxHp, e.hp + e.maxHp * rate);
}

static bool spawnerGun(GunType t) { return t == G_DRONE || t == G_MINION || t == G_ORBIT; }

// Satellites (Whirlwind line). How many places the circle of radius `orbit` has: a class with two circles
// shares its satellites out between them.
static float orbitRadius(const GunDef& g) { return std::max(1.2f, g.orbit); }
static int orbitPlaces(const TankDef& d, float orbit) {
    int circles = 0, places = 0;
    for (const GunDef& g : d.guns) circles += g.type == G_ORBIT ? 1 : 0;
    int k = 0;
    for (const GunDef& g : d.guns) {
        if (g.type != G_ORBIT) continue;
        if (orbitRadius(g) == orbit) places += d.maxDrones / circles + (k < d.maxDrones % circles ? 1 : 0);
        k++;
    }
    return std::max(1, places);
}

// The tank's satellites on that circle, the ones launched this tick included.
std::vector<Entity*> Room::satellitesOn(uint32_t owner, float orbit) {
    std::vector<Entity*> out;
    for (const std::vector<Entity*>* list : {&ents, &pending_})
        for (Entity* o : *list)
            if (!o->dead && o->hp > 0 && o->kind == K_DRONE && o->counted && o->owner == owner && o->orbit == orbit) out.push_back(o);
    return out;
}

// Where on its circle a new satellite goes: the first free place. The places are spread evenly and turn with
// the satellites that are out there already, so they are counted from one of those; the first goes where the tank aims.
float Room::orbitPlace(const Entity& tank, const GunDef& g, float ang) {
    const float orbit = orbitRadius(g);
    const std::vector<Entity*> there = satellitesOn(tank.id, orbit);
    if (there.empty()) return ang;
    const int places = orbitPlaces(TANKS[size_t(tank.tank->def)], orbit);
    const float step = TAU / float(places), from = there[0]->orbitPh;
    const float turn = there[0]->age ? g.orbitSpin : 0.f;  // (the ones out there have yet to move this tick: Room::tick thinks for the tank first)
    for (int k = 1; k < places; k++) {
        const float ph = from + float(k) * step;
        if (std::none_of(there.begin(), there.end(), [&](const Entity* o) { return std::fabs(wrapAngle(o->orbitPh - ph)) < step * 0.5f; })) return wrapAngle(ph + turn);
    }
    return ang;
}

// A class change: the satellites the tank keeps (Room::setDef) take places on the new class's circles.
void Room::orbitDeal(const TankDef& d, std::vector<Entity*>& kept) {
    if (kept.empty()) return;
    std::vector<const GunDef*> circles;
    for (const GunDef& g : d.guns)
        if (g.type == G_ORBIT) circles.push_back(&g);
    const float from = kept[0]->orbitPh;
    auto along = [&](const Entity* o) { const float a = wrapAngle(o->orbitPh - from); return a < 0 ? a + TAU : a; };
    std::stable_sort(kept.begin(), kept.end(), [&](const Entity* a, const Entity* b) { return along(a) < along(b); });
    for (size_t i = 0; i < kept.size(); i++) {
        const GunDef& g = *circles[i % circles.size()];
        kept[i]->orbit = orbitRadius(g);
        kept[i]->orbitSpin = g.orbitSpin;
        kept[i]->orbitPh = wrapAngle(from + float(i / circles.size()) * TAU / float(orbitPlaces(d, kept[i]->orbit)));
    }
}

void Room::updateGuns(Entity& e) {
    TankData& t = *e.tank;
    const TankDef& d = TANKS[t.def];
    if (t.gunT.size() != d.guns.size()) t.gunT.assign(d.guns.size(), 0.f);
    float base = BASE_RELOAD * std::pow(0.93f, float(t.skills[S_RELOAD]));
    if (e.st && e.st->active(ST_SHOCK, tickNo)) base *= 1 + e.st->sSlow;  // Shock: everything reloads more slowly
    // Two triggers: the main guns follow the fire button, secondary guns (GunDef::alt) follow
    // alt-fire. Each group starts its own burst, with the barrels staggered by their delay.
    const bool firing[2] = {t.fire && t.invuln == 0, t.alt && t.invuln == 0};
    const bool was[2] = {t.wasFiring, t.wasAlt};
    for (int k = 0; k < 2; k++) {
        if (!firing[k] || was[k]) continue;
        bool ready = true, any = false;
        for (size_t i = 0; i < d.guns.size(); i++) {
            const GunDef& g = d.guns[i];
            if (spawnerGun(g.type) || g.type == G_DECOR || int(g.alt) != k) continue;
            any = true;
            if (t.gunT[i] > 0) ready = false;
        }
        if (any && ready)
            for (size_t i = 0; i < d.guns.size(); i++)
                if (!spawnerGun(d.guns[i].type) && int(d.guns[i].alt) == k) t.gunT[i] = d.guns[i].delay * base * d.guns[i].reload;
    }
    t.wasFiring = firing[0];
    t.wasAlt = firing[1];
    for (size_t i = 0; i < d.guns.size(); i++) {
        const GunDef& g = d.guns[i];
        if (g.type == G_DECOR) continue;
        if (t.gunT[i] > 0) t.gunT[i] -= 1;
        // Drone and minion launchers work on their own until the tank has its full complement.
        // Necromancer-style classes never launch anything: they convert the shapes they destroy.
        bool want = spawnerGun(g.type) ? (!d.necro && t.drones < d.maxDrones) : firing[g.alt ? 1 : 0];
        if (want && g.type == G_ORBIT && t.gunT[i] <= 0)  // (its own circle may be full while the class's other one is not)
            want = int(satellitesOn(e.id, orbitRadius(g)).size()) < orbitPlaces(d, orbitRadius(g));
        if (want && t.gunT[i] <= 0) {
            fireGun(e, int(i));
            t.gunT[i] += base * g.reload;
        } else if (!want && t.gunT[i] < 0) {
            t.gunT[i] = 0;
        }
    }
}

void Room::fireGun(Entity& e, int gi) {
    const GunDef& g = TANKS[e.tank->def].guns[gi];
    launch(e, &e, g, e.pos, e.angle, e.size);
    e.vel -= fromAngle(e.angle + g.ang) * (RECOIL * g.recoil);
}

// Create whatever a gun fires. `from` is the thing holding the gun (a tank, a turret's tank, a missile...),
// `tank` is the tank that gets the credit and whose skill points apply (may be null).
Entity* Room::launch(Entity& from, Entity* tank, const GunDef& g, Vec2 origin, float ang, float scale) {
    static const int noSkills[S_COUNT] = {0};
    TankData* td = (tank && tank->tank) ? tank->tank.get() : nullptr;
    const int* sk = td ? td->skills : noSkills;
    float ga = ang + g.ang;
    Vec2 fwd = fromAngle(ga), side{-fwd.y, fwd.x};
    Vec2 dir = fromAngle(ga + (rng_.uni() - 0.5f) * g.spread);

    Kind kind = (g.type == G_BULLET) ? K_BULLET : (g.type == G_TRAP || g.type == G_BLOCK) ? K_TRAP : K_DRONE;
    Entity* b = create(kind);
    b->team = from.team;
    b->color = from.color;
    b->owner = tank ? tank->id : 0;
    b->size = std::max(3.f, g.w * 0.5f * scale * g.bsize);
    b->pos = origin + fwd * (g.len * scale) + side * (g.ox * scale);
    b->angle = dir.angle();
    b->from = origin;
    b->leash = g.leash;
    b->knock = g.knock;
    b->fx = g.fx;
    b->fxPow = g.fxPow;
    b->fxDur = g.fxDur;
    b->fxCap = g.fxCap;
    b->fxFlags = g.fxFlags;
    b->fxCd = g.fxCd;
    b->ghost = from.ghost && !(from.tank && from.tank->role == R_BOSS);  // (a boss that floats over maze walls still fires into them)
    float sp = BULLET_SPEED * g.speed * (1 + 0.06f * sk[S_BSPEED]);
    b->damage = b->projDamage = BULLET_DMG * g.dmg * (1 + 0.11f * sk[S_BDMG]);
    b->hp = b->maxHp = BULLET_HP * g.hp * (1 + 0.08f * sk[S_BHEALTH]);
    b->resist = 1.f / (1 + 0.08f * sk[S_BPEN]);
    switch (g.type) {
        case G_BULLET:
            b->vel = dir * sp + from.vel * 0.3f;
            b->damp = 1;
            b->life = int(BULLET_LIFE * g.life);
            b->pushf = 0;
            b->mass = b->size * b->size * 0.6f;
            b->heal = g.heal;
            if (g.wave != 0) {
                // Alt-fire mirrors the weave of the Desmos family: the shot starts towards the other side.
                b->wave = g.wave * BULLET_SPEED * (td && td->alt ? -1.f : 1.f);
                b->wperp = {-dir.y, dir.x};
            }
            break;
        case G_TRAP:
        case G_BLOCK:
            b->shape = g.type == G_TRAP ? 3 : 4;
            b->vel = dir * (sp * 1.35f) + from.vel * 0.3f;
            b->damp = 0.935f;
            b->life = int((g.type == G_TRAP ? 12 : 18) * TICK_RATE * g.life);
            b->pushf = 0.35f;
            b->mass = b->size * b->size * 2;
            b->spin = 0;
            b->boom = g.boom;
            b->merge = g.merge;
            // Classes with a trap limit (Hexa-Trapper, Septa-Trapper): laying one more than the
            // limit removes the oldest. A Siege gate's Trapper Dominator has a small limit of its
            // own, so that its traps cannot wall up the gap it stands in.
            if (const int cap = !td ? 0 : (mode == M_SIEGE && td->role == R_DOM) ? SIEGE_GATE_TRAPS : TANKS[td->def].maxTraps; cap > 0) {
                std::vector<uint32_t>& own = td->traps;
                own.erase(std::remove_if(own.begin(), own.end(), [&](uint32_t id) { Entity* o = get(id); return !o || o->hp <= 0; }), own.end());
                own.push_back(b->id);
                while (int(own.size()) > cap) {
                    if (Entity* old = get(own.front())) { old->hp = 0; old->lastHitBy = 0; }
                    own.erase(own.begin());
                    statTrapCaps++;
                }
            }
            break;
        default:  // drones, swarm drones and minions
            b->shape = (td && TANKS[td->def].shape == SH_SQUARE) ? 4 : 3;
            if (g.dshape) b->shape = g.dshape;  // 4 square, 5 pentagon, 6 egg (the mysticals' drones)
            if (g.type == G_MINION) { b->shape = 1; b->arm = 1; }
            else if (g.armed) { b->shape = 2; b->arm = 2; }
            if (g.type == G_ORBIT) {  // a satellite: drawn round, it takes its place on the circle beside the others
                b->shape = 6;
                b->orbitPh = td ? orbitPlace(*tank, g, ang) : ang;
                b->orbit = orbitRadius(g);
                b->orbitSpin = g.orbitSpin;
            }
            b->indep = g.indep;
            b->vel = dir * (sp * 0.6f);
            b->damp = 1;
            b->maxSpeed = sp * 0.85f;
            b->pushf = 1;
            b->mass = b->size * b->size;
            if (spawnerGun(g.type) && td) {
                b->counted = true;
                td->drones++;
            } else {
                b->life = int(60 * g.life);  // swarm drones are short-lived instead of capped
            }
            break;
    }
    if (g.sub >= 0 && g.sub < int(SUBS.size()) && kind != K_DRONE) {
        const SubDef& s = SUBS[size_t(g.sub)];
        b->sub = g.sub;
        b->spin = s.spin;
        float base = BASE_RELOAD * std::pow(0.93f, float(sk[S_RELOAD]));
        for (size_t i = 0; i < s.guns.size() && i < 4; i++) b->subT[i] = s.guns[i].delay * base * s.guns[i].reload;
    }
    return b;
}

// Can something on `team` shoot at x? Spawn-protected, invulnerable and invisible tanks are left alone.
bool Room::targetable(const Entity& x, int team) const {
    if (x.dead || x.hp <= 0 || x.team == team) return false;
    if (x.kind == K_FOOD) return true;
    if (x.kind != K_TANK) return false;
    const TankData& t = *x.tank;
    if (t.role == R_SANCT && x.team != 0 && team != 0) return false;  // a fallen sanctuary only matters to the players
    return t.invuln == 0 && !t.invincible && t.alpha >= 0.3f;
}

// Nearest visible enemy tank around `from` (optionally only inside an arc); shapes are a last resort.
uint32_t Room::pickTarget(Vec2 from, int team, float range, float dir, float arc, bool foodToo) {
    uint32_t best = 0;
    float bestD = 1e12f;
    query(from, range, [&](Entity& x) {
        if (x.kind != K_TANK && !(foodToo && x.kind == K_FOOD)) return;
        if (!targetable(x, team)) return;
        Vec2 to = x.pos - from;
        if (arc < PI - 0.01f && std::fabs(wrapAngle(to.angle() - dir)) > arc) return;
        float d = to.len() + (x.kind == K_FOOD ? range : 0);
        if (d < bestD && los(from, x.pos, team)) { bestD = d; best = x.id; }
    });
    return best;
}

// The most badly hurt team-mate tank in range (never the healer itself).
uint32_t Room::pickAlly(const Entity& self, Vec2 from, float range, float dir, float arc) {
    uint32_t best = 0;
    float bestFrac = 0.97f;
    query(from, range, [&](Entity& x) {
        if (x.kind != K_TANK || x.team != self.team || x.id == self.id || x.tank->invincible) return;
        if (self.owner && x.id == self.owner) return;  // a repair block cannot mend the tank that laid it
        Vec2 to = x.pos - from;
        if (arc < PI - 0.01f && std::fabs(wrapAngle(to.angle() - dir)) > arc) return;
        float frac = x.hp / std::max(1.f, x.maxHp);
        if (frac < bestFrac && los(from, x.pos, self.team)) { bestFrac = frac; best = x.id; }
    });
    return best;
}

// Auto-turrets: each one tracks its own target. While the player holds fire, turrets that can
// reach the cursor aim there instead.
void Room::updateTurrets(Entity& e) {
    TankData& t = *e.tank;
    const TankDef& d = TANKS[t.def];
    if (d.turrets.empty()) return;
    float base = BASE_RELOAD * std::pow(0.93f, float(d.engine ? 0 : t.skills[S_RELOAD]));
    const bool shocked = e.st && e.st->active(ST_SHOCK, tickNo);  // Shock: no targets of their own while it lasts
    if (shocked) base *= 1 + e.st->sSlow;
    if (t.tur.size() != d.turrets.size()) {
        t.tur.assign(d.turrets.size(), TurretState());
        for (size_t k = 0; k < d.turrets.size(); k++) {
            t.tur[k].ang = e.angle + d.turrets[k].ang;
            for (const GunDef& g : d.turrets[k].guns) t.tur[k].t.push_back(g.delay * base * g.reload);
        }
    }
    for (size_t k = 0; k < d.turrets.size(); k++) {
        const TurretDef& td = d.turrets[k];
        TurretState& ts = t.tur[k];
        float mountDir = e.angle + td.ang;
        Vec2 mp = e.pos + fromAngle(mountDir) * (td.dist * e.size);
        float range = td.range * (t.role == R_BOSS ? 1.4f : TANKS[t.def].fov);
        const bool healer = !td.guns.empty() && td.guns[0].heal;
        if ((tickNo + int(e.id) + int(k) * 2) % 6 == 0) {
            if (t.manual || (shocked && !healer)) ts.tgt = 0;
            else if (healer) ts.tgt = pickAlly(e, mp, range, mountDir, td.arc);
            else if (td.unslowed) {  // Rime: the nearest enemy that Frost has not slowed yet, then the rest
                uint32_t best = 0;
                float bestD = 1e12f;
                query(mp, range, [&](Entity& x) {
                    if (x.kind != K_TANK && !(t.role == R_PLAYER && x.kind == K_FOOD)) return;
                    if (!targetable(x, e.team)) return;
                    Vec2 to = x.pos - mp;
                    if (td.arc < PI - 0.01f && std::fabs(wrapAngle(to.angle() - mountDir)) > td.arc) return;
                    float dd = to.len() + (x.kind == K_FOOD ? 2 * range : 0) + ((x.st && x.st->active(ST_ICE, tickNo)) ? range : 0);
                    if (dd < bestD && los(mp, x.pos, e.team)) { bestD = dd; best = x.id; }
                });
                ts.tgt = best;
            } else {
                ts.tgt = pickTarget(mp, e.team, range, mountDir, td.arc, t.role == R_PLAYER);
            }
        }
        Entity* tg = get(ts.tgt);
        if (tg && healer) {  // a healing turret keeps on a friend until it is patched up
            if (tg->team != e.team || tg->hp >= tg->maxHp) tg = nullptr;
        } else if (tg && (t.manual || (shocked && !healer) || !targetable(*tg, e.team))) {
            tg = nullptr;  // override: no targets of their own
        }

        bool want = false;
        float desired = mountDir;
        // With override on, every turret follows the cursor; otherwise only ones that fire bullets do
        // (trap-laying turrets place their traps by themselves, and Rime's picks its own targets).
        if (t.role == R_PLAYER && t.fire && !td.guns.empty() && (t.manual || (!td.indep && td.guns[0].type == G_BULLET))) {
            Vec2 a = e.pos + t.aim - mp;
            if (a.len2() > 1 && std::fabs(wrapAngle(a.angle() - mountDir)) <= td.arc) {
                desired = a.angle();
                want = true;
            }
        }
        if (!want && tg) {
            Vec2 to = tg->pos - mp;
            float bs = BULLET_SPEED * (td.guns.empty() ? 1.f : td.guns[0].speed) * (1 + 0.06f * t.skills[S_BSPEED]);
            Vec2 at = tg->pos + tg->vel * std::min(to.len() / bs, 40.f) - mp;
            if (std::fabs(wrapAngle(at.angle() - mountDir)) <= td.arc) {
                desired = at.angle();
                want = true;
            }
        }
        ts.ang = wrapAngle(ts.ang + clampf(wrapAngle(desired - ts.ang), -0.24f, 0.24f));
        bool aimed = want && t.invuln == 0 && std::fabs(wrapAngle(desired - ts.ang)) < 0.3f;
        for (size_t i = 0; i < td.guns.size(); i++) {
            const GunDef& g = td.guns[i];
            float hold = g.delay * base * g.reload;  // idle guns wait at their stagger offset
            if (aimed && g.type != G_DECOR) {  // (a decorative barrel never fires, on a turret as on a tank)
                ts.t[i] -= 1;
                if (ts.t[i] <= 0) {
                    launch(e, &e, g, mp, ts.ang, e.size * td.size);
                    ts.t[i] += base * g.reload;
                }
            } else {
                ts.t[i] = std::max(ts.t[i] - 1, hold);
            }
        }
    }
}

// Missiles, pillboxes and boomerang blocks.
void Room::thinkProjectile(Entity& e) {
    Entity* o = get(e.owner);
    if (e.boom && o && e.age > 16 && e.age < 75) e.vel += (o->pos - e.pos).norm() * 0.55f;
    if (e.sub < 0) return;
    const SubDef& s = SUBS[size_t(e.sub)];
    bool fire = true;
    if (s.aim) {
        const bool healer = !s.guns.empty() && s.guns[0].heal;  // the Surgeon's blocks look for hurt friends instead
        if ((tickNo + int(e.id)) % 6 == 0)
            e.tgt = healer ? pickAlly(e, e.pos, 470, 0, PI) : pickTarget(e.pos, e.team, 470, 0, PI, false);
        Entity* tg = get(e.tgt);
        if (tg && (healer ? (tg->team == e.team && tg->hp > 0 && tg->hp < tg->maxHp) : targetable(*tg, e.team))) {
            float want = (tg->pos + tg->vel * 8 - e.pos).angle();
            e.angle = wrapAngle(e.angle + clampf(wrapAngle(want - e.angle), -0.25f, 0.25f));
            fire = std::fabs(wrapAngle(want - e.angle)) < 0.3f;
        } else {
            fire = false;
        }
    } else if (s.spin == 0 && e.vel.len2() > 0.01f) {
        e.angle = e.vel.angle();
    }
    if (s.accel > 0) e.vel += fromAngle(e.angle) * s.accel;
    if (!o || !o->tank || e.age < s.delay || s.onDeath) return;  // (Meteor's sparks wait for the fireball to die: Room::fireOnDeath)
    float base = BASE_RELOAD * std::pow(0.93f, float(o->tank->skills[S_RELOAD]));
    for (size_t i = 0; i < s.guns.size() && i < 4; i++) {
        const GunDef& g = s.guns[i];
        if (e.subT[i] > 0) e.subT[i] -= 1;
        if (fire && e.subT[i] <= 0) {
            launch(e, o, g, e.pos, e.angle, e.size);
            e.subT[i] += base * g.reload;
        } else if (!fire && e.subT[i] < 0) {
            e.subT[i] = 0;
        }
    }
}

// Guns carried by minions (index 0) and by armed drones (index 1).
static const GunDef& droneArm(int arm) {
    struct Arms { GunDef guns[2]; };
    static const Arms arms = [] {  // (filled by its initialiser: safe when arenas tick on threads of their own)
        Arms a;
        GunDef* guns = a.guns;
        guns[0].len = 1.7f; guns[0].w = 0.8f; guns[0].reload = 1.3f; guns[0].speed = 1.0f; guns[0].dmg = 0.45f; guns[0].hp = 0.7f;
        guns[1].len = 0.4f; guns[1].w = 0.6f; guns[1].reload = 1.7f; guns[1].speed = 1.0f; guns[1].dmg = 0.3f; guns[1].hp = 0.5f;
        return a;
    }();
    return arms.guns[arm == 1 ? 0 : 1];
}

void Room::thinkDrone(Entity& e) {
    Entity* o = get(e.owner);
    if (!o || !o->tank) {
        e.hp = 0;
        e.lastHitBy = 0;
        return;
    }
    const TankData& t = *o->tank;
    if (e.orbit > 0) {  // a satellite (Whirlwind line): it circles its tank, wider while fire is held, closer with alt-fire
        e.orbitPh = wrapAngle(e.orbitPh + e.orbitSpin);
        const float k = t.invuln > 0 || t.manual ? 1.f : t.alt ? 0.55f : t.fire ? 2.f : 1.f;
        const Vec2 spot = o->pos + fromAngle(e.orbitPh, e.orbit * o->size * k);
        e.vel = (spot - e.pos) * 0.45f + o->vel;  // (held firmly on the circle: a shove only knocks it out for a moment)
        e.angle = e.orbitPh;
        return;
    }
    Vec2 aimPt = o->pos + t.aim;
    Vec2 target, shootAt;
    bool have = false, slowNear = false, shoot = false;
    // A spawn-protected tank is not in the fight yet, and neither are its drones: they are launched
    // as usual, so that it has them when it joins in, but until then they take no orders, pick no
    // targets and keep beside the tank. (What they touch meanwhile is not hurt: Room::collidePair.)
    const bool held = t.invuln > 0;
    // Repel comes before attract, as in arras: right-click (or Shift) pushes the drones away from
    // the cursor even while the fire button or autofire is pulling them towards it. (Attract used
    // to win, so with autofire on a drone class could not repel at all.)
    if (!held && !e.indep && t.alt) {  // repel from the cursor
        target = e.pos + (e.pos - aimPt).norm() * 300;
        have = true;
    } else if (!held && !e.indep && t.fire) {  // attract to the cursor
        target = shootAt = aimPt;
        have = shoot = true;
    } else {
        if (t.manual || held) {
            e.tgt = 0;  // override: drones wait for orders instead of picking fights
        } else if ((tickNo + int(e.id)) % 6 == 0) {
            Vec2 centre = e.counted ? o->pos : e.pos;
            float bestD = 1e12f;
            e.tgt = 0;
            query(centre, e.counted ? 420.f : 350.f, [&](Entity& x) {
                if (x.kind != K_TANK && x.kind != K_FOOD) return;
                if (!targetable(x, e.team) || !los(e.pos, x.pos, e.team)) return;
                float d = (x.pos - e.pos).len2();
                if (d < bestD) { bestD = d; e.tgt = x.id; }
            });
        }
        Entity* g = get(e.tgt);
        if (g && g->team != e.team) {
            target = shootAt = g->pos;
            have = shoot = true;
        } else if (e.counted) {  // idle: orbit the owner
            // (within one turn, in double: as one growing float it moves in ever coarser steps after days of uptime)
            float a = float(std::fmod(tickNo * 0.03, double(TAU))) + float(e.id % 16) * (TAU / 16);
            target = o->pos + fromAngle(a, o->size * 3.2f + 30);
            have = slowNear = true;
        }
    }
    if (have) {
        Vec2 to = target - e.pos;
        float dist = to.len();
        float sp = e.maxSpeed * ((slowNear && dist < 60) ? dist / 60 : 1);
        Vec2 want = to.norm() * sp;
        if (e.arm == 1 && !slowNear && dist < 200) {  // minions keep their distance and circle
            Vec2 n = to.norm();
            want = (Vec2{-n.y, n.x} * 0.8f - n * 0.3f) * sp;
        }
        e.vel += (want - e.vel) * 0.14f;
    }
    if (e.vel.len2() > 0.01f) e.angle = e.vel.angle();
    if (e.arm) {
        if (e.gunT > 0) e.gunT -= 1;
        if (shoot) {
            Vec2 to = shootAt - e.pos;
            float a = to.angle();
            if (e.arm == 1) e.angle = a;
            if (e.gunT <= 0 && to.len2() < 650 * 650 && to.len2() > 4) {
                const GunDef& g = droneArm(e.arm);
                launch(e, o, g, e.pos, a, e.size);
                e.gunT = BASE_RELOAD * std::pow(0.93f, float(t.skills[S_RELOAD])) * g.reload;
            }
        }
    }
}

void Room::collide() {
    for (int cy = 0; cy < grows_; cy++)
        for (int cx = 0; cx < gcols_; cx++) {
            std::vector<Entity*>& v = grid_[size_t(cy) * gcols_ + cx];
            size_t n = v.size();
            for (size_t i = 0; i + 1 < n; i++)
                for (size_t j = i + 1; j < n; j++) {
                    Entity* a = v[i];
                    Entity* b = v[j];
                    if (std::max(a->gx0, b->gx0) != cx || std::max(a->gy0, b->gy0) != cy) continue;
                    if (a->kind == K_FOOD && b->kind == K_FOOD && asleep(*a) && asleep(*b)) continue;  // two polygons that sit still: nothing to do
                    collidePair(*a, *b);
                }
        }
}

void Room::collidePair(Entity& a, Entity& b) {
    if (a.dead || b.dead || a.hp <= 0 || b.hp <= 0) return;
    // Siege gates. One the attackers have taken stands open: nothing touches it any more. One that
    // still stands is a door for its own team's tanks, which drive straight through it (their
    // bullets, traps and drones pass through a friendly tank anyway); everyone else is stopped.
    if (mode == M_SIEGE && (a.tank || b.tank))
        for (int k = 0; k < 2; k++) {
            const Entity& g = k ? b : a;
            const Entity& o = k ? a : b;
            if (!g.tank || g.tank->role != R_DOM) continue;
            if (g.team == 0) return;
            if (o.kind == K_TANK && o.team == g.team && g.tank->dom < int(siegeGateCells_.size())) return;
        }
    if (mode == M_SANDBOX && keptApart(a, b)) return;
    bool same = a.team == b.team;
    Vec2 d = b.pos - a.pos;
    float r = a.size + b.size;
    float d2 = d.len2();
    if (!same && d2 >= r * r)  // the tips of a triangle boss
        for (int k = 0; k < 2; k++) {
            const Entity& boss = k ? b : a;
            const Entity& shot = k ? a : b;
            if (shot.kind != K_TANK && shot.kind != K_FOOD && triangleBoss(boss)) r = shot.size + triangleReach(boss, (shot.pos - boss.pos).angle());
        }
    if (same && (a.heal || b.heal)) {  // healing bullets repair hurt team-mates (never the tank that fired them)
        Entity& shot = a.heal ? a : b;
        Entity& friendTank = a.heal ? b : a;
        if (d2 < r * r && friendTank.kind == K_TANK && friendTank.id != shot.owner && friendTank.hp < friendTank.maxHp) {
            float before = friendTank.hp;
            friendTank.hp = std::min(friendTank.maxHp, friendTank.hp + shot.damage * 5);  // (Poison does not stop healing)
            // A repair shot also takes half a second off the Poison and the Burn on it (once a shot): a soft counter, not a cleanse.
            if (friendTank.st && shot.fxFirst(friendTank.id, tickNo)) {
                if (friendTank.st->active(ST_POISON, tickNo)) friendTank.st->pEnd -= FX_TICK;
                if (friendTank.st->active(ST_BURN, tickNo)) friendTank.st->bEnd -= FX_TICK;
            }
            shot.hp -= shot.maxHp * 0.34f;  // used up after three ticks of contact
            shot.lastHitBy = 0;
            // Healers earn their score by healing. Only another player's damage counts, not a base
            // protector's or a sanctuary's upkeep.
            if (Entity* o = fighter(shot.owner))
                if (o->tank) {
                    if (friendTank.tank->role == R_PLAYER) addScore(*o, (friendTank.hp - before) * 0.5);
                    if (o->tank->client) o->tank->client->helpTick = tickNo;
                }
        }
        return;
    }
    // Assembler: two of the same tank's blocks that touch become one bigger, tougher block.
    if (same && a.merge && b.merge && a.kind == K_TRAP && b.kind == K_TRAP && a.owner && a.owner == b.owner && d2 < r * r) {
        Entity& big = a.size >= b.size ? a : b;
        Entity& small = &big == &a ? b : a;
        Entity* o = get(a.owner);
        float cap = o ? o->size * 2.2f : 60;
        if (big.size < cap) {
            float wa = big.size * big.size, wb = small.size * small.size;
            big.pos = (big.pos * wa + small.pos * wb) * (1 / (wa + wb));
            big.vel = (big.vel * wa + small.vel * wb) * (1 / (wa + wb));
            big.size = std::min(cap, std::sqrt(wa + wb));
            big.maxHp += small.maxHp * 0.9f;
            big.hp += small.hp * 0.9f;
            big.damage += small.damage * 0.15f;
            big.projDamage = big.damage;
            big.life = std::max(big.life, small.life);
            big.mass = big.size * big.size * 2;
            small.hp = 0;
            small.lastHitBy = 0;
            statMerges++;
            return;
        }
    }
    // Friendly things only shove their own kind (tanks, drones, traps, food); bullets ignore friends entirely,
    // and so do satellites (they keep their places on the circle).
    if (same && (a.kind != b.kind || a.kind == K_BULLET || a.orbit > 0 || b.orbit > 0)) return;
    if (d2 >= r * r) return;

    // Battle Royale: until the battle begins the tanks (and what they fire) cannot hurt each other.
    const bool truce = mode == M_BR && !brBegun_ && a.team >= 0 && b.team >= 0;
    if (!same && !truce) {
        bool inv = (a.tank && a.tank->invuln > 0) || (b.tank && b.tank->invuln > 0);
        // A spawn-protected tank cannot hurt or be hurt, and that goes for whatever is its own as
        // well: the drones and minions it launches before it has fired a shot, and what those fire.
        // (Otherwise it could fight with them for as long as its protection lasts.)
        for (const Entity* x : {&a, &b}) {
            if (inv || x->tank || !x->owner) continue;
            const Entity* o = get(x->owner);
            if (o && o->tank && o->tank->invuln > 0) inv = true;
        }
        if (!inv) {
            bool aBody = a.kind == K_TANK || a.kind == K_FOOD;
            bool bBody = b.kind == K_TANK || b.kind == K_FOOD;
            float da = (aBody ? b.damage : b.projDamage) * a.resist;
            float db = (bBody ? a.damage : a.projDamage) * b.resist;
            // If one side dies part-way through the tick, the other only takes that fraction of the damage.
            // (An arena closer or a base protector never dies: its one point of health is no reason to spare the other.)
            float ea = a.hp + a.shield, eb = b.hp + b.shield;
            float f = 1;
            if (da > ea && !(a.tank && a.tank->invincible)) f = ea / da;
            if (db > eb && !(b.tank && b.tank->invincible)) f = std::min(f, eb / db);
            hurt(a, da * f, &b, nullptr);
            hurt(b, db * f, &a, nullptr);
            // Status effects: what an elemental shot, drone or trap carries lands on what it damaged.
            // (Only a hit that did damage: a gate that cannot be hurt yet, or a fallen sanctuary hit by
            // the bosses, gets nothing. Hurt sets hitTick only when the damage went through.)
            for (int k = 0; k < 2; k++) {
                Entity& shot = k ? b : a;
                Entity& hit = k ? a : b;
                if (!shot.fx || (shot.fxFlags & FX_AURA) || shot.kind == K_TANK || shot.kind == K_FOOD) continue;
                if (hit.hitTick != tickNo || (k ? da : db) <= 0) continue;
                applyStatus(hit, shot, get(shot.owner));
            }
            // Knock-back projectiles (base protectors): one big shove away from whoever fired, then gone.
            for (int k = 0; k < 2; k++) {
                Entity& shot = k ? b : a;
                Entity& hit = k ? a : b;
                if (shot.knock <= 0 || hit.kind != K_TANK) continue;
                Entity* o = get(shot.owner);
                Vec2 away = ((o ? hit.pos - o->pos : hit.pos - shot.pos)).norm();
                hit.vel += away * (shot.knock * hit.pushf);
                shot.hp = 0;
                shot.lastHitBy = 0;
            }
        }
    }
    float dist = std::sqrt(d2);
    Vec2 n = dist > 0.01f ? d * (1 / dist) : fromAngle(rng_.range(0, TAU));
    // Siege: a gate that still stands is as solid as a wall to everything that is not on its
    // team. The shove below is soft: a tank with rear thrusters could out-run it, and a small
    // body could squeeze past where the gate meets the wall. So the body is put back outside
    // the gate and loses its speed towards it, as with a wall (Room::resolveWalls).
    if (mode == M_SIEGE && !same)
        for (int i = 0; i < 2; i++) {
            Entity& g = i ? b : a;
            Entity& o = i ? a : b;
            if (!g.tank || g.tank->role != R_DOM || g.tank->dom >= int(siegeGateCells_.size()) || o.pushf <= 0 || o.ghost) continue;
            const Vec2 out = i ? n * -1.f : n;  // from the gate to the body
            o.pos = g.pos + out * r;
            const float vn = o.vel.x * out.x + o.vel.y * out.y;
            if (vn < 0) o.vel -= out * vn;
            return;
        }
    float k = std::min(r - dist, 14.f) * 0.2f;
    float ms = a.mass + b.mass;
    a.vel -= n * (k * (b.mass / ms) * a.pushf);
    b.vel += n * (k * (a.mass / ms) * b.pushf);
}

void Room::hurt(Entity& e, float amount, Entity* src, const char* cause) {
    if (amount <= 0) return;
    if (e.tank) {
        if (e.tank->invuln > 0 || e.tank->invincible) return;
        // Only the players can knock down a fallen sanctuary (that is how they restore it).
        if (e.tank->role == R_SANCT && e.team != 0 && !(src && src->team == 0)) return;
        // Siege: only the attackers can wear a dominator down (not a boss, not a crasher), and
        // the clock's overtime needs to know when they last did.
        if (mode == M_SIEGE && e.tank->role == R_DOM) {
            if (!src || src->team != 0) return;
            siegeHitTick_ = tickNo;
        }
        // A ringed dominator (the Bastion) shrugs off most of what comes from outside its ring. What
        // counts is where the attacking tank is when the hit lands, so drones and traps do not get round it.
        if (e.tank->role == R_DOM && src && TANKS[size_t(e.tank->def)].armourRing > 0) {
            const float ring = TANKS[size_t(e.tank->def)].armourRing;
            const Entity* from = src->kind == K_TANK ? src : get(src->owner);
            if (!from || (from->pos - e.pos).len2() > ring * ring) amount *= ARMOUR_FAR;
        }
        e.tank->lastHurt = tickNo;
        if (e.tank->alpha < 1 && !e.tank->vanish) e.tank->alpha = std::min(1.f, e.tank->alpha + 0.4f);  // getting hit gives you away (not the tools' vanish)
    }
    e.hitTick = tickNo;
    // Acid: everything that hits the target does more. The extra is credited to whoever put the Acid there.
    float bonus = 0;
    uint32_t acidBy = 0;
    if (src && e.st && e.st->active(ST_ACID, tickNo)) {
        bonus = amount * e.st->aAmp;
        acidBy = e.st->aBy;
    }
    if (src) {
        uint32_t by = src->kind == K_TANK ? src->id : src->owner;
        if (by) {
            e.lastHitBy = by;
            e.lastHitTeam = src->team;
            e.lastHitTick = tickNo;
            e.cause = nullptr;  // (a crasher or a base that hurt it before this hit is not what destroyed it)
            // Remember who did how much: score is shared by damage dealt (tanks and polygons only).
            if (e.kind == K_TANK || e.kind == K_FOOD) {
                creditHit(e, by, std::min(amount, e.hp + e.shield));
                if (bonus > 0 && fighter(acidBy)) creditHit(e, acidBy, std::min(bonus, std::max(0.f, e.hp + e.shield - amount)));
            }
        } else if (src->kind == K_FOOD) {
            e.cause = foodName(src->shape, src->tier, src->mut, src->crasher);
        }
    } else if (cause) {
        e.cause = cause;
    }
    amount += bonus;
    if (e.shield > 0) {
        float s = std::min(e.shield, amount);
        e.shield -= s;
        amount -= s;
    }
    e.hp -= amount;
    if (e.hp < 0.001f) e.hp = 0;
}

// Remember who did how much damage to a tank or polygon: score is shared by damage dealt. At most
// twelve attackers are remembered; when full, the one who has not added to it for longest makes room.
void Room::creditHit(Entity& e, uint32_t by, float dealt) {
    if (!by || !(dealt > 0)) return;
    if (rushMode())
        if (const Entity* k = get(by); k && k->tank && k->tank->client) k->tank->client->helpTick = tickNo;
    Entity::Hit* slot = nullptr;
    for (Entity::Hit& h : e.hits)
        if (h.by == by) { slot = &h; break; }
    if (!slot) {
        if (e.hits.size() < 12) {
            e.hits.push_back({by, 0, tickNo});
            slot = &e.hits.back();
        } else {
            slot = &e.hits[0];
            for (Entity::Hit& h : e.hits)
                if (h.tick < slot->tick) slot = &h;
            *slot = {by, 0, tickNo};
        }
    }
    slot->dmg += dealt;
    slot->tick = tickNo;
}

// Entity sleep (--no-sleep turns it off): a polygon that has all but stopped and has not been hit
// lately skips its movement and its collisions with other sleeping polygons. Anything that touches it
// (a tank, a shot, a waking polygon) still collides with it as before, and wakes it.
bool Room::asleep(const Entity& e) const {
    return entitySleep && e.kind == K_FOOD && !e.crasher && e.vel.len2() < 0.0025f && tickNo - e.hitTick > QUIET_AFTER;
}

void Room::integrate() {
    for (Entity* e : ents) {
        if (e->dead || e->hp <= 0) continue;
        if (asleep(*e)) {  // it only turns (the client sees no difference: its position stays as it was)
            e->vel *= e->damp;
            if (e->spin != 0) e->angle = wrapAngle(e->angle + e->spin);
            e->age++;
            continue;
        }
        // Frost: whatever it slows covers that much less ground (its speed is otherwise untouched).
        if (e->st && e->st->iSlow > 0 && e->st->active(ST_ICE, tickNo)) e->pos += e->vel * (1 - e->st->iSlow);
        else e->pos += e->vel;
        e->vel *= e->damp;
        if (e->spin != 0) e->angle = wrapAngle(e->angle + e->spin);
        if (e->wave != 0) e->pos += e->wperp * (e->wave * std::cos(e->age * WAVE_FREQ));
        e->age++;
        if ((e->life > 0 && --e->life == 0) || (e->leash > 0 && (e->pos - e->from).len2() > e->leash * e->leash)) {
            e->hp = 0;  // ran out of time, or left the view of whatever fired it
            e->lastHitBy = 0;
            continue;
        }
        if (e->kind != K_BULLET) {
            if (e->pos.x < 0) { e->pos.x = 0; e->vel.x = std::max(e->vel.x, 0.f); }
            if (e->pos.y < 0) { e->pos.y = 0; e->vel.y = std::max(e->vel.y, 0.f); }
            if (e->pos.x > W) { e->pos.x = W; e->vel.x = std::min(e->vel.x, 0.f); }
            if (e->pos.y > H) { e->pos.y = H; e->vel.y = std::min(e->vel.y, 0.f); }
        } else if (e->pos.x < -120 || e->pos.y < -120 || e->pos.x > W + 120 || e->pos.y > H + 120) {
            e->hp = 0;
            e->lastHitBy = 0;
            continue;
        }
        // Arena closers (and what they fire) pass through maze walls and ignore bases: nowhere is safe.
        if (e->ghost) {
            // (A boss of a maze Boss Rush floats over the maze's walls; in a portal version over the wall
            // between the parts too, like every boss: see Room::crossesParts.)
            // Battle Royale: the closers work outside the safe circle, and their shots stop at its edge.
            if (mode == M_BR && !closing() && e->kind == K_BULLET && inZone(e->pos, -10)) { e->hp = 0; e->lastHitBy = 0; }
            continue;
        }
        if (cols_ && resolveWalls(*e) && e->kind == K_BULLET) {
            e->hp = 0;
            e->lastHitBy = 0;
            continue;
        }
        if (!bases_.empty() && e->kind != K_FOOD) {
            for (const Base& b : bases_) {
                if (b.team == e->team) continue;
                if (e->pos.x < b.x || e->pos.y < b.y || e->pos.x > b.x + b.w || e->pos.y > b.y + b.h) continue;
                if (e->kind == K_TANK) {  // bases burn intruders and shove them back out
                    if (e->tank->role == R_PLAYER) hurt(*e, e->maxHp * 0.03f + 1, nullptr, b.team == TEAM_BOSS ? "the bosses' base" : "the enemy base");
                    e->vel += (e->pos - Vec2{b.x + b.w / 2, b.y + b.h / 2}).norm() * 1.2f;
                } else {
                    e->hp = 0;
                    e->lastHitBy = 0;
                }
            }
        }
    }
}

void Room::reap() {
    for (size_t i = 0; i < ents.size(); i++) {
        Entity* e = ents[i];
        if (e->dead || e->hp > 0) continue;
        onFxDeath(*e);  // Wildfire's jump, Meteor's sparks
        switch (e->kind) {
            case K_TANK:
                onTankDeath(*e);
                break;
            case K_FOOD: {
                Entity* k = fighter(e->lastHitBy);
                // The polygon's score goes to everyone who damaged it, in proportion.
                for (const Share& sh : damageShares(*e, 1 << 30)) addScore(*sh.tank, e->xp * double(sh.frac));
                if (k && k->tank) {
                    // The one who finished it counts it as destroyed. (From a seat too: like the kills, it goes to the driver's own numbers.)
                    const Client* seat = k->tank->role != R_PLAYER ? k->tank->client : nullptr;
                    (seat ? k->tank->client->domPolys : k->tank->polys)++;
                    if (e->mut && (seat || k->tank->role == R_PLAYER)) {  // a rare find: tell the finder, and everyone if it is rarer than shiny
                        std::string what = foodName(e->shape, e->tier, e->mut, e->crasher);
                        what = (std::string("AEIOU").find(what[0]) != std::string::npos ? "an " : "a ") + what;  // "an Octahedron"
                        if (e->mut > MU_SHINY) sendMsg(nullptr, (seat ? seat->name : k->tank->name) + " destroyed " + what + "!");
                        else if (k->tank->client) sendMsg(k->tank->client, "You destroyed " + what + "!");
                    }
                    // Necromancer-style classes turn the shape into a drone instead of just destroying it.
                    const TankDef& kd = TANKS[k->tank->def];
                    if (!e->crasher && e->tier == T_NORMAL && ((kd.necro >> e->shape) & 1) && k->tank->drones < kd.maxDrones && !kd.guns.empty()) {
                        Entity* dr = launch(*k, k, kd.guns[0], e->pos, e->angle, 1);
                        dr->pos = e->pos;
                        dr->vel = {0, 0};
                        dr->size = e->size * 0.95f;
                        dr->mass = dr->size * dr->size;
                        dr->shape = FOODS[e->shape].sides;
                        if (e->shape == F_TRIANGLE) { dr->hp = dr->maxHp = dr->hp * 1.6f; dr->damage *= 1.3f; }
                    }
                }
                (e->nest ? nestCount_ : foodCount_)--;
                e->dead = true;
                break;
            }
            case K_DRONE:
                if (e->counted) {
                    Entity* o = get(e->owner);
                    if (o && o->tank && o->tank->drones > 0) o->tank->drones--;
                }
                e->dead = true;
                break;
            default:
                e->dead = true;
        }
    }
}
