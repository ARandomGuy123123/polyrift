// Bosses: the ones that visit every arena, and Boss Rush / Endless Boss Rush (sanctuaries, waves,
// victory and defeat).
#include "room.hpp"
#include "room_internal.hpp"

#include <cstdio>
#include <initializer_list>
#include <iterator>

// Boss Rush: four sanctuaries around the middle of the map. Everyone is on one team, spawns beside a
// sanctuary and loses the game when the last one falls.
void Room::setupSanctuaries() {
    sancts_.clear();
    for (int i = 0; i < 4; i++) {
        Entity* e = spawnNpc("Sanctuary", R_SANCT, 0, teamColor(0), sanctSpot(i), 62, 6000);
        e->damage = 6;
        sancts_.push_back({e->pos, e->id});
    }
}

// A sanctuary is never removed. When it is destroyed it turns yellow and stops working; the players
// get it back by destroying the yellow one, like capturing a dominator.
bool Room::sanctuaryHeld(const Dom& d) const {
    Entity* e = get(d.ent);
    return e && e->team == 0;
}

int Room::sanctuariesAlive() const {
    int n = 0;
    for (const Dom& d : sancts_)
        if (sanctuaryHeld(d)) n++;
    return n;
}

namespace {
const int BOSS_REGULAR = 11;  // the first eleven visit every arena

const BossKind& bossKind(const char* name) {
    for (const BossKind& k : BOSS_KINDS)
        if (std::string(k.name) == name) return k;
    std::fprintf(stderr, "room: unknown boss '%s'\n", name);
    return BOSS_KINDS[0];
}

const char* const ELITES[] = {"Elite Destroyer", "Elite Gunner", "Elite Sprayer", "Elite Battleship",
                              "Elite Spawner", "Elite Trap Guard", "Elite Spinner"};
// The first twenty waves of Endless deal three celestials and three terrestrials a game from pools of ten. The
// celestials: these seven always, and three of the other twenty-six, different every game. (Boss Rush draws from all of them.)
const char* const CELESTIALS[] = {"Paladin", "Freyja", "Zaphkiel", "Theia", "Nyx", "Rime Sovereign", "Cinder Tyrant"};
const char* const MORE_CELESTIALS[] = {"Atlas", "Rhea", "Hyperion", "Aether", "Styx", "Eros", "Tethys", "Iapetus", "Apollo",
                                       "Hera", "Sif", "Freyr", "Tyr", "Hjordis", "Vor", "Alcis", "Baldr", "Dellingr",
                                       "Ullr", "Isis", "Nephthys", "Osiris", "Horus", "Anubis", "Khonsu", "Ptah"};
const int CEL_EXTRA = 3;
const char* const TERRESTRIALS[] = {"Ares", "Gersemi", "Ezekiel", "Selene", "Eris", "Tellus", "Demeter", "Geb", "Tempest Core", "Miasma Warden"};
const char* const ROGUE_CELESTIALS[] = {"Julius", "Genghis", "Napoleon"};
const char* const ETERNALS[] = {"Kronos", "Amun", "Odin", "Ragnarok"};  // (Ragnarok last: Endless keeps it for wave 20)
// The nest's guards and Boss Rush's first wave.
const char* const SENTRIES[] = {"Sentry", "Swarm Sentry", "Gun Sentinel", "Swarm Sentinel", "Trap Sentinel", "Minigun Sentinel",
                                "Crossbow Sentinel", "Missile Sentinel"};
const int SENTRY_KINDS = int(sizeof(SENTRIES) / sizeof(SENTRIES[0]));
const int BOSS_COUNT = int(sizeof(BOSS_KINDS) / sizeof(BOSS_KINDS[0]));

using Names = std::vector<const char*>;
template <size_t N> void append(Names& to, const char* const (&from)[N]) { to.insert(to.end(), from, from + N); }

// The lesser bosses that may come in wave w: elites at first, then the strange ones, the mysticals and the
// nesters, and the Delta elites and the Legions late.
Names lesserBosses(int w) {
    Names pool(std::begin(ELITES), std::end(ELITES));
    if (w >= 3) pool.insert(pool.end(), {"Elite Skimmer", "Summoner", "Nest Keeper", "Rogue Palisade"});
    if (w >= 6) pool.insert(pool.end(), {"Sorcerer", "Enchantress", "Exorcistor", "Nest Warden"});
    if (w >= 6) pool.insert(pool.end(), {"Witch", "Shaman", "Preacher", "Herbalist", "Sangoma", "Blight Matriarch", "Vesper Leech"});
    if (w >= 9) pool.insert(pool.end(), {"Nest Guardian", "Rogue Armada", "Nest Champion", "Nest Curator", "Nest Deacon", "Ravager", "Devastator", "Mega Crasher"});
    if (w >= 11)
        pool.insert(pool.end(), {"Delta Destroyer", "Delta Gunner", "Delta Sprayer", "Delta Battleship", "Delta Crasher",
                                 "Destroyer Legion", "Gunner Legion", "Sprayer Legion", "Spawner Legion", "Battleship Legion"});
    return pool;
}
// The Polygon Kings of one tier (one for every polygon).
Names kingsOf(int tier) {
    Names out;
    for (const BossKind& k : BOSS_KINDS)
        if (k.king == tier) out.push_back(k.name);
    return out;
}
// The waves in which each tier of king may come among the lesser bosses.
const int KING_WAVES[KING_TIERS][2] = {{1, 8}, {4, 12}, {8, 16}, {12, 20}, {16, 20}};
bool kingWave(int tier, int w) { return w >= KING_WAVES[tier - 1][0] && w <= KING_WAVES[tier - 1][1]; }

// One special boss comes at a random moment in each of these stretches (the last is always wave 20).
const int RUSH_SPECIALS[][2] = {{5, 6}, {7, 9}, {10, 11}, {12, 13}, {14, 15}, {16, 17}, {18, 19}, {20, 20}};
const float RUSH_SECOND_SPECIAL = 0.35f;  // chance that a second one comes with it from wave 12 on (two are the most)
// What kinds of special there are, and from which wave each may come. A kind is rolled first, then one of its
// bosses that has not been in this game yet: the thirty-three celestials do not crowd the others out.
struct SpecialKind { const char* what; int from; Names bosses; };
std::vector<SpecialKind> specialKinds() {
    std::vector<SpecialKind> out = {{"A TERRESTRIAL APPROACHES", 5, {}}, {"A CELESTIAL APPROACHES", 7, {}},
                                    {"THE LEGION MARCHES", 12, {"Legionary Crasher"}}, {"A ROGUE CELESTIAL APPROACHES", 12, {}}, {"AN ETERNAL AWAKENS", 18, {}}};
    append(out[0].bosses, TERRESTRIALS);
    append(out[1].bosses, CELESTIALS);
    append(out[1].bosses, MORE_CELESTIALS);
    append(out[3].bosses, ROGUE_CELESTIALS);
    append(out[4].bosses, ETERNALS);
    return out;
}
// The share of its full health a special boss arrives with. Terrestrials come a little weakened, and so does the
// Legionary Crasher, which carries the weapons of a whole army; an eternal before the last wave comes just before the
// big one, so it has about half; the final boss is at full strength.
float specialHealth(const char* kind, int w) {
    auto in = [&](const auto& list) { return std::any_of(std::begin(list), std::end(list), [&](const char* n) { return std::string(n) == kind; }); };
    if (in(ETERNALS)) return w < RUSH_WAVES ? 0.55f : 1.f;
    if (in(TERRESTRIALS)) return 0.85f;
    return std::string(kind) == "Legionary Crasher" ? 0.7f : 1.f;
}

// Names for the bosses that have no name of their own (elites, nesters, mysticals, rogues).
const char* const BOSS_NAMES[] = {
    "Vexa", "Torrin", "Oberon", "Maelis", "Karn", "Isolde", "Brakka", "Zuri", "Halvard", "Nyssa", "Corvin", "Thessaly",
    "Garrick", "Orla", "Dravik", "Seraphine", "Ulric", "Petra", "Mordan", "Lysa", "Fenwick", "Astrid", "Borin", "Calla",
    "Dunstan", "Elara", "Hesper", "Ivo", "Junia", "Lorcan", "Mirela", "Nadir", "Odalys", "Phaedra", "Roan", "Sunniva"};
const int BOSS_NAME_COUNT = int(sizeof(BOSS_NAMES) / sizeof(BOSS_NAMES[0]));
}  // namespace

