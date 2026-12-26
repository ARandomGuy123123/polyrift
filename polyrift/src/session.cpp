// Players coming and going: connecting and disconnecting, the packets they send (onMessage), the
// dominator key, idle players, and the guard against guessing the developer code.
#include "room.hpp"
#include "room_internal.hpp"
#include "moderation.hpp"

#include <chrono>
#include <cstdio>
#include <initializer_list>
#include <iterator>

// Developer-code guessing protection, shared by every arena. Wrong codes are counted per address,
// so whoever is guessing locks out only their own address: the owner, coming from another one,
// still gets in with the right code. (Up to v8 one count was kept for the whole server, and twenty
// wrong codes from anybody locked the owner out as well.)
//   - DEV_TRIES wrong codes from one address within DEV_WINDOW lock that address out for DEV_LOCK;
//     while it is locked not even the right code is accepted from it.
//   - Each further lock-out of the same address is twice as long, up to DEV_LOCK_MAX. An address
//     that sends no wrong code for DEV_FORGET starts afresh, and so does one that gets it right.
//   - One connection may send one code every DEV_PAUSE; a code sent sooner is not looked at.
// With a code of DEV_CODE_MIN characters or more (main.cpp refuses shorter ones) guessing is hopeless
// at these rates even from thousands of addresses, which is why no server-wide lock is needed.
namespace {
const int DEV_TRIES = 5;
const double DEV_WINDOW = 10 * 60;       // seconds
const double DEV_LOCK = 10 * 60;         // seconds, the first lock-out
const double DEV_LOCK_MAX = 6 * 60 * 60; // seconds, the longest
const double DEV_FORGET = 24 * 60 * 60;  // seconds
const double DEV_PAUSE = 1;              // seconds
const size_t DEV_TABLE = 4096;           // addresses remembered at most (the stalest goes first)

struct DevGuard {
    int fails = 0;     // wrong codes in the current window
    int locks = 0;     // lock-outs so far: each one doubles the next
    double lastFail = 0, lockedUntil = 0;
};
std::unordered_map<std::string, DevGuard> g_devGuard;

double devClock() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() + Room::devClockShift;
}

// Room for one more address: drop the ones whose count no longer matters, then the stalest.
void devGuardMakeRoom(double now) {
    if (g_devGuard.size() < DEV_TABLE) return;
    for (auto it = g_devGuard.begin(); it != g_devGuard.end();)
        it = (now >= it->second.lockedUntil && now - it->second.lastFail > DEV_WINDOW) ? g_devGuard.erase(it) : std::next(it);
    while (g_devGuard.size() >= DEV_TABLE) {
        auto oldest = g_devGuard.begin();
        for (auto it = g_devGuard.begin(); it != g_devGuard.end(); ++it)
            if (it->second.lastFail < oldest->second.lastFail) oldest = it;
        g_devGuard.erase(oldest);
    }
}

bool sameCode(const std::string& a, const std::string& b) {  // compare without stopping at the first difference
    unsigned diff = unsigned(a.size() ^ b.size());
    for (size_t i = 0; i < a.size(); i++) diff |= unsigned(a[i] ^ b[i % std::max<size_t>(1, b.size())]);
    return diff == 0;
}
}  // namespace

size_t Room::devGuardCount() { return g_devGuard.size(); }
void Room::devGuardClear() { g_devGuard.clear(); }

void Room::addClient(Client* c) {
    c->room = this;
    c->tankId = 0;
    c->keepScore = c->keepFree = 0;
    c->spectate = 0;
    c->played = false;
    c->dev = false;
    c->devTries = 0;
    c->inDom = false;
    c->domReadyTick = 0;
    c->leashWarnTick = -100000;
    c->uid = nextClientUid_++;
    c->lastActTick = tickNo;
    c->lastInput = 0xffffffffu;
    c->idleWarned = false;
    c->sandSayTick = -100000;
    c->waveAt = 0;
    c->waveWait = false;
    c->team = -1;  // chosen at first spawn so menu spectators don't skew team balance
    c->cam = {W / 2, H / 2};
    c->seen.clear();  // a new arrival has been sent nothing yet: its first snapshot is all full records
    c->snapSeq = 0;
    c->snapQuiet = 1 << 20;
    c->token.clear();  // (the tab sends it next: packet 11)
    c->removed = false;
    c->helpTick = -100000;
    c->chatOwnTick = tickNo;  // (a new connection is no way to a line of its own)
    c->backTeam = -1;
    clients.push_back(c);
    sendInit(*c);
}

