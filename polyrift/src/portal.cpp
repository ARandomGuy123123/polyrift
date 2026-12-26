// Portal versions of the modes. The map is four parts, mirror images of each other (left to right
// and top to bottom), with a wall between them from edge to edge: the middle row and the middle
// column of a 29-cell map (Room::portalWalls; a maze version draws its maze in one part and mirrors
// it into the others). There is no way from one part to another except through a wormhole.
//
// Wormholes open at random places, stay open for half a minute or so, close and open again
// somewhere else. They come in sets of four, one in each part, at (x, y), (W-x, y), (x, H-y) and
// (W-x, H-y), so no team or corner is ever favoured, linked in two pairs. Sets take turns linking
// the parts in three ways: across (top left with bottom right, top right with bottom left), side to
// side, and top to bottom. With two sets open at once, every part has a way to every other. Twins
// share a colour. Driving into one brings a tank out of its twin, still moving the way it was going,
// with the drones that were round it.
//
// Who goes through: tanks with a player or a bot at the controls, a flag carrier included (in Portal
// Capture the Flag the flags are in different parts). Not dominators, Motherships, bosses or anything
// else the computer drives, not polygons and not bullets, and not a tank waiting for its player
// (Room::holdTank). After going through, a tank has WH_COOLDOWN seconds before it can again.
#include "room.hpp"

#include <initializer_list>

// Somewhere a wormhole may open: open ground with room round it, clear of team bases (and the
// ground their protectors guard), of what the mode has set up, of the map's edge and of other
// wormholes, inside the Battle Royale circle, and (Assault) on the open ground of the map, never in
// Green's fortress or a spawn.
bool Room::holeSpotOk(Vec2 p) const {
    const float edge = 360;
    if (p.x < edge || p.y < edge || p.x > W - edge || p.y > H - edge) return false;
    if (!openSpot(p, WH_RADIUS + 50)) return false;
    if (quadrantOf(p) < 0) return false;
    if (!ground_.empty())
        for (float dx : {-120.f, 0.f, 120.f})
            for (float dy : {-120.f, 0.f, 120.f})
                if (groundAt(p + Vec2{dx, dy}) != 0) return false;
    for (const Base& b : bases_) {
        const float m = 380 + b.reach;
        if (p.x > b.x - m && p.x < b.x + b.w + m && p.y > b.y - m && p.y < b.y + b.h + m) return false;
    }
    for (const auto& [at, r] : objectiveSpots())
        if ((p - at).len2() < (r + 220) * (r + 220)) return false;
    for (const Wormhole& h : holes_)
        if ((p - h.pos).len2() < 700.f * 700.f) return false;
    if (mode == M_BR && brBegun_ && !inZone(p, 350)) return false;
    return true;
}

// Four wormholes, one in each part, as mirror images. Which ones are twins depends on the kind of
// set: across, side to side, or top to bottom (holeKind_ takes them in turn).
bool Room::openHoleSet() {
    const float half = (PORTAL_CELLS / 2) * PORTAL_CELL;  // one part, wall excluded
    for (int tries = 0; tries < 80; tries++) {
        const Vec2 p{rng_.range(360, half - 160), rng_.range(360, half - 160)};
        const Vec2 at[4] = {p, {W - p.x, p.y}, {p.x, H - p.y}, {W - p.x, H - p.y}};  // top left, top right, bottom left, bottom right
        bool ok = true;
        for (const Vec2& q : at) ok = ok && holeSpotOk(q);
        if (!ok) continue;
        static const int twins[3][4] = {{3, 2, 1, 0}, {1, 0, 3, 2}, {2, 3, 0, 1}};  // across, side to side, top to bottom
        const int kind = holeKind_;
        holeKind_ = (holeKind_ + 1) % 3;
        const int life = rng_.irange(WH_OPEN_MIN, WH_OPEN_MAX) * TICK_RATE;
        uint32_t ids[4];
        for (uint32_t& id : ids) id = nextHoleId_++;
        const uint8_t hue = uint8_t((statHoleSets * 2) % 4);  // each pair its own colour, so it is plain which two belong together
        for (int i = 0; i < 4; i++) {
            Wormhole h;
            h.id = ids[i];
            h.twin = ids[twins[kind][i]];
            h.pos = at[i];
            h.born = tickNo;
            h.openAt = tickNo + WH_OPENING * TICK_RATE;
            h.closeAt = h.openAt + life;
            h.goneAt = h.closeAt + WH_OPENING * TICK_RATE;
            h.hue = uint8_t((hue + (std::min(i, twins[kind][i]) == 0 ? 0 : 1)) % 4);  // (the pair with the top left one colour, the other the next)
            holes_.push_back(h);
        }
        statHoleSets++;
        return true;
    }
    return false;
}

