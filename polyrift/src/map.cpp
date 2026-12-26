// Maps: maze and Siege map generation, walls (collision and line of sight), teams and their
// bases, dominators and base protectors.
#include "room.hpp"

#include <cstdio>
#include <deque>
#include <initializer_list>

namespace {
// Siege maps are drawn by hand, one character for every cell, the top row first:
//   #    wall                          .    open ground
//   1-9  the gap in a gate wall, numbered in the order the attackers must take them (a dominator plugs it)
//   C    the Citadel                   A D  the attackers' base and the defenders' base
//   a    where the attackers respawn once they have taken the gate that leads into this zone
//   d    where the defenders respawn while the gate that leads into this zone is the front
// A zone is the ground between one gate and the next (Room::generateSiegeMap numbers them by
// flooding out from the attackers' base), so a layout need not be stacked rows like this one:
// rings around the Citadel or one straight lane work the same way. Every layout must be as big
// as the grid Room::configure gives Siege and have exactly one gap in each gate wall. A team
// with no mark in the zone it is due in comes back in its base, as the defenders always do once
// the Citadel is exposed. Keep both teams' marks about as far from the gate they will fight over.
// To add a layout, add it to SIEGE_LAYOUTS: every game then picks one of them at random.
struct SiegeLayout { const char* name; std::vector<const char*> rows; };
const SiegeLayout SIEGE_LAYOUTS[] = {
    // Three walls from edge to edge, the gaps on alternate sides so the way in zigzags. In front of
    // every gate is an open plaza framed by two pillars; each zone has a block of cover half-way.
    {"Zigzag",
     {"DDDD..ddd..................",
      "DDDD..ddd#.....#...........",
      "DDDD.......................",
      "DDDD........C.........aaa..",
      "DDDD..................aaa..",
      "DDDD.....#.....#......aaa..",
      "DDDD.......................",
      "###################3#######",
      "..................ddd......",
      "................#.ddd.#....",
      "............##....ddd......",
      "......aaa...##.............",
      "......aaa..................",
      "......aaa..................",
      "#######2###################",
      "......ddd..................",
      "....#.ddd.#................",
      "......ddd...##.............",
      "............##....aaa......",
      "..................aaa......",
      "..................aaa......",
      "###################1#######",
      "...........................",
      "................#.....#....",
      ".....AAAAA...#.............",
      ".....AAAAA...#.............",
      ".....AAAAA................."}},
};
const int SIEGE_LAYOUT_COUNT = int(sizeof(SIEGE_LAYOUTS) / sizeof(SIEGE_LAYOUTS[0]));
}  // namespace