void Room::removeClient(Client* c) {
    if (c->inDom) releaseDominator(*c);  // the seat goes back to the computer: what leaves is the player's own tank
    // Keep the tank: a tab that sent its token gets a minute to come back to its tank.
    if (holdTank(*c)) {
        c->tankId = 0;
    } else if (Entity* e = get(c->tankId)) {
        e->tank->client = nullptr;
        if (e->tank->role == R_PLAYER) {
            e->hp = 0;  // reaped on the next tick
            e->cause = nullptr;
            // Closing the tab is no way out of a fight. A tank that goes with its connection (no
            // token, or its address at Room::tanksPerAddr) while a tank of another team has hit it
            // lately is destroyed by that tank: the kill, the bounty and, in Tag, the change of
            // team go as if it had landed the last shot. Otherwise nobody is credited, as before.
            const Entity* k = tickNo - e->lastHitTick < COMBAT_LOG_TICKS ? fighter(e->lastHitBy) : nullptr;
            if (!(k && k != e && k->tank && k->team != e->team) && e->st && e->st->dot(tickNo)) {
                // No direct hit lately, but Poison, Burn or a Leech tether is still eating at it (a
                // toxic cloud poisons without a hit): the one doing the most damage gets the kill,
                // as dotHurt would have given it.
                const auto& s = *e->st;
                uint32_t by = 0;
                float most = 0;
                if (s.active(ST_POISON, tickNo))
                    for (int i = 0; i < s.pStacks && i < 3; i++)
                        if (s.pDps[i] > most) { most = s.pDps[i]; by = s.pBy[i]; }
                if (s.active(ST_BURN, tickNo) && s.bDps > most) { most = s.bDps; by = s.bBy; }
                if (s.active(ST_LEECH, tickNo) && s.lDps > most) { most = s.lDps; by = s.lBy; }
                k = fighter(by);
                if (k && k->tank) { e->lastHitBy = by; e->lastHitTeam = k->team; }
            }
            if (k && k != e && k->tank && k->team != e->team) {
                e->lastHitTick = tickNo;  // (still inside onTankDeath's window when it is reaped)
                const bool countsKill = k->tank->role == R_PLAYER || k->tank->client;  // a tank, a bot, or a seat a player drives
                if (mode == M_TAG && closeAt_ < 0 && countsKill && k->team >= 0 && k->team < teamCount_) c->team = k->team;  // (tagRemember, below)
            } else {
                e->lastHitBy = 0;
                e->lastHitTick = -100000;
            }
        }
    }
    tagRemember(*c);  // Tag: reloading the page is not a way out of the team that tagged you
    c->inDom = false;
    clients.erase(std::remove(clients.begin(), clients.end(), c), clients.end());
    c->room = nullptr;
}