// "Vexa the Elite Gunner" for a boss with a name of its own, otherwise just "Paladin" (or "Shiny Sentry").
std::string Room::bossLabel(const Entity& e) const {
    const std::string& cls = TANKS[e.tank->def].name;
    const std::string& n = e.tank->name;
    if (n.size() > cls.size() && n.compare(n.size() - cls.size(), cls.size(), cls) == 0) return n;  // "Shiny Sentry"
    if (n.compare(0, cls.size() + 2, cls + " #") == 0) return n;                                    // "Paladin #2"
    return n == cls ? cls : n + " the " + cls;
}

// Now and then a Sentry is shiny: green, three times as tough and worth ten times as much. The odds
// follow --mutations like the shiny polygons' (1 in 50 at the default of 100; none at 0).
void Room::shinySentry(Entity& e) {
    if (mutationScale <= 0 || !rng_.chance(float(std::min(1.0, mutationScale / 5000.0)))) return;
    e.color = C_SHINY;
    e.maxHp *= 3;
    e.hp = e.maxHp;
    e.xp *= 10;
    e.tank->name = "Shiny " + TANKS[e.tank->def].name;
    statShinySentries++;
}

Entity* Room::makeBoss(const char* kind, Vec2 pos, float hpScale) {
    const BossKind& k = bossKind(kind);
    Entity* e = spawnNpc(k.name, R_BOSS, TEAM_BOSS, k.color, pos, k.size, k.hp * hpScale);
    e->damage = k.body;
    e->projDamage = 5;
    e->mass = k.size * k.size * 5;
    e->pushf = 0.2f;
    e->damp = 0.9f;
    // Shared out by damage when it dies: as much more (or less) as its health. (The top is only there for the integer.)
    e->xp = int(std::min(2e8, double(k.reward) * std::max(hpScale, 0.3f)));
    e->tank->accel = k.accel;
    e->tank->ai.offset = rng_.irange(0, 63);
    // Maze versions of Boss Rush: a celestial is wider than a corridor, so the bosses of the waves
    // float over the walls on their way to the sanctuaries. What they fire does not.
    if (rushMode() && cols_ && !TANKS[size_t(e->tank->def)].minor) e->ghost = true;  // (a Sentry fits a corridor)
    auto taken = [&](const std::string& n) {  // is another boss in the arena using this name?
        for (const std::vector<Entity*>* list : {&ents, &pending_})
            for (const Entity* o : *list)
                if (o != e && !o->dead && o->kind == K_TANK && o->tank->role == R_BOSS && o->tank->name == n) return true;
        return false;
    };
    if (k.named) {
        for (int tries = 0; tries < 8; tries++) {
            e->tank->name = BOSS_NAMES[rng_.irange(0, BOSS_NAME_COUNT - 1)];
            if (!taken(e->tank->name)) break;
        }
    } else {  // two of a kind at once: "Paladin" and "Paladin #2"
        for (int no = 2; taken(e->tank->name); no++) e->tank->name = std::string(k.name) + " #" + std::to_string(no);
    }
    if (!TANKS[size_t(e->tank->def)].minor) statBosses++;
    return e;
}

