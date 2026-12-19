// Sandbox: the commands its panel sends, the host, and pruning summoned bosses.
#include "room.hpp"
#include "room_internal.hpp"

#include <initializer_list>
#include <iterator>

std::vector<int> Room::bossDefs() {
    std::vector<int> out;
    for (const BossKind& k : BOSS_KINDS) out.push_back(std::max(0, tankIndex(k.name)));
    return out;
}

// Message 10: what the Sandbox panel sends.  cmd, two small arguments, and a point relative to the tank.
//    1 spawn a polygon   a = shape, b = size (bits 0-1), crasher (bit 2), mutation (bits 3-5)
//    2 spawn a boss      a = its place in BOSS_KINDS
//    3 natural polygons  a = 1 on, 0 off (off also clears the map)
//    4 send away the bosses I summoned (the host: all of them)
//    5 set my level      a = level
//    6 bots              a = 1 one more, 0 one fewer (the last one I added; the host: any)
//    7 switch damage to my tank off or on
//    8 next bot difficulty (easy, normal, hard, mixed)
//    9 repair my tank
// 3 and 8 change the arena for everybody and are the host's alone (Room::sandHost).
void Room::sandboxCommand(Client& c, ByteReader& r) {
    if (mode != M_SANDBOX || closing()) return;
    Entity* e = get(c.tankId);
    if (!e || e->tank->role != R_PLAYER) return;
    const uint32_t cmd = r.u8(), a = r.u8(), b = r.u8();
    const float dx = r.f32(), dy = r.f32();
    if (!r.ok || !std::isfinite(dx) || !std::isfinite(dy)) return;
    // Six commands at once, then three a second: enough for play, too few to flood the arena.
    if (tickNo < c.sandTick) c.sandTick = tickNo;
    c.sandTokens = std::min(6.f, c.sandTokens + float(tickNo - c.sandTick) / 10.f);
    c.sandTick = tickNo;
    if (c.sandTokens < 1) return;
    c.sandTokens -= 1;
    Vec2 at = e->pos + Vec2{clampf(dx, -1600, 1600), clampf(dy, -1600, 1600)};
    at.x = clampf(at.x, 60, W - 60);
    at.y = clampf(at.y, 60, H - 60);
    TankData& t = *e->tank;
    // Everyone in the Sandbox shares one arena, so what a command may touch depends on whose it
    // is. A player's own things are theirs: the shapes, bosses and bots they add, their level,
    // their tank. What changes the arena for everybody (clearing the map, the natural polygons,
    // how well the bots play, other players' bosses and bots) is the host's: the player who has
    // been playing there longest.
    Client* host = sandHost();
    const bool hosting = host == &c;
    const std::string hostOnly = "Only the Sandbox host" + (host && !hosting ? " (" + host->name + ") " : std::string(" "));
    int here = 0;  // players in the Sandbox
    for (const Client* o : clients) here += o->played ? 1 : 0;
    switch (cmd) {
        case 1: {
            if (foodCount_ + nestCount_ >= SAND_POLYGONS) { sendMsg(&c, "There are too many polygons already."); return; }
            if (here > 1) {  // with company, nobody fills the map alone: the polygons a player has spawned count against their share
                int mine = 0;
                for (const std::vector<Entity*>* list : {&ents, &pending_})
                    for (const Entity* o : *list) mine += (!o->dead && o->kind == K_FOOD && o->sandBy == c.uid) ? 1 : 0;
                if (mine >= SAND_POLYGONS / here) {
                    sendMsg(&c, "With " + std::to_string(here) + " players here, each can have " + std::to_string(SAND_POLYGONS / here) + " spawned polygons on the map at a time.");
                    return;
                }
            }
            const bool crasher = (b & 4) != 0;
            const int type = crasher ? int(F_TRIANGLE) : std::min(int(a), int(F_COUNT) - 1);
            const int tier = crasher ? int(b & 1) : int(b & 3);
            const int mut = std::min(int((b >> 3) & 7), int(MU_COUNT) - 1);
            Entity* f = create(K_FOOD);
            f->team = TEAM_FOOD;
            f->pos = at;
            f->maxHp = 0;
            setFood(*f, type, tier, mut, crasher);
            f->hp = f->maxHp;
            f->angle = rng_.range(0, TAU);
            f->spin = rng_.range(-0.012f, 0.012f);
            f->sandBy = c.uid;
            foodCount_++;
            break;
        }
        case 2: {
            const int kinds = int(sizeof(BOSS_KINDS) / sizeof(BOSS_KINDS[0]));
            if (int(a) >= kinds) return;
            sandPrune();
            if (int(bossEnts_.size()) >= SAND_BOSSES) { sendMsg(&c, "Six bosses at a time is the limit."); return; }
            int mine = 0;
            for (const auto& kv : sandBossBy_) mine += kv.second == c.uid ? 1 : 0;
            if (here > 1 && mine >= std::max(1, SAND_BOSSES / here)) {  // nobody takes every place for themselves
                sendMsg(&c, "With " + std::to_string(here) + " players here, each can have " + std::to_string(std::max(1, SAND_BOSSES / here)) +
                                " of the six bosses out at a time.");
                return;
            }
            Entity* boss = makeBoss(BOSS_KINDS[a].name, at, 1);
            bossEnts_.push_back(boss->id);
            sandBossBy_[boss->id] = c.uid;
            bossSpawnTick_ = tickNo;
            sandSay(c, t.name + " summoned " + bossLabel(*boss) + ".", "You summoned " + bossLabel(*boss) + ".");
            break;
        }
        case 3: {
            if (!hosting) { sendMsg(&c, hostOnly + "can clear the map or switch the natural polygons."); return; }
            // Once in SAND_SWITCH seconds: the switch is for setting the arena up, not for flicking everybody's shapes on and off.
            if (tickNo - sandSwitchTick_ < SAND_SWITCH * TICK_RATE) {
                sendMsg(&c, "The map was cleared or restored a moment ago. Try again in " + std::to_string(SAND_SWITCH - (tickNo - sandSwitchTick_) / TICK_RATE) + " seconds.");
                return;
            }
            sandSwitchTick_ = tickNo;
            const bool on = a != 0;
            foodTarget_ = on ? 220 : 0;
            nestTarget_ = on ? 12 : 0;
            if (!on) {
                for (Entity* f : ents)
                    if (f->kind == K_FOOD) f->dead = true;
                for (Entity* f : pending_)
                    if (f->kind == K_FOOD) f->dead = true;
                foodCount_ = nestCount_ = 0;
            }
            sandSay(c, on ? t.name + " switched the natural polygons back on." : t.name + " cleared the polygons.",
                    on ? "The natural polygons are back on." : "The polygons are cleared.");
            break;
        }
        case 4: {  // the bosses this player summoned; the host sends them all away. (A boss whose summoner has left is anyone's.)
            sandPrune();
            size_t gone = 0;
            for (auto it = bossEnts_.begin(); it != bossEnts_.end();) {
                const auto by = sandBossBy_.find(*it);
                const bool own = by == sandBossBy_.end() || by->second == c.uid || !clientByUid(by->second);
                if (!hosting && !own) { ++it; continue; }
                if (Entity* boss = get(*it)) boss->dead = true;  // (its drones notice and vanish)
                sandBossBy_.erase(*it);
                it = bossEnts_.erase(it);
                gone++;
            }
            if (!gone) {
                sendMsg(&c, bossEnts_.empty() ? "There are no bosses to send away." : "You can only send away the bosses you summoned. " + hostOnly + "can send them all away.");
                return;
            }
            const std::string what = gone == 1 ? "a boss" : std::to_string(gone) + " bosses";
            sandSay(c, t.name + " sent " + what + " away.", "You sent " + what + " away.");
            break;
        }
        case 5:
            setLevel(*e, int(a));
            break;
        case 6: {
            if (a) {
                if (int(bots_.size()) >= SAND_BOTS) { sendMsg(&c, "Twelve bots is the limit."); return; }
                int mine = 0;
                for (const BotSlot& s : bots_) mine += s.by == c.uid ? 1 : 0;
                if (here > 1 && mine >= std::max(1, SAND_BOTS / here)) {
                    sendMsg(&c, "With " + std::to_string(here) + " players here, each can add " + std::to_string(std::max(1, SAND_BOTS / here)) + " of the twelve bots.");
                    return;
                }
                BotSlot s;
                s.name = BOT_NAMES[(size_t(rng_.irange(0, BOT_NAME_COUNT - 1)) + bots_.size()) % BOT_NAME_COUNT];
                s.respawnAt = tickNo + 15;
                s.by = c.uid;
                bots_.push_back(s);
            } else {
                // The last bot this player added. The host may remove any bot, and so may anyone
                // a bot whose player has left.
                int pick = -1;
                for (int i = int(bots_.size()) - 1; i >= 0 && pick < 0; i--)
                    if (bots_[size_t(i)].by == c.uid) pick = i;
                for (int i = int(bots_.size()) - 1; i >= 0 && pick < 0; i--)
                    if (hosting || !bots_[size_t(i)].by || !clientByUid(bots_[size_t(i)].by)) pick = i;
                if (pick < 0) {
                    sendMsg(&c, bots_.empty() ? "There are no bots to remove." : "You can only remove the bots you added. " + hostOnly + "can remove any of them.");
                    return;
                }
                if (Entity* bot = get(bots_[size_t(pick)].ent)) {
                    bot->tank->invuln = 0;
                    bot->tank->slot = -1;  // its place in the list is going: its death must not write to whoever moves into it
                    bot->hp = 0;
                    bot->lastHitBy = 0;
                    bot->lastHitTick = -100000;
                    bot->cause = nullptr;
                }
                bots_.erase(bots_.begin() + pick);
                // The bots behind it in the list each move up one place.
                for (const std::vector<Entity*>* list : {&ents, &pending_})
                    for (Entity* o : *list)
                        if (o->kind == K_TANK && o->tank && o->tank->slot > pick) o->tank->slot--;
            }
            sandBots_ = int(bots_.size());
            sandSay(c, "Bots in the Sandbox: " + std::to_string(sandBots_), "Bots in the Sandbox: " + std::to_string(sandBots_));
            break;
        }
        case 7:
            t.god = !t.god;
            refresh(*e);
            sendMsg(&c, t.god ? "Nothing can damage your tank now." : "Your tank can be damaged again.");
            break;
        case 8: {
            if (!hosting) { sendMsg(&c, hostOnly + "can change how well the bots play."); return; }
            if (tickNo - sandSkillTick_ < SAND_SWITCH * TICK_RATE) {
                sendMsg(&c, "The bots' skill was changed a moment ago. Try again in " + std::to_string(SAND_SWITCH - (tickNo - sandSkillTick_) / TICK_RATE) + " seconds.");
                return;
            }
            sandSkillTick_ = tickNo;
            static const char* const names[4] = {"easy", "normal", "hard", "mixed"};
            botLevel = (botLevel + 1) % 4;
            for (Entity* o : ents)
                if (!o->dead && o->kind == K_TANK && o->tank->bot) o->tank->ai.level = uint8_t(botLevel < 3 ? botLevel : rng_.irange(0, 2));
            sandSay(c, std::string("Bot difficulty: ") + names[botLevel], std::string("Bot difficulty: ") + names[botLevel]);
            break;
        }
        case 9:
            e->hp = e->maxHp;
            e->shield = e->maxShield;
            break;
        default: break;
    }
}