// Random wall segments, then keep only the largest connected open region so nobody spawns in a sealed pocket.
void Room::generateMaze() {
    const int n = cols_ * rows_;
    // Cells that must stay open and reachable: team bases and dominator sites (Maze Domination).
    std::vector<uint8_t> keep(size_t(n), 0);
    auto reserve = [&](float x0, float y0, float x1, float y1) {
        int cx0 = std::clamp(int(std::floor(x0 / cell_)), 0, cols_ - 1), cx1 = std::clamp(int(std::floor(x1 / cell_)), 0, cols_ - 1);
        int cy0 = std::clamp(int(std::floor(y0 / cell_)), 0, rows_ - 1), cy1 = std::clamp(int(std::floor(y1 / cell_)), 0, rows_ - 1);
        for (int cy = cy0; cy <= cy1; cy++)
            for (int cx = cx0; cx <= cx1; cx++) keep[size_t(cy * cols_ + cx)] = 1;
    };
    for (const Base& b : bases_) reserve(b.x - 150, b.y - 150, b.x + b.w + 150, b.y + b.h + 150);
    // ...and what each mode sets up: dominators, sanctuaries, Motherships, flags, the hill, Assault's bases.
    // (A portal version keeps the four parts mirror images: what one part keeps clear, they all do.)
    for (const auto& [p, r] : objectiveSpots())
        for (int m = 0; m < (portal ? 4 : 1); m++) {
            const Vec2 q{(m & 1) ? W - p.x : p.x, (m & 2) ? H - p.y : p.y};
            reserve(q.x - r, q.y - r, q.x + r, q.y + r);
        }

    // The wall randomizer: every game rolls one of these layouts, so no two mazes feel the same.
    //   segments = thin wall pieces (how many, as a percentage of the number of cells; shortest and longest piece in cells)
    //   blocks   = solid squares (how many, smallest and largest side in cells)
    struct Style { const char* name; int segPct, lenMin, lenMax, blocks, blockMin, blockMax; };
    static const Style styles[] = {
        {"Classic", 8, 2, 6, 7, 2, 2},    {"Open field", 4, 2, 5, 4, 2, 2},  {"Tight", 10, 2, 5, 5, 2, 2},
        {"Corridors", 3, 6, 11, 2, 2, 2}, {"Blocks", 2, 2, 3, 13, 2, 3},     {"Pillars", 14, 1, 1, 3, 2, 2},
        {"Fortresses", 3, 3, 6, 5, 3, 4}};
    const int styleCount = int(sizeof(styles) / sizeof(styles[0]));
    // Team mazes are mirrored left to right so neither side gets the easier half; free-for-all mazes sometimes are.
    // Where something stands in every corner (four teams, Boss Rush), they are mirrored top to bottom as well.
    // A portal version is four parts that mirror each other: always both ways, then the wall between them.
    const bool mirror = portal || teamCount_ > 0 || rng_.chance(0.3f);
    const bool mirrorY = portal || teamCount_ == 4 || rushMode();

    for (int attempt = 0; attempt < 120; attempt++) {
        const Style& st = styles[rng_.irange(0, styleCount - 1)];  // a layout that cannot be made fair is simply re-rolled
        walls_.assign(n, 0);
        int segs = n * st.segPct / 100;
        for (int s = 0; s < segs; s++) {
            bool horiz = rng_.chance(0.5f);
            int len = rng_.irange(st.lenMin, st.lenMax);
            int x = rng_.irange(0, cols_ - 1), y = rng_.irange(0, rows_ - 1);
            for (int k = 0; k < len; k++) {
                int cx = horiz ? x + k : x, cy = horiz ? y : y + k;
                if (cx < cols_ && cy < rows_) walls_[cy * cols_ + cx] = 1;
            }
        }
        for (int b = 0; b < st.blocks; b++) {
            int size = rng_.irange(st.blockMin, st.blockMax);
            int x = rng_.irange(0, cols_ - size), y = rng_.irange(0, rows_ - size);
            for (int dy = 0; dy < size; dy++)
                for (int dx = 0; dx < size; dx++) walls_[(y + dy) * cols_ + x + dx] = 1;
        }
        if (mirror)
            for (int y = 0; y < rows_; y++)
                for (int x = 0; x < cols_ / 2; x++) walls_[y * cols_ + (cols_ - 1 - x)] = walls_[y * cols_ + x];
        if (mirrorY)
            for (int y = 0; y < rows_ / 2; y++)
                for (int x = 0; x < cols_; x++) walls_[(rows_ - 1 - y) * cols_ + x] = walls_[y * cols_ + x];
        for (int i = 0; i < n; i++)
            if (keep[size_t(i)]) walls_[i] = 0;
        const int mid = cols_ / 2;
        if (portal)
            for (int i = 0; i < cols_; i++) walls_[size_t(mid) * cols_ + i] = walls_[size_t(i) * cols_ + mid] = 1;
        mazeStyle_ = std::string(st.name) + (mirror && mirrorY ? " (mirrored both ways)" : mirror ? " (mirrored)" : "");
        std::vector<int> comp(n, -1);
        int best = -1, bestSize = 0, compCount = 0;
        int qBest[4] = {-1, -1, -1, -1}, qSize[4] = {0, 0, 0, 0};  // portal versions: the biggest region in each part
        for (int start = 0; start < n; start++) {
            if (walls_[start] || comp[start] >= 0) continue;
            int id = compCount++, size = 0;
            std::deque<int> q{start};
            comp[start] = id;
            while (!q.empty()) {
                int c = q.front();
                q.pop_front();
                size++;
                int cx = c % cols_, cy = c / cols_;
                const int nx[4] = {cx + 1, cx - 1, cx, cx}, ny[4] = {cy, cy, cy + 1, cy - 1};
                for (int k = 0; k < 4; k++) {
                    if (nx[k] < 0 || ny[k] < 0 || nx[k] >= cols_ || ny[k] >= rows_) continue;
                    int o = ny[k] * cols_ + nx[k];
                    if (walls_[o] || comp[o] >= 0) continue;
                    comp[o] = id;
                    q.push_back(o);
                }
            }
            if (size > bestSize) { bestSize = size; best = id; }
            const int part = (start % cols_ > mid ? 1 : 0) + (start / cols_ > mid ? 2 : 0);
            if (size > qSize[part]) { qSize[part] = size; qBest[part] = id; }
        }
        // Every base and dominator must be in the one big open region (in a portal version: in its
        // part's big region, for the parts only meet through wormholes).
        auto mainRegion = [&](int c) {
            if (!portal) return comp[c] == best;
            const int q = (c % cols_ > mid ? 1 : 0) + (c / cols_ > mid ? 2 : 0);
            return comp[c] == qBest[q];
        };
        bool reachable = true;
        for (int i = 0; i < n; i++)
            if (keep[size_t(i)] && !walls_[i] && !mainRegion(i)) reachable = false;
        int kept = 0;
        for (int i = 0; i < n; i++) {
            if (!walls_[i] && !mainRegion(i)) walls_[i] = 1;
            kept += walls_[i] ? 0 : 1;
        }
        if (reachable && kept >= n * 50 / 100) return;
    }
    walls_.assign(n, 0);  // could not make a fair maze: play this round without walls
    mazeStyle_ = "No walls";
    if (portal) portalWalls();  // (but a portal version still has its four parts)
}