void Room::portalLogic() {
    bool changed = false;
    // In Battle Royale a wormhole the circle has left behind closes early.
    for (Wormhole& h : holes_)
        if (mode == M_BR && brBegun_ && tickNo < h.closeAt && !inZone(h.pos, 60)) {
            for (Wormhole& o : holes_)
                if (o.id == h.id || o.id == h.twin) {
                    o.closeAt = std::max(tickNo, o.openAt);
                    o.goneAt = o.closeAt + WH_OPENING * TICK_RATE;
                }
        }
    const size_t before = holes_.size();
    holes_.erase(std::remove_if(holes_.begin(), holes_.end(), [&](const Wormhole& h) { return tickNo >= h.goneAt; }), holes_.end());
    changed = holes_.size() != before;
    // A new set now and then (not while the arena is closing: the closers are clearing it).
    if (!closing() && tickNo >= nextHoleTick_) {
        if (int(holes_.size()) / 4 < WH_SETS && openHoleSet()) {
            changed = true;
            if (!holesSeen_) sendMsg(nullptr, "Wormholes have opened! They are the only way into the other parts of the map.");
            holesSeen_ = true;
        }
        nextHoleTick_ = tickNo + rng_.irange(WH_EVERY_MIN, WH_EVERY_MAX) * TICK_RATE;
    }
    // The clients draw each wormhole opening, open and closing: they are told whenever one changes.
    for (Wormhole& h : holes_) {
        const uint8_t phase = tickNo < h.openAt ? 0 : tickNo < h.closeAt ? 1 : 2;
        if (phase != h.phase) {
            h.phase = phase;
            changed = true;
        }
    }
    // Through they go.
    if (!holes_.empty() && !closing()) {
        for (Entity* e : ents) {
            if (e->dead || e->hp <= 0 || e->kind != K_TANK) continue;
            TankData& t = *e->tank;
            if (t.role != R_PLAYER || tickNo - t.warpTick < int(WH_COOLDOWN * TICK_RATE)) continue;
            for (const Wormhole& h : holes_) {
                if (!h.open(tickNo) || (e->pos - h.pos).len2() > WH_RADIUS * WH_RADIUS) continue;
                if (heldTank(e->id)) break;  // nobody at the controls: it stays put
                const Wormhole* to = nullptr;
                for (const Wormhole& o : holes_)
                    if (o.id == h.twin) to = &o;
                if (to && to->open(tickNo)) warp(*e, h, *to);
                break;
            }
        }
    }
    if (changed) sendBoards();
}

// Out of the twin, beyond its rim, still going the way it went in (or the nearest way that is open).
void Room::warp(Entity& e, const Wormhole& from, const Wormhole& to) {
    Vec2 dir = e.vel.len2() > 0.25f ? e.vel.norm() : (e.pos - from.pos).len2() > 1 ? (e.pos - from.pos).norm() : fromAngle(e.angle, 1);
    const float out = WH_RADIUS + e.size + 24;
    const int part = quadrantOf(to.pos);
    Vec2 exit = to.pos;  // (no room round the rim at all: out of the middle of the twin; the cooldown keeps it from going straight back)
    for (int k = 0; k < 8; k++) {
        const Vec2 p = to.pos + fromAngle(dir.angle() + float((k + 1) / 2) * (k % 2 ? 1 : -1) * (PI / 4), out);
        if (openSpot(p, e.size) && quadrantOf(p) == part) { exit = p; break; }
    }
    const Vec2 was = e.pos;
    e.pos = exit;
    breakTethers(e.id);  // a Leech tether snaps when either end goes through a wormhole
    bringDrones(e, was);
    e.tank->warpTick = tickNo;
    statWarps++;
}

// A tank has been put somewhere else (a wormhole, $team, the teleport tool; `from`: where it was).
// All its drones come along, where they were round it if that is open ground in the same part,
// or else close beside it. (A drone left on the other side of the wall could never come back,
// and would still count against the tank's limit. One shifted into the wall used to be pushed
// out of it on whichever side was nearer: sometimes the wrong part.)
void Room::bringDrones(const Entity& e, Vec2 from) {
    const Vec2 shift = e.pos - from;
    const int part = quadrantOf(e.pos);
    for (const std::vector<Entity*>* list : {&ents, &pending_})  // (pending_: launched in this very tick, or since the last one)
        for (Entity* o : *list) {
            if (o->dead || o->kind != K_DRONE || o->owner != e.id) continue;
            Vec2 p = o->pos + shift;
            if (quadrantOf(p) != part || !openSpot(p, o->size)) {
                p = e.pos;
                for (int k = 0; k < 12; k++) {
                    const Vec2 q = e.pos + fromAngle(rng_.range(0, TAU), rng_.range(e.size + o->size, e.size + o->size + 120));
                    if (quadrantOf(q) == part && openSpot(q, o->size)) { p = q; break; }
                }
            }
            o->pos = p;
        }
}

// Bots: the way to a point. In another part of the map, that is through a wormhole on this side:
// the nearest one whose twin is in the right part, or failing that any (it leads somewhere closer,
// or at least elsewhere). With none open, the bot keeps to its own part, on the side nearest where
// it wants to be, until one opens.
Vec2 Room::routeStep(const Entity& e, Vec2 to) {
    if (portal) {
        const int here = quadrantOf(e.pos), there = quadrantOf(to);
        if (here >= 0 && here != there) {
            const Wormhole* best = nullptr;
            float bestCost = 1e30f;
            for (const Wormhole& h : holes_) {
                if (quadrantOf(h.pos) != here || tickNo >= h.closeAt - TICK_RATE) continue;  // (one about to close is not worth the drive)
                int twinPart = -1;
                for (const Wormhole& o : holes_)
                    if (o.id == h.twin) twinPart = quadrantOf(o.pos);
                const float cost = (h.pos - e.pos).len() + (twinPart == there ? 0 : 2500);
                if (cost < bestCost) { bestCost = cost; best = &h; }
            }
            if (best) {
                to = best->pos;
            } else {
                const float lo = (PORTAL_CELLS / 2) * PORTAL_CELL, hi = lo + PORTAL_CELL;
                to.x = (here & 1) ? std::max(to.x, hi + 150) : std::min(to.x, lo - 150);
                to.y = (here & 2) ? std::max(to.y, hi + 150) : std::min(to.y, lo - 150);
            }
        }
    }
    return pathStep(e.pos, to, e.size, e.team);
}
