// The Room itself: construction and mode setup, the entity list, the tick loop, the mode logic
// that runs every tick, and closing and resetting the arena.
#include "room.hpp"
#include "room_internal.hpp"

#include <cstdio>

double levelScore(int level) {
    if (level <= 1) return 0;
    return std::floor(1.3 * std::pow(double(level - 1), 2.6));
}

// ============================================================ setup
std::vector<Room*>& Room::allRooms() {
    static std::vector<Room*> rooms;
    return rooms;
}

// Tanks an address has in the whole server: tanks (or seats) its connected players are in, and tanks
// waiting for one of its players to come back. `except` is left out (the player who is leaving).
int Room::tanksFrom(const std::string& addr, const Client* except) {
    int n = 0;
    for (const Room* r : allRooms()) {
        for (const Client* c : r->clients)
            if (c != except && c->tankId && c->addr == addr) n++;
        for (const Held& h : r->held_)
            if (h.tank && h.addr == addr) n++;
    }
    return n;
}

Room::Room(std::vector<Variant> opts, uint32_t seed) : rng_(seed) {
    allRooms().push_back(this);
    options = std::move(opts);
    if (options.empty()) options.push_back(Variant(M_FFA));
    configure(options[size_t(rng_.irange(0, int(options.size()) - 1))]);
    populate();
    flushPending();
}

static std::vector<Variant> plainVersions(const std::vector<Mode>& modes) {
    std::vector<Variant> v;
    for (Mode m : modes) v.emplace_back(m);
    return v;
}
Room::Room(std::vector<Mode> opts, uint32_t seed) : Room(plainVersions(opts), seed) {}
Room::Room(Mode m, uint32_t seed) : Room(std::vector<Variant>{Variant(m)}, seed) {}
Room::Room(Variant v, uint32_t seed) : Room(std::vector<Variant>{v}, seed) {}