// Siege: read one of the hand-drawn layouts (SIEGE_LAYOUTS at the top of this file) into the wall
// grid, the bases, the dominator sites and the spawn cells, and number the zones of the route.
void Room::generateSiegeMap() {
    const SiegeLayout& lay = SIEGE_LAYOUTS[size_t(rng_.irange(0, SIEGE_LAYOUT_COUNT - 1))];
    const int n = cols_ * rows_;
    mazeStyle_ = lay.name;
    walls_.assign(size_t(n), 0);
    siegeZone_.assign(size_t(n), 255);
    std::vector<int> gates(9, -1), marks[2];  // marks: the cells each team respawns in away from its base
    int citadel = -1, start = -1;             // start: a cell of the attackers' base, where the route begins
    float box[2][4] = {{1e9f, 1e9f, -1e9f, -1e9f}, {1e9f, 1e9f, -1e9f, -1e9f}};  // each base: left, top, right, bottom
    if (int(lay.rows.size()) != rows_) std::fprintf(stderr, "room: Siege layout '%s' has %zu rows, the grid has %d\n", lay.name, lay.rows.size(), rows_);
    for (int cy = 0; cy < rows_; cy++) {
        const char* row = cy < int(lay.rows.size()) ? lay.rows[size_t(cy)] : "";
        const int len = int(std::strlen(row));
        if (len != cols_) std::fprintf(stderr, "room: Siege layout '%s', row %d is %d cells wide, the grid is %d\n", lay.name, cy, len, cols_);
        for (int cx = 0; cx < cols_; cx++) {
            const char ch = cx < len ? row[cx] : '.';
            const int c = cy * cols_ + cx;
            if (ch == '#') walls_[size_t(c)] = 1;
            else if (ch >= '1' && ch <= '9') gates[size_t(ch - '1')] = c;
            else if (ch == 'C') citadel = c;
            else if (ch == 'a' || ch == 'd') marks[ch == 'a' ? 0 : 1].push_back(c);
            else if (ch == 'A' || ch == 'D') {
                if (ch == 'A' && start < 0) start = c;
                float* b = box[ch == 'A' ? 0 : 1];
                b[0] = std::min(b[0], cx * cell_);
                b[1] = std::min(b[1], cy * cell_);
                b[2] = std::max(b[2], (cx + 1) * cell_);
                b[3] = std::max(b[3], (cy + 1) * cell_);
            }
        }
    }
    auto centre = [&](int c) { return Vec2{(c % cols_ + 0.5f) * cell_, (c / cols_ + 0.5f) * cell_}; };
    for (int g : gates) {
        if (g < 0) break;
        siegeGateCells_.push_back(g);
        siegeSpots_.push_back(centre(g));
        siegeZone_[size_t(g)] = uint8_t(siegeGateCells_.size());  // the gap itself counts as the far side
    }
    if (citadel < 0 || start < 0 || box[1][0] > box[1][2]) {
        std::fprintf(stderr, "room: Siege layout '%s' needs a Citadel (C) and both bases (A and D)\n", lay.name);
        if (citadel < 0) citadel = cols_ / 2;
        if (start < 0) start = n - 1 - cols_ / 2;
    }
    siegeSpots_.push_back(centre(citadel));
    for (int team = 0; team < 2; team++)
        if (box[team][0] <= box[team][2]) bases_.push_back({box[team][0], box[team][1], box[team][2] - box[team][0], box[team][3] - box[team][1], team});

    // Zones: zone 0 is everything the attackers can reach without passing a gate, zone 1 what the
    // first gate opens, and so on. The last zone holds the Citadel.
    auto flood = [&](int from, uint8_t zone) {
        std::vector<int> q{from};
        siegeZone_[size_t(from)] = zone;
        for (size_t head = 0; head < q.size(); head++) {
            const int c = q[head], cx = c % cols_, cy = c / cols_;
            const int nx[4] = {cx + 1, cx - 1, cx, cx}, ny[4] = {cy, cy, cy + 1, cy - 1};
            for (int k = 0; k < 4; k++) {
                if (nx[k] < 0 || ny[k] < 0 || nx[k] >= cols_ || ny[k] >= rows_) continue;
                const int o = ny[k] * cols_ + nx[k];
                if (walls_[size_t(o)] || siegeZone_[size_t(o)] != 255) continue;
                siegeZone_[size_t(o)] = zone;
                q.push_back(o);
            }
        }
    };
    flood(start, 0);
    for (size_t g = 0; g < siegeGateCells_.size(); g++) {
        const int c = siegeGateCells_[g], cx = c % cols_, cy = c / cols_;
        const int nx[4] = {cx + 1, cx - 1, cx, cx}, ny[4] = {cy, cy, cy + 1, cy - 1};
        bool opened = false;
        for (int k = 0; k < 4; k++) {
            if (nx[k] < 0 || ny[k] < 0 || nx[k] >= cols_ || ny[k] >= rows_) continue;
            const int o = ny[k] * cols_ + nx[k];
            if (walls_[size_t(o)] || siegeZone_[size_t(o)] != 255) continue;
            flood(o, uint8_t(g + 1));
            opened = true;
        }
        if (!opened) std::fprintf(stderr, "room: Siege layout '%s', gate %zu leads nowhere new\n", lay.name, g + 1);
    }
    for (int team = 0; team < 2; team++) {
        siegeSpawn_[team].assign(siegeGateCells_.size() + 1, {});
        for (int c : marks[team])
            if (siegeZone_[size_t(c)] < siegeSpawn_[team].size()) siegeSpawn_[team][siegeZone_[size_t(c)]].push_back(c);
    }
}