void Room::onMessage(Client& c, const uint8_t* data, size_t n) {
    ByteReader r(data, n);
    uint32_t op = r.u8();
    if (!r.ok) return;
    Entity* e = get(c.tankId);
    // A tank out of health is only waiting to be cleared away on the next tick: it takes no other class, no seat and no
    // repair. (Each of those could bring it back: a class change a tick in the Sandbox kept an arena from ever closing.)
    if (e && e->hp <= 0 && (op == 3 || op == 6 || op == 10)) return;
    // Idle players (Room::idleLogic): every message is something the player did, except a
    // keep-alive (4), a latency probe (8) and an input (1), which the browser sends thirty times a
    // second whether anyone is there or not. An input only counts when its keys have changed.
    auto active = [&]() {
        c.lastActTick = tickNo;
        c.idleWarned = false;
    };
    // (On the death screen only Play counts: there is nothing else to do there, and a page that goes on sending
    // things would hold its place on the team for ever without playing.)
    if (op == 0 || (e && (op == 2 || op == 3 || op == 5 || op == 6 || op == 7 || op == 9 || op == 10 || op == 12))) active();
    switch (op) {
        case 0: {  // spawn: name
            if (e) return;
            if (closing() || (rushMode() && closeAt_ >= 0 && allLostTick_ >= 0)) {  // (a lost Boss Rush too: nobody comes back once the defeat is announced)
                if (send) send(c, "{\"t\":\"closed\"}", false);
                return;
            }
            if (rushMode() && closeAt_ < 0 && allLostTick_ >= 0) {  // nowhere to spawn until a sanctuary is restored
                if (send) send(c, "{\"t\":\"nospawn\"}", false);
                return;
            }
            if (mode == M_BR && brBegun_) {  // Battle Royale: watch this one, play the next
                if (send) send(c, "{\"t\":\"nospawn\",\"why\":\"The battle has begun. You can watch it and join the next one.\"}", false);
                return;
            }
            if (players() >= maxPlayers) {
                if (send) send(c, "{\"t\":\"full\"}", false);
                return;
            }
            std::string name = mod::filter(sanitizeName(r.rest()));
            if (name.empty()) name = "Unnamed";
            c.name = name;
            if (!c.played) {
                int back = tagRecall(c);  // Tag: a player who left a moment ago comes back on the same team
                // (Known by their token, a player whose tank was destroyed while they were away comes
                // back on the team it was on then, unless that team is out of the game.)
                if (const int bt = c.backTeam; mode == M_TAG && bt >= 0 && bt < teamCount_ && !(tagSeen_[bt] && teamMembers()[size_t(bt)] == 0))
                    back = bt;
                c.backTeam = -1;
                c.team = back >= 0 ? back : smallestTeam();
                c.played = true;
                c.playedTick = tickNo;
            }
            if (mode == M_SIEGE && siegeWave > 0 && c.team == 0 && tickNo < c.waveAt) {  // Siege respawn waves: wait for the others
                c.waveWait = true;
                sendMsg(&c, "You rejoin the attack with the next wave, in " + secondsText((c.waveAt - tickNo) / TICK_RATE + 1) + ".");
                break;
            }
            spawnPlayer(c);
            break;
        }
        case 1: {  // input: flags, aim offset
            uint32_t flags = r.u8();
            float dx = r.f32(), dy = r.f32();
            if (!r.ok || !e || !std::isfinite(dx) || !std::isfinite(dy)) return;
            TankData& t = *e->tank;
            t.move = {float((flags >> 3) & 1) - float((flags >> 2) & 1), float((flags >> 1) & 1) - float(flags & 1)};
            t.aim = {clampf(dx, -5000, 5000), clampf(dy, -5000, 5000)};
            t.fire = (flags & 16) != 0;
            t.alt = (flags & 32) != 0;
            t.lvlKey = (flags & 64) != 0;
            t.manual = (flags & 128) != 0;
            // An optional second flag byte (newer clients): bit 0 = reverse tank.
            uint32_t more = r.left() ? r.u8() : 0;
            t.reverse = (more & 1) != 0 && t.role == R_PLAYER;
            // A key or a button went down or up: somebody is there. (The aim alone does not say so:
            // autospin turns it without anyone at the keyboard.)
            if (const uint32_t keysNow = (flags & 0xff) | ((more & 0xff) << 8); keysNow != c.lastInput) {
                c.lastInput = keysNow;
                active();
            }
            break;
        }
        case 2: {  // spend a skill point
            uint32_t i = r.u8();
            if (!r.ok || !e || i >= S_COUNT || e->tank->role != R_PLAYER) return;
            TankData& t = *e->tank;
            const TankDef& d = TANKS[t.def];  // each class has its own stats and cap (the Smasher line: five stats, 10 each)
            if (t.skillPts > 0 && ((d.statMask >> i) & 1) && t.skills[i] < d.statCap) {
                t.skills[i]++;
                t.skillPts--;
                refresh(*e);
            }
            break;
        }
        case 3: {  // upgrade class
            uint32_t def = r.u16();
            if (!r.ok || !e || e->tank->role != R_PLAYER) return;
            if (c.dev) {  // developers may become anything, computer-controlled classes included
                if (def < TANKS.size()) {
                    setDef(*e, int(def));
                    e->hp = e->maxHp;
                }
                break;
            }
            if (mode == M_SANDBOX) {  // Sandbox: any playable class at any level
                if (def < TANKS.size() && !TANKS[def].hidden) {
                    setDef(*e, int(def));
                    e->hp = e->maxHp;
                }
                break;
            }
            for (int o : upgradeOptions(*e->tank))
                if (uint32_t(o) == def) {
                    setDef(*e, o);
                    break;
                }
            break;
        }
        case 5: {  // developer code, or a staff token (moderation.cpp): the same box, the same guard against guessing
            std::string code = r.rest();
            if (!c.codesOk && !c.dev) {
                // A page that is not known to be this server's own: its codes are neither tried nor counted
                // as wrong, so another site's page cannot lock this address (and the owner on it) out.
                if (send) send(c, "{\"t\":\"dev\",\"ok\":0,\"foreign\":1}", false);
                break;
            }
            const double now = devClock();
            // (A developer may still sign in as staff: what they send is only taken as said already when it cannot be a token.)
            bool ok = c.dev && (!c.codesOk || !mod::hasTokens() || sameCode(code, devCode));
            int role = 0;  // a staff token matched: the role it gives
            double wait = 0;  // seconds until another code is worth sending (0 = this one was looked at and is wrong)
            if (!ok && (!devCode.empty() || mod::hasTokens())) {
                DevGuard* g = nullptr;
                if (!c.addr.empty()) {
                    auto it = g_devGuard.find(c.addr);
                    if (it != g_devGuard.end()) {
                        if (now >= it->second.lockedUntil && now - it->second.lastFail > DEV_FORGET) g_devGuard.erase(it);
                        else g = &it->second;
                    }
                }
                if (g && now < g->lockedUntil) {
                    wait = g->lockedUntil - now;  // this address is locked out: the code is not even looked at
                } else if (now < c.devNext) {
                    wait = c.devNext - now;       // too soon after this connection's last code
                } else if (c.addr.empty() && c.devTries >= DEV_TRIES) {
                    wait = DEV_LOCK;              // no address to count by (tests only): five tries per connection
                } else {
                    c.devNext = now + DEV_PAUSE;
                    if (!devCode.empty() && int(code.size()) <= DEV_CODE_MAX && sameCode(code, devCode)) {
                        ok = true;
                        if (g) g_devGuard.erase(c.addr);
                    } else if ((role = mod::roleFor(code)) != 0) {
                        if (g) g_devGuard.erase(c.addr);
                    } else {
                        c.devTries++;
                        if (!c.addr.empty()) {
                            if (!g) {
                                devGuardMakeRoom(now);
                                g = &g_devGuard[c.addr];
                            }
                            if (now - g->lastFail > DEV_WINDOW) g->fails = 0;
                            g->lastFail = now;
                            if (++g->fails >= DEV_TRIES) {  // this address is guessing: shut the door on it, and on nobody else
                                g->fails = 0;
                                g->locks++;
                                wait = std::min(DEV_LOCK_MAX, DEV_LOCK * double(1 << std::min(g->locks - 1, 10)));
                                g->lockedUntil = now + wait;
                                std::string shown;
                                for (char ch : c.addr)
                                    if (ch > 32 && ch < 127) shown += ch;
                                if (!devQuiet)
                                    std::printf("[dev] %d wrong developer codes from %s; that address is locked out for %d minutes\n",
                                                DEV_TRIES, shown.c_str(), int(wait / 60));
                            }
                        }
                    }
                }
            }
            if (role) {  // staff: the role for this connection, and nothing else
                if (role > c.role) {
                    c.role = uint8_t(role);
                    mod::opLog("[slot " + slot + "] " + (c.addr.empty() ? std::string("?") : c.addr) + " signed in as " + mod::roleName(role));
                }
                if (send) send(c, std::string("{\"t\":\"role\",\"role\":\"") + mod::roleName(c.role) + "\"}", false);
                break;
            }
            if (ok) c.dev = true;
            if (send) {
                std::string reply = ok ? "{\"t\":\"dev\",\"ok\":1}" : c.dev ? "{\"t\":\"dev\",\"ok\":1,\"bad\":1" : "{\"t\":\"dev\",\"ok\":0";  // (bad: a developer already, but what they sent now was not accepted)
                if (!c.dev && devCode.empty() && !mod::hasTokens()) reply += ",\"off\":1}";  // this server has no developer code at all
                else if (!ok && wait > 0) reply += ",\"wait\":" + std::to_string(int(std::ceil(wait))) + "}";
                else if (!ok) reply += "}";
                send(c, reply, false);
            }
            if (ok && e && e->tank->role == R_PLAYER) {  // already playing: switch straight away
                addFreeScore(*e, levelScore(MAX_LEVEL) - e->tank->score);
                setDef(*e, tankIndex("Developer"));
            }
            break;
        }
        case 6:  // take control of one of your team's dominators, or let go of it
            toggleDominator(c);
            break;
        case 7: {  // self-destruct: only while the tank is still spawn-protected, so it can undo a bad
                   // spawn but never get a tank out of a fight, deny a kill or serve as a quick trip home
            if (!e || e->tank->role != R_PLAYER || closing() || e->tank->invuln <= 0) return;
            e->tank->invuln = 0;
            e->hp = 0;
            e->cause = "self-destruct";
            break;
        }
        case 8: {  // latency probe: send the client's number straight back
            uint32_t v = r.u32();
            if (r.ok && send) send(c, "{\"t\":\"pong\",\"v\":" + std::to_string(v) + "}", false);
            break;
        }
        case 9:   // chat: one line, to everyone in the arena (a line starting with $ is a command: moderation.cpp)
        case 12:  // team chat: one line, to the sender's team only
            chatLine(c, e, r.rest(), op == 12);
            break;
        case 10:  // Sandbox: spawn shapes and bosses, set a level, add bots...
            sandboxCommand(c, r);
            break;
        case 11: {  // keep the tank: the tab's token, sent as soon as the connection opens
            // Exactly TOKEN_BYTES bytes, and once per connection (a tab whose tank another tab took
            // over is told so and sends a new one: takeOver clears it).
            if (n != 1 + TOKEN_BYTES || !c.token.empty() || c.removed) return;
            std::string token(reinterpret_cast<const char*>(data) + 1, TOKEN_BYTES);
            // The same token on another connection in this arena: a tab that reconnected before the
            // server noticed its old connection had died, or a copy of the tab. Either way one tank
            // has one player: the newest connection gets it and the other goes back to the start screen.
            for (size_t i = 0; i < clients.size(); i++)
                if (clients[i] != &c && !clients[i]->removed && sameCode(clients[i]->token, token)) takeOver(*clients[i]);  // (kicked: its tank goes with it)
            c.token = std::move(token);
            resumeTank(c);
            break;
        }
        default:  // 4 = keep-alive ping; the network layer has already noted the activity
            break;
    }
}

