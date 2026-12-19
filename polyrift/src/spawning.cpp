// Spawning and progression: tanks, levels, score and stats, polygons and how they evolve, the
// bot and polygon populations, and the rewards for destroying a tank.
#include "room.hpp"
#include "room_internal.hpp"

#include <cstdio>
#include <initializer_list>

namespace {
const float BASE_SIZE = 20;       // tank radius at level 1
}  // namespace

// Computer-controlled tanks (dominators, protectors, closers, bosses) share this skeleton:
// fixed size and health, never level up, and by default cannot be pushed around.
Entity* Room::spawnNpc(const char* def, Role role, int team, uint8_t color, Vec2 pos, float size, float hp) {
    Entity* e = create(K_TANK);
    e->tank = std::make_unique<TankData>();
    TankData& t = *e->tank;
    t.role = role;
    t.def = std::max(0, tankIndex(def));
    t.name = def;
    t.spawnTick = tickNo;
    e->team = team;
    e->color = color;
    e->pos = pos;
    e->size = size;
    e->hp = e->maxHp = hp;
    e->damage = 5;
    e->projDamage = 4;
    e->mass = 1e9f;
    e->pushf = 0;
    e->damp = 0;
    return e;
}

Vec2 Room::randomOpenPoint(float r) {
    for (int i = 0; i < 300; i++) {
        Vec2 p{rng_.range(r, W - r), rng_.range(r, H - r)};
        if (openSpot(p, r)) return p;
    }
    return {W / 2, H / 2};
}

Vec2 Room::spawnPoint(int team) {
    if (mode == M_SIEGE && (team == 0 || team == 1)) return siegeSpawnPoint(team);
    if (mode == M_ASSAULT && (team == 0 || team == 1)) return assaultSpawnPoint(team);
    if (mode == M_MOTHER && team >= 0 && team < int(mothers_.size())) {  // beside the team's Mothership
        if (Entity* m = get(mothers_[size_t(team)].ent))
            for (int tries = 0; tries < 16; tries++) {
                Vec2 p = m->pos + fromAngle(rng_.range(0, TAU), m->size + rng_.range(150, 360));
                if (openSpot(p, 50)) return p;
            }
    }
    if (rushMode()) {  // beside a sanctuary that is still standing
        std::vector<Vec2> alive;
        for (const Dom& d : sancts_)
            if (sanctuaryHeld(d)) alive.push_back(d.pos);
        if (!alive.empty()) return alive[size_t(rng_.irange(0, int(alive.size()) - 1))] + fromAngle(rng_.range(0, TAU), rng_.range(130, 260));
    }
    {   // in the team's base (a team can have more than one: a portal map's wall cuts the 2 Teams bases in two)
        std::vector<const Base*> own;
        for (const Base& b : bases_)
            if (b.team == team) own.push_back(&b);
        if (!own.empty()) {
            Vec2 p;
            for (int tries = 0; tries < 30; tries++) {
                const Base& b = *own[size_t(rng_.irange(0, int(own.size()) - 1))];
                p = {rng_.range(b.x + 50, b.x + b.w - 50), rng_.range(b.y + 50, b.y + b.h - 50)};
                if (openSpot(p, 50)) break;
            }
            return p;
        }
    }
    // Free-for-all: pick the candidate that is farthest from every other tank. Teams without a
    // base (Tag) do the same, but only enemies count. Battle Royale spawns inside the safe circle.
    Vec2 best{W / 2, H / 2};
    float bestD = -1;
    for (int i = 0; i < 14; i++) {
        Vec2 p = randomOpenPoint(50);
        if (mode == M_BR && !inZone(p, 120)) continue;
        float d = 1e12f;
        for (Entity* e : ents)
            if (!e->dead && e->kind == K_TANK && !(teamCount_ && e->team == team)) d = std::min(d, (e->pos - p).len2());
        if (d > bestD) { bestD = d; best = p; }
    }
    return best;
}

