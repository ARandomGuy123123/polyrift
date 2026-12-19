// Bosses: the ones that visit every arena, and Boss Rush / Endless Boss Rush (sanctuaries, waves,
// victory and defeat).
#include "room.hpp"
#include "room_internal.hpp"

#include <cstdio>
#include <initializer_list>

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
// Boss Rush deals three celestials and three terrestrials a game from pools of ten. The celestials:
// these seven always, and three of the other twenty-six, different every game.
const char* const CELESTIALS[] = {"Paladin", "Freyja", "Zaphkiel", "Theia", "Nyx", "Rime Sovereign", "Cinder Tyrant"};
const char* const MORE_CELESTIALS[] = {"Atlas", "Rhea", "Hyperion", "Aether", "Styx", "Eros", "Tethys", "Iapetus", "Apollo",
                                       "Hera", "Sif", "Freyr", "Tyr", "Hjordis", "Vor", "Alcis", "Baldr", "Dellingr",
                                       "Ullr", "Isis", "Nephthys", "Osiris", "Horus", "Anubis", "Khonsu", "Ptah"};
const int CEL_EXTRA = 3;
const char* const TERRESTRIALS[] = {"Ares", "Gersemi", "Ezekiel", "Selene", "Eris", "Tellus", "Demeter", "Geb", "Tempest Core", "Miasma Warden"};
const char* const ROGUE_CELESTIALS[] = {"Julius", "Genghis", "Napoleon"};
// The nest's guards and Boss Rush's first wave.
const char* const SENTRIES[] = {"Sentry", "Swarm Sentry", "Gun Sentinel", "Swarm Sentinel", "Trap Sentinel", "Minigun Sentinel",
                                "Crossbow Sentinel", "Missile Sentinel"};
const int SENTRY_KINDS = int(sizeof(SENTRIES) / sizeof(SENTRIES[0]));

// Names for the bosses that have no name of their own (elites, nesters, mysticals, rogues).
const char* const BOSS_NAMES[] = {
    "Vexa", "Torrin", "Oberon", "Maelis", "Karn", "Isolde", "Brakka", "Zuri", "Halvard", "Nyssa", "Corvin", "Thessaly",
    "Garrick", "Orla", "Dravik", "Seraphine", "Ulric", "Petra", "Mordan", "Lysa", "Fenwick", "Astrid", "Borin", "Calla",
    "Dunstan", "Elara", "Hesper", "Ivo", "Junia", "Lorcan", "Mirela", "Nadir", "Odalys", "Phaedra", "Roan", "Sunniva"};
const int BOSS_NAME_COUNT = int(sizeof(BOSS_NAMES) / sizeof(BOSS_NAMES[0]));
}  // namespace

// "Vexa the Elite Gunner" for a boss with a name of its own, otherwise just "Paladin".
std::string Room::bossLabel(const Entity& e) const {
    const std::string& cls = TANKS[e.tank->def].name;
    return e.tank->name == cls ? cls : e.tank->name + " the " + cls;
}