// Domination: a player may sit in one of their team's dominators. Their own tank is put away
// (class, skills and score are remembered) and comes back at the base when they let go.
void Room::toggleDominator(Client& c) {
    if (c.inDom) {
        releaseDominator(c);
        sendMsg(&c, "You are back in your own tank.");
        return;
    }
    Entity* e = get(c.tankId);
    if (!e || (doms_.empty() && mothers_.empty()) || closing() || e->tank->role != R_PLAYER) return;
    TankData& t = *e->tank;
    const bool ship = !mothers_.empty();  // Mothership mode: the seat is the team's Mothership
    if (tickNo < c.domReadyTick) {  // just out of a seat: the key is not a way to hop in and out of the fight
        sendMsg(&c, std::string(ship ? "You can drive the Mothership again in " : "You can control a dominator again in ") +
                        secondsText((c.domReadyTick - tickNo) / TICK_RATE + 1) + ".");
        return;
    }
    if (tickNo - t.lastHurt < 5 * TICK_RATE) {
        sendMsg(&c, ship ? "You cannot take over the Mothership while under fire." : "You cannot take control of a dominator while under fire.");
        return;
    }
    // Damage over time is no hit for lastHurt, but the seat would still be a way out of it: the tank is
    // put away and the one that comes back has no effects on it, so a lethal dose would be shrugged
    // off and its owner would lose the kill. (Upgrading is no way out either: setDef.)
    if (e->st && e->st->dot(tickNo)) {
        sendMsg(&c, std::string(ship ? "You cannot take over the Mothership" : "You cannot take control of a dominator") +
                        " while poisoned, burning or leeched.");
        return;
    }
    // The nearest seat within reach: a free one, or failing that one whose driver has had their
    // turn (SEAT_TURN) and now hands over. The tank has to be beside the seat: it is put away
    // where it stands and comes back there, so the key takes nobody across the map.
    Entity *best = nullptr, *handover = nullptr;
    float bestD = SEAT_RANGE * SEAT_RANGE, handD = SEAT_RANGE * SEAT_RANGE;
    bool any = false, near = false;
    int wait = 0;  // seconds until the nearest occupied seat in reach can be taken over
    for (const std::vector<Dom>* seats : {&doms_, &mothers_})
        for (const Dom& d : *seats) {
            Entity* de = get(d.ent);
            if (!de || de->hp <= 0 || de->team != e->team) continue;
            if (de->tank->role != R_DOM && de->tank->role != R_MOTHER) continue;
            if (mode == M_SIEGE && de->team == 0) continue;  // Siege: a gate the attackers took cannot be manned
            if (mode == M_ASSAULT && de->tank->invincible && de->team == 0) continue;  // Assault: nor can a fallen sanctuary (weaponless, and it cannot be hurt)
            any = true;
            float dd = (de->pos - e->pos).len2();
            if (dd > SEAT_RANGE * SEAT_RANGE) continue;
            near = true;
            if (const Client* driver = de->tank->client) {
                const int left = SEAT_TURN * TICK_RATE - (tickNo - driver->domSince);
                if (left > 0) wait = wait ? std::min(wait, left / TICK_RATE + 1) : left / TICK_RATE + 1;
                else if (dd < handD) { handD = dd; handover = de; }
            } else if (dd < bestD) {
                bestD = dd;
                best = de;
            }
        }
    if (!best && handover) {  // a team-mate has had the seat long enough: they get their own tank back
        Client& old = *handover->tank->client;
        releaseDominator(old);
        sendMsg(&old, ship ? "A team-mate has taken over the Mothership. You are back in your own tank."
                           : "A team-mate has taken over the dominator. You are back in your own tank.");
        best = handover;
        statHandovers++;
    }
    if (!best) {
        std::string why;
        if (!any)
            why = ship ? "Your team has no Mothership to drive."
                       : mode == M_SIEGE ? (e->team == 0 ? "In Siege a captured gate cannot be controlled." : "Your team has no dominator to control.")
                                         : "Your team has no dominator to control. Capture one first.";
        else if (!near)
            why = ship ? "Get closer to your Mothership to drive it." : "Get closer to one of your team's dominators to control it.";
        else
            why = std::string(ship ? "A team-mate is driving your Mothership." : "A team-mate is controlling that dominator.") + " You can take over in " +
                  secondsText(std::max(1, wait)) + ".";
        sendMsg(&c, why);
        return;
    }
    c.domHp = e->maxHp > 0 ? clampf(e->hp / e->maxHp, 0, 1) : 1;
    c.domShield = e->maxShield > 0 ? clampf(e->shield / e->maxShield, 0, 1) : 0;
    c.domPos = e->pos;
    c.domHurtAgo = std::clamp(tickNo - t.lastHurt, 0, 100000);
    c.domHits = e->hits;
    c.domHitBy = e->lastHitBy;
    c.domHitTeam = e->lastHitTeam;
    c.domHitTick = e->lastHitTick;
    c.domSince = tickNo;
    c.domScore = t.score;
    c.domFree = t.freeScore;
    c.domDef = t.def;
    c.domPts = t.skillPts;
    for (int i = 0; i < S_COUNT; i++) c.domSkills[i] = t.skills[i];
    c.domKills = t.kills;
    c.domAssists = t.assists;
    c.domBossKills = t.bossKills;
    c.domPolys = t.polys;
    c.domSpawn = t.spawnTick;
    c.domTank = e->id;
    t.client = nullptr;
    e->dead = true;  // put away quietly: no death screen, no kill credit (its drones notice and vanish)
    best->tank->client = &c;
    best->tank->fire = false;
    best->tank->move = {};
    c.tankId = best->id;
    c.inDom = true;
    c.spectate = 0;
    sendMsg(&c, best->tank->role == R_MOTHER ? "You are driving the Mothership: move, aim and click to send its drones. Press the same key again to leave it."
                                             : "You are controlling a dominator. Press the same key again to leave it.");
}

