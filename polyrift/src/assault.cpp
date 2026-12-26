// Assault, as D-Day in arras. Blue (the attackers, more of them than Green) comes in from the top of
// a hand-drawn map. The bottom half is Green's fortress: a maze of walls with dominators in it, and
// in the middle of Green's spawn a sanctuary behind a door. Green spawns round the sanctuary and
// drives straight through its own door; to Blue (its tanks and everything it fires) the door is a
// wall until Blue holds every dominator that guards it. Then the door opens for good, the
// sanctuary loses its shield, and destroying it wins the game for Blue.
//   - A dominator that is destroyed changes sides: Blue captures it, Green can win it back.
//   - Green's clock starts at ASSAULT_TIME (ten minutes). It stands still while Blue holds at least
//     half of the dominators, and Green wins when it runs out.
//   - The sanctuary is a Trapper Dominator with three healing turrets (the Assault Sanctuary class),
//     as arras's sanctuaries in Assault are. Destroyed, it turns into a weaponless Blue dominator.
//   - Portal Assault is the same game on a map of four parts: Blue's two at the top, Green's two
//     fortresses at the bottom, each with three dominators and a sanctuary of its own. Only
//     wormholes lead from one part to another (portal.cpp), and they never open in the fortresses.
//     Blue must destroy both sanctuaries.
// No dominator can shoot another, whoever holds them: a player driving a Destroyer or a Bastion
// Dominator (each fires 1,120 units) could otherwise destroy a neighbouring one from the seat. One wall
// cell between each pair that is within reach stops every line of fire both ways (checked against the
// game's own physics; see testAssault). Each stands beside the upper dominator of its pair, on the side
// away from where Blue comes in, so Blue's own approach and lines of sight are left almost as they were.
// Map characters (one per cell of 200, the top row first):
//   #  wall          .  open ground           ,  fortress floor           =  sanctuary door
//   B  Blue's base   g  Green's spawn (round the sanctuary)   D  a dominator   S  the sanctuary
#include "room.hpp"

#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace {
enum Ground : uint8_t { G_OPEN = 0, G_FORT = 1, G_DOOR = 2, G_SPAWN = 3, G_BASE = 4 };
struct AssaultLayout { const char* name; std::vector<const char*> rows; };
// The classic map: 27 cells, the fortress in the bottom half.
const AssaultLayout DDAY = {"D-Day", {
     "BBBBBBBBBBBBBBBBBBBBBBBBBBB",
     "BBBBBBBBBBBBBBBBBBBBBBBBBBB",
     "...........................",
     "...........................",
     "....##...............##....",
     "....##...............##....",
     "...........................",
     "..........##...##..........",
     "..........##...##..........",
     "...........................",
     "..##...................##..",
     "..##...................##..",
     "...........................",
     "####,,,#####,,,#####,,,####",
     ",,,,,,,,,,,,,,,,,,,,,,,,,,,",
     ",D,,##,,,,,,,,,,,,,,,##,,D,",
     ",#,,##,,,,,,,,,,,,,,,##,,#,",  // (1 and 25: no Destroyer or Bastion shot between the top and middle dominators)
     "##,,##,,####,,,####,,##,,##",
     ",,,,,,,,,,,,,,,,,,,,,,,,,,,",
     ",,D,,,#,,,,,,,,,,,,,#,,,D,,",
     ",,#,,,#,,###===###,,#,,,#,,",  // (2 and 24: ...nor between the middle and bottom ones)
     ",,,,,,#,,#ggggggg#,,#,,,,,,",
     ",,,,,,,,,#ggggggg#,,,,,,,,,",
     ",,,D,,,,,#gggSggg#,,,,,D,,,",
     ",,,,##,,,#ggggggg#,,,##,,,,",
     ",,,,,,,,,#ggggggg#,,,,,,,,,",
     ",,,,,,,,,#ggggggg#,,,,,,,,,",
}};
// Portal Assault: 29 cells in four parts. Blue's parts at the top, a fortress in each part at the bottom.
const AssaultLayout PORTAL_DDAY = {"D-Day in four parts", {
     "BBBBBBBBBBBBBB#BBBBBBBBBBBBBB",
     "BBBBBBBBBBBBBB#BBBBBBBBBBBBBB",
     "..............#..............",
     "..............#..............",
     "....##........#........##....",
     "....##........#........##....",
     "..............#..............",
     "..............#..............",
     ".........##...#...##.........",
     ".........##...#...##.........",
     "..............#..............",
     "..##..........#..........##..",
     "..##..........#..........##..",
     "..............#..............",
     "#############################",
     "..............#..............",
     "..##..........#..........##..",
     "..............#..............",
     "...D..........#..........D...",
     ".........##...#...##.........",
     "..............#..............",
     "..............#..............",
     "###,,####,,#######,,####,,###",
     ",,,,,,D,,,,,,,#,,,,,,,D,,,,,,",
     ",,,,,#,,##===###===##,,#,,,,,",  // (5 and 23: no Destroyer or Bastion shot between the two lower dominators of a fortress)
     ",,D,,,,,#ggggg#ggggg#,,,,,D,,",
     ",,,,,,,,#ggSgg#ggSgg#,,,,,,,,",
     ",,,,,,,,#ggggg#ggggg#,,,,,,,,",
     ",,,,,,,,#ggggg#ggggg#,,,,,,,,",
}};
}  // namespace

