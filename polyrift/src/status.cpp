// Status effects: Poison, Burn, Frost, Shock, Acid and Leech.
//
// Elemental guns (GunDef::fx) give what they fire an effect, and it lands on the enemy tanks,
// polygons and drones that the shot damages (Room::collidePair calls applyStatus). Bullets and traps
// themselves are never affected. The rules:
//   - At most FX_MAX_ACTIVE effects on one target. A new one takes the place of the weakest only if
//     it ranks higher (Shock, Frost, Acid, Poison, Burn, Leech, strongest first); otherwise it is refused.
//   - Damage over time is flat (no skill points make it stronger) and lands every FX_TICK ticks, on a
//     beat of its own: a refresh never moves the beat, so a stream of hits never holds it at zero.
//   - Damage over time does not count as being hit for the shield and the faster rest regeneration
//     (TankData::lastHurt is left alone); instead both simply wait while it runs (Room::thinkTank).
//   - Each kind keeps who put it there. A kill by damage over time goes to them; their damage counts
//     in Entity::hits like any other, so score is shared fairly. A weaker refresh never takes the credit.
//   - Computer-controlled targets resist (Room::fxResist): bosses, dominators and sanctuaries take
//     less, never anything scaled by their maximum health, and the arena closers take nothing.
#include "room.hpp"

namespace {
// Strongest first: what the two-effect limit keeps.
const int PRIO[] = {ST_SHOCK, ST_ICE, ST_ACID, ST_POISON, ST_BURN, ST_LEECH};
int rank(int st) {
    for (int i = 0; i < 6; i++)
        if (PRIO[i] == st) return i;
    return 6;
}
const char* const FX_CAUSE[] = {"", "Poison", "Burn", "Frost", "Shock", "Acid", "Leech"};

bool isBig(const Entity& v) {
    if (v.kind != K_TANK) return false;
    const TankData& t = *v.tank;
    return t.role == R_MOTHER || (t.role == R_BOSS && TANKS[size_t(t.def)].npc == NC_BIG);
}
// Targets that only lose their auto-turrets' targets to Shock (nothing of their reload).
bool lockOnly(const Entity& v) {
    if (v.kind != K_TANK) return false;
    const Role r = Role(v.tank->role);
    return r == R_DOM || r == R_SANCT || isBig(v);
}
}  // namespace

// How much of an effect reaches a target: a multiplier on its strength (0 = immune).
//                       Poison/Burn  Frost  Shock          Acid  Leech
//   player tanks             1        1     1                1     1
//   polygons, crashers       1        1     0.5 (no guns)    1     1
//   drones, minions          0.5      1*    0                1     1 (the attacker heals a tenth)
//   elites, nest bosses,    0.75     0.5*   0.5             0.75   0.5
//   sentries, protectors
//   celestials, terrestrials 0.5     0.25*  targets only    0.6    0.5 (and the heal cap)
//   eternals, Motherships
//   dominators               0.2      0     targets only    0.5    0
//   sanctuaries              0.35     0     targets only    0.5    0
//   arena closers            0        0     0                0     0
// (* Frost also has a cap per kind of target: see applyFx.)
float Room::fxResist(const Entity& v, int st) const {
    const bool dot = st == ST_POISON || st == ST_BURN;
    if (v.kind == K_FOOD) return st == ST_SHOCK ? 0.5f : 1.f;
    if (v.kind == K_DRONE) return dot ? 0.5f : st == ST_SHOCK ? 0.f : 1.f;
    if (v.kind != K_TANK) return 0;  // bullets and traps: never
    const TankData& t = *v.tank;
    switch (t.role) {
        case R_PLAYER: return 1;
        case R_CLOSER: return 0;
        case R_DOM:
            return dot ? 0.2f : st == ST_ICE ? 0.f : st == ST_SHOCK ? 1.f : st == ST_ACID ? 0.5f : 0.f;
        case R_SANCT:
            return dot ? 0.35f : st == ST_ICE ? 0.f : st == ST_SHOCK ? 1.f : st == ST_ACID ? 0.5f : 0.f;
        default: break;
    }
    if (isBig(v)) return dot ? 0.5f : st == ST_ICE ? 0.25f : st == ST_SHOCK ? 1.f : st == ST_ACID ? 0.6f : 0.5f;
    return dot ? 0.75f : st == ST_ICE ? 0.5f : st == ST_SHOCK ? 0.5f : st == ST_ACID ? 0.75f : 0.5f;  // elites and the like
}