// Recompute a tank's derived stats from its class, level and skill points.
void Room::refresh(Entity& e) {
    TankData& t = *e.tank;
    if (t.role != R_PLAYER) return;
    const TankDef& d = TANKS[t.def];
    float lv = float(t.level - 1);
    e.size = BASE_SIZE * (1 + 0.012f * lv) * d.size;
    float oldMax = e.maxHp;
    t.invincible = d.godmode || t.god;
    e.maxHp = (100 + 2 * lv) * (1 + 0.18f * t.skills[S_HEALTH]) * d.hp;
    e.hp = oldMax > 0 ? e.hp / oldMax * e.maxHp : e.maxHp;
    e.maxShield = (20 + 0.5f * lv) * (1 + 0.3f * t.skills[S_SHIELD]);
    e.shield = std::min(e.shield, e.maxShield);
    e.damage = 3 * (1 + 0.2f * t.skills[S_BODY]) * d.body;
    e.projDamage = 3 * (1 + 0.04f * t.skills[S_BODY]);  // how fast this body wears bullets down
    e.mass = e.size * e.size * (1 + 0.08f * t.skills[S_BODY]);
}

void Room::setDef(Entity& e, int def) {
    TankData& t = *e.tank;
    t.def = def;
    t.gunT.clear();
    t.tur.clear();
    t.alpha = 1;
    t.zooming = false;
    t.zoomAmt = 0;
    t.wasFiring = t.wasAlt = false;
    t.traps.clear();
    // A new body sheds Frost and Shock (no carrying a slow or a jammed turret into it), but keeps
    // Poison and Burn: upgrading is no way out of a kill by damage over time.
    if (e.st) {
        e.st->clear(ST_ICE);
        e.st->clear(ST_SHOCK);
    }
    const TankDef& d = TANKS[t.def];
    // The tank keeps its drones through a class change, up to what the new class may have. They
    // take on the habits of the new class's own drones (do they follow the cursor, do they carry a
    // gun). A drone of another kind altogether (a Spawner's small tanks, say) is let go.
    const GunDef* hatch = nullptr;  // what the new class launches (for the Necromancer line: what it converts shapes into)
    for (const GunDef& g : d.guns)
        if (g.type == G_DRONE || g.type == G_MINION) { hatch = &g; break; }
    int kept = 0;
    auto keep = [&](Entity* o) {
        if (o->kind != K_DRONE || o->owner != e.id || !o->counted || o->hp <= 0) return;
        const bool minion = o->arm == 1;
        if (!hatch || kept >= d.maxDrones || minion != (hatch->type == G_MINION)) {
            o->hp = 0;
            o->lastHitBy = 0;
            o->counted = false;
            return;
        }
        kept++;
        o->indep = hatch->indep;
        if (!minion) {
            o->arm = hatch->armed ? 2 : 0;
            if (hatch->armed) o->shape = 2;
            else if (o->shape == 2) o->shape = 3;
        }
    };
    for (Entity* o : ents)
        if (!o->dead) keep(o);
    for (Entity* o : pending_) keep(o);
    t.drones = kept;
    // The new class may have other stats or another cap (the Smasher line): points that no longer
    // fit are handed back to be spent again.
    for (int i = 0; i < S_COUNT; i++) {
        int allowed = ((d.statMask >> i) & 1) ? d.statCap : 0;
        if (t.skills[i] > allowed) {
            t.skillPts += t.skills[i] - allowed;
            t.skills[i] = allowed;
        }
    }
    refresh(e);
    giveStarters(e);
}

// The Necromancer line cannot launch drones (it converts the squares it destroys), so a tank that
// has just become one would have nothing to fight with. It is given a few to start from.
void Room::giveStarters(Entity& e) {
    TankData& t = *e.tank;
    const TankDef& d = TANKS[t.def];
    if (t.role != R_PLAYER || d.starter <= 0 || d.guns.empty()) return;
    for (int i = t.drones; i < std::min(d.starter, d.maxDrones); i++) {
        float a = TAU * float(i) / float(d.starter) + e.angle;
        Entity* dr = launch(e, &e, d.guns[0], e.pos + fromAngle(a, e.size * 2.2f), a, 1);
        dr->pos = e.pos + fromAngle(a, e.size * 2.2f);
        dr->vel = {0, 0};
        dr->size = FOODS[F_SQUARE].size * 0.95f;
        dr->mass = dr->size * dr->size;
        dr->shape = FOODS[F_SQUARE].sides;
    }
}