int Room::groundAt(Vec2 p) const {
    if (ground_.empty() || p.x < 0 || p.y < 0 || p.x >= W || p.y >= H) return -1;
    const int c = std::clamp(int(p.y / cell_), 0, rows_ - 1) * cols_ + std::clamp(int(p.x / cell_), 0, cols_ - 1);
    return ground_[size_t(c)];
}

void Room::generateAssaultMap() {
    const AssaultLayout& lay = portal ? PORTAL_DDAY : DDAY;
    assaultMapName_ = lay.name;
    const int n = cols_ * rows_;
    walls_.assign(size_t(n), 0);
    ground_.assign(size_t(n), G_OPEN);
    float bx0[2] = {1e9f, 1e9f}, by0[2] = {1e9f, 1e9f}, bx1[2] = {-1, -1}, by1[2] = {-1, -1};  // Blue's base: one per half of the map
    for (int cy = 0; cy < rows_; cy++) {
        const char* row = cy < int(lay.rows.size()) ? lay.rows[size_t(cy)] : "";
        if (int(std::strlen(row)) != cols_) std::fprintf(stderr, "room: Assault map '%s', row %d is %d cells wide, the grid is %d\n", lay.name, cy, int(std::strlen(row)), cols_);
        for (int cx = 0; cx < cols_; cx++) {
            const char ch = cx < int(std::strlen(row)) ? row[cx] : '#';
            const size_t c = size_t(cy * cols_ + cx);
            const Vec2 centre{(cx + 0.5f) * cell_, (cy + 0.5f) * cell_};
            switch (ch) {
                case '#': walls_[c] = 1; break;
                case ',': ground_[c] = G_FORT; break;
                case '=': ground_[c] = G_DOOR; break;
                case 'g': ground_[c] = G_SPAWN; assaultGreenSpawn_.push_back(centre); break;
                case 'S': ground_[c] = G_SPAWN; assaultSanctSpots_.push_back(centre); break;
                case 'D': ground_[c] = G_FORT; assaultDomSpots_.push_back(centre); break;
                case 'B': {
                    ground_[c] = G_BASE;
                    const int h = portal && cx > cols_ / 2 ? 1 : 0;
                    bx0[h] = std::min(bx0[h], cx * cell_); bx1[h] = std::max(bx1[h], (cx + 1) * cell_);
                    by0[h] = std::min(by0[h], cy * cell_); by1[h] = std::max(by1[h], (cy + 1) * cell_);
                    break;
                }
                default: break;
            }
        }
    }
    bases_.clear();
    for (int h = 0; h < 2; h++)
        if (bx1[h] > 0) bases_.push_back({bx0[h], by0[h], bx1[h] - bx0[h], by1[h] - by0[h], 0});
    // Each dominator guards the door of the sanctuary nearest to it.
    for (Vec2 d : assaultDomSpots_) {
        int best = 0;
        for (size_t s = 1; s < assaultSanctSpots_.size(); s++)
            if ((assaultSanctSpots_[s] - d).len2() < (assaultSanctSpots_[size_t(best)] - d).len2()) best = int(s);
        assaultDomGroup_.push_back(best);
    }
    mazeStyle_ = lay.name;
}

// A sanctuary door that is still shut: a wall to everything of Blue's (and to anything that belongs
// to no team), a way through for Green.
bool Room::doorShut(int cx, int cy, int team) const {
    if (ground_.empty() || team == 1 || cx < 0 || cy < 0 || cx >= cols_ || cy >= rows_) return false;
    if (ground_[size_t(cy * cols_ + cx)] != G_DOOR) return false;
    const Vec2 p{(cx + 0.5f) * cell_, (cy + 0.5f) * cell_};
    int best = 0;
    for (size_t s = 1; s < assaultSanctSpots_.size(); s++)
        if ((assaultSanctSpots_[s] - p).len2() < (assaultSanctSpots_[size_t(best)] - p).len2()) best = int(s);
    return !assaultDoorOpen(best);
}