bool Room::applyStatus(Entity& v, Entity& what, Entity* by) {
    if (!what.fx || v.dead || v.hp <= 0) return false;
    // A shot puts its effect on one target once; a drone, which keeps bumping, once a beat.
    if (!(what.kind == K_DRONE ? what.fxFirst(v.id, tickNo, FX_TICK) : what.fxFirst(v.id, tickNo))) return false;
    const bool ok = applyFx(v, what.fx, what.fxPow, what.fxDur, what.fxCap, what.fxFlags, what.fxCd, by, what.owner);
    // Catalyst: a Burn hit and a Frost hit from the same tank, close together, set off a Thermal
    // Shock: a burst of flat damage. It needs two real hits from the two barrels, not effects that
    // are merely still running, and comes at most once in FX_THERMAL_CD on one target.
    if ((what.fxFlags & FX_COMBO) && by && by->tank && !v.dead && v.hp > 0 && fxResist(v, ST_BURN) > 0) {
        if (!v.st) v.st = std::make_unique<Effects>();
        Effects& s = *v.st;
        if (s.cBy != by->id) {
            s.cBy = by->id;
            s.cBurn = s.cIce = -100000;
        }
        (what.fx == ST_BURN ? s.cBurn : s.cIce) = tickNo;
        if (tickNo - s.cBurn <= FX_THERMAL_WINDOW && tickNo - s.cIce <= FX_THERMAL_WINDOW && tickNo >= s.cReady) {
            s.cReady = tickNo + FX_THERMAL_CD;
            s.cBurn = s.cIce = -100000;
            float burst = FX_THERMAL * fxResist(v, ST_BURN);
            if (isBig(v)) burst = std::min(burst, FX_BIG_DOT_CAP * 2);
            hurt(v, burst, by, nullptr);
            statThermal++;
        }
    }
    // Tesla: a Shock that lands jumps to the nearest other enemy tank close by.
    if (ok && (what.fxFlags & FX_CHAIN) && what.fx == ST_SHOCK) {
        Entity* best = nullptr;
        float bestD = 260 * 260;
        query(v.pos, 260, [&](Entity& x) {
            if (&x == &v || x.kind != K_TANK || !targetable(x, what.team)) return;
            const float d = (x.pos - v.pos).len2();
            if (d < bestD && los(v.pos, x.pos, what.team)) { bestD = d; best = &x; }
        });
        if (best && applyFx(*best, ST_SHOCK, what.fxPow, what.fxDur, 1, 0, what.fxCd, by, what.owner)) statJumps++;
    }
    return ok;
}