int Room::siegeZoneAt(Vec2 p) const {
    if (siegeZone_.empty() || p.x < 0 || p.y < 0 || p.x >= W || p.y >= H) return -1;
    const int c = std::clamp(int(p.y / cell_), 0, rows_ - 1) * cols_ + std::clamp(int(p.x / cell_), 0, cols_ - 1);
    return siegeZone_[size_t(c)] == 255 ? -1 : siegeZone_[size_t(c)];
}

// Siege spawns follow the front. The attackers come back in the zone behind the last gate they
// took (in their base before that). The defenders come back one zone behind the gate under
// attack, at the far end of that zone from the gate, and in their base once the Citadel is exposed.
Vec2 Room::siegeSpawnPoint(int team) {
    const int zones = int(siegeSpawn_[team].size());
    const int zone = team == 0 ? siegeTaken_ : siegeTaken_ + 1;  // (for the defenders, past the last zone = the Citadel is exposed)
    if (zone < 0 || zone >= zones || siegeSpawn_[team][size_t(zone)].empty()) {
        for (const Base& b : bases_)
            if (b.team == team) return {rng_.range(b.x + 50, b.x + b.w - 50), rng_.range(b.y + 50, b.y + b.h - 50)};
        return {W / 2, H / 2};
    }
    const std::vector<int>& cells = siegeSpawn_[team][size_t(zone)];
    const int c = cells[size_t(rng_.irange(0, int(cells.size()) - 1))];
    return {(c % cols_) * cell_ + rng_.range(50, cell_ - 50), (c / cols_) * cell_ + rng_.range(50, cell_ - 50)};
}