// FFA's pentagon nest keeps a couple of Sentries on guard (Room::manageFood). They are minor bosses:
// no announcement, and the reward is small.
void Room::spawnSentry() {
    nestSentries_.erase(std::remove_if(nestSentries_.begin(), nestSentries_.end(), [&](uint32_t id) { return get(id) == nullptr; }), nestSentries_.end());
    if (nestSentries_.size() >= 2) return;
    // two in three are the small kinds
    const char* kind = rng_.chance(0.67f) ? SENTRIES[rng_.irange(0, 1)] : SENTRIES[rng_.irange(2, SENTRY_KINDS - 1)];
    for (int tries = 0; tries < 12; tries++) {
        Vec2 p = Vec2{W / 2, H / 2} + fromAngle(rng_.range(0, TAU), std::sqrt(rng_.uni()) * W * 0.09f);
        if (!openSpot(p, 50)) continue;
        bool near = false;
        for (Entity* e : ents)
            if (!e->dead && e->kind == K_TANK && e->tank->role == R_PLAYER && (e->pos - p).len2() < 500 * 500) near = true;
        if (near) continue;  // never on top of somebody
        Entity* sen = makeBoss(kind, p, 1);
        shinySentry(*sen);
        nestSentries_.push_back(sen->id);
        statSentries++;
        return;
    }
}