void Room::releaseDominator(Client& c) {
    if (!c.inDom) return;
    c.inDom = false;
    // The tank comes back where it was put away. A Mothership moves, so its driver comes back beside it.
    Vec2 at = c.domPos;
    if (Entity* d = get(c.tankId))
        if ((d->tank->role == R_DOM || d->tank->role == R_MOTHER) && d->tank->client == &c) {
            d->tank->client = nullptr;
            // (Override too: left on, a sanctuary's turrets would never heal again, nor a Mothership's drones guard it.)
            d->tank->fire = d->tank->alt = d->tank->manual = false;
            d->tank->move = {};
            d->tank->ai.target = 0;
            if (d->tank->role == R_MOTHER)
                for (int tries = 0; tries < 16; tries++) {
                    const Vec2 p = d->pos + fromAngle(rng_.range(0, TAU), d->size + rng_.range(150, 360));
                    if (openSpot(p, 50)) { at = p; break; }
                }
        }
    Entity* e = spawnTank(c.name, c.team, c.domScore, &c, -1, c.domFree);
    TankData& t = *e->tank;
    e->pos = at;  // (before setDef: a Necromancer's first drones are put round the tank, and in a portal version its base can be in another part)
    setDef(*e, std::clamp(c.domDef, 0, int(TANKS.size()) - 1));
    // Its skills as they were. Levels gained from the score earned in the seat bring their skill
    // points with them: what is left to spend is what the tank's level gives, less what is spent.
    // (This used to put back the old number of unspent points, which threw those points away.)
    int spent = 0;
    for (int i = 0; i < S_COUNT; i++) {
        t.skills[i] = c.domSkills[i];
        spent += t.skills[i];
    }
    t.skillPts = std::max(c.domPts, skillPointsAt(t.level) - spent);
    t.kills = c.domKills;
    t.assists = c.domAssists;
    t.bossKills = c.domBossKills;
    t.polys = c.domPolys;
    t.spawnTick = c.domSpawn;
    refresh(*e);
    // As it left: the same place, the same health and shield, and no spawn protection. The key
    // is neither a repair nor a trip home (it used to be both: full health at the base).
    e->hp = e->maxHp * clampf(c.domHp, 0.01f, 1);
    e->shield = e->maxShield * clampf(c.domShield, 0, 1);
    t.invuln = 0;
    t.stirred = true;
    t.lastHurt = tickNo - std::clamp(c.domHurtAgo, 0, 100000);
    e->hits = std::move(c.domHits);  // and whoever wore it down still has their part in it
    c.domHits.clear();
    e->lastHitBy = c.domHitBy;
    e->lastHitTeam = c.domHitTeam;
    e->lastHitTick = c.domHitTick;
    for (const std::vector<Entity*>* list : {&ents, &pending_})  // what it had damaged before it was put away goes on counting as its own...
        for (Entity* o : *list) {
            for (Entity::Hit& h : o->hits)
                if (h.by == c.domTank) h.by = e->id;
            if (o->lastHitBy == c.domTank) o->lastHitBy = e->id;
            if (o->st) o->st->handOn(c.domTank, e->id);
            if ((o->kind == K_BULLET || o->kind == K_TRAP) && o->owner == c.domTank) {  // ...and so do its shots in the air and the traps it laid
                o->owner = e->id;
                if (o->kind == K_TRAP && TANKS[size_t(t.def)].maxTraps > 0) t.traps.push_back(o->id);
            }
        }
    for (Client* o : clients) {  // (...and what it did to a tank that is put away itself)
        for (Entity::Hit& h : o->domHits)
            if (h.by == c.domTank) h.by = e->id;
        if (o->inDom && o->domHitBy == c.domTank) o->domHitBy = e->id;
    }
    c.domTank = 0;
    c.tankId = e->id;
    c.domReadyTick = tickNo + SEAT_COOLDOWN * TICK_RATE;
}