// Everything that depends on the mode: map size, teams, maze, bot list. Used when the arena is
// created and again whenever a slot switches mode for a new game (all entities are gone by then).
void Room::configure(Variant v) {
    // The maze versions of FFA and Domination have their own modes; Siege and the Sandbox have no other versions.
    Mode m = v.mode;
    if (v.maze && m == M_FFA) m = M_MAZE;
    if (v.maze && m == M_DOM) m = M_MAZEDOM;
    const bool single = m == M_SIEGE || m == M_SANDBOX;
    mode = m;
    cols_ = rows_ = 0;
    teamCount_ = 0;
    nestTarget_ = 0;
    noBases_ = false;
    walls_.clear();
    bases_.clear();
    // every mode starts from a clean slate
    leaderId_ = 0;
    leaderBounty_ = 0;
    for (bool& b : tagSeen_) b = false;
    brBegun_ = false;
    brStartTick_ = -1;
    brWaiting_ = false;
    brBeganTick_ = brStarters_ = 0;
    brRadius_ = brRadius0_ = 1e9f;
    for (uint32_t& id : brClosers_) id = 0;
    mothers_.clear();
    for (int& s : hillScore_) s = 0;
    hillOwner_ = -1;
    siegeEnd_ = siegeTaken_ = 0;
    siegeOver_ = false;
    siegeHitTick_ = -100000;
    siegeSpots_.clear();
    siegeGateCells_.clear();
    siegeZone_.clear();
    for (auto& zones : siegeSpawn_) zones.clear();
    flags_.clear();
    ctfScore_[0] = ctfScore_[1] = 0;
    ctfEnd_ = 0;
    ctfOvertime_ = false;
    holes_.clear();
    holeKind_ = rng_.irange(0, 2);
    holesSeen_ = false;
    ground_.clear();
    assaultDomSpots_.clear();
    assaultSanctSpots_.clear();
    assaultGreenSpawn_.clear();
    assaultDomGroup_.clear();
    assaultDoms_.clear();
    assaultSancts_.clear();
    assaultOpen_.clear();
    assaultFallen_.clear();
    assaultClock_ = 0;
    assaultPaused_ = false;
    int botCount = 14;
    switch (m) {
        case M_FFA:  key = "ffa";  title = "Free For All"; W = H = 5000; foodTarget_ = 340; nestTarget_ = 22; break;
        case M_MAZE: key = "maze"; title = "Maze"; cols_ = rows_ = 28; cell_ = 200; W = H = 5600; foodTarget_ = 300; break;
        case M_TDM2: key = "2tdm"; title = "2 Teams"; W = H = 5000; teamCount_ = 2; foodTarget_ = 340; nestTarget_ = 22; break;
        case M_TDM4: key = "4tdm"; title = "4 Teams"; W = H = 5400; teamCount_ = 4; foodTarget_ = 380; nestTarget_ = 22; botCount = 16; break;
        case M_DOM:  key = "dom";  title = "Domination"; W = H = 5400; teamCount_ = 2; foodTarget_ = 360; nestTarget_ = 14; break;
        case M_RUSH: key = "rush"; title = "Boss Rush"; W = H = 5400; teamCount_ = 1; foodTarget_ = 160; botCount = 12; break;
        case M_MAZEDOM:
            key = "mazedom"; title = "Maze Domination"; cols_ = rows_ = 28; cell_ = 200; W = H = 5600; teamCount_ = 2; foodTarget_ = 300;
            break;
        case M_SANDBOX: key = "sandbox"; title = "Sandbox"; W = H = 4200; foodTarget_ = 220; nestTarget_ = 12; botCount = 0; break;
        case M_TAG:     key = "tag"; title = "Tag"; W = H = 5200; teamCount_ = 4; noBases_ = true; foodTarget_ = 360; nestTarget_ = 22; botCount = 16; break;
        case M_BR:      key = "br"; title = "Battle Royale"; W = H = 5000; foodTarget_ = 340; nestTarget_ = 22; botCount = 15; break;
        case M_MOTHER:  key = "mother"; title = "Mothership"; W = H = 5400; teamCount_ = 2; noBases_ = true; foodTarget_ = 360; nestTarget_ = 14; break;
        case M_KOTH:    key = "koth"; title = "King of the Hill"; W = H = 5000; teamCount_ = 2; foodTarget_ = 340; break;
        case M_SIEGE:   key = "siege"; title = "Siege"; cols_ = rows_ = 27; cell_ = 200; W = H = 5400; teamCount_ = 2; foodTarget_ = 360; break;
        case M_CTF:     key = "ctf"; title = "Capture the Flag"; W = H = 5000; teamCount_ = 2; foodTarget_ = 340; nestTarget_ = 14; break;
        case M_ENDLESS: key = "endless"; title = "Endless Boss Rush"; W = H = 5400; teamCount_ = 1; foodTarget_ = 160; botCount = 12; break;
        // (Assault's map is drawn by hand, bases included: see assault.cpp. Blue outnumbers Green, as in arras.)
        case M_ASSAULT: key = "assault"; title = "Assault"; cols_ = rows_ = 27; cell_ = 200; W = H = 5400; teamCount_ = 2; foodTarget_ = 320; botCount = 16; break;
        case M_COUNT: break;
    }
    baseKey = m == M_MAZE ? "ffa" : m == M_MAZEDOM ? "dom" : key;
    // A maze version: the map of the maze modes (a little bigger, in cells of 200), no nest in the middle.
    if (v.maze && !cols_ && !single && m != M_ASSAULT) {
        cols_ = rows_ = 28;
        cell_ = 200;
        W = H = 5600;
        nestTarget_ = 0;
        foodTarget_ = std::min(foodTarget_, 300);
        key = "maze" + key;
        title = "Maze " + title;
    }
    maze = m == M_MAZE || m == M_MAZEDOM || (v.maze && !single && m != M_ASSAULT);
    portal = v.portal && !single;
    if (portal) {
        // Four parts, each a mirror image of the next, and a wall between them: a map of 29 cells, so
        // that the middle row and column are the wall and each part is 14 cells (2800) across.
        key = "portal" + key;
        title = "Portal " + title;
        cols_ = rows_ = PORTAL_CELLS;
        cell_ = PORTAL_CELL;
        W = H = PORTAL_CELLS * PORTAL_CELL;
        nestTarget_ = 0;  // (the middle of the map is the wall)
        nextHoleTick_ = tickNo + 5 * TICK_RATE;  // the first wormholes open a few seconds into the game
    }
    hill_ = portal ? hillSpot(rng_.irange(0, 3)) : Vec2{W / 2, H / 2};
    hillMoveTick_ = tickNo + 45 * TICK_RATE;
    brCentre_ = {W / 2, H / 2};
    gcols_ = int(std::ceil(W / gcell_)) + 1;
    grows_ = int(std::ceil(H / gcell_)) + 1;
    grid_.assign(size_t(gcols_) * grows_, {});
    setupTeams();
    if (mode == M_SIEGE) generateSiegeMap();  // a map drawn by hand, bases included
    else if (mode == M_ASSAULT) generateAssaultMap();  // so is Assault's (its portal version has the four parts drawn in)
    else if (maze) generateMaze();  // after the teams: bases and dominator sites are kept clear of walls (and in four parts in a portal version)
    else if (portal) portalWalls();
    nextBossTick_ = -1;
    // Sandbox has the bots its players ask for; everywhere else the host's --bots or the mode's own number.
    makeBots(mode == M_SANDBOX ? sandBots_ : botOverride_ >= 0 ? botOverride_ : botCount);
}