Entity* Room::makeBoss(const char* kind, Vec2 pos, float hpScale) {
    const BossKind& k = bossKind(kind);
    Entity* e = spawnNpc(k.name, R_BOSS, TEAM_BOSS, k.color, pos, k.size, k.hp * hpScale);
    e->damage = k.body;
    e->projDamage = 5;
    e->mass = k.size * k.size * 5;
    e->pushf = 0.2f;
    e->damp = 0.9f;
    e->xp = int(k.reward * clampf(hpScale, 0.3f, 1.5f));  // shared out by damage when it dies
    e->tank->accel = k.accel;
    e->tank->ai.offset = rng_.irange(0, 63);
    // Maze versions of Boss Rush: a celestial is wider than a corridor, so the bosses of the waves
    // float over the walls on their way to the sanctuaries. What they fire does not.
    if (rushMode() && cols_ && !TANKS[size_t(e->tank->def)].minor) e->ghost = true;  // (a Sentry fits a corridor)
    if (k.named) {  // a name no other boss in the arena is using
        for (int tries = 0; tries < 8; tries++) {
            const char* n = BOSS_NAMES[rng_.irange(0, BOSS_NAME_COUNT - 1)];
            bool taken = false;
            for (Entity* o : ents)
                if (!o->dead && o->kind == K_TANK && o->tank->role == R_BOSS && o->tank->name == n) taken = true;
            for (Entity* o : pending_)
                if (o->kind == K_TANK && o != e && o->tank->name == n) taken = true;
            e->tank->name = n;
            if (!taken) break;
        }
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
        nestSentries_.push_back(makeBoss(kind, p, 1)->id);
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
            if (mode == M_ENDLESS)  // Endless has no victory: how far the players got is the result
                sendBanner("THE SANCTUARIES HAVE FALLEN", "You cleared " + std::to_string(std::max(0, wave_ - 1)) + " waves. Best on this server: " +
                                                              std::to_string(bestWave_) + ". The arena is closing.", C_NEUTRAL);
            else
                sendBanner("DEFEAT", "No sanctuary was restored in time (wave " + std::to_string(std::max(1, wave_)) + "). The arena is closing.", C_RED);
            closeAt_ = tickNo + 6 * TICK_RATE;
            return;
        }
    } else if (allLostTick_ >= 0) {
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

void Room::spawnWave() {
    int players = 0;
    for (Entity* e : ents)
        if (!e->dead && e->kind == K_TANK && e->tank->role == R_PLAYER) players++;
    // Endless Boss Rush plays the same twenty waves over and over. Every lap the bosses have twice
    // the health of the lap before and three more lesser bosses come along (eight at most).
    const int lap = mode == M_ENDLESS ? (wave_ - 1) / RUSH_WAVES : 0;
    const int w = mode == M_ENDLESS ? (wave_ - 1) % RUSH_WAVES + 1 : wave_;  // where we are in the twenty
    const float lapMul = std::pow(2.f, float(lap));
    // Bosses toughen up as the waves go on, and a crowded arena gets a little extra.
    float crowd = clampf(0.45f + 0.045f * players, 0.5f, 1.4f);
    float hpScale = (0.3f + 0.03f * w) * crowd * lapMul;
    int escorts = 1 + (w - 1) / 4 + (players >= 10 ? 1 : 0) + (players >= 20 ? 1 : 0) + 3 * lap;
    // Every boss arrives inside one of the bosses' four corner bases (setupTeams), where nobody can camp it: a base
    // burns intruders and stops their shots, and its Anti-Tank Machine Gun fires on whoever waits outside. A wave
    // is dealt round the four corners in turn.
    int turn = rng_.irange(0, 3);
    auto corner = [&]() -> Vec2 {
        const Base& b = bases_[size_t(turn++) % bases_.size()];
        return {rng_.range(b.x + 150, b.x + b.w - 150), rng_.range(b.y + 150, b.y + b.h - 150)};
    };
    if (w == 1 || rushCel_.empty()) {  // a new game (or a new lap): deal the celestials and terrestrials
        rushCel_.assign(std::begin(CELESTIALS), std::end(CELESTIALS));
        std::vector<const char*> more(std::begin(MORE_CELESTIALS), std::end(MORE_CELESTIALS));
        for (int k = 0; k < CEL_EXTRA && !more.empty(); k++) {  // three of the others join this game's pool
            const size_t pick = size_t(rng_.irange(0, int(more.size()) - 1));
            rushCel_.push_back(more[pick]);
            more.erase(more.begin() + long(pick));
        }
        rushTerr_.assign(std::begin(TERRESTRIALS), std::end(TERRESTRIALS));
        for (size_t k = rushCel_.size() - 1; k > 0; k--) std::swap(rushCel_[k], rushCel_[size_t(rng_.irange(0, int(k)))]);
        for (size_t k = rushTerr_.size() - 1; k > 0; k--) std::swap(rushTerr_[k], rushTerr_[size_t(rng_.irange(0, int(k)))]);
    }
    // The big ones:  5, 10, 15 a celestial · 8 a terrestrial · 12 the Legionary Crasher · 14 two
    // terrestrials · 17 a rogue celestial · 19 Kronos · 20 Ragnarok.
    std::vector<const char*> specials;
    const char* what = "";
    switch (w) {
        case 5: case 10: case 15: specials = {rushCel_[size_t(w / 5 - 1)]}; what = "A CELESTIAL APPROACHES"; break;
        case 8: specials = {rushTerr_[0]}; what = "A TERRESTRIAL APPROACHES"; break;
        case 12: specials = {"Legionary Crasher"}; what = "THE LEGION MARCHES"; break;
        case 14: specials = {rushTerr_[1], rushTerr_[2]}; what = "TERRESTRIALS APPROACH"; break;
        case 17: specials = {ROGUE_CELESTIALS[rng_.irange(0, 2)]}; what = "A ROGUE CELESTIAL APPROACHES"; break;
        case 19: specials = {rng_.chance(0.5f) ? "Kronos" : "Amun"}; what = "AN ETERNAL AWAKENS"; break;
        case RUSH_WAVES: specials = {"Ragnarok"}; what = "THE FINAL BOSS"; break;
        default: break;
    }
    if (!specials.empty()) {
        escorts = std::max(1, w / 5 - 1) + 3 * lap;  // one to three lesser bosses come along
        std::string names;
        // Kronos (or Amun) is no longer the last boss, so it arrives weakened; Ragnarok after it is at full strength.
        float big = w == 19 ? 0.55f : (w == 8 || w == 14) ? 0.85f : 1.f;
        for (size_t i = 0; i < specials.size(); i++) {
            waveBosses_.push_back(makeBoss(specials[i], corner(), crowd * big * lapMul)->id);
            names += std::string(i ? " and " : "") + specials[i];
        }
        sendBanner("WAVE " + std::to_string(wave_), std::string(what) + ": " + names, bossKind(specials[0]).color);
    }
    // Lesser bosses: elite crashers at first, then the strange ones, the mysticals and the nesters.
    std::vector<const char*> pool(std::begin(ELITES), std::end(ELITES));
    if (w >= 3 || lap) pool.insert(pool.end(), {"Elite Skimmer", "Summoner", "Nest Keeper", "Rogue Palisade"});
    if (w >= 6 || lap) pool.insert(pool.end(), {"Sorcerer", "Enchantress", "Exorcistor", "Nest Warden"});
    if (w >= 6 || lap) pool.insert(pool.end(), {"Witch", "Shaman", "Preacher", "Herbalist", "Sangoma", "Blight Matriarch", "Vesper Leech"});
    if (w >= 9 || lap) pool.insert(pool.end(), {"Nest Guardian", "Rogue Armada", "Nest Champion", "Nest Curator", "Nest Deacon", "Ravager", "Devastator", "Mega Crasher"});
    if (w >= 11 || lap)  // the Delta elites and the Legions come late
        pool.insert(pool.end(), {"Delta Destroyer", "Delta Gunner", "Delta Sprayer", "Delta Battleship", "Delta Crasher",
                                 "Destroyer Legion", "Gunner Legion", "Sprayer Legion", "Spawner Legion", "Battleship Legion"});
    for (size_t k = pool.size() - 1; k > 0; k--) std::swap(pool[k], pool[size_t(rng_.irange(0, int(k)))]);
    escorts = std::min(escorts, 8);
    for (int i = 0; i < escorts; i++) {
        // As escorts, the bigger lesser bosses are trimmed to an elite's league: here it is their weapons that differ.
        const char* kind = pool[size_t(i) % pool.size()];
        waveBosses_.push_back(makeBoss(kind, corner(), hpScale * std::min(1.f, 6500.f / bossKind(kind).hp))->id);
    }
    if (w == 1) {  // the first wave brings Sentries to cut your teeth on
        const int n = std::min(4, 2 + players / 6);
        for (int i = 0; i < n; i++) waveBosses_.push_back(makeBoss(SENTRIES[rng_.irange(0, 1)], corner(), std::max(0.6f, hpScale * 2) * lapMul)->id);
    }
    if (w >= 10 && rng_.chance(0.03f)) {  // another rare guest
        waveBosses_.push_back(makeBoss("Nemesis", corner(), std::max(hpScale, 0.5f))->id);
        sendMsg(nullptr, "Nemesis has found you.");
    }
    if (wave_ >= 2 && rng_.chance(0.03f)) {  // a rare guest
        waveBosses_.push_back(makeBoss("Bob", corner(), std::max(hpScale, 0.5f))->id);
        sendMsg(nullptr, "Bob has joined the wave. Nobody invited Bob.");
    }
    sendMsg(nullptr, "Wave " + std::to_string(wave_) + (mode == M_ENDLESS ? "" : " of " + std::to_string(RUSH_WAVES)) + ": " +
                         std::to_string(waveBosses_.size()) + (waveBosses_.size() == 1 ? " boss is coming!" : " bosses are coming!"));
}