Client* Room::clientByUid(uint32_t uid) const {
    for (Client* c : clients)
        if (c->uid == uid) return c;
    return nullptr;
}

// ============================================================ idle players
// A browser keeps its connection alive by itself, so a player who has walked away used to stay in
// the game for ever: a tank standing in the base, a place on a team, a bot kept out, and in Tag a
// team that could not be finished off while its last member sat on the death screen. Now a player
// who does nothing for idleTicks is warned, and IDLE_WARN seconds later is sent back to the start
// screen. They stay connected and can press Play again; until then they count as a spectator.
void Room::idleLogic() {
    if (idleTicks <= 0) return;
    for (Client* c : clients) {
        if (!c->played) continue;  // on the start screen: holds no place
        Entity* e = get(c->tankId);
        // On the death screen with no way back in yet (the arena is closing, the battle is on, the
        // sanctuaries are down, waiting for the wave): that is not idling.
        const bool noWayIn = closing() || (mode == M_BR && brBegun_) || (rushMode() && allLostTick_ >= 0) || c->waveWait;
        if (!e && noWayIn) {
            c->lastActTick = tickNo;
            continue;
        }
        const int limit = e ? idleTicks : std::max(idleTicks / 2, 20 * TICK_RATE);  // the death screen: half as long
        const int idle = tickNo - c->lastActTick;
        if (idle >= limit) {
            dropIdle(*c);
        } else if (e && !c->idleWarned && idle >= std::max(limit - IDLE_WARN * TICK_RATE, limit / 2)) {  // (never before half the time is up: with a short limit the warning used to come every second)
            c->idleWarned = true;
            sendMsg(c, "Are you still there? Press a key or click within " + secondsText(std::max(1, (limit - idle) / TICK_RATE)) +
                           ", or you will be sent back to the start screen.");
        }
    }
}