void Room::populate() {
    if (domMode()) setupDominators();
    if (mode == M_SIEGE) setupSiege();
    if (rushMode()) setupSanctuaries();
    if (mode == M_MOTHER) setupMotherships();
    if (mode == M_CTF) setupFlags();
    if (mode == M_ASSAULT) setupAssault();
    setupProtectors();
    while (foodCount_ < foodTarget_) spawnFood(false);
    while (nestCount_ < nestTarget_) spawnFood(true);
}

void Room::setBots(int n) {
    botOverride_ = n;
    if (mode != M_SANDBOX) makeBots(n);
}

void Room::makeBots(int n) {
    bots_.clear();
    int nameStart = rng_.irange(0, BOT_NAME_COUNT - 1);
    for (int i = 0; i < n; i++) {
        BotSlot s;
        s.name = BOT_NAMES[(nameStart + i) % BOT_NAME_COUNT];
        if (i >= BOT_NAME_COUNT) s.name += " " + std::to_string(i / BOT_NAME_COUNT + 1);
        s.respawnAt = tickNo + rng_.irange(0, 60);
        bots_.push_back(s);
    }
}

int Room::players() const {
    int n = 0;
    for (const Client* c : clients)
        if (c->tankId) n++;
    return n + away();  // a tank waiting for its player keeps its place (Room::holdTank)
}

Room::~Room() {
    auto& all = allRooms();
    all.erase(std::remove(all.begin(), all.end(), this), all.end());
    for (Entity* e : ents) delete e;
    for (Entity* e : pending_) delete e;
}

// ============================================================ entity management
Entity* Room::create(Kind k) {
    Entity* e = new Entity();
    e->id = nextId_++;
    e->kind = k;
    byId_[e->id] = e;
    pending_.push_back(e);
    return e;
}

Entity* Room::get(uint32_t id) const {
    if (!id) return nullptr;
    auto it = byId_.find(id);
    return (it == byId_.end() || it->second->dead) ? nullptr : it->second;
}

void Room::flushPending() {
    for (Entity* e : pending_) ents.push_back(e);
    pending_.clear();
}

void Room::sweep() {
    size_t w = 0;
    for (size_t i = 0; i < ents.size(); i++) {
        Entity* e = ents[i];
        if (e->dead) {
            byId_.erase(e->id);
            delete e;
        } else {
            ents[w++] = e;
        }
    }
    ents.resize(w);
}

int Room::countKind(Kind k) const {
    int n = 0;
    for (Entity* e : ents)
        if (!e->dead && e->kind == k) n++;
    return n;
}

// ============================================================ per-tick logic
void Room::tick() {
    tickNo++;
    buildGrid();
    for (Entity* e : ents) {
        if (e->dead || e->hp <= 0) continue;
        if (e->kind == K_TANK) thinkTank(*e);
        else if (e->kind == K_DRONE) thinkDrone(*e);
        else if (e->kind == K_FOOD) { if (e->crasher) crasherThink(*e); }
        else if (e->sub >= 0 || e->boom) thinkProjectile(*e);
    }
    flushPending();
    collide();
    statusLogic();  // damage over time, tethers, toxic clouds, and effects running out (status.cpp)
    integrate();
    reap();
    manageFood();
    if (tickNo % TICK_RATE == 7) evolveFood();
    manageBots();
    holdLogic();
    if (portal) portalLogic();
    if (tickNo % TICK_RATE == 11) idleLogic();
    if (sandUsed_ && tickNo % TICK_RATE == 13) sandLeft();
    modeLogic();
    flushPending();
    sendUpdates();
    if (tickNo % TICK_RATE == 0) sendBoards();
    sweep();
}