void Room::spawnBoss() {
    // Arrive somewhere open, away from bases and dominators and as far from the tanks as possible.
    Vec2 best{W / 2, H / 2};
    float bestD = -1;
    for (int i = 0; i < 24; i++) {
        Vec2 p = randomOpenPoint(110);
        bool bad = false;
        for (const Base& b : bases_)
            if (p.x > b.x - 700 && p.x < b.x + b.w + 700 && p.y > b.y - 700 && p.y < b.y + b.h + 700) bad = true;
        for (const Dom& d : doms_)
            if ((d.pos - p).len2() < 500 * 500) bad = true;
        if (bad) continue;
        float d = 1e12f;
        for (Entity* e : ents)
            if (!e->dead && e->kind == K_TANK) d = std::min(d, (e->pos - p).len2());
        if (d > bestD) { bestD = d; best = p; }
    }
    int count = std::clamp(nextBossCount_, 1, 3);
    nextBossCount_ = 1;
    std::string who;
    for (int i = 0; i < count; i++) {
        if (bossBag_.empty()) {  // every boss turns up once before any of them comes back
            for (int k = 0; k < BOSS_REGULAR; k++) bossBag_.push_back(k);
            for (int k = BOSS_REGULAR - 1; k > 0; k--) std::swap(bossBag_[size_t(k)], bossBag_[size_t(rng_.irange(0, k))]);
        }
        const BossKind& kind = BOSS_KINDS[bossBag_.back()];
        bossBag_.pop_back();
        Vec2 p = best;
        for (int tries = 0; i > 0 && tries < 12; tries++) {  // companions arrive beside the first
            Vec2 q = best + fromAngle(rng_.range(0, TAU), rng_.range(260, 420));
            if (openSpot(q, kind.size + 20)) { p = q; break; }
        }
        Entity* e = makeBoss(kind.name, p, 1);
        bossEnts_.push_back(e->id);
        who += std::string(i == 0 ? "" : i + 1 == count ? " and " : ", ") + bossLabel(*e);
    }
    if (count > 1) statGroups++;
    bossSpawnTick_ = tickNo;
    sendMsg(nullptr, who + (count > 1 ? " have arrived! Destroy them for a huge reward." : " has arrived! Destroy it for a huge reward."));
}