void Room::setupAssault() {
    doms_.clear();
    const char* kinds[4] = {"Gunner Dominator", "Destroyer Dominator", "Trapper Dominator", "Bastion Dominator"};
    const int shift = rng_.irange(0, 3);
    for (size_t i = 0; i < assaultDomSpots_.size(); i++) {
        Entity* e = spawnNpc(kinds[(i + size_t(shift)) % 4], R_DOM, 1, teamColor(1), assaultDomSpots_[i], 62, ASSAULT_DOM_HP);
        e->tank->dom = int(doms_.size());
        e->tank->name = "Dominator";
        doms_.push_back({e->pos, e->id});
        assaultDoms_.push_back(e->id);
    }
    for (size_t i = 0; i < assaultSanctSpots_.size(); i++) {
        Entity* e = spawnNpc("Assault Sanctuary", R_DOM, 1, teamColor(1), assaultSanctSpots_[i], 84, ASSAULT_SANCT_HP);
        e->tank->dom = int(doms_.size());
        e->tank->name = "Sanctuary";
        e->tank->invincible = true;  // shielded until its door opens
        doms_.push_back({e->pos, e->id});
        assaultSancts_.push_back(e->id);
    }
    assaultOpen_.assign(assaultSancts_.size(), 0);
    assaultFallen_.assign(assaultSancts_.size(), 0);
    assaultClock_ = ASSAULT_TIME * TICK_RATE;
    assaultPaused_ = false;
}

int Room::assaultHeld() const {
    int n = 0;
    for (uint32_t id : assaultDoms_)
        if (Entity* e = get(id); e && e->team == 1) n++;
    return n;
}

void Room::openDoors(int group) {
    if (group < 0 || group >= int(assaultOpen_.size()) || assaultOpen_[size_t(group)]) return;
    assaultOpen_[size_t(group)] = 1;
    if (Entity* s = get(assaultSancts_[size_t(group)])) s->tank->invincible = false;
    // The door is gone: its cells are fortress floor from now on, for the clients as well.
    for (int c = 0; c < cols_ * rows_; c++)
        if (ground_[size_t(c)] == G_DOOR) {
            const Vec2 p{(c % cols_ + 0.5f) * cell_, (c / cols_ + 0.5f) * cell_};
            int best = 0;
            for (size_t s = 1; s < assaultSanctSpots_.size(); s++)
                if ((assaultSanctSpots_[s] - p).len2() < (assaultSanctSpots_[size_t(best)] - p).len2()) best = int(s);
            if (best == group) ground_[size_t(c)] = G_FORT;
        }
    sendBanner("THE DOOR IS OPEN", assaultSancts_.size() > 1 ? "Blue holds that fortress's dominators: its sanctuary can be destroyed."
                                                             : "Blue holds every dominator: the sanctuary can be destroyed.", teamColor(0));
    if (send) {
        std::string g = "{\"t\":\"ground\",\"ground\":\"";
        for (uint8_t v : ground_) g.push_back(char('0' + v));
        g += "\"}";
        for (Client* c : clients) send(*c, g, false);
    }
    sendBoards();
}

void Room::assaultLogic() { assaultCheck(true); }

// Doors and the pause; with `tick`, also one tick off Green's clock (a capture checks the rest at once
// without taking an extra tick off the clock).
void Room::assaultCheck(bool tick) {
    if (closeAt_ >= 0 || assaultSancts_.empty()) return;
    // Doors: a fortress whose dominators are all Blue's opens (and stays open).
    for (size_t g = 0; g < assaultSancts_.size(); g++) {
        if (assaultOpen_[g]) continue;
        bool all = true, any = false;
        for (size_t i = 0; i < assaultDoms_.size(); i++) {
            if (assaultDomGroup_[i] != int(g)) continue;
            any = true;
            Entity* d = get(assaultDoms_[i]);
            if (!d || d->team != 0) all = false;
        }
        if (any && all) openDoors(int(g));
    }
    // Green's clock: it stands still while Blue holds at least half of the dominators.
    const int total = int(assaultDoms_.size()), blue = total - assaultHeld();
    const bool paused = total > 0 && blue * 2 >= total;
    if (paused != assaultPaused_) {
        assaultPaused_ = paused;
        sendMsg(nullptr, paused ? "Blue holds half of the dominators: Green's clock has stopped!" : "Green's clock is running again.");
        sendBoards();
    }
    if (!tick) return;
    if (!paused) assaultClock_--;
    if (!paused && assaultClock_ == 60 * TICK_RATE) sendMsg(nullptr, "One minute left on Green's clock!");
    if (assaultClock_ <= 0) win("GREEN HAS WON THE GAME!", "They held the fortress until the clock ran out. The arena is closing.", teamColor(1));
}