void Room::modeLogic() {
    // --- closing the arena: after a Domination win, or on the optional timer
    if (closeTick_ < 0) {
        if (closeAt_ >= 0 && tickNo >= closeAt_) closeArena("");
        else if (staffCloseAt_ >= 0 && tickNo >= staffCloseAt_) closeArena("An admin has closed the arena. A new round starts once it is clear.");
        // the timer only applies to modes that have no ending of their own
        else if (closeAt_ < 0 && closeEvery > 0 && openEnded() && tickNo - openedTick_ >= closeEvery) {
            if (mode == M_TAG) {  // Tag: when time runs out, the biggest team has won
                std::vector<int> n = teamMembers();
                int best = 0;
                bool level = false;  // two or more teams share the lead
                for (int i = 1; i < teamCount_; i++) {
                    if (n[size_t(i)] == n[size_t(best)]) level = true;
                    if (n[size_t(i)] > n[size_t(best)]) { best = i; level = false; }
                }
                if (level) win("DRAW", "Time is up and the biggest teams are level. The arena is closing.", C_NEUTRAL);
                else win(std::string(teamName(best)) + " HAS WON THE GAME!", "Time is up, and they are the biggest team. The arena is closing.", teamColor(best));
            } else {
                closeArena("Time is up. A new round starts once the arena is clear.");
            }
        }
    }
    if (closeTick_ >= 0) {
        if (reopenTick_ >= 0) {
            if (tickNo >= reopenTick_) resetArena();
            return;
        }
        int alive = 0;
        for (Entity* e : ents)
            if (!e->dead && e->kind == K_TANK && e->tank->role == R_PLAYER) alive++;
        if (alive == 0 && tickNo - closeTick_ > 3 * TICK_RATE) {
            reopenTick_ = tickNo + 4 * TICK_RATE;
        } else if (tickNo - closeTick_ > 40 * TICK_RATE) {  // the closers were too slow: finish the job
            for (Entity* e : ents)
                if (!e->dead && e->kind == K_TANK && e->tank->role == R_PLAYER) {
                    e->tank->invuln = 0;
                    e->hp = 0;
                    e->lastHitBy = 0;
                    e->lastHitTick = -100000;
                    e->cause = "the arena closing";
                }
        }
        return;
    }

    if (rushMode()) {  // bosses come in waves here, not one at a time
        rushLogic();
        return;
    }
    if (tickNo % TICK_RATE == 0) bountyLogic();
    switch (mode) {
        case M_TAG: tagLogic(); break;
        case M_MOTHER: motherLogic(); break;
        case M_KOTH: kothLogic(); break;
        case M_SIEGE: siegeLogic(); break;
        case M_CTF: ctfLogic(); break;
        case M_ASSAULT: assaultLogic(); break;
        case M_BR: brLogic(); return;  // no boss visits: the circle is trouble enough
        case M_SANDBOX:                // bosses only come when a player spawns one
            sandPrune();
            if (tickNo % TICK_RATE == 0) sandHost();  // the host has left or gone idle: the next player takes over
            return;
        default: break;
    }

    // --- bosses drop in every so often: usually one, sometimes two or three together
    if (bossEvery > 0) {
        if (nextBossTick_ < 0) nextBossTick_ = tickNo + bossEvery / 2;
        bossEnts_.erase(std::remove_if(bossEnts_.begin(), bossEnts_.end(), [&](uint32_t id) { return get(id) == nullptr; }), bossEnts_.end());
        if (bossEnts_.empty()) {
            if (!bossWarned_ && tickNo >= nextBossTick_ - 8 * TICK_RATE) {
                bossWarned_ = true;
                // A crowded arena can take more than one visitor at a time.
                int tanks = 0;
                for (Entity* e : ents)
                    if (!e->dead && e->kind == K_TANK && e->tank->role == R_PLAYER) tanks++;
                float u = rng_.uni();
                nextBossCount_ = tanks >= 8 ? (u < 0.1f ? 3 : u < 0.35f ? 2 : 1) : (tanks >= 4 && u < 0.15f) ? 2 : 1;
                sendMsg(nullptr, nextBossCount_ > 1 ? "Several big things are approaching the arena..." : "Something big is approaching the arena...");
            }
            if (tickNo >= nextBossTick_) spawnBoss();
        } else if (tickNo - bossSpawnTick_ > 8 * 60 * TICK_RATE) {  // nobody could beat them: they wander off
            std::string who;
            for (size_t i = 0; i < bossEnts_.size(); i++) {
                Entity* boss = get(bossEnts_[i]);
                who += std::string(i == 0 ? "" : i + 1 == bossEnts_.size() ? " and " : ", ") + bossLabel(*boss);
                boss->dead = true;
            }
            sendMsg(nullptr, who + (bossEnts_.size() > 1 ? " have left the arena." : " has left the arena."));
            bossEnts_.clear();
            bossWarned_ = false;
            nextBossTick_ = tickNo + bossEvery;
        }
    }
}