// Boss Rush: 20 waves. Clearing a wave starts the next one; clearing the last wins the game.
// Losing every sanctuary loses it. Either way the arena closes and a new game begins.
void Room::rushLogic() {
    waveBosses_.erase(std::remove_if(waveBosses_.begin(), waveBosses_.end(), [&](uint32_t id) { return get(id) == nullptr; }),
                      waveBosses_.end());
    if (closeAt_ >= 0) return;  // the result has been announced
    // Losing: every sanctuary yellow for 30 seconds in a row. Nobody can respawn during that time,
    // so the tanks still alive have to win one back.
    if (sanctuariesAlive() == 0) {
        if (allLostTick_ < 0) {
            allLostTick_ = tickNo;
            sendBanner("ALL SANCTUARIES LOST", "Restore one within 30 seconds or the game is lost. Nobody can respawn until then.", C_NEUTRAL);
        } else if (tickNo - allLostTick_ >= 30 * TICK_RATE) {
            if (mode == M_ENDLESS) {  // Endless has no victory: how far the players got is the result
                // A wave whose bosses are all gone is cleared, even if the next one has not come yet
                // (lost between waves). The record is kept here too: nothing else runs once the game is lost.
                const int cleared = waveBosses_.empty() ? wave_ : std::max(0, wave_ - 1);
                bestWave_ = std::max(bestWave_, cleared);
                sendBanner("THE SANCTUARIES HAVE FALLEN", "You cleared " + std::to_string(cleared) + (cleared == 1 ? " wave" : " waves") + ". Best on this server: " +
                                                              std::to_string(bestWave_) + ". The arena is closing.", C_NEUTRAL);
            } else
                sendBanner("DEFEAT", "No sanctuary was restored in time (wave " + std::to_string(std::max(1, wave_)) + "). The arena is closing.", C_RED);
            closeAt_ = tickNo + 6 * TICK_RATE;
            return;
        }
        // Until one is won back nothing else is decided: no wave is cleared and none begins, even if its last boss falls now.
        if (waveNextTick_ >= 0) waveNextTick_++;
        return;
    }
    if (allLostTick_ >= 0) {
        allLostTick_ = -1;
        sendMsg(nullptr, "A sanctuary stands again. The fight goes on!");
    }
    if (!waveBosses_.empty()) return;
    if (mode == M_ENDLESS && wave_ > bestWave_) {  // a wave cleared: Endless keeps the server's record
        bestWave_ = wave_;
        if (wave_ > 1) sendMsg(nullptr, "New record for this server: " + std::to_string(wave_) + " waves cleared!");
    }
    if (mode == M_RUSH && wave_ >= RUSH_WAVES) {
        sendBanner("VICTORY!", "All " + std::to_string(RUSH_WAVES) + " waves are cleared. The arena is closing.", C_GREEN);
        closeAt_ = tickNo + 6 * TICK_RATE;
        statWins++;
        return;
    }
    if (waveNextTick_ < 0) {
        waveNextTick_ = tickNo + (wave_ == 0 ? 12 : 8) * TICK_RATE;
        if (wave_ > 0) sendMsg(nullptr, "Wave " + std::to_string(wave_) + " cleared! The next wave arrives in 8 seconds.");
    } else if (tickNo >= waveNextTick_) {
        waveNextTick_ = -1;
        wave_++;
        spawnWave();
    }
}

// Every boss arrives inside one of the bosses' four corner bases (setupTeams), where nobody can camp it: a base
// burns intruders and stops their shots, and its Anti-Tank Machine Gun fires on whoever waits outside. A wave
// is dealt round the four corners in turn.
Entity* Room::waveBoss(const char* kind, float hpScale) {
    const Base& b = bases_[size_t(waveTurn_++) % bases_.size()];
    // Not on top of a boss that is already there: of a few places, the first with room, or else the one with the most.
    const float size = bossKind(kind).size;
    Vec2 at;
    float room = -1e9f;
    for (int tries = 0; tries < 60 && room < 10; tries++) {
        const Vec2 p{rng_.range(b.x + 150, b.x + b.w - 150), rng_.range(b.y + 150, b.y + b.h - 150)};
        float gap = 1e9f;
        for (const std::vector<Entity*>* list : {&ents, &pending_})
            for (const Entity* o : *list)
                if (!o->dead && o->kind == K_TANK && o->tank->role == R_BOSS) gap = std::min(gap, (o->pos - p).len() - o->size - size);
        if (gap > room) { room = gap; at = p; }
    }
    Entity* e = makeBoss(kind, at, hpScale);
    if (TANKS[size_t(e->tank->def)].minor) shinySentry(*e);
    waveBosses_.push_back(e->id);
    return e;
}