bool Room::applyFx(Entity& v, uint8_t fx, float pow, float dur, int cap, uint8_t flags, float cd, Entity* by, uint32_t owner) {
    if (fx < ST_POISON || fx > ST_LAST || !(pow > 0) || !(dur > 0) || v.dead || v.hp <= 0) return false;
    if (v.tank && (v.tank->invuln > 0 || v.tank->invincible)) return false;  // spawn protection: no effect at all
    if (mode == M_SANDBOX && by && keptApart(*by, v)) return false;
    if (mode == M_BR && !brBegun_) return false;  // Battle Royale's lobby: nobody can hurt anybody yet
    if (v.tank && v.tank->role == R_SANCT && v.team != 0 && !(by && by->team == 0)) return false;  // a fallen sanctuary: the players' alone to knock down (as in Room::hurt)
    const float r = fxResist(v, fx);
    if (r <= 0) return false;
    const int now = tickNo;
    const int ticks = std::max(1, int(dur * TICK_RATE + 0.5f));
    const bool fromBoss = by && by->tank && by->tank->role == R_BOSS;
    const bool player = v.kind == K_TANK && v.tank->role == R_PLAYER;
    // A ringed dominator (the Bastion) shrugs off most of what is fired from outside its ring, and
    // damage over time and Acid are no way round that.
    if (v.kind == K_TANK && v.tank->role == R_DOM && (fx == ST_POISON || fx == ST_BURN || fx == ST_ACID))
        if (const float ring = TANKS[size_t(v.tank->def)].armourRing; ring > 0)
            if (!by || (by->pos - v.pos).len2() > ring * ring) pow *= ARMOUR_FAR;
    if (!v.st) v.st = std::make_unique<Effects>();
    Effects& s = *v.st;
    const uint32_t byId = by ? by->id : fighter(owner) ? owner : 0;

    // A Shock that will be refused (one is on, or the target's cooldown is running) is refused here,
    // before the two-effect limit below can make room for it by clearing another effect.
    if (fx == ST_SHOCK && (s.active(ST_SHOCK, now) || now < s.sReady)) return false;

    // The two-effect limit. Refreshing one already on is always allowed; a new one must outrank the weakest.
    if (!s.active(fx, now) && s.count(now) >= FX_MAX_ACTIVE) {
        int weakest = 0;
        for (int st = ST_POISON; st <= ST_LAST; st++)
            if (s.active(st, now) && (!weakest || rank(st) > rank(weakest))) weakest = st;
        if (!weakest || rank(fx) >= rank(weakest)) {
            statFxRefused++;
            return false;
        }
        s.clear(weakest);
        statFxDisplaced++;
    }

    switch (fx) {
        case ST_POISON: {
            const float dps = pow * r;
            if (!s.active(ST_POISON, now)) {
                s.clear(ST_POISON);
                s.pNext = now + FX_TICK;
                s.pCap = 1;
                s.pLastBy = 0;
                s.pEnd = now + ticks;
            }
            s.pCap = std::max(s.pCap, std::clamp(cap, 1, 3));  // a dedicated Poison class raises the cap a hybrid set
            s.pEnd = std::max(s.pEnd, now + ticks);            // a short hit never shortens a long one
            // One attacker adds at most one stack in FX_POISON_ICD ticks (a point-blank spread is not three hits).
            const bool fresh = !(byId && byId == s.pLastBy && now - s.pLastTick < FX_POISON_ICD);
            if (fresh) {
                s.pLastBy = byId;
                s.pLastTick = now;
                if (s.pStacks < std::min(s.pCap, std::clamp(cap, 1, 3))) {  // a hit adds stacks only up to its own cap
                    s.pBy[s.pStacks] = byId;
                    s.pDps[s.pStacks] = dps;
                    s.pStacks++;
                } else {  // full: the weakest stack is replaced if this hit is stronger (never fewer stacks)
                    int w = 0;
                    for (int i = 1; i < s.pStacks; i++)
                        if (s.pDps[i] < s.pDps[w]) w = i;
                    if (dps > s.pDps[w]) { s.pDps[w] = dps; s.pBy[w] = byId; }
                }
            }
            break;
        }
        case ST_BURN: {
            const float dps = pow * r;
            if (!s.active(ST_BURN, now)) {
                s.bNext = now + FX_TICK;
                s.bDps = dps;
                s.bBy = byId;
                s.bEnd = now + ticks;
                s.bSpread = (flags & FX_SPREAD) != 0;
            } else {
                if (dps > s.bDps) {  // one slot: the strongest Burn, and its owner, are kept
                    s.bDps = dps;
                    s.bBy = byId;
                    s.bSpread = (flags & FX_SPREAD) != 0;
                } else if (byId == s.bBy && (flags & FX_SPREAD)) {
                    s.bSpread = true;
                }
                s.bEnd = std::max(s.bEnd, now + ticks);
            }
            break;
        }
        case ST_ICE: {
            float slow = pow * r;
            float most = FX_ICE_MAX;
            if (v.kind == K_DRONE) most = FX_ICE_DRONE_MAX;
            else if (v.kind == K_TANK && !player) most = isBig(v) ? 0.09f : 0.15f;
            if (player && fromBoss) most = std::min(most, FX_ICE_BOSS_MAX);
            if (player && carriedBy(v.id)) most = std::min(most, FX_ICE_FLAG_MAX);
            slow = std::min(slow, most);
            if (!s.active(ST_ICE, now)) {
                s.iSlow = slow;
                s.iEnd = now + ticks;
                s.iBy = byId;
            } else if (slow >= s.iSlow) {  // only an equal or stronger slow refreshes: a light fan cannot keep a heavy slow going
                s.iSlow = slow;
                s.iEnd = std::max(s.iEnd, now + ticks);
                s.iBy = byId;
            } else {
                return false;
            }
            break;
        }
        case ST_SHOCK: {  // (ignored while on, and on cooldown, per target, whoever shoots: checked above)
            const bool lock = lockOnly(v);
            float slow = lock ? 0.f : pow * r;
            if (v.kind == K_TANK && TANKS[size_t(v.tank->def)].engine) slow = 0;  // the Smasher line has no reload: its Engine Acceleration is left alone
            float cdSec = cd > 0 ? cd : FX_SHOCK_CD;
            if (lock) cdSec = std::max(cdSec, FX_NPC_SHOCK_CD);
            if (player && fromBoss) cdSec = std::max(cdSec, FX_BOSS_SHOCK_CD);
            s.sSlow = slow;
            s.sEnd = now + ticks;
            s.sReady = now + int(cdSec * TICK_RATE);
            s.sBy = byId;
            if (v.tank)  // the auto-turrets lose their targets, and find none while it lasts (Room::updateTurrets)
                for (TurretState& ts : v.tank->tur) ts.tgt = 0;
            break;
        }
        case ST_ACID: {
            const float amp = std::min(pow * r, (v.kind == K_TANK && !player) ? FX_ACID_BOSS_MAX : FX_ACID_MAX);
            if (!s.active(ST_ACID, now)) {
                s.aAmp = amp;
                s.aBy = byId;
                s.aEnd = now + ticks;
            } else {
                if (amp > s.aAmp) { s.aAmp = amp; s.aBy = byId; }
                s.aEnd = std::max(s.aEnd, now + ticks);
            }
            break;
        }
        case ST_LEECH: {
            if (!by || !by->tank || by == &v) return false;
            TankData& at = *by->tank;
            const int tier = at.role == R_PLAYER ? TANKS[size_t(at.def)].tier : 4;
            if (s.active(ST_LEECH, now)) {
                if (s.lBy == byId) {  // the same attacker: the one tether is refreshed
                    s.lEnd = std::max(s.lEnd, now + ticks);
                    break;
                }
                if (tier <= s.lTier) return false;  // somebody else's tether: the first one holds (unless this one is stronger)
            }
            // An attacker holds at most FX_LEECH_TETHERS at once. (Checked before a stronger tether takes
            // over, so a refused one leaves the old holder's tether, and its count, as they were.)
            at.tethers.erase(std::remove_if(at.tethers.begin(), at.tethers.end(), [&](uint32_t id) {
                                 Entity* x = get(id);
                                 return !x || !x->st || x->st->lBy != by->id || !x->st->active(ST_LEECH, now);
                             }), at.tethers.end());
            if (int(at.tethers.size()) >= FX_LEECH_TETHERS) return false;
            if (s.active(ST_LEECH, now))  // taking over: the old holder lets go
                if (Entity* old = get(s.lBy))
                    if (old->tank) old->tank->tethers.erase(std::remove(old->tank->tethers.begin(), old->tank->tethers.end(), v.id), old->tank->tethers.end());
            s.lBy = byId;
            s.lDps = pow * r;
            s.lHeal = v.kind == K_DRONE ? 0.1f : 1.f;  // draining a drone heals very little: no farming health off a swarm
            s.lEnd = now + ticks;
            s.lNext = now + FX_TICK;
            s.lTier = tier;
            at.tethers.push_back(v.id);
            statTethers++;
            break;
        }
        default: return false;
    }
    statFx[fx]++;
    return true;
}