// Sandbox: put a tank at any level. Its skill points are handed back so the build can be redone.
void Room::setLevel(Entity& e, int level) {
    TankData& t = *e.tank;
    level = std::clamp(level, 1, MAX_LEVEL);
    t.score = levelScore(level);
    t.level = level;
    for (int& s : t.skills) s = 0;
    t.skillPts = skillPointsAt(level);
    if (TANKS[t.def].minLevel > level && !TANKS[t.def].hidden) setDef(e, 0);  // too low for this class: back to Basic
    refresh(e);
}

void Room::addScore(Entity& e, double s) {
    TankData& t = *e.tank;
    if (t.role != R_PLAYER && t.client && s > 0) t.client->domScore += s;  // a player is driving it (dominator, Mothership): they keep what it earns
    if (t.role != R_PLAYER || s <= 0) return;
    t.score += s;
    bool up = false;
    while (t.level < MAX_LEVEL && t.score >= levelScore(t.level + 1)) {
        t.level++;
        // One point per level up to 40, then every second level: 42 points in total at level 45.
        if (t.level <= 40 || t.level % 2 == 0 || t.level == MAX_LEVEL) t.skillPts++;
        up = true;
    }
    if (up) refresh(e);
}

std::vector<int> Room::upgradeOptions(const TankData& t) const {
    std::vector<int> out;
    if (t.role != R_PLAYER) return out;
    for (int i : TANKS[t.def].upgrades)
        if (TANKS[i].minLevel <= t.level) out.push_back(i);
    return out;
}

Entity* Room::spawnTank(const std::string& name, int team, double score, Client* c, int slot) {
    Entity* e = create(K_TANK);
    e->tank = std::make_unique<TankData>();
    TankData& t = *e->tank;
    t.name = name;
    t.client = c;
    t.bot = (c == nullptr);
    t.slot = slot;
    t.spawnTick = tickNo;
    t.invuln = SPAWN_PROTECT;
    e->team = teamCount_ ? team : ffaTeamSeq_++;
    if (mode == M_TAG && e->team >= 0 && e->team < 4) tagSeen_[e->team] = true;
    e->color = teamColor(e->team);
    e->damp = 0.9f;
    e->pushf = 1;
    e->pos = spawnPoint(e->team);
    e->angle = rng_.range(-PI, PI);
    e->maxHp = 0;
    refresh(*e);
    addScore(*e, std::max(score, startScore));
    e->hp = e->maxHp;
    e->shield = e->maxShield;
    if (t.bot) {
        BotBrain& b = t.ai;
        b.offset = rng_.irange(0, 63);
        b.strafe = rng_.chance(0.5f) ? 1.f : -1.f;
        const int base[S_COUNT] = {0, 3, 2, 3, 3, 5, 5, 3, 1, 2};
        for (int i = 0; i < S_COUNT; i++) b.weights[i] = base[i] + rng_.irange(0, 2);
        botPlan(*e);  // difficulty, the class to work towards, and the skill build that suits it
    }
    return e;
}

// (Re)apply the stats of a polygon: its shape, its size (normal, beta, alpha, omega), its mutation
// and whether it is a crasher. Health keeps its fraction, so this also serves when a polygon evolves.
void Room::setFood(Entity& e, int type, int tier, int mut, bool crasher) {
    const FoodDef& f = FOODS[type];
    const TierDef& td = TIERS[tier];
    const MutationDef& m = MUTATIONS[mut];
    float frac = e.maxHp > 0 ? e.hp / e.maxHp : 1;
    float size, hp, dmg, xp;
    if (crasher) {  // two sizes only
        size = tier ? 22.f : 13.f;
        hp = tier ? 110.f : 24.f;
        dmg = tier ? 2.8f : 1.8f;
        xp = tier ? 90.f : 25.f;
    } else {
        size = f.size * td.size;
        hp = f.hp * td.hp;
        dmg = f.dmg * td.dmg;
        xp = f.xp * td.xp;
    }
    e.shape = uint8_t(type);
    e.tier = uint8_t(tier);
    e.mut = uint8_t(mut);
    e.crasher = crasher;
    e.color = m.color != 255 ? m.color : crasher ? uint8_t(C_ELITE) : f.color;
    e.size = size;
    e.maxHp = hp * m.hp;
    e.hp = e.maxHp * frac;
    e.damage = e.projDamage = dmg;
    e.xp = int(std::min(double(FOOD_XP_CAP), double(xp) * m.xp));
    e.mass = size * size * 1.5f;
}