// Invulnerable closers sweep the map; once every player and bot is gone the arena starts afresh.
void Room::closeArena(const std::string& reason) {
    if (closeTick_ >= 0) return;
    closeTick_ = tickNo;
    closeAt_ = staffCloseAt_ = -1;
    reopenTick_ = -1;
    leaderId_ = 0;  // no bounty in a closing arena, as after a win (bountyLogic no longer runs)
    leaderBounty_ = 0;
    for (Client* c : clients)
        if (c->inDom) releaseDominator(*c);  // nobody sits out the closing inside a dominator
    sendBanner("ARENA CLOSED", reason.empty() ? "No players may join. Arena closers are on their way." : reason, C_CLOSER);
    sendMsg(nullptr, "Arena closed: no players may join.");
    int tanks = 0;
    for (Entity* e : ents)
        if (!e->dead && e->kind == K_TANK && e->tank->role == R_PLAYER) tanks++;
    int n = std::clamp(2 + tanks / 5, 3, 6);
    for (int i = 0; i < n; i++) {
        Vec2 p;
        switch (i % 4) {
            case 0: p = {rng_.range(100, W - 100), 80}; break;
            case 1: p = {rng_.range(100, W - 100), H - 80}; break;
            case 2: p = {80, rng_.range(100, H - 100)}; break;
            default: p = {W - 80, rng_.range(100, H - 100)}; break;
        }
        // Team Polygon: their shots go straight through shapes, bosses and neutral dominators to the tanks.
        Entity* e = spawnNpc("Arena Closer", R_CLOSER, TEAM_FOOD, C_CLOSER, p, 44, 1);
        e->ghost = true;
        e->tank->invincible = true;
        e->tank->accel = 1.05f;
        e->tank->ai.offset = i * 3;
        e->damage = 45;
        e->projDamage = 45;
        e->damp = 0.9f;
    }
}