// Damage over time: no knock-back, no "hit" for the regeneration clocks, credited to whoever put it there.
void Room::dotHurt(Entity& v, float dmg, uint32_t by, bool shieldFirst, const char* cause) {
    if (!(dmg > 0) || v.dead || v.hp <= 0) return;
    if (v.tank) {
        if (v.tank->invuln > 0 || v.tank->invincible) return;
        if (isBig(v)) dmg = std::min(dmg, FX_BIG_DOT_CAP);  // flat, never a share of a boss's health
    }
    Entity* a = fighter(by);
    // Siege: a gate or the Citadel that is still being eaten away is under attack (the clock's overtime: Room::hurt).
    if (mode == M_SIEGE && v.tank && v.tank->role == R_DOM && (!a || a->team == 0)) siegeHitTick_ = tickNo;
    if (a && a != &v && (v.kind == K_TANK || v.kind == K_FOOD)) creditHit(v, by, std::min(dmg, v.hp + (shieldFirst ? v.shield : 0.f)));
    v.hitTick = tickNo;
    if (shieldFirst && v.shield > 0) {
        const float s = std::min(v.shield, dmg);
        v.shield -= s;
        dmg -= s;
    }
    v.hp -= dmg;
    if (v.hp < 0.001f) {
        v.hp = 0;
        if (a && a->tank && a != &v) {  // the kill (and any bounty) goes to whoever put it there
            v.lastHitBy = by;
            v.lastHitTeam = a->team;
            v.lastHitTick = tickNo;
        } else {  // they have gone: died to the effect itself, or to the last tank that hit it, if one did lately (as with a base's burn: Room::hurt)
            v.cause = cause;
        }
        statDotKills++;
    }
}