// Where the four dominators stand. In a maze they sit in the middle of a cell.
Vec2 Room::domSpot(int i) const {
    const float fx[4] = {0.32f, 0.68f, 0.32f, 0.68f}, fy[4] = {0.32f, 0.32f, 0.68f, 0.68f};
    Vec2 p{W * fx[i], H * fy[i]};
    if (cols_) {
        p.x = (std::floor(p.x / cell_) + 0.5f) * cell_;
        p.y = (std::floor(p.y / cell_) + 0.5f) * cell_;
    }
    return p;
}

// Where each mode's fixed pieces stand, and how much room each needs. A maze keeps these clear of
// walls (and in one connected open region); wormholes keep their distance from them.
std::vector<std::pair<Vec2, float>> Room::objectiveSpots() const {
    std::vector<std::pair<Vec2, float>> out;
    if (domMode())
        for (int i = 0; i < 4; i++) out.push_back({domSpot(i), 330});
    if (rushMode())
        for (int i = 0; i < 4; i++) out.push_back({sanctSpot(i), 330});
    if (mode == M_MOTHER)
        for (int t = 0; t < 2; t++) out.push_back({motherSpot(t), 460});
    if (mode == M_CTF)
        for (int t = 0; t < 2; t++) out.push_back({flagHome(t), 300});
    if (mode == M_KOTH) {
        if (portal) for (int q = 0; q < 4; q++) out.push_back({hillSpot(q), KOTH_RADIUS + 120});  // (the hill moves between the four parts)
        else out.push_back({hill_, KOTH_RADIUS + 120});
    }
    if (mode == M_ASSAULT) {
        for (Vec2 p : assaultDomSpots_) out.push_back({p, 260});
        for (Vec2 p : assaultSanctSpots_) out.push_back({p, 500});
    }
    return out;
}

// Portal versions: the hill stands in the middle of one of the four parts at a time.
Vec2 Room::hillSpot(int q) const {
    const float half = (PORTAL_CELLS / 2) * PORTAL_CELL;  // one part, wall excluded
    Vec2 p{half / 2, half / 2};
    if (q & 1) p.x = W - p.x;
    if (q & 2) p.y = H - p.y;
    return p;
}

int Room::quadrantOf(Vec2 p) const {
    if (!portal) return 0;
    const float lo = (PORTAL_CELLS / 2) * PORTAL_CELL, hi = lo + PORTAL_CELL;  // the wall between the parts
    if ((p.x >= lo && p.x < hi) || (p.y >= lo && p.y < hi)) return -1;
    return (p.x >= hi ? 1 : 0) + (p.y >= hi ? 2 : 0);
}

// The wall between the four parts: the middle row and the middle column, edge to edge.
void Room::portalWalls() {
    walls_.assign(size_t(cols_) * rows_, 0);
    const int mid = cols_ / 2;
    for (int i = 0; i < cols_; i++) {
        walls_[size_t(mid) * cols_ + i] = 1;
        walls_[size_t(i) * cols_ + mid] = 1;
    }
    mazeStyle_ = "Four parts";
}