void Room::dropIdle(Client& c) {
    tagRemember(c);  // Tag: sitting it out on the death screen is no way out of a team either
    if (c.inDom) releaseDominator(c);  // (the seat goes back to the computer; the tank it returns is removed below)
    if (Entity* e = get(c.tankId)) {
        c.keepScore = std::min(std::floor(e->tank->score * 0.33), levelScore(30));  // what a destroyed tank keeps
        c.keepFree = keptFree(*e->tank, c.keepScore);
        e->tank->client = nullptr;
        e->tank->invuln = 0;
        e->hp = 0;  // reaped on the next tick: no kill credit, no death screen
        e->lastHitBy = 0;
        e->lastHitTick = -100000;
        e->cause = nullptr;
    }
    c.tankId = 0;
    c.played = false;  // a spectator again: no place on a team, and a bot may come back
    c.team = -1;
    c.spectate = 0;
    c.waveWait = false;
    c.idleWarned = false;
    c.lastActTick = tickNo;
    statIdle++;
    if (send) send(c, "{\"t\":\"nospawn\",\"why\":\"You were away for a while, so your tank was removed. Press Play to rejoin.\"}", false);
}

// ============================================================ keep the tank
// A tab that closes, reloads or loses its connection used to take its tank with it: one dropped
// connection on a phone cost a whole game. Now a tab sends a random token as soon as it connects
// (packet 11; public/net.js keeps it for the life of the tab), and when its connection goes:
//   - a live tank stays where it is for HOLD_TANK seconds, with nobody at the controls. It stands
//     still, does not fire, and can be shot at and destroyed like any other tank;
//   - the same tab coming back to this arena in that time gets the tank back, exactly as it was,
//     and goes straight back into play;
//   - otherwise it is removed as before, and the score a destroyed tank carries over (keepScore)
//     is kept for the token for HOLD_SCORE seconds. So is the score of a player who leaves from the
//     start screen or the death screen, and of a tank destroyed while its player was away.
// Players are told apart by the token alone, never by their address: two people behind one
// router are two tabs with two tokens. A copy of a tab carries the same token, so a token is in
// one connection at a time (Room::takeOver). A new game forgets everything (resetArena).

bool Room::holdTank(Client& c, bool handover) {
    if (c.token.empty() || c.removed) return false;   // no token: the old way. Kicked or banned: they lose their tank
    if (c.inDom) releaseDominator(c);    // the seat goes back to the computer; their own tank comes back where they left it
    Held h;
    h.token = c.token;
    h.name = c.name;
    h.addr = c.addr;
    h.team = c.team;
    h.uid = c.uid;
    h.playedTick = c.playedTick;
    h.dev = c.dev;
    Entity* e = get(c.tankId);
    const bool mine = e && !e->dead && e->kind == K_TANK && e->tank->role == R_PLAYER && e->tank->client == &c;
    const bool live = mine && e->hp > 0;
    // One address, at most tanksPerAddr tanks in the whole server, waiting ones included. Past that
    // the tank is not kept: it goes with its connection (removeClient), as before tokens. Its score
    // is not kept for the token either: a record would cost nothing to make, and enough of them would
    // push the genuine ones out of the arena's HELD_MAX. (A tank handed straight to another tab of
    // the same player is not left waiting, so the limit does not apply to it.)
    if (live && !handover && tanksPerAddr > 0 && !c.addr.empty() && tanksFrom(c.addr, &c) >= tanksPerAddr) {
        statHoldRefused++;
        return false;
    }
    if (live) {
        TankData& t = *e->tank;
        t.client = nullptr;
        // Nobody at the controls: it stops, holds its fire, and its turrets and drones wait for
        // orders that do not come (override). No spawn protection either: it is fair game.
        t.move = {};
        t.fire = t.alt = t.lvlKey = t.reverse = false;
        t.manual = true;
        t.invuln = 0;
        h.tank = e->id;
        h.until = tickNo + HOLD_TANK * TICK_RATE;
        c.tankId = 0;
        statHeld++;
    } else if (mine) {  // destroyed since the last tick: onTankDeath finds the record and puts there what the tank carries over
        e->tank->client = nullptr;
        h.tank = e->id;
        h.until = tickNo + HOLD_SCORE * TICK_RATE;
        c.tankId = 0;
    } else if (c.keepScore > 0) {
        h.keep = c.keepScore;
        h.keepFree = c.keepFree;
        h.until = tickNo + HOLD_SCORE * TICK_RATE;
    } else {
        return false;
    }
    c.keepScore = c.keepFree = 0;  // (it is the record's now)
    if (held_.size() >= HELD_MAX) {  // full: the oldest record without a tank goes (tanks are few: one per player at most)
        for (auto it = held_.begin(); it != held_.end(); ++it)
            if (!it->tank) { held_.erase(it); break; }
    }
    if (held_.size() >= HELD_MAX && !h.tank) return false;
    held_.push_back(std::move(h));
    return held_.back().tank != 0;
}