// A dominator or a sanctuary ran out of health (Room::onTankDeath).
void Room::assaultCapture(Entity& dom, Entity* killer) {
    TankData& t = *dom.tank;
    dom.hp = dom.maxHp;
    dom.lastHitBy = 0;
    dom.lastHitTick = -100000;
    dom.hits.clear();
    t.ai.target = 0;
    if (closeAt_ >= 0 || closing()) return;  // the game is already decided: it is simply repaired
    for (Entity* o : ents)  // what it fired for its old side goes with it
        if (!o->dead && o->kind != K_TANK && o->owner == dom.id) { o->hp = 0; o->lastHitBy = 0; }
    for (size_t g = 0; g < assaultSancts_.size(); g++) {
        if (assaultSancts_[g] != dom.id) continue;
        if (dom.team != 1 || assaultFallen_[g]) return;
        // A sanctuary has fallen: it becomes a weaponless Blue dominator.
        assaultFallen_[g] = 1;
        dom.team = 0;
        dom.color = teamColor(0);
        t.invincible = true;
        t.fire = t.alt = false;
        statCaptures++;
        Client* seat = killer && killer->tank && killer->tank->role != R_PLAYER ? killer->tank->client : nullptr;  // (destroyed from a seat: its driver's)
        if (killer && killer->tank) { (seat ? seat->domBossKills : killer->tank->bossKills)++; addScore(*killer, 5000); }
        int standing = 0;
        for (uint8_t f : assaultFallen_) standing += f ? 0 : 1;
        if (standing == 0) {
            sendMsg(nullptr, killer && killer->tank ? (seat ? seat->name : killer->tank->name) + " destroyed the last sanctuary!" : std::string("The last sanctuary has fallen!"));
            win("BLUE HAS WON THE GAME!", "Green's sanctuary has fallen. The arena is closing.", teamColor(0));
        } else {
            sendMsg(nullptr, "A sanctuary has fallen! " + std::to_string(standing) + " left.");
            sendBoards();
        }
        return;
    }
    const int to = dom.team == 1 ? 0 : 1;
    dom.team = to;
    dom.color = teamColor(to);
    t.fire = t.alt = false;
    if (killer && killer->tank) addScore(*killer, 800);
    statCaptures++;
    sendMsg(nullptr, std::string(to == 0 ? "Blue has captured a dominator!" : "Green has won a dominator back!") + " Green holds " +
                         std::to_string(assaultHeld()) + " of " + std::to_string(assaultDoms_.size()) + ".");
    assaultCheck(false);  // (a door may open, and the clock stop or start, at once)
    sendBoards();
}

// Blue comes in along the top of the map, in its base; Green spawns round a sanctuary still standing.
Vec2 Room::assaultSpawnPoint(int team) {
    if (team == 1 && !assaultGreenSpawn_.empty()) {
        std::vector<Vec2> ok;
        for (Vec2 p : assaultGreenSpawn_) {
            int best = 0;
            for (size_t s = 1; s < assaultSanctSpots_.size(); s++)
                if ((assaultSanctSpots_[s] - p).len2() < (assaultSanctSpots_[size_t(best)] - p).len2()) best = int(s);
            if (best >= int(assaultFallen_.size()) || !assaultFallen_[size_t(best)]) ok.push_back(p);
        }
        const std::vector<Vec2>& from = ok.empty() ? assaultGreenSpawn_ : ok;
        for (int tries = 0; tries < 20; tries++) {
            const Vec2 p = from[size_t(rng_.irange(0, int(from.size()) - 1))] + Vec2{rng_.range(-60, 60), rng_.range(-60, 60)};
            bool clear = true;
            for (Vec2 s : assaultSanctSpots_) clear = clear && (s - p).len2() > 160.f * 160.f;
            if (clear && openSpot(p, 40)) return p;
        }
        return from[0];
    }
    for (int tries = 0; tries < 30; tries++)
        if (!bases_.empty()) {
            const Base& b = bases_[size_t(rng_.irange(0, int(bases_.size()) - 1))];
            const Vec2 p{rng_.range(b.x + 50, b.x + b.w - 50), rng_.range(b.y + 50, b.y + b.h - 50)};
            if (openSpot(p, 50)) return p;
        }
    return {W / 2, 300};
}