Vec2 Room::sanctSpot(int i) const {
    const float fx[4] = {0.38f, 0.62f, 0.38f, 0.62f}, fy[4] = {0.38f, 0.38f, 0.62f, 0.62f};
    return {W * fx[i & 3], H * fy[i & 3]};
}
// (Portal versions: the middle row is the wall, so each team's Mothership and flag are in a part of
// their own: Blue's top left, Green's bottom right, mirror images of each other.)
Vec2 Room::motherSpot(int team) const {
    if (portal) return team ? Vec2{W * 0.78f, H * 0.75f} : Vec2{W * 0.22f, H * 0.25f};
    return {W * (team ? 0.84f : 0.16f), H / 2};
}
Vec2 Room::flagHome(int team) const {
    if (portal) return team ? Vec2{W * 0.8f, H * 0.75f} : Vec2{W * 0.2f, H * 0.25f};
    return {W * (team ? 0.8f : 0.2f), H / 2};
}

void Room::setupTeams() {
    if (noBases_) return;  // Tag and Mothership: teams without a base
    if (mode == M_SIEGE || mode == M_ASSAULT) return;  // Siege and Assault: the layout says where the bases are
    if (teamCount_ == 2) {
        float bw = W * 0.11f, bh = H * 0.3f;
        bases_.push_back({0, (H - bh) / 2, bw, bh, 0});
        bases_.push_back({W - bw, (H - bh) / 2, bw, bh, 1});
    } else if (teamCount_ == 4 || rushMode()) {  // a base in every corner; in Boss Rush all four are the bosses' (see spawnWave)
        float s = W * 0.14f;
        bases_.push_back({0, 0, s, s, rushMode() ? TEAM_BOSS : 0});
        bases_.push_back({W - s, H - s, s, s, rushMode() ? TEAM_BOSS : 1});
        bases_.push_back({W - s, 0, s, s, rushMode() ? TEAM_BOSS : 2});
        bases_.push_back({0, H - s, s, s, rushMode() ? TEAM_BOSS : 3});
    }
}

void Room::setupDominators() {
    const char* types[4] = {"Destroyer Dominator", "Gunner Dominator", "Trapper Dominator", "Bastion Dominator"};
    int shift = rng_.irange(0, 3);
    for (int i = 0; i < 4; i++) {
        // Until a team captures it, a dominator is on Team Polygon: it shoots tanks, never shapes or bosses.
        Entity* e = spawnNpc(types[(i + shift) % 4], R_DOM, TEAM_FOOD, C_NEUTRAL, domSpot(i), 62, 1800);
        e->tank->dom = i;
        e->tank->name = "Dominator";
        doms_.push_back({e->pos, e->id});
    }
}

// Every base gets invulnerable protectors: a team's chase intruders away with drone swarms, the bosses' (Boss Rush) shoot them.
void Room::setupProtectors() {
    for (Base& b : bases_) {
        // A tall base (2 Teams) has two protectors, a quarter of the way in from each end; any other has one in the middle.
        const bool tall = b.h > b.w * 1.6f, wide = b.w > b.h * 3;  // (a long strip along an edge, as Assault's: three)
        const int count = wide ? 3 : tall ? 2 : 1;
        for (int i = 0; i < count; i++) {
            const Vec2 p = wide ? Vec2{b.x + b.w * (i + 0.5f) / 3, b.y + b.h / 2} : Vec2{b.x + b.w / 2, b.y + b.h * (tall ? 0.25f + 0.5f * i : 0.5f)};
            const bool boss = b.team == TEAM_BOSS;  // Boss Rush: an Anti-Tank Machine Gun guards each corner where the bosses arrive
            Entity* e = spawnNpc(boss ? "Anti-Tank Machine Gun" : "Base Protector", R_PROTECTOR, b.team, boss ? uint8_t(C_ELITE) : teamColor(b.team), p, 46, 1);
            e->tank->invincible = true;
            e->angle = rng_.range(0, TAU);
            // How far its turrets reach from the middle of the base. The clients shade that ground, and the bots keep off it.
            const TankDef& d = TANKS[size_t(e->tank->def)];
            if (boss && !d.turrets.empty()) b.reach = d.turrets[0].range * d.fov + d.turrets[0].dist * e->size;
        }
    }
}