void Room::breakTethers(uint32_t id) {
    Entity* e = get(id);
    if (e && e->st && e->st->lBy) {
        if (Entity* a = get(e->st->lBy))
            if (a->tank) a->tank->tethers.erase(std::remove(a->tank->tethers.begin(), a->tank->tethers.end(), id), a->tank->tethers.end());
        e->st->clear(ST_LEECH);
    }
    if (e && e->tank) {
        for (uint32_t v : e->tank->tethers)
            if (Entity* x = get(v))
                if (x->st && x->st->lBy == id) x->st->clear(ST_LEECH);
        e->tank->tethers.clear();
    }
}

void Room::statusLogic() {
    const int now = tickNo;
    const float beat = float(FX_TICK) / TICK_RATE;  // seconds in one beat
    for (Entity* e : ents) {
        if (e->dead || e->hp <= 0) continue;
        // A toxic trap's cloud: everything of another team within reach gets its effect, once a beat.
        // Not inside a wormhole's mouth, where it would wait for whatever comes through.
        if (e->kind == K_TRAP && (e->fxFlags & FX_AURA) && e->fx && (now + int(e->id)) % FX_TICK == 0) {
            bool mouth = false;
            for (const Wormhole& h : holes_)
                if ((h.pos - e->pos).len2() < (WH_RADIUS * 2) * (WH_RADIUS * 2)) mouth = true;
            if (!mouth) {
                Entity* o = get(e->owner);
                const float reach = e->size + FX_AURA_RADIUS;
                query(e->pos, reach, [&](Entity& x) {
                    if (x.team == e->team || x.kind != K_TANK || !los(e->pos, x.pos, e->team)) return;
                    applyFx(x, e->fx, e->fxPow, e->fxDur, e->fxCap, 0, 0, o, e->owner);
                });
            }
        }
        if (!e->st) continue;
        Effects& s = *e->st;
        // (A beat that falls on the last tick still lands: 2 s of Burn is four beats, all of its damage.)
        if (s.pStacks > 0) {
            if (now >= s.pNext && s.pNext <= s.pEnd) {
                s.pNext += FX_TICK;
                for (int i = 0; i < s.pStacks && e->hp > 0; i++) dotHurt(*e, s.pDps[i] * beat, s.pBy[i], false, FX_CAUSE[ST_POISON]);  // through the shield
            }
            if (now >= s.pEnd) s.clear(ST_POISON);
        }
        if (s.bDps > 0 && e->hp > 0) {
            if (now >= s.bNext && s.bNext <= s.bEnd) {
                s.bNext += FX_TICK;
                dotHurt(*e, s.bDps * beat, s.bBy, true, FX_CAUSE[ST_BURN]);  // the shield takes it first
            }
            if (now >= s.bEnd && e->hp > 0) s.clear(ST_BURN);  // (destroyed by the last beat: Room::onFxDeath still needs it)
        }
        if (s.lBy && e->hp > 0) {
            Entity* a = get(s.lBy);
            if (now > s.lEnd || !a || !a->tank || a->hp <= 0 || (a->pos - e->pos).len2() > FX_LEECH_RANGE * FX_LEECH_RANGE) {
                if (a && a->tank) a->tank->tethers.erase(std::remove(a->tank->tethers.begin(), a->tank->tethers.end(), e->id), a->tank->tethers.end());
                s.clear(ST_LEECH);
            } else if (now >= s.lNext && s.lNext <= s.lEnd) {
                s.lNext += FX_TICK;
                const float before = e->hp + e->shield;
                dotHurt(*e, s.lDps * beat, s.lBy, true, FX_CAUSE[ST_LEECH]);
                const float dealt = std::max(0.f, before - (e->hp + e->shield));
                TankData& at = *a->tank;
                const int sec = now / TICK_RATE;
                if (at.healSec != sec) { at.healSec = sec; at.healed = 0; }
                float h = dealt * FX_LEECH_HEAL * s.lHeal;
                // Battle Royale: no living off shapes and drones outside the safe circle.
                if (mode == M_BR && (e->kind == K_FOOD || e->kind == K_DRONE) && !inZone(a->pos)) h = 0;
                h = std::min(h, FX_LEECH_HEAL_MAX - at.healed);  // a second's cap, shared by every tether
                if (h > 0 && a->hp < a->maxHp) {
                    a->hp = std::min(a->maxHp, a->hp + h);
                    at.healed += h;
                }
            }
        }
        if (s.iSlow > 0 && now >= s.iEnd) s.clear(ST_ICE);
        if (s.sEnd && now >= s.sEnd) s.clear(ST_SHOCK);
        if (s.aAmp > 0 && now >= s.aEnd) s.clear(ST_ACID);
        // A hidden tank is given away: damage over time stops it fading past faint, Frost leaves an outline.
        if (e->tank && e->hp > 0 && !e->tank->vanish) {
            if (s.dot(now)) e->tank->alpha = std::max(e->tank->alpha, 0.35f);
            else if (s.active(ST_ICE, now)) e->tank->alpha = std::max(e->tank->alpha, 0.12f);
        }
    }
}