void Room::spawnFood(bool nest) {
    float u = rng_.uni() * 100;
    int type;
    if (nest) type = u < 86 ? F_PENTAGON : F_HEXAGON;
    else if (narrowMap()) type = u < 14 ? F_EGG : u < 61 ? F_SQUARE : u < 84.5f ? F_TRIANGLE : u < 97.9f ? F_PENTAGON : F_HEXAGON;
    else type = u < 15 ? F_EGG : u < 64.5f ? F_SQUARE : u < 88 ? F_TRIANGLE : u < 97.9f ? F_PENTAGON : F_HEXAGON;  // 1 hexagon in 48

    // Size: every shape has a beta, an alpha and an omega. The nest grows the big ones, and a maze
    // (which has no nest) gets a few more than an open map.
    static const float sizeOdds[3][3] = {{3, 0.4f, 0.04f}, {8, 1.2f, 0.15f}, {19, 3, 0.4f}};  // % beta, alpha, omega
    const float* so = sizeOdds[nest ? 2 : narrowMap() ? 1 : 0];
    float v = rng_.uni() * 100;
    int tier = v < so[2] ? T_OMEGA : v < so[2] + so[1] ? T_ALPHA : v < so[2] + so[1] + so[0] ? T_BETA : T_NORMAL;

    // A maze cell is 200 across: nothing bigger than an Alpha Pentagon fits between its walls.
    while (narrowMap() && tier > T_NORMAL && FOODS[type].size * TIERS[tier].size > 92) tier--;

    // One polygon in twenty is a crasher (more of them guard the nest). They come small or large.
    bool crasher = rng_.chance(nest ? 0.12f : 0.047f);
    if (crasher) {
        type = F_TRIANGLE;
        tier = rng_.chance(0.2f) ? 1 : 0;
    }

    // Mutation: rarest first, each with its own odds.
    int mut = MU_NONE;
    if (mutationScale > 0) {
        double r = (double(rng_.gen()) + 0.5) / 4294967296.0;
        for (int m = MU_COUNT - 1; m > MU_NONE; m--) {
            double p = mutationScale / MUTATIONS[m].oneIn;
            if (r < p) { mut = m; break; }
            r -= p;
        }
    }

    float radius = crasher ? 22 : FOODS[type].size * TIERS[tier].size;
    Vec2 p;
    if (nest) {
        p = Vec2{W / 2, H / 2} + fromAngle(rng_.range(0, TAU), std::sqrt(rng_.uni()) * W * 0.1f);
    } else {
        for (int tries = 0; tries < 30; tries++) {
            p = randomOpenPoint(radius + 6);
            bool bad = false;
            for (const Base& b : bases_)
                if (p.x > b.x - 60 - radius && p.x < b.x + b.w + 60 + radius && p.y > b.y - 60 - radius && p.y < b.y + b.h + 60 + radius) bad = true;
            for (const Dom& d : doms_)
                if ((d.pos - p).len2() < (220 + radius) * (220 + radius)) bad = true;
            for (const Dom& d : sancts_)
                if ((d.pos - p).len2() < (220 + radius) * (220 + radius)) bad = true;
            if (!bad) break;
        }
    }
    Entity* e = create(K_FOOD);
    e->team = TEAM_FOOD;
    e->pos = p;
    e->maxHp = 0;
    setFood(*e, type, tier, mut, crasher);
    e->hp = e->maxHp;
    e->angle = rng_.range(0, TAU);
    e->spin = rng_.range(-0.012f, 0.012f);
    e->vel = fromAngle(rng_.range(0, TAU), 0.3f);
    e->nest = nest;
    (nest ? nestCount_ : foodCount_)++;
    if (crasher) statCrashers++;
    if (mut) statMutations++;
}