void Room::resumeTank(Client& c) {
    if (c.token.empty() || c.tankId || c.inDom) return;  // (this connection plays already: what was kept waits, and runs out)
    // A tank waiting for this token comes first...
    for (size_t i = 0; i < held_.size(); i++) {
        Held& h = held_[i];
        if (!h.tank || !sameCode(h.token, c.token)) continue;
        Entity* e = get(h.tank);
        if (!e || e->dead || e->hp <= 0 || e->tank->client || e->tank->role != R_PLAYER) continue;  // (on its way out: the record turns into a score)
        const Held back = h;
        held_.erase(held_.begin() + long(i));
        // Everything that was this player's is theirs again, the Sandbox's bosses and bots
        // (known by uid) and developer mode included.
        e->tank->client = &c;
        c.tankId = e->id;
        c.name = back.name;
        c.team = back.team;
        c.uid = back.uid;
        c.playedTick = back.playedTick;
        c.dev = c.dev || back.dev;
        c.played = true;
        c.keepScore = c.keepFree = 0;
        c.spectate = 0;
        c.waveWait = false;
        c.lastActTick = tickNo;
        c.idleWarned = false;
        c.cam = e->pos;
        if (mode == M_TAG) tagRecall(c);  // (the team was noted by address when the tab closed: the tank has it already)
        statResumed++;
        if (send) send(c, "{\"t\":\"resume\",\"name\":\"" + jsonEscape(c.name) + "\",\"dev\":" + (c.dev ? "1" : "0") +
                           ",\"grow\":" + std::to_string(int(e->tank->sizeMul * 100 + 0.5f)) + "}", false);  // grow: the size tool's percentage
        sendMsg(&c, "Welcome back: your tank waited for you.");
        return;
    }
    // ...then the score that was kept: the largest, if there are several.
    double keep = 0, keepFree = 0;
    std::string fate;
    int team = -1;
    bool found = false;
    for (auto it = held_.begin(); it != held_.end();) {
        if (it->tank || !sameCode(it->token, c.token)) { ++it; continue; }
        found = true;
        if (it->keep >= keep) { keep = it->keep; keepFree = it->keepFree; team = it->team; }
        if (!it->fate.empty()) fate = it->fate;
        it = held_.erase(it);
    }
    if (!found) return;
    if (keep > c.keepScore) {
        c.keepScore = keep;
        c.keepFree = keepFree;
    }
    if (mode == M_TAG && team >= 0) c.backTeam = team;  // Tag: back on the team it was on (spawnPlayer checks it is still in the game)
    if (send && (keep > 0 || !fate.empty())) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.0f", keep);
        send(c, "{\"t\":\"away\",\"keep\":" + std::string(buf) + ",\"fate\":\"" + jsonEscape(fate) + "\"}", false);
    }
}

void Room::takeOver(Client& o) {
    tagRemember(o);
    const bool hadTank = holdTank(o, true);  // as if that tab had closed: resumeTank then hands the tank on
    // A tank destroyed since the last tick is not held, and is reaped after o may have closed: it must not point at o.
    if (Entity* e = get(o.tankId); e && e->tank && e->tank->client == &o) e->tank->client = nullptr;
    o.token.clear();  // it sends a new one (net.js does when it is told why)
    // The tab taking over inherits o's uid with the tank (holdTank kept it in the record), so o
    // becomes a newcomer with a number of its own: two clients must never share one (the Sandbox
    // knows whose bosses, bots and polygons are whose, and who is host, by it).
    o.uid = nextClientUid_++;
    o.tankId = 0;
    o.played = false;  // a spectator again, like a player sent back for idling
    o.team = -1;
    o.spectate = 0;
    o.waveWait = false;
    o.inDom = false;
    o.keepScore = o.keepFree = 0;
    o.lastActTick = tickNo;
    if (hadTank) statTakenOver++;
    if (send) send(o, "{\"t\":\"taken\"}", false);
}

void Room::forgetHeld(const std::string& token, const std::string& addr) {
    for (size_t i = 0; i < held_.size();) {
        const Held& h = held_[i];
        if (!(!token.empty() && h.token == token) && !(!addr.empty() && h.addr == addr)) { i++; continue; }
        if (Entity* e = get(h.tank)) {  // (reaped on the next tick: no kill credit)
            e->hp = 0;
            e->lastHitBy = 0;
            e->lastHitTick = -100000;
            e->cause = nullptr;
        }
        held_.erase(held_.begin() + long(i));
    }
}

void Room::holdLogic() {
    for (size_t i = 0; i < held_.size();) {
        Held& h = held_[i];
        if (h.tank) {
            Entity* e = get(h.tank);
            if (!e || e->dead || e->tank->client) {  // gone without passing through onTankDeath (or claimed): nothing to keep
                h.tank = 0;
                h.until = tickNo + HOLD_SCORE * TICK_RATE;
            } else if (e->hp > 0 && tickNo >= h.until) {
                // Nobody came back for it: removed as a closed tab's tank always was (reaped on
                // the next tick, no kill credit). onTankDeath turns the record into its score.
                e->hp = 0;
                e->lastHitBy = 0;
                e->lastHitTick = -100000;
                e->cause = nullptr;
            }
        }
        if (!h.tank && tickNo >= h.until) held_.erase(held_.begin() + long(i));
        else i++;
    }
}

Room::Held* Room::heldByTank(uint32_t id) {
    if (id)
        for (Held& h : held_)
            if (h.tank == id) return &h;
    return nullptr;
}

bool Room::heldTank(uint32_t id) const {
    if (id)
        for (const Held& h : held_)
            if (h.tank == id) return true;
    return false;
}

int Room::away() const {
    int n = 0;
    for (const Held& h : held_)
        if (h.tank) n++;
    return n;
}