void Room::spawnWave() {
    // The whole team counts, not only the tanks that happen to be alive: a wave does not get easier because half of the team is waiting to respawn.
    const int players = teamMembers()[0];
    waveTurn_ = rng_.irange(0, 3);
    if (mode == M_RUSH) rushWave(players);
    else if (wave_ <= RUSH_WAVES) endlessWave(players);
    else randomWave(players);
    sendMsg(nullptr, "Wave " + std::to_string(wave_) + (mode == M_ENDLESS ? "" : " of " + std::to_string(RUSH_WAVES)) + ": " +
                         std::to_string(waveBosses_.size()) + (waveBosses_.size() == 1 ? " boss is coming!" : " bosses are coming!"));
}

// Now and then somebody joins a wave uninvited (Boss Rush, and the first twenty waves of Endless).
std::vector<const char*> Room::waveGuests() {
    Names out;
    if (wave_ >= 10 && rng_.chance(0.03f)) {
        out.push_back("Nemesis");
        sendMsg(nullptr, "Nemesis has found you.");
    }
    if (wave_ >= 13 && rng_.chance(0.04f)) {  // the developer's own boss
        out.push_back("Riftwarden");
        sendMsg(nullptr, "The Riftwarden has torn its way into the wave.");
    }
    if (wave_ >= 2 && rng_.chance(0.03f)) {
        out.push_back("Bob");
        sendMsg(nullptr, "Bob has joined the wave. Nobody invited Bob.");
    }
    return out;
}

// The lesser bosses of a wave (the first `count` of `kinds`), the first wave's Sentries, and the guests.
void Room::waveEscorts(const Names& kinds, int count, float hpScale, int players) {
    // As escorts, the bigger lesser bosses are trimmed to an elite's league: here it is their weapons that differ.
    // (Those of a king of tier 4 or 5 are a celestial's or better: it gets less still.)
    for (size_t i = 0; i < kinds.size() && int(i) < std::min(count, 8); i++) {
        const BossKind& k = bossKind(kinds[i]);
        waveBoss(k.name, hpScale * std::min(1.f, 6500.f / k.hp) * (k.king >= 4 ? 0.45f : 1.f));
    }
    if (wave_ == 1) {  // the first wave brings Sentries to cut your teeth on
        const int n = std::min(4, 2 + players / 6);
        for (int i = 0; i < n; i++) waveBoss(SENTRIES[rng_.irange(0, 1)], std::max(0.6f, hpScale * 2));
    }
    for (const char* guest : waveGuests()) waveBoss(guest, std::max(hpScale, std::string(guest) == "Riftwarden" ? 0.6f : 0.5f));
}