// Polygons that are left alone slowly grow: egg, square, triangle, pentagon, then the bigger sizes
// (hexagons only grow in size). A mutated polygon grows much faster, so a shiny egg rarely stays
// an egg. Called once a second.
void Room::evolveFood() {
    for (Entity* e : ents) {
        if (e->dead || e->hp <= 0 || e->kind != K_FOOD || e->crasher || e->age < 40 * TICK_RATE) continue;
        if (!rng_.chance(e->mut ? 0.02f : 0.001f)) continue;
        int type = e->shape, tier = e->tier;
        if (type < F_PENTAGON) type++;
        else if (tier < (e->nest || e->mut ? T_OMEGA : T_ALPHA)) tier++;
        else continue;
        float radius = FOODS[type].size * TIERS[tier].size;
        if (narrowMap() && radius > 92) continue;        // too big for a maze corridor
        if (!openSpot(e->pos, radius * 0.8f)) continue;  // no room to grow here (maze walls)
        setFood(*e, type, tier, e->mut, false);
        statEvolved++;
    }
}

// The living players that damaged `e` in the last `window` ticks, each with their part of all the
// damage it took in that time. Damage by computer-controlled tanks counts towards the total, so
// finishing off something a boss nearly killed pays only for the part you did.
std::vector<Room::Share> Room::damageShares(const Entity& e, int window) const {
    std::vector<Share> out;
    float total = 0;
    for (const Entity::Hit& h : e.hits)
        if (tickNo - h.tick <= window) total += h.dmg;
    if (total <= 0) return out;
    for (const Entity::Hit& h : e.hits) {
        if (tickNo - h.tick > window) continue;
        Entity* k = get(h.by);
        if (!k || k == &e || !k->tank) continue;
        const TankData& kt = *k->tank;
        if (kt.role != R_PLAYER && !kt.client) continue;  // computer-controlled, unless a player is driving it
        out.push_back({k, h.dmg / total});
    }
    return out;
}