// What happens when something carrying an effect dies (called from Room::reap).
void Room::onFxDeath(Entity& e) {
    // Wildfire: a tank or polygon it set burning sets the nearest enemy of its attacker alight when it dies.
    if (e.st && e.st->bSpread && e.st->bDps > 0 && tickNo <= e.st->bEnd && (e.kind == K_TANK || e.kind == K_FOOD)) {
        Entity* a = get(e.st->bBy);
        if (a && a->tank) {
            const float raw = e.st->bDps / std::max(0.05f, fxResist(e, ST_BURN));
            const float dur = float(e.st->bEnd - tickNo) / TICK_RATE;
            Entity* best = nullptr;
            float bestD = 1e12f;
            query(e.pos, 320, [&](Entity& x) {
                if (&x == &e || (x.kind != K_TANK && x.kind != K_FOOD) || !targetable(x, a->team)) return;
                const float d = (x.pos - e.pos).len2() + (x.kind == K_FOOD ? 320.f * 320.f : 0.f);  // tanks first, then shapes
                if (d < bestD && los(e.pos, x.pos, a->team)) { bestD = d; best = &x; }
            });
            if (best && applyFx(*best, ST_BURN, raw, std::max(2.f, dur), 1, FX_SPREAD, 0, a)) statJumps++;
        }
    }
    if (e.sub >= 0 && e.kind != K_DRONE) fireOnDeath(e);
}

// Meteor: when the fireball dies (it hit something, ran out of time or left the map), its guns fire
// once, all together: the sparks.
void Room::fireOnDeath(Entity& p) {
    if (p.sub < 0 || p.sub >= int(SUBS.size()) || !SUBS[size_t(p.sub)].onDeath) return;
    Entity* o = get(p.owner);
    if (!o || !o->tank) return;
    const SubDef& s = SUBS[size_t(p.sub)];
    for (size_t i = 0; i < s.guns.size() && i < 4; i++) {
        launch(p, o, s.guns[i], p.pos, p.angle, p.size);
        statSparks++;
    }
}