bool Room::wallAt(int cx, int cy) const {
    if (!cols_ || cx < 0 || cy < 0 || cx >= cols_ || cy >= rows_) return false;
    return walls_[size_t(cy) * cols_ + cx] != 0;
}

bool Room::openSpot(Vec2 p, float r) const {
    if (p.x < r || p.y < r || p.x > W - r || p.y > H - r) return false;
    if (!cols_) return true;
    int x0 = int(std::floor((p.x - r) / cell_)), x1 = int(std::floor((p.x + r) / cell_));
    int y0 = int(std::floor((p.y - r) / cell_)), y1 = int(std::floor((p.y + r) / cell_));
    for (int cy = y0; cy <= y1; cy++)
        for (int cx = x0; cx <= x1; cx++)
            if (wallAt(cx, cy)) return false;
    return true;
}

int Room::smallestTeam() const {
    if (!teamCount_) return -1;
    if (mode == M_TAG) {  // the smallest team that is still in the game (a team that has lost everyone is out)
        std::vector<int> n = teamMembers();
        int best = -1;
        for (int i = 0; i < teamCount_; i++) {
            if (tagSeen_[i] && n[size_t(i)] == 0) continue;
            if (best < 0 || n[size_t(i)] < n[size_t(best)]) best = i;
        }
        return std::max(best, 0);
    }
    std::vector<int> n(teamCount_, 0);
    for (const BotSlot& b : bots_)
        if (b.ent && b.team >= 0 && b.team < teamCount_) n[b.team]++;
    for (const Client* c : clients)
        if (c->played && c->team >= 0 && c->team < teamCount_) n[c->team]++;
    for (const Held& h : held_)  // a tank waiting for its player still counts
        if (h.tank && h.team >= 0 && h.team < teamCount_) n[h.team]++;
    if (mode == M_ASSAULT) return n[0] * 2 <= n[1] * 3 ? 0 : 1;  // the attackers outnumber the defenders, about three to two, as in arras
    int best = 0;
    for (int i = 1; i < teamCount_; i++)
        if (n[i] < n[best]) best = i;
    return best;
}

// Portal versions: bosses, and the drones they send out, are not held in a part. They pass the wall
// between the parts (the middle row and column of the map) as if it were not there; the maze walls,
// the bases and everything else treat them as before, and what they fire still stops at the wall.
bool Room::crossesParts(const Entity& e) const {
    if (!portal) return false;
    if (e.kind == K_TANK) return e.tank && e.tank->role == R_BOSS;
    if (e.kind != K_DRONE) return false;
    const Entity* o = get(e.owner);
    return o && o->tank && o->tank->role == R_BOSS;
}

// The nearest place outside the walls for something of this size (as far as a cell has room for it).
Vec2 Room::nearestOpen(Vec2 p, float size, int team) const {
    const float in = std::min(size, cell_ * 0.5f);
    Vec2 best = p;
    float bestD = 1e30f;
    for (int cy = 0; cy < rows_; cy++)
        for (int cx = 0; cx < cols_; cx++) {
            if (wallAt(cx, cy) || doorShut(cx, cy, team)) continue;
            const Vec2 q{clampf(p.x, cx * cell_ + in, (cx + 1) * cell_ - in), clampf(p.y, cy * cell_ + in, (cy + 1) * cell_ - in)};
            if (q.x > W || q.y > H) continue;  // (the last column of a grid laid over an open map can stick out)
            const float d = (q - p).len2();
            if (d < bestD) { bestD = d; best = q; }
        }
    return best;
}