void Room::onTankDeath(Entity& e) {
    TankData& t = *e.tank;
    breakTethers(e.id);
    if (t.dom >= 0 || t.role == R_SANCT) e.st.reset();  // a dominator or sanctuary stays on the map: it changes hands clean
    Entity* k = (tickNo - e.lastHitTick < 300) ? get(e.lastHitBy) : nullptr;
    if (k == &e) k = nullptr;

    if (t.dom >= 0) {
        if (Client* driver = t.client) {
            releaseDominator(*driver);
            sendMsg(driver, "Your dominator was destroyed. You are back in your own tank.");
        }
        if (mode == M_SIEGE) {  // Siege has its own rules: a dominator the attackers destroy is out of the game
            siegeCapture(e, k);
            return;
        }
        if (mode == M_ASSAULT) {  // Assault: an outer base changes sides; the main base ends the game
            assaultCapture(e, k);
            return;
        }
        // A held dominator falls back to contested; a contested one goes to whoever finished it.
        bool recent = tickNo - e.lastHitTick < 300;
        int newTeam = (e.team >= 0 || !recent || e.lastHitTeam < 0) ? TEAM_FOOD : e.lastHitTeam;  // neutral = Team Polygon
        if (e.team >= 0) sendMsg(nullptr, std::string("A ") + teamName(e.team) + " dominator is being contested!");
        else if (newTeam >= 0) sendMsg(nullptr, std::string("A dominator was captured by ") + teamName(newTeam) + "!");
        e.team = newTeam;
        e.color = newTeam >= 0 ? teamColor(newTeam) : uint8_t(C_NEUTRAL);
        e.hp = e.maxHp;
        e.lastHitBy = 0;
        e.lastHitTick = -100000;
        e.hits.clear();
        t.ai.target = 0;
        if (k && k->tank) addScore(*k, 600);
        statCaptures++;
        if (newTeam >= 0 && closeAt_ < 0 && closeTick_ < 0) {
            bool all = true;
            for (const Dom& d : doms_) {
                Entity* de = get(d.ent);
                if (!de || de->team != newTeam) all = false;
            }
            if (all) {  // victory: announce it, then the arena closers end the round
                sendBanner(std::string(teamName(newTeam)) + " HAS WON THE GAME!", "They hold all four dominators. The arena is closing.",
                           teamColor(newTeam));
                sendMsg(nullptr, std::string(teamName(newTeam)) + " holds every dominator and wins the game!");
                closeAt_ = tickNo + 5 * TICK_RATE;
                statWins++;
            }
        }
        return;
    }
    if (t.role == R_MOTHER) {  // Mothership mode: the team that loses its Mothership loses the game
        if (Client* driver = t.client) {
            releaseDominator(*driver);
            sendMsg(driver, "Your Mothership was destroyed. You are back in your own tank.");
        }
        for (Entity* o : ents)
            if (!o->dead && o->kind == K_DRONE && o->owner == e.id) { o->hp = 0; o->dead = true; }
        for (const Share& sh : damageShares(e, 600 * TICK_RATE)) addScore(*sh.tank, e.xp * double(sh.frac));
        if (k && k->tank && k->tank->role == R_PLAYER) {
            k->tank->bossKills++;
            sendMsg(nullptr, k->tank->name + " destroyed the " + teamName(e.team) + " Mothership!");
        }
        const int winner = e.team == 0 ? 1 : 0;
        win(std::string(teamName(winner)) + " HAS WON THE GAME!", std::string("The ") + teamName(e.team) + " Mothership was destroyed. The arena is closing.",
            teamColor(winner));
        e.dead = true;
        return;
    }
    if (t.role == R_BOSS) {
        for (Entity* o : ents)
            if (!o->dead && o->kind == K_DRONE && o->owner == e.id) { o->hp = 0; o->dead = true; }
        const std::string label = bossLabel(e);
        Entity* killer = (k && k->tank && k->tank->role == R_PLAYER) ? k : nullptr;
        const bool visiting = std::find(bossEnts_.begin(), bossEnts_.end(), e.id) != bossEnts_.end();
        if (TANKS[size_t(t.def)].minor) {  // a Sentry: its reward, quietly
            for (const Share& sh : damageShares(e, 180 * TICK_RATE)) addScore(*sh.tank, e.xp * double(sh.frac));
            if (killer && killer->tank->client) sendMsg(killer->tank->client, "You destroyed a " + label + ".");
            bossEnts_.erase(std::remove(bossEnts_.begin(), bossEnts_.end(), e.id), bossEnts_.end());
            nestSentries_.erase(std::remove(nestSentries_.begin(), nestSentries_.end(), e.id), nestSentries_.end());
            e.dead = true;
            return;
        }
        // The reward is shared by damage dealt. Whoever did a real part of the work without landing
        // the last hit gets an assist.
        for (const Share& sh : damageShares(e, 180 * TICK_RATE)) {
            addScore(*sh.tank, e.xp * double(sh.frac));
            TankData& st = *sh.tank->tank;
            if (sh.tank == killer || st.role != R_PLAYER || sh.frac < 0.05f) continue;
            st.assists++;
            statAssists++;
            if (st.client) sendMsg(st.client, "You assisted in killing " + label + ".");
        }
        if (killer) {
            killer->tank->bossKills++;
            if (killer->tank->client) sendMsg(killer->tank->client, "You killed " + label + ".");
            sendMsg(nullptr, killer->tank->name + " has defeated " + label + "!");
        } else {
            sendMsg(nullptr, label + " has been destroyed.");
        }
        statBossKills++;
        bossEnts_.erase(std::remove(bossEnts_.begin(), bossEnts_.end(), e.id), bossEnts_.end());
        if (visiting && bossEnts_.empty()) {  // the last of the visitors is gone: the next visit can be scheduled
            bossWarned_ = false;
            nextBossTick_ = tickNo + int(bossEvery * rng_.range(0.8f, 1.2f));
        }
        e.dead = true;
        return;
    }
    if (t.role == R_SANCT) {
        e.lastHitBy = 0;
        e.lastHitTick = -100000;
        t.ai.target = 0;
        t.fire = false;
        if (e.team == 0) {  // destroyed: it turns yellow, joins Team Polygon and must be won back
            e.team = TEAM_FOOD;
            e.color = C_NEUTRAL;
            e.hits.clear();
            e.maxHp = 6000;  // winning it back takes as much work as it took to destroy
            e.hp = e.maxHp;
            int left = sanctuariesAlive();
            sendMsg(nullptr, left > 0 ? "A sanctuary has fallen! " + std::to_string(left) + " left. Destroy the yellow sanctuary to restore it."
                                      : "The last sanctuary has fallen!");
        } else {  // the players destroyed the yellow one: it is theirs again
            e.team = 0;
            e.color = teamColor(0);
            e.maxHp = 6000;
            e.hp = e.maxHp;
            if (k && k->tank && k->tank->role == R_PLAYER) {
                addScore(*k, 5000);
                sendMsg(nullptr, k->tank->name + " has restored a sanctuary!");
            } else {
                sendMsg(nullptr, "A sanctuary has been restored!");
            }
        }
        return;
    }
    if (t.role != R_PLAYER) {  // protectors and closers cannot die, but never leave a husk behind
        e.dead = true;
        return;
    }

    std::string killerName, killerTank, helpers;
    Entity* killer = (k && k->tank && k->tank->role == R_PLAYER) ? k : nullptr;
    // What this tank was worth is shared between the players who damaged it in the last half
    // minute, by damage dealt. The one who landed the last hit gets the kill, the others an assist.
    const double pool = std::max(20.0, std::min(t.score, 24000.0) * 0.5);
    const std::string victim = t.name + "'s " + TANKS[t.def].name;
    bool killerPaid = false;
    int nHelpers = 0;
    for (const Share& sh : damageShares(e, 30 * TICK_RATE)) {
        addScore(*sh.tank, pool * double(sh.frac));
        if (sh.tank == killer) { killerPaid = true; continue; }
        TankData& st = *sh.tank->tank;
        if (st.role != R_PLAYER || sh.frac < 0.1f) continue;
        st.assists++;
        statAssists++;
        if (st.client) sendMsg(st.client, "You assisted in killing " + victim + ".");
        if (nHelpers++ < 3) helpers += std::string(helpers.empty() ? "" : ",") + "\"" + jsonEscape(st.name) + "\"";
    }
    if (k && k->tank) {
        killerName = k->tank->role == R_BOSS ? bossLabel(*k) : k->tank->name;
        if (killer) {
            killerTank = TANKS[k->tank->def].name;
            if (!killerPaid) addScore(*k, 20);
            k->tank->kills++;
            statKills++;
            if (statClassKills.size() != TANKS.size()) { statClassKills.assign(TANKS.size(), 0); statClassDeaths.assign(TANKS.size(), 0); }
            statClassKills[size_t(k->tank->def)]++;   // for --sim: which classes win their fights
            statClassDeaths[size_t(t.def)]++;
            if (k->tank->client) sendMsg(k->tank->client, "You killed " + victim + ".");
        }
    } else if (e.cause) {
        killerName = e.cause;
        if (killerName.find("Crasher") != std::string::npos) statCrasherDeaths++;
    }
    statDeaths++;
    for (Entity* o : ents)
        if (!o->dead && o->kind == K_DRONE && o->owner == e.id) { o->hp = 0; o->dead = true; }

    // The bounty on the leader: whoever destroys the top tank is paid extra, shared by damage like the kill itself.
    std::string note;  // one more line for the death screen
    if (killer && e.id == leaderId_ && leaderBounty_ > 0 && bountyMode()) {
        for (const Share& sh : damageShares(e, 30 * TICK_RATE)) addScore(*sh.tank, leaderBounty_ * double(sh.frac));
        char amount[32];
        std::snprintf(amount, sizeof(amount), "%.0f", leaderBounty_);
        sendMsg(nullptr, killer->tank->name + " claimed the bounty on " + t.name + " (+" + amount + ")");
        note = std::string("You were the leader: there was a bounty of ") + amount + " on you.";
        statBounties++;
        leaderId_ = 0;
        leaderBounty_ = 0;
    }
    // Tag: the loser changes sides.
    if (mode == M_TAG && killer && killer->team != e.team && killer->team >= 0 && closeAt_ < 0) {
        tagConvert(e, *killer);
        note = std::string("You were tagged: you now play for ") + teamName(killer->team) + ".";
    }
    // Battle Royale: there is no way back in, so say how far the tank got.
    if (mode == M_BR && brBegun_) {
        int left = 0;
        for (Entity* o : ents)
            if (!o->dead && o != &e && o->hp > 0 && o->kind == K_TANK && o->tank->role == R_PLAYER) left++;
        note = "You placed " + std::to_string(left + 1) + " of " + std::to_string(std::max(brStarters_, left + 1)) + ". The next battle starts when this one is over.";
    }

    double keep = std::min(std::floor(t.score * 0.33), levelScore(30));
    if (t.client) {
        Client& c = *t.client;
        c.tankId = 0;
        c.keepScore = keep;
        c.spectate = k ? k->id : 0;
        if (mode == M_SIEGE && siegeWave > 0 && e.team == 0) c.waveAt = siegeNextWave();
        char buf[240];
        std::snprintf(buf, sizeof(buf), "\",\"score\":%.0f,\"level\":%d,\"kills\":%d,\"assists\":%d,\"bosses\":%d,\"polys\":%d,\"time\":%d,\"helpers\":[",
                      t.score, t.level, t.kills, t.assists, t.bossKills, t.polys, (tickNo - t.spawnTick) / TICK_RATE);
        if (send)
            send(c, "{\"t\":\"dead\",\"killer\":\"" + jsonEscape(killerName) + "\",\"killerTank\":\"" +
                        jsonEscape(killerTank) + "\",\"tank\":\"" + jsonEscape(TANKS[t.def].name) + buf + helpers + "],\"note\":\"" +
                        jsonEscape(note) + "\"}", false);
    } else if (Held* h = heldByTank(e.id)) {  // its player is away (Room::holdTank): what it carries over waits for them
        h->tank = 0;
        h->keep = keep;
        h->until = tickNo + HOLD_SCORE * TICK_RATE;
        h->fate = !killerName.empty() ? "Your " + std::string(TANKS[t.def].name) + " was destroyed by " + killerName + " while you were away."
                                      : "Your " + std::string(TANKS[t.def].name) + " waited a minute for you, then it was removed.";
    }
    if (t.slot >= 0 && t.slot < int(bots_.size())) {
        bots_[t.slot].ent = 0;
        bots_[t.slot].respawnAt = tickNo + 60 + rng_.irange(0, 90);
        if (mode == M_SIEGE && siegeWave > 0 && e.team == 0) bots_[t.slot].respawnAt = siegeNextWave();  // attackers come back together
        bots_[t.slot].keep = keep;
    }
    e.dead = true;
}