// The Sandbox host: the player who has been playing there longest. When the host leaves or goes
// idle, the next longest takes over and everyone is told.
Client* Room::sandHost() {
    Client *host = nullptr, *next = nullptr;
    for (Client* c : clients) {
        if (!c->played) continue;
        if (c->uid == sandHostUid_) host = c;
        if (!next || c->uid < next->uid) next = c;
    }
    if (!host && next) {
        host = next;
        sandHostUid_ = next->uid;
        sendMsg(nullptr, host->name + " is now the Sandbox host. Only the host can clear the map, switch the natural polygons and change the bots' skill.");
    }
    if (!host) sandHostUid_ = 0;
    return host;
}

// A Sandbox command that everyone is told about. One player's commands are announced at most once
// in SAND_SAY seconds; in between only that player is told. (They used to be announced every
// time, three a second, each with the player's name in it: a way to flood everyone's screen, and to
// talk on a server that has chat switched off.)
void Room::sandSay(Client& c, const std::string& everyone, const std::string& self) {
    if (tickNo - c.sandSayTick >= SAND_SAY * TICK_RATE) {
        c.sandSayTick = tickNo;
        sendMsg(nullptr, everyone);
    } else {
        sendMsg(&c, self);
    }
}

void Room::sandPrune() {
    bossEnts_.erase(std::remove_if(bossEnts_.begin(), bossEnts_.end(), [&](uint32_t id) { return get(id) == nullptr; }), bossEnts_.end());
    for (auto it = sandBossBy_.begin(); it != sandBossBy_.end();)
        it = get(it->first) ? std::next(it) : sandBossBy_.erase(it);
}