// Boss Rush: which bosses come is different every game, and twenty waves are too few for all of them. How many come,
// and how tough they are in which wave, is what it is in Endless up to wave 20.
void Room::rushWave(int players) {
    const int w = wave_;
    if (w == 1) {  // a new game: on which waves the special bosses come
        rushSpecial_.clear();
        rushSeen_.clear();
        for (const auto& s : RUSH_SPECIALS) rushSpecial_.push_back(rng_.irange(s[0], s[1]));
    }
    // Bosses toughen up as the waves go on, and a crowded arena gets a little extra.
    const float crowd = clampf(0.45f + 0.045f * players, 0.5f, 1.4f);
    const float hpScale = (0.3f + 0.03f * w) * crowd;
    int escorts = 1 + (w - 1) / 4 + (players >= 10 ? 1 : 0) + (players >= 20 ? 1 : 0);
    // --- the special bosses of this wave: none that has already been in this game
    if (std::find(rushSpecial_.begin(), rushSpecial_.end(), w) != rushSpecial_.end()) {
        std::string names;
        const char* what = "";
        uint8_t color = C_FINAL;
        const int count = w >= 12 && w < RUSH_WAVES && rng_.chance(RUSH_SECOND_SPECIAL) ? 2 : 1;
        for (int i = 0; i < count; i++) {
            std::vector<SpecialKind> kinds = specialKinds();
            for (SpecialKind& k : kinds) {
                const bool eternal = k.from >= 18;
                if (w < k.from || (w == RUSH_WAVES && !eternal) || (i > 0 && eternal)) k.bosses.clear();  // an eternal ends every game, and brings no equal
                k.bosses.erase(std::remove_if(k.bosses.begin(), k.bosses.end(), [&](const char* n) { return std::find(rushSeen_.begin(), rushSeen_.end(), n) != rushSeen_.end(); }),
                               k.bosses.end());
            }
            kinds.erase(std::remove_if(kinds.begin(), kinds.end(), [](const SpecialKind& k) { return k.bosses.empty(); }), kinds.end());
            if (kinds.empty()) break;
            const SpecialKind& k = kinds[size_t(rng_.irange(0, int(kinds.size()) - 1))];
            const char* boss = k.bosses[size_t(rng_.irange(0, int(k.bosses.size()) - 1))];
            what = i > 0 ? "THEY COME TOGETHER" : w == RUSH_WAVES ? "THE FINAL BOSS" : k.what;
            if (i == 0) color = bossKind(boss).color;
            names += std::string(i ? " and " : "") + boss;
            rushSeen_.push_back(boss);
            waveBoss(boss, crowd * specialHealth(boss, w));
        }
        if (!names.empty()) {
            escorts = std::max(1, w / 5 - 1);  // one to three lesser bosses come along
            sendBanner("WAVE " + std::to_string(w), std::string(what) + ": " + names, color);
        }
    }
    // --- everybody else: lesser bosses and the kings whose tier this wave may bring, no two alike
    Names pool = lesserBosses(w);
    for (int tier = 1; tier <= KING_TIERS; tier++) {
        if (!kingWave(tier, w)) continue;
        const Names kings = kingsOf(tier);
        pool.insert(pool.end(), kings.begin(), kings.end());
    }
    for (size_t k = pool.size() - 1; k > 0; k--) std::swap(pool[k], pool[size_t(rng_.irange(0, int(k)))]);
    waveEscorts(pool, escorts, hpScale, players);
}