void Room::manageFood() {
    for (int i = 0; i < 3 && foodCount_ < foodTarget_; i++) spawnFood(false);
    if (nestCount_ < nestTarget_ && tickNo % 20 == 0) spawnFood(true);
    // the nest's guards come back now and then (not with --boss-minutes 0: no bosses means no Sentries either)
    if (nestTarget_ > 0 && bossEvery > 0 && !rushMode() && !closing() && tickNo % (20 * TICK_RATE) == 300) spawnSentry();
}

// Bots keep the arena lively when it is quiet and step aside as real players arrive:
// every player who has joined takes one bot's place (the bot simply isn't respawned).
void Room::manageBots() {
    if (closing()) return;  // nobody joins a closed arena
    if (rushMode() && allLostTick_ >= 0) return;  // Boss Rush: no sanctuary, no respawn
    if (mode == M_BR && brBegun_) return;         // Battle Royale: nobody comes back once the battle is on
    int playing = 0, active = 0;
    for (const Client* c : clients)
        if (c->played) playing++;
    playing += away();  // a tank waiting for its player keeps its place too
    for (const BotSlot& s : bots_)
        if (s.ent) active++;
    // (Sandbox bots were asked for by the players, so they do not step aside.)
    int allowed = mode == M_SANDBOX ? int(bots_.size()) : std::max(0, int(bots_.size()) - playing);
    for (size_t i = 0; i < bots_.size() && active < allowed; i++) {
        BotSlot& s = bots_[i];
        if (s.ent == 0 && tickNo >= s.respawnAt) {
            // Tag: a bot stays on the team that tagged it. Everywhere else teams are evened out at every respawn.
            bool keepTeam = mode == M_TAG && s.team >= 0 && s.team < teamCount_;
            if (keepTeam && tagSeen_[s.team] && teamMembers()[size_t(s.team)] == 0) keepTeam = false;  // its team is out
            if (!keepTeam) s.team = smallestTeam();
            Entity* e = spawnTank(s.name, s.team, s.keep, nullptr, int(i));
            s.ent = e->id;
            active++;
        }
    }
}

void Room::spawnPlayer(Client& c) {
    Entity* t = spawnTank(c.name, c.team, c.dev ? std::max(c.keepScore, levelScore(MAX_LEVEL)) : c.keepScore, &c, -1);
    if (c.dev) setDef(*t, tankIndex("Developer"));
    c.tankId = t->id;
    c.keepScore = 0;
    c.spectate = 0;
}