// Throw everything away and start a new round: fresh map furniture, scores back to zero.
void Room::resetArena(bool sameMode) {
    for (Entity* e : ents) e->dead = true;
    for (Entity* e : pending_) e->dead = true;
    foodCount_ = nestCount_ = 0;
    doms_.clear();
    sancts_.clear();
    waveBosses_.clear();
    wave_ = 0;
    waveNextTick_ = -1;
    allLostTick_ = -1;
    bossEnts_.clear();
    bossWarned_ = false;
    nextBossTick_ = -1;
    nextBossCount_ = 1;
    rushCel_.clear();
    rushTerr_.clear();
    rushSpecial_.clear();
    rushSeen_.clear();
    sandBossBy_.clear();
    sandHostUid_ = 0;
    sandSwitchTick_ = sandSkillTick_ = -100000;
    tagLeft_.clear();
    held_.clear();  // keep the tank: a new game forgets the tanks and scores kept for players who left
    closeTick_ = reopenTick_ = closeAt_ = staffCloseAt_ = -1;
    openedTick_ = tickNo;
    statRounds++;
    // A slot with several modes picks one at random for the new game.
    configure(sameMode ? Variant(mode) : options[size_t(rng_.irange(0, int(options.size()) - 1))]);
    if (sandUsed_ && mode != M_SANDBOX) {  // a slot that goes on from the Sandbox to another mode: what its panel set stays behind
        sandUsed_ = false;
        sandBots_ = 0;
        botLevel = botLevelDefault;
    }
    populate();
    for (Client* c : clients) {
        c->tankId = 0;
        c->inDom = false;
        c->domReadyTick = 0;
        c->lastActTick = tickNo;  // (a new game: nobody is idle yet)
        c->idleWarned = false;
        c->waveAt = 0;
        c->waveWait = false;
        c->helpTick = -100000;
        c->keepScore = c->keepFree = 0;
        c->backTeam = -1;
        c->spectate = 0;
        c->team = -1;      // teams are dealt again at the next spawn (the mode may have changed)
        c->played = false;
        c->cam = {W / 2, H / 2};
        // Nothing of the old game is left to refer to. Only the quiet polygons the client keeps are
        // remembered, so that its next snapshot names them as gone (writeSnapshot).
        c->seen.erase(std::remove_if(c->seen.begin(), c->seen.end(), [](const Client::Seen& x) { return !x.quiet; }), c->seen.end());
        sendInit(*c);      // new mode, new map
    }
    std::string sub = "The arena is open again.";
    switch (mode) {
        case M_DOM: case M_MAZEDOM: sub = "Capture all four dominators to win."; break;
        case M_RUSH: sub = "Defend the sanctuaries through 20 waves of bosses."; break;
        case M_ENDLESS: sub = "The waves never end. How many can you clear?"; break;
        case M_TAG: sub = "Destroy a tank and it joins your team. Tag everyone to win."; break;
        case M_BR: sub = "No respawns. Stay inside the circle. The last tank alive wins."; break;
        case M_MOTHER: sub = "Protect your Mothership and destroy theirs."; break;
        case M_KOTH: sub = std::string(portal ? "Hold the hill, which moves from part to part." : "Hold the hill in the middle.") + " First team to " + std::to_string(KOTH_GOAL) + " points wins."; break;
        case M_SIEGE: sub = "Blue attacks, Green defends: break the gates and take the Citadel before time runs out."; break;
        case M_CTF: sub = "Bring the enemy flag back to your own stand. First to " + std::to_string(CTF_GOAL) + " wins."; break;
        case M_ASSAULT: sub = portal ? "Blue attacks, Green defends: take a fortress's dominators to open its door, then destroy both sanctuaries."
                                     : "Blue attacks, Green defends: take every dominator to open the door, then destroy the sanctuary."; break;
        case M_SANDBOX: sub = "Free levels, any class, and a panel to spawn shapes and bosses."; break;
        default: break;
    }
    if (maze) sub += " Maze layout: " + mazeStyle_ + ".";
    if (mode == M_ASSAULT) sub += " Map: " + assaultMapName_ + ".";
    if (portal) sub += " Four parts, and wormholes are the only way between them.";
    sendBanner("NEW GAME: " + title, sub, C_GREEN);
}