// Endless, waves 1 to 20: the big bosses come on fixed waves. 5, 10, 15 a celestial · 8 a terrestrial · 12 the
// Legionary Crasher · 14 two terrestrials · 17 a rogue celestial · 19 Kronos, Amun or Odin · 20 Ragnarok. The
// lesser bosses that fill the waves are drawn by lot, the Polygon Kings among them.
void Room::endlessWave(int players) {
    const int w = wave_;
    // Bosses toughen up as the waves go on, and a crowded arena gets a little extra.
    const float crowd = clampf(0.45f + 0.045f * players, 0.5f, 1.4f);
    const float hpScale = (0.3f + 0.03f * w) * crowd;
    int escorts = 1 + (w - 1) / 4 + (players >= 10 ? 1 : 0) + (players >= 20 ? 1 : 0);
    if (w == 1 || rushCel_.empty()) {  // a new game: deal the celestials and terrestrials
        rushCel_.assign(std::begin(CELESTIALS), std::end(CELESTIALS));
        Names more(std::begin(MORE_CELESTIALS), std::end(MORE_CELESTIALS));
        for (int k = 0; k < CEL_EXTRA && !more.empty(); k++) {  // three of the others join this game's pool
            const size_t pick = size_t(rng_.irange(0, int(more.size()) - 1));
            rushCel_.push_back(more[pick]);
            more.erase(more.begin() + long(pick));
        }
        rushTerr_.assign(std::begin(TERRESTRIALS), std::end(TERRESTRIALS));
        for (size_t k = rushCel_.size() - 1; k > 0; k--) std::swap(rushCel_[k], rushCel_[size_t(rng_.irange(0, int(k)))]);
        for (size_t k = rushTerr_.size() - 1; k > 0; k--) std::swap(rushTerr_[k], rushTerr_[size_t(rng_.irange(0, int(k)))]);
    }
    Names specials;
    const char* what = "";
    switch (w) {
        case 5: case 10: case 15: specials = {rushCel_[size_t(w / 5 - 1)]}; what = "A CELESTIAL APPROACHES"; break;
        case 8: specials = {rushTerr_[0]}; what = "A TERRESTRIAL APPROACHES"; break;
        case 12: specials = {"Legionary Crasher"}; what = "THE LEGION MARCHES"; break;
        case 14: specials = {rushTerr_[1], rushTerr_[2]}; what = "TERRESTRIALS APPROACH"; break;
        case 17: specials = {ROGUE_CELESTIALS[rng_.irange(0, 2)]}; what = "A ROGUE CELESTIAL APPROACHES"; break;
        case 19: specials = {ETERNALS[rng_.irange(0, 2)]}; what = "AN ETERNAL AWAKENS"; break;
        case RUSH_WAVES: specials = {"Ragnarok"}; what = "THE FINAL BOSS"; break;
        default: break;
    }
    if (!specials.empty()) {
        escorts = std::max(1, w / 5 - 1);  // one to three lesser bosses come along
        std::string names;
        for (size_t i = 0; i < specials.size(); i++) {
            waveBoss(specials[i], crowd * specialHealth(specials[i], w));
            names += std::string(i ? " and " : "") + specials[i];
        }
        sendBanner("WAVE " + std::to_string(w), std::string(what) + ": " + names, bossKind(specials[0]).color);
    }
    Names pool = lesserBosses(w);
    std::vector<int> tiers;  // the kings: one for each polygon, of any tier that has had its first wave
    for (int tier = 1; tier <= KING_TIERS; tier++)
        if (w >= KING_WAVES[tier - 1][0]) tiers.push_back(tier);
    for (int type = 0; type < F_COUNT; type++) pool.push_back(kingsOf(tiers[size_t(rng_.irange(0, int(tiers.size()) - 1))])[size_t(type)]);
    for (size_t k = pool.size() - 1; k > 0; k--) std::swap(pool[k], pool[size_t(rng_.irange(0, int(k)))]);
    waveEscorts(pool, escorts, hpScale, players);
}

// Endless, wave 21 and on: anything goes. Every boss of a wave is one independent roll over the whole of
// BOSS_KINDS, each entry as likely as the next: no order, no weights, no limits, and the same boss can come twice.
// Only their number and their health grow, the same for all of them: wave 21 is a few bosses at a fifth of
// their full health, one more comes every seven waves (eight at most), and every twenty waves their health doubles.
void Room::randomWave(int players) {
    const int past = wave_ - RUSH_WAVES - 1;  // 0 in wave 21
    const float crowd = clampf(0.45f + 0.045f * players, 0.5f, 1.4f);
    const float health = 0.2f * crowd * std::pow(2.f, float(past) / float(RUSH_WAVES));
    const int count = std::min(8, 2 + past / 7 + (players >= 10 ? 1 : 0) + (players >= 20 ? 1 : 0));
    for (int i = 0; i < count; i++) waveBoss(BOSS_KINDS[rng_.irange(0, BOSS_COUNT - 1)].name, health);
    if (past == 0) sendBanner("WAVE " + std::to_string(wave_), "ANYTHING GOES: from here on any boss can come, in any company", C_FINAL);
}