// Push a circle out of any wall cells it overlaps. Returns true if it touched a wall.
bool Room::resolveWalls(Entity& e) {
    bool touched = false;
    const Vec2 was = e.pos;
    const bool cross = crossesParts(e);
    const int mid = cols_ / 2;
    int x0 = int(std::floor((e.pos.x - e.size) / cell_)), x1 = int(std::floor((e.pos.x + e.size) / cell_));
    int y0 = int(std::floor((e.pos.y - e.size) / cell_)), y1 = int(std::floor((e.pos.y + e.size) / cell_));
    for (int cy = y0; cy <= y1; cy++)
        for (int cx = x0; cx <= x1; cx++) {
            if (!wallAt(cx, cy) && !doorShut(cx, cy, e.team)) continue;  // (Assault: a shut door is a wall to Blue)
            if (cross && (cx == mid || cy == mid)) continue;              // (the wall between the parts: see crossesParts)
            float rx = cx * cell_, ry = cy * cell_;
            float nx = clampf(e.pos.x, rx, rx + cell_), ny = clampf(e.pos.y, ry, ry + cell_);
            float dx = e.pos.x - nx, dy = e.pos.y - ny;
            float d2 = dx * dx + dy * dy;
            if (d2 >= e.size * e.size) continue;
            touched = true;
            if (d2 > 1e-4f) {
                float d = std::sqrt(d2);
                Vec2 n{dx / d, dy / d};
                e.pos += n * (e.size - d);
                float vn = e.vel.x * n.x + e.vel.y * n.y;
                if (vn < 0) e.vel -= n * vn;
            } else {
                // Centre is inside the wall: leave through the nearest side that opens onto free space. (Past the
                // edge of the map is not free space: what went out there was held outside by this very wall.)
                if (e.kind == K_BULLET) return true;  // (it is gone anyway: Room::integrate)
                float best = 1e9f;
                Vec2 out{0, 0};
                const float dist[4] = {e.pos.x - rx, rx + cell_ - e.pos.x, e.pos.y - ry, ry + cell_ - e.pos.y};
                const Vec2 dir[4] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
                const int ox[4] = {-1, 1, 0, 0}, oy[4] = {0, 0, -1, 1};
                for (int k = 0; k < 4; k++) {
                    const int sx = cx + ox[k], sy = cy + oy[k];
                    if (sx < 0 || sy < 0 || sx >= cols_ || sy >= rows_ || wallAt(sx, sy) || doorShut(sx, sy, e.team)) continue;
                    if (dist[k] < best) { best = dist[k]; out = dir[k] * (dist[k] + e.size); }
                }
                if (best < 1e8f) e.pos += out;
                else e.pos = nearestOpen(e.pos, e.size, e.team);  // walls all round (built there with the wall tool)
                e.vel = {0, 0};
            }
        }
    if (touched && e.kind != K_BULLET) {  // a wall never pushes anything off the map
        e.pos.x = clampf(e.pos.x, 0, W);
        e.pos.y = clampf(e.pos.y, 0, H);
    }
    // A tank wider than the corridor (the size tool), or a polygon as wide, is pushed from both sides, and one push may put it into the wall
    // across: then it stays where it was.
    auto inWall = [&](Vec2 p) { return wallAt(int(p.x / cell_), int(p.y / cell_)) || doorShut(int(p.x / cell_), int(p.y / cell_), e.team); };
    if (touched && (e.kind == K_TANK || e.kind == K_FOOD) && !cross && inWall(e.pos)) {
        e.pos = inWall(was) ? nearestOpen(was, e.size, e.team) : was;
        e.vel = {0, 0};
    }
    return touched;
}

// Is the straight line between two points free of maze walls, for something of this team? (Assault: a shut door is a wall to Blue.)
bool Room::los(Vec2 a, Vec2 b, int team) const {
    if (!cols_) return true;
    Vec2 d = b - a;
    int n = int(d.len() / (cell_ * 0.2f)) + 1;
    for (int i = 0; i <= n; i++) {
        Vec2 p = a + d * (float(i) / n);
        const int cx = int(std::floor(p.x / cell_)), cy = int(std::floor(p.y / cell_));
        if (wallAt(cx, cy) || doorShut(cx, cy, team)) return false;
    }
    return true;
}