std::string Room::summary() const {
    int tanks = 0, maxLevel = 0;
    double top = 0;
    std::string topName, topTank;
    for (Entity* e : ents) {
        if (e->dead || e->kind != K_TANK || e->tank->role != R_PLAYER) continue;
        tanks++;
        maxLevel = std::max(maxLevel, e->tank->level);
        if (e->tank->score >= top) { top = e->tank->score; topName = e->tank->name; topTank = TANKS[e->tank->def].name; }
    }
    char buf[400];
    std::snprintf(buf, sizeof(buf),
                  "%-5s tick %6d | ents %4zu  tanks %2d  food %3d  bullets %3d  traps %3d  drones %3d | top %s (%s) %.0f, max lvl %d",
                  key.c_str(), tickNo, ents.size(), tanks, countKind(K_FOOD), countKind(K_BULLET), countKind(K_TRAP),
                  countKind(K_DRONE), topName.c_str(), topTank.c_str(), top, maxLevel);
    std::string s = buf;
    s += " | kills " + std::to_string(statKills) + ", assists " + std::to_string(statAssists) + ", bosses " + std::to_string(statBossKills) +
         "/" + std::to_string(statBosses) + " (" + std::to_string(statGroups) + " groups), rounds " + std::to_string(statRounds);
    s += "\n      polygons: " + std::to_string(statCrashers) + " crashers, " + std::to_string(statMutations) + " mutated, " +
         std::to_string(statEvolved) + " evolved | " + std::to_string(statMerges) + " block merges | deaths " +
         std::to_string(statDeaths) + " (" + std::to_string(statCrasherDeaths) + " to crashers)";
    s += " | bounties " + std::to_string(statBounties) + ", dodges " + std::to_string(statDodges) + ", traps over the limit " + std::to_string(statTrapCaps);
    if (rushMode())
        s += " | wave " + std::to_string(wave_) + (mode == M_RUSH ? "/" + std::to_string(RUSH_WAVES) : " (best " + std::to_string(bestWave_) + ")") +
             ", bosses alive " + std::to_string(waveBosses_.size()) +
             ", sanctuaries " + std::to_string(sanctuariesAlive()) + ", wins " + std::to_string(statWins);
    if (mode == M_TAG) {
        s += " | tagged " + std::to_string(statTagged) + ", wins " + std::to_string(statWins) + ", teams:";
        for (int n : teamMembers()) s += " " + std::to_string(n);
    }
    if (mode == M_BR) s += std::string(" | battle ") + (brBegun_ ? "on" : "not begun") + ", wins " + std::to_string(statWins);
    if (mode == M_KOTH) s += " | hill " + std::to_string(hillScore_[0]) + ":" + std::to_string(hillScore_[1]) + ", wins " + std::to_string(statWins);
    if (mode == M_CTF)
        s += " | flags taken " + std::to_string(statFlagGrabs) + ", captured " + std::to_string(statFlagCaps) + ", score " + std::to_string(ctfScore_[0]) +
             ":" + std::to_string(ctfScore_[1]) + ", wins " + std::to_string(statWins);
    if (mode == M_SIEGE)
        s += " | map " + mazeStyle_ + ", taken " + std::to_string(siegeTaken_) + "/" + std::to_string(doms_.size()) + (siegeOver_ ? " (overtime)" : "") +
             ", wins " + std::to_string(statWins);
    if (mode == M_ASSAULT) {
        int open = 0, fallen = 0;
        for (size_t i = 0; i < assaultOpen_.size(); i++) { open += assaultOpen_[i]; fallen += assaultFallen_[i]; }
        s += " | map " + assaultMapName_ + ", Green holds " + std::to_string(assaultHeld()) + "/" + std::to_string(assaultDoms_.size()) + " dominators, doors open " +
             std::to_string(open) + "/" + std::to_string(assaultOpen_.size()) + ", sanctuaries fallen " + std::to_string(fallen) + ", " +
             std::to_string(assaultLeft()) + " s left" + (assaultPaused_ ? " (stopped)" : "") + ", wins " + std::to_string(statWins);
    }
    if (portal) s += " | wormholes: " + std::to_string(statHoleSets) + " sets, " + std::to_string(statWarps) + " trips";
    {   // status effects: how often each landed, and what the special rules did
        s += "\n      effects: poison " + std::to_string(statFx[ST_POISON]) + ", burn " + std::to_string(statFx[ST_BURN]) + ", frost " +
             std::to_string(statFx[ST_ICE]) + ", shock " + std::to_string(statFx[ST_SHOCK]) + ", acid " + std::to_string(statFx[ST_ACID]) + ", leech " +
             std::to_string(statFx[ST_LEECH]) + " | displaced " + std::to_string(statFxDisplaced) + ", refused " + std::to_string(statFxRefused) +
             " | kills by damage over time " + std::to_string(statDotKills) + ", thermal shocks " + std::to_string(statThermal) + ", jumps " +
             std::to_string(statJumps) + ", sparks " + std::to_string(statSparks) + ", tethers " + std::to_string(statTethers) +
             (statSentries ? ", sentries " + std::to_string(statSentries) : "");
    }
    if (mode == M_MOTHER) {
        s += " | wins " + std::to_string(statWins) + ", motherships:";
        for (const Dom& d : mothers_) {
            Entity* e = get(d.ent);
            s += " " + (e ? std::to_string(int(100 * e->hp / e->maxHp)) + "%" : std::string("-"));
        }
    }
    if (!doms_.empty()) {
        s += " | captures " + std::to_string(statCaptures) + ", wins " + std::to_string(statWins) + ", doms:";
        for (const Dom& d : doms_) {
            Entity* e = get(d.ent);
            s += std::string(" ") + (e ? (e->team >= 0 ? teamName(e->team) : "-") : "?");
        }
    }
    return s;
}
