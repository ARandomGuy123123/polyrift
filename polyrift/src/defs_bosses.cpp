// Every class that is not in the upgrade tree: dominators, base protectors and arena closers,
// sanctuaries, crashers, the bosses (elites, nesters, mysticals, celestials, terrestrials, rogues, Polygon Kings),
// the tanks of the newer modes, and the developer-only classes.
#include "defs.hpp"
#include "defs_build.hpp"

#include <algorithm>
#include <cmath>

void defbuild::addComputerTanks(const ComputerSubs& subs) {
    const int SUB_SKIMMER = subs.skimmer, SUB_TWISTER = subs.twister, SUB_ROCKET = subs.rocket, SUB_PILLBOX = subs.pillbox, SUB_SPARKS = subs.sparks;
    // Body of a computer-controlled class for when a developer drives it (the computer's own copies
    // get their size and health where they are spawned: Room::spawnNpc in spawning.cpp, and its callers).
    auto npcBody = [](TankDef& t, float size, float hp, float speed) { t.size = size; t.hp = hp; t.speed = speed; t.fov = 1.3f; };

    // ------------------------------------------------------------ dominators (Domination mode)
    // How far each kind sees. A player driving one sees exactly this far to the sides, and its
    // shots vanish at that distance.
    const float DOM_NEAR = 560, DOM_FAR = DOM_NEAR * 2;
    {
        // Sees twice as far as the Gunner. Reloads slowly; its shell is slow (a Destroyer's speed) but destroys any tank it touches.
        TankDef& t = add(make("Destroyer Dominator", 0,
            {GB(0, 1.55f, 0.6f).reload(4.5f).stats(0.8f, 200, 12).recoil(0).spread(0.01f).life(2.4f).leash(DOM_FAR)}));
        t.hidden = true;
        t.shape = SH_DOM;
        npcBody(t, 2.0f, 6, 0.4f);
        t.reach = DOM_FAR;
        t.fov = DOM_FAR * 2 / 1700;
    }
    {
        TankDef& t = add(make("Gunner Dominator", 0,
            // Short-sighted: a storm of hard-hitting bullets that vanish at the edge of its small view.
            {GB(0, 1.45f, 0.2f).ox(-0.24f).reload(0.3f).stats(1.6f, 1.5f, 2.2f).recoil(0).bsize(1.3f).leash(DOM_NEAR),
             GB(0, 1.45f, 0.2f).ox(0.24f).delay(0.33f).reload(0.3f).stats(1.6f, 1.5f, 2.2f).recoil(0).bsize(1.3f).leash(DOM_NEAR),
             GB(0, 1.6f, 0.2f).delay(0.66f).reload(0.3f).stats(1.6f, 1.5f, 2.2f).recoil(0).bsize(1.3f).leash(DOM_NEAR)}));
        t.hidden = true;
        t.shape = SH_DOM;
        npcBody(t, 2.0f, 6, 0.4f);
        t.reach = DOM_NEAR;
        t.fov = DOM_NEAR * 2 / 1700;
    }
    {
        Guns g;
        for (int i = 0; i < 8; i++)
            g.push_back(GB(i * 45.0f, 1.35f, 0.3f).type(G_TRAP).delay((i % 2) * 0.5f).reload(2.4f).stats(1.3f, 1.2f, 8).bsize(1.7f).recoil(0));
        // Sees as far as the Destroyer and never stops laying traps.
        TankDef& t = add(make("Trapper Dominator", 0, g));
        t.hidden = true;
        t.shape = SH_DOM;
        npcBody(t, 2.0f, 6, 0.4f);
        t.reach = DOM_FAR;
        t.fov = DOM_FAR * 2 / 1700;
        t.ai = AI_TRAPPER;
    }
    {
        // The one to fight at close range. Armoured against whatever is fired from outside its ring
        // (armourRing: see Room::hurt), and armed for the opposite: a fast, heavy, accurate shell that
        // reaches as far as the Destroyer's, from a barrel that turns too slowly to follow a tank
        // circling inside the ring.
        TankDef& t = add(make("Bastion Dominator", 0,
            {GB(0, 1.8f, 0.36f).reload(1.5f).stats(2.2f, 3.0f, 3.0f).recoil(0).spread(0.01f).leash(DOM_FAR)}));
        t.hidden = true;
        t.shape = SH_DOM;
        npcBody(t, 2.0f, 6, 0.4f);
        t.reach = DOM_FAR;
        t.fov = DOM_FAR * 2 / 1700;
        t.armourRing = 450;
        t.aimTurn = 0.018f;
    }

    // ------------------------------------------------------------ other computer-controlled tanks
    {   // sits in a team base and sends swarms at intruders; cannot be damaged
        Guns g;
        for (int i = 0; i < 3; i++)
            g.push_back(GB(i * 120.0f, 1.4f, 0.5f).asp(1.4f).type(G_SWARM).delay(i / 3.0f).reload(0.5f)
                            .stats(1.35f, 0.05f, 3.5f).bsize(1.5f).life(1.6f).recoil(0).knock(32));
        TankDef& t = add(make("Base Protector", 0, g));
        t.hidden = true;
        t.shape = SH_DOM;
        npcBody(t, 1.5f, 1, 0.7f);
        t.godmode = true;
        t.ai = AI_SPIN;
    }
    {   // clears the arena when a round is over; cannot be damaged
        TankDef& t = add(make("Arena Closer", 0,
            {GB(0, 1.75f, 0.8f).reload(0.45f).stats(2.4f, 30, 40).recoil(0).life(1.4f).spread(0.02f)}));
        t.hidden = true;
        npcBody(t, 1.45f, 1, 1.8f);
        t.body = 12;
        t.godmode = true;
    }
    {
        TankDef& t = add(make("Elite Destroyer", 0,
            {GB(60, 1.45f, 0.62f).reload(2.6f).stats(0.9f, 2.4f, 4.5f).recoil(0).life(1.4f),
             GB(180, 1.45f, 0.62f).delay(0.33f).reload(2.6f).stats(0.9f, 2.4f, 4.5f).recoil(0).life(1.4f),
             GB(300, 1.45f, 0.62f).delay(0.66f).reload(2.6f).stats(0.9f, 2.4f, 4.5f).recoil(0).life(1.4f)}));
        t.hidden = true;
        t.shape = SH_TRI;
        t.ai = AI_SPIN;
        npcBody(t, 1.8f, 14, 0.5f);
        t.turrets.push_back(turret(0, 0, 0.3f, 180, {autoGun().stats(1.3f, 0.9f, 1.4f).reload(0.8f)}));
    }
    {
        TankDef& t = add(make("Elite Gunner", 0,
            {GB(180, 1.2f, 0.7f).type(G_TRAP).reload(1.6f).stats(1.1f, 1.4f, 7).bsize(0.9f).recoil(0),
             GB(0, 1.75f, 0.3f).reload(0.4f).stats(1.4f, 0.9f, 1.4f).recoil(0).spread(0.06f).bsize(1.2f)}));
        t.hidden = true;
        t.shape = SH_TRI;
        npcBody(t, 1.75f, 13, 0.5f);
        for (int s = -1; s <= 1; s += 2)
            t.turrets.push_back(turret(s * 120.0f, 0.95f, 0.26f, 115,
                {GB(0, 2.0f, 0.55f).ox(0.36f).reload(0.7f).stats(1.3f, 0.7f, 1.1f).recoil(0),
                 GB(0, 2.0f, 0.55f).ox(-0.36f).delay(0.5f).reload(0.7f).stats(1.3f, 0.7f, 1.1f).recoil(0)}));
    }
    {
        Guns g;
        for (int i = 0; i < 4; i++)
            g.push_back(GB(i * 90.0f, 1.3f, 0.7f).asp(1.35f).type(G_DRONE).reload(1.1f).stats(0.95f, 0.8f, 2.0f).bsize(0.6f).recoil(0).dshape(4));
        TankDef& t = add(make("Summoner", 0, g));
        t.hidden = true;
        t.shape = SH_SQUARE;
        t.maxDrones = 18;
        t.ai = AI_DRONES;
        npcBody(t, 1.75f, 14, 0.5f);
    }
    {
        TankDef& t = add(make("Nest Keeper", 0, {}));
        t.hidden = true;
        t.shape = SH_PENT;
        t.ai = AI_SPIN;
        npcBody(t, 2.15f, 18, 0.45f);
        for (int i = 0; i < 5; i++)
            t.turrets.push_back(turret(36 + i * 72.0f, 0.72f, 0.2f, 110, {autoGun().stats(1.3f, 0.9f, 1.3f).reload(0.9f)}));
        t.turrets.push_back(turret(0, 0, 0.36f, 180, {GB(0, 1.9f, 1.0f).reload(2.2f).stats(1.0f, 2.2f, 4).recoil(0)}));
    }
    {   // Boss Rush: the players' home. A trapper dominator with a healing turret on top.
        Guns g;
        for (int i = 0; i < 8; i++)
            g.push_back(GB(i * 45.0f, 1.35f, 0.3f).type(G_TRAP).delay((i % 2) * 0.5f).reload(2.2f).stats(1.3f, 1.3f, 9).bsize(1.7f).recoil(0));
        TankDef& t = add(make("Sanctuary", 0, g));
        t.hidden = true;
        t.shape = SH_DOM;
        t.ai = AI_TRAPPER;
        npcBody(t, 2.0f, 8, 0.4f);
        t.turrets.push_back(turret(0, 0, 0.42f, 180, {GB(0, 1.7f, 0.8f).reload(0.45f).stats(1.6f, 0.8f, 1.2f).recoil(0).spread(0.03f).life(1.2f).heal()}));
        t.turrets.back().range = 760;
    }
    {   // Assault: Green's sanctuary. A Trapper Dominator with three healing turrets, as arras's are in Assault.
        Guns g;
        for (int i = 0; i < 8; i++)
            g.push_back(GB(i * 45.0f, 1.35f, 0.3f).type(G_TRAP).delay((i % 2) * 0.5f).reload(2.4f).stats(1.3f, 1.2f, 8).bsize(1.7f).recoil(0));
        TankDef& t = add(make("Assault Sanctuary", 0, g));
        t.hidden = true;
        t.shape = SH_DOM;
        t.ai = AI_TRAPPER;
        npcBody(t, 2.2f, 8, 0.4f);
        t.reach = DOM_FAR;
        t.fov = DOM_FAR * 2 / 1700;
        for (int i = 0; i < 3; i++) {
            t.turrets.push_back(turret(90 + i * 120.0f, 0.52f, 0.24f, 200,
                                       {GB(0, 1.7f, 0.8f).reload(0.5f).stats(1.6f, 0.8f, 1.2f).recoil(0).spread(0.03f).life(1.2f).heal()}));
            t.turrets.back().range = 720;
        }
    }
    // Celestials (one or more in every Boss Rush; waves 5, 10 and 15 of Endless): nine-sided giants with rings of turrets.
    auto ring = [](TankDef& t, int count, float dist, float size, float arcDeg, const Guns& guns, float offsetDeg) {
        for (int i = 0; i < count; i++) t.turrets.push_back(turret(offsetDeg + i * 360.0f / count, dist, size, arcDeg, guns));
    };
    // What a celestial carries on the faces of its body.
    auto trapsAround = [](int sides) {
        Guns g;
        for (int i = 0; i < sides; i++)
            g.push_back(GB((i + 0.5f) * 360.0f / sides, 1.12f, 0.3f).type(G_TRAP).delay((i % 3) / 3.0f).reload(2.6f).stats(1.2f, 1.6f, 9).bsize(1.25f).life(0.7f).recoil(0));
        return g;
    };
    auto gunsAround = [](int sides) {  // a ring of rapid-fire barrels
        Guns g;
        for (int i = 0; i < sides; i++)
            g.push_back(GB((i + 0.5f) * 360.0f / sides, 1.2f, 0.16f).delay((i % 3) / 3.0f).reload(0.75f).stats(1.35f, 0.9f, 1.3f).bsize(2.0f).spread(0.12f).recoil(0));
        return g;
    };
    auto dronesAround = [](int sides) {  // drone hatches
        Guns g;
        for (int i = 0; i < sides; i++)
            g.push_back(GB((i + 0.5f) * 360.0f / sides, 1.1f, 0.36f).asp(1.4f).type(G_DRONE).reload(1.4f).stats(1.0f, 0.9f, 2.4f).bsize(0.5f).recoil(0));
        return g;
    };
    auto celestial = [&](const char* name, int sides, const Guns& bodyGuns) -> TankDef& {
        TankDef& t = add(make(name, 0, bodyGuns));
        t.hidden = true;
        t.shape = uint8_t(sides);
        t.ai = AI_SPIN;
        t.npc = NC_BIG;  // status effects bite less (status.cpp)
        return t;
    };
    {   // Paladin: traps all round, a ring of swarm launchers, and heavy cannons in the middle
        TankDef& t = celestial("Paladin", 9, trapsAround(9));
        npcBody(t, 3.0f, 40, 0.35f);
        ring(t, 7, 0.66f, 0.15f, 100,
             {GB(0, 1.8f, 1.1f).asp(1.6f).type(G_SWARM).reload(1.0f).stats(1.1f, 0.9f, 1.6f).bsize(1.2f).life(1.5f).recoil(0)}, 0);
        ring(t, 5, 0.33f, 0.19f, 120, {GB(0, 1.8f, 1.5f).reload(3.2f).stats(0.9f, 2.8f, 5.5f).bsize(1.0f).recoil(0)}, 36);
    }
    {   // Freyja: bullets all round, a ring of twin guns, and long sniper barrels in the middle
        TankDef& t = celestial("Freyja", 9, gunsAround(9));
        npcBody(t, 3.0f, 44, 0.35f);
        ring(t, 7, 0.66f, 0.15f, 100,
             {GB(0, 2.0f, 0.55f).ox(0.38f).reload(0.6f).stats(1.4f, 0.75f, 1.2f).bsize(1.5f).recoil(0),
              GB(0, 2.0f, 0.55f).ox(-0.38f).delay(0.5f).reload(0.6f).stats(1.4f, 0.75f, 1.2f).bsize(1.5f).recoil(0)}, 0);
        ring(t, 5, 0.33f, 0.19f, 120,
             {GB(0, 3.0f, 0.55f).reload(1.9f).stats(2.1f, 2.0f, 2.8f).bsize(1.6f).spread(0.01f).life(1.4f).recoil(0)}, 36);
        for (size_t k = 7; k < t.turrets.size(); k++) t.turrets[k].range = 820;  // the snipers reach farther
    }
    {   // Zaphkiel: drone hatches all round, a ring of skimmer-missile launchers, and twister launchers in the middle
        TankDef& t = celestial("Zaphkiel", 9, dronesAround(9));
        npcBody(t, 3.0f, 48, 0.35f);
        t.maxDrones = 24;
        ring(t, 7, 0.66f, 0.15f, 100,
             {GB(0, 1.3f, 1.5f).type(G_DECOR), GB(0, 1.8f, 1.1f).reload(1.8f).stats(0.8f, 1.5f, 3.0f).bsize(1.4f).recoil(0).life(1.3f).sub(SUB_SKIMMER)}, 0);
        ring(t, 5, 0.33f, 0.19f, 120,
             {GB(0, 1.3f, 1.4f).asp(1.3f).type(G_DECOR), GB(0, 1.8f, 1.0f).reload(2.1f).stats(0.8f, 1.4f, 3.0f).bsize(1.3f).recoil(0).life(1.3f).sub(SUB_TWISTER)}, 36);
    }
    {   // the final boss of Boss Rush
        TankDef& t = celestial("Kronos", 11, trapsAround(11));
        npcBody(t, 4.0f, 110, 0.3f);
        ring(t, 9, 0.74f, 0.1f, 95,
             {GB(0, 2.0f, 0.5f).ox(0.34f).reload(0.5f).stats(1.5f, 0.85f, 1.3f).bsize(1.7f).recoil(0),
              GB(0, 2.0f, 0.5f).ox(-0.34f).delay(0.5f).reload(0.5f).stats(1.5f, 0.85f, 1.3f).bsize(1.7f).recoil(0)}, 0);
        ring(t, 7, 0.5f, 0.12f, 105, {GB(0, 1.9f, 1.0f).reload(2.4f).stats(0.8f, 1.6f, 3.2f).bsize(1.6f).recoil(0).life(1.3f).sub(SUB_TWISTER)}, 0);
        ring(t, 5, 0.27f, 0.13f, 120, {GB(0, 1.9f, 1.1f).reload(2.6f).stats(0.95f, 2.6f, 5.0f).bsize(1.4f).recoil(0)}, 36);
        for (int i = 0; i < 4; i++)
            t.guns.push_back(GB(i * 90.0f, 1.05f, 0.3f).asp(1.3f).type(G_DRONE).reload(1.1f).stats(1.05f, 1.0f, 2.6f).bsize(0.6f).recoil(0).g);
        t.maxDrones = 22;
    }
    // ------------------------------------------------------------ the rest of the boss roster
    // Elite crashers are pink triangles: faces at 60/180/300 degrees, corners at 0/120/240.
    auto elite = [&](const char* name, const Guns& guns) -> TankDef& {
        TankDef& t = add(make(name, 0, guns));
        t.hidden = true;
        t.shape = SH_TRI;
        npcBody(t, 1.8f, 14, 0.5f);
        return t;
    };
    const Guns twinTurret = {GB(0, 2.0f, 0.55f).ox(0.36f).reload(0.7f).stats(1.3f, 0.7f, 1.1f).recoil(0),
                             GB(0, 2.0f, 0.55f).ox(-0.36f).delay(0.5f).reload(0.7f).stats(1.3f, 0.7f, 1.1f).recoil(0)};
    const Guns eliteAuto = {autoGun().stats(1.3f, 0.9f, 1.4f).reload(0.8f)};
    const Guns skimmerTurret = {GB(0, 1.3f, 1.5f).asp(0.8f).type(G_DECOR),
                                GB(0, 1.85f, 1.1f).reload(2.0f).stats(0.8f, 1.5f, 3.0f).bsize(1.1f).recoil(0).life(1.35f).sub(SUB_SKIMMER)};
    const Guns sniperTurret = {GB(0, 3.0f, 0.55f).reload(1.9f).stats(2.1f, 2.0f, 2.8f).bsize(1.6f).spread(0.01f).life(1.4f).recoil(0)};
    const Guns sprayTurret = {GB(0, 2.1f, 0.55f).reload(0.45f).stats(1.2f, 0.5f, 0.9f).spread(0.1f).recoil(0),
                              GB(0, 1.75f, 0.9f).asp(1.6f).delay(0.5f).reload(0.45f).stats(1.0f, 0.75f, 1.1f).spread(0.45f).recoil(0)};
    const Guns swarmTurret = {GB(0, 1.8f, 1.0f).asp(1.5f).type(G_SWARM).reload(0.8f).stats(1.1f, 0.85f, 1.6f).bsize(1.2f).life(1.6f).recoil(0)};
    {   // Elite Sprayer: a machine-gun turret on every face
        TankDef& t = elite("Elite Sprayer", {});
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(60 + i * 120.0f, 0.5f, 0.3f, 125, sprayTurret));
        t.turrets.push_back(turret(0, 0, 0.24f, 180, eliteAuto));
        t.ai = AI_SPIN;
    }
    {   // Elite Battleship: swarms from every face, auto-turrets on the corners
        Guns g;
        for (int i = 0; i < 3; i++)
            for (int k = -1; k <= 1; k++)
                g.push_back(GB(60 + i * 120.0f, 1.3f, 0.34f).asp(1.4f).ox(k * 0.42f).type(G_SWARM).delay((k + 1) / 3.0f).reload(1.0f)
                                .stats(1.0f, 0.8f, 1.6f).bsize(1.25f).life(1.6f).recoil(0));
        TankDef& t = elite("Elite Battleship", g);
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(i * 120.0f, 0.95f, 0.24f, 115, eliteAuto));
        t.ai = AI_DRONES;
    }
    {   // Elite Spawner: keeps a squad of small tanks around it
        Guns g;
        for (int i = 0; i < 3; i++)
            g.push_back(GB(60 + i * 120.0f, 1.35f, 0.75f).type(G_MINION).reload(5).stats(0.8f, 0.6f, 5).bsize(0.55f).recoil(0));
        TankDef& t = elite("Elite Spawner", g);
        t.maxDrones = 6;
        t.ai = AI_DRONES;
        t.turrets.push_back(turret(0, 0, 0.3f, 180, twinTurret));
    }
    {   // Elite Trap Guard: traps from every face, twin guns on the corners
        Guns g;
        for (int i = 0; i < 3; i++)
            g.push_back(GB(60 + i * 120.0f, 1.3f, 0.6f).type(G_TRAP).delay(i / 3.0f).reload(1.1f).stats(1.2f, 1.3f, 7).bsize(1.0f).recoil(0));
        TankDef& t = elite("Elite Trap Guard", g);
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(i * 120.0f, 0.95f, 0.26f, 115, twinTurret));
        t.ai = AI_SPIN;
    }
    {   // Elite Spinner: spins fast and throws spirals of bullets
        Guns g;
        for (int i = 0; i < 3; i++)
            for (int k = -1; k <= 1; k++)
                g.push_back(GB(60 + i * 120.0f + k * 24.0f, k ? 1.3f : 1.45f, 0.24f).delay((k + 1) / 3.0f).reload(0.5f)
                                .stats(1.2f, 0.7f, 1.1f).bsize(1.5f).spread(0.03f).recoil(0));
        TankDef& t = elite("Elite Spinner", g);
        t.ai = AI_SPIN;
        t.spin = 0.085f;
    }
    {   // Elite Skimmer: an orange triangle with a missile turret on every face
        TankDef& t = elite("Elite Skimmer", {});
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(60 + i * 120.0f, 0.5f, 0.34f, 125, skimmerTurret));
        npcBody(t, 1.9f, 16, 0.5f);
        t.ai = AI_SPIN;
    }
    {   // Rogue Palisade: a dark hexagon ringed with trap launchers and cannons
        Guns g;
        for (int i = 0; i < 6; i++)
            g.push_back(GB(30 + i * 60.0f, 1.25f, 0.42f).type(G_TRAP).delay((i % 2) * 0.5f).reload(1.5f).stats(1.2f, 1.4f, 8).bsize(1.2f).recoil(0));
        TankDef& t = add(make("Rogue Palisade", 0, g));
        t.hidden = true;
        t.shape = SH_BODY6;
        t.ai = AI_SPIN;
        npcBody(t, 2.3f, 22, 0.4f);
        for (int i = 0; i < 6; i++)
            t.turrets.push_back(turret(i * 60.0f, 0.92f, 0.17f, 100, {GB(0, 1.9f, 1.0f).reload(1.8f).stats(1.0f, 1.5f, 2.2f).recoil(0)}));
    }
    {   // Rogue Armada: a dark heptagon; shotgun blasts from the faces, small missiles from the corners
        Guns g;
        for (int i = 0; i < 7; i++)
            for (int k = 0; k < 3; k++)
                g.push_back(GB((i + 0.5f) * 360.0f / 7, 1.2f, 0.34f - k * 0.03f).delay((i % 2) * 0.5f).reload(2.2f)
                                .stats(1.1f + 0.1f * k, 0.9f, 1.4f).bsize(1.3f).spread(0.45f).recoil(0));
        TankDef& t = add(make("Rogue Armada", 0, g));
        t.hidden = true;
        t.shape = SH_BODY7;
        t.ai = AI_SPIN;
        npcBody(t, 2.5f, 28, 0.38f);
        for (int i = 0; i < 7; i++)
            t.turrets.push_back(turret(i * 360.0f / 7, 0.9f, 0.15f, 95,
                {GB(0, 1.8f, 1.1f).reload(3.0f).stats(0.8f, 1.2f, 2.4f).bsize(1.3f).recoil(0).life(1.2f).sub(SUB_SKIMMER)}));
    }
    {   // Nest Warden: walls itself in with traps while the corners send swarms
        Guns g;
        for (int i = 0; i < 5; i++)
            for (int k = 0; k < 2; k++)
                g.push_back(GB(36 + i * 72.0f, 1.3f - k * 0.18f, 0.4f).type(G_TRAP).delay(k * 0.5f).reload(0.9f)
                                .stats(1.3f, 0.9f, 4).bsize(1.0f).life(0.6f).recoil(0));
        TankDef& t = add(make("Nest Warden", 0, g));
        t.hidden = true;
        t.shape = SH_PENT;
        t.ai = AI_SPIN;
        npcBody(t, 2.3f, 24, 0.42f);
        for (int i = 0; i < 5; i++) t.turrets.push_back(turret(i * 72.0f, 0.9f, 0.17f, 100, swarmTurret));
        t.turrets.push_back(turret(0, 0, 0.36f, 180, {GB(0, 1.9f, 1.0f).reload(2.0f).stats(1.0f, 2.2f, 4).recoil(0)}));
    }
    {   // Nest Guardian: heavy cannons on the faces, twin guns on the corners, a twister launcher on top
        Guns g;
        for (int i = 0; i < 5; i++)
            g.push_back(GB(36 + i * 72.0f, 1.3f, 0.55f).delay(i / 5.0f).reload(3.0f).stats(0.9f, 2.6f, 5).recoil(0).life(1.3f));
        TankDef& t = add(make("Nest Guardian", 0, g));
        t.hidden = true;
        t.shape = SH_PENT;
        t.ai = AI_SPIN;
        npcBody(t, 2.45f, 30, 0.4f);
        for (int i = 0; i < 5; i++) t.turrets.push_back(turret(i * 72.0f, 0.9f, 0.17f, 100, twinTurret));
        t.turrets.push_back(turret(0, 0, 0.38f, 180,
            {GB(0, 1.3f, 1.4f).asp(1.25f).type(G_DECOR),
             GB(0, 1.8f, 1.0f).reload(1.9f).stats(0.8f, 1.5f, 3.0f).bsize(1.2f).recoil(0).life(1.3f).sub(SUB_TWISTER)}));
    }
    // Mysticals: each keeps a cloud of drones shaped like one kind of polygon (the Summoner's are squares).
    auto mystic = [&](const char* name, int shape, int hatches, float faceDeg, const GB& hatch, int cap) -> TankDef& {
        Guns g;
        for (int i = 0; i < hatches; i++) {
            GB h = hatch;
            h.g.ang = (faceDeg + i * 360.0f / hatches) * PI / 180.0f;
            g.push_back(h);
        }
        TankDef& t = add(make(name, 0, g));
        t.hidden = true;
        t.shape = uint8_t(shape);
        t.maxDrones = cap;
        t.ai = AI_DRONES;
        return t;
    };
    npcBody(mystic("Sorcerer", SH_CIRCLE, 3, 0,
                   GB(0, 1.3f, 0.6f).asp(1.35f).type(G_DRONE).reload(0.45f).stats(1.2f, 0.45f, 0.9f).bsize(0.42f).recoil(0).dshape(6), 26),
            1.6f, 12, 0.5f);
    npcBody(mystic("Enchantress", SH_TRI, 3, 60,
                   GB(0, 1.35f, 0.7f).asp(1.35f).type(G_DRONE).reload(1.3f).stats(1.0f, 1.0f, 3.0f).bsize(0.6f).recoil(0).dshape(3), 14),
            1.8f, 15, 0.5f);
    npcBody(mystic("Exorcistor", SH_PENT, 5, 36,
                   GB(0, 1.3f, 0.7f).asp(1.35f).type(G_DRONE).reload(2.6f).stats(0.9f, 1.6f, 6.0f).bsize(0.8f).recoil(0).dshape(5), 10),
            2.0f, 18, 0.45f);
    // Terrestrials: seven-sided, between the elites and the celestials. Traps all round, five turrets on top.
    auto terrestrial = [&](const char* name, float hp, float speed) -> TankDef& {
        TankDef& t = add(make(name, 0, trapsAround(7)));
        t.hidden = true;
        t.shape = SH_BODY7;
        t.ai = AI_SPIN;
        t.npc = NC_BIG;
        npcBody(t, 2.7f, hp, speed);
        return t;
    };
    {   // Ares: the toughest and the slowest; heavy cannons and a drone escort
        TankDef& t = terrestrial("Ares", 44, 0.3f);
        ring(t, 5, 0.5f, 0.2f, 120, {GB(0, 1.8f, 1.4f).reload(3.0f).stats(0.9f, 2.6f, 5).recoil(0)}, 36);
        for (int i = 0; i < 5; i++)
            t.guns.push_back(GB(i * 72.0f, 1.08f, 0.3f).asp(1.3f).type(G_DRONE).reload(1.4f).stats(1.0f, 0.9f, 2.4f).bsize(0.55f).recoil(0).g);
        t.maxDrones = 10;
    }
    {   // Gersemi: the fastest; it charges straight at you with swarms pouring off it
        TankDef& t = terrestrial("Gersemi", 30, 0.6f);
        t.ai = AI_RAMMER;
        ring(t, 5, 0.5f, 0.2f, 120, swarmTurret, 36);
    }
    {   // Ezekiel: missile launchers
        TankDef& t = terrestrial("Ezekiel", 36, 0.4f);
        ring(t, 5, 0.5f, 0.2f, 120, skimmerTurret, 36);
    }
    {   // Selene: long sniper barrels and an escort of square drones
        TankDef& t = terrestrial("Selene", 34, 0.4f);
        ring(t, 5, 0.5f, 0.2f, 120, sniperTurret, 36);
        for (TurretDef& td : t.turrets) td.range = 820;
        for (int i = 0; i < 5; i++)
            t.guns.push_back(GB(i * 72.0f, 1.08f, 0.3f).asp(1.3f).type(G_DRONE).reload(1.2f).stats(1.0f, 0.9f, 2.2f).bsize(0.55f).recoil(0).dshape(4).g);
        t.maxDrones = 10;
    }
    {   // Eris: swarms that pick their own victims
        TankDef& t = terrestrial("Eris", 32, 0.45f);
        ring(t, 5, 0.5f, 0.2f, 120,
             {GB(0, 1.8f, 0.9f).asp(1.5f).type(G_SWARM).reload(0.7f).stats(1.2f, 0.8f, 1.4f).bsize(1.25f).life(2.2f).recoil(0).indep()}, 36);
    }
    {   // Theia, the yellow celestial: a ring of square-swarm launchers and five very heavy cannons
        TankDef& t = celestial("Theia", 9, trapsAround(9));
        npcBody(t, 3.0f, 46, 0.35f);
        ring(t, 7, 0.66f, 0.15f, 100,
             {GB(0, 1.8f, 1.1f).asp(1.5f).type(G_SWARM).reload(0.8f).stats(1.05f, 0.9f, 1.8f).bsize(1.2f).life(1.7f).recoil(0).dshape(4)}, 0);
        ring(t, 5, 0.33f, 0.19f, 120, {GB(0, 2.1f, 1.5f).reload(3.4f).stats(1.0f, 3.2f, 6.0f).recoil(0).life(1.3f)}, 36);
    }
    {   // Nyx, the pink celestial: a ring of rocket launchers and five wide-mouthed machine guns
        TankDef& t = celestial("Nyx", 9, trapsAround(9));
        npcBody(t, 3.0f, 50, 0.35f);
        ring(t, 7, 0.66f, 0.15f, 100,
             {GB(0, 1.3f, 1.5f).asp(0.75f).type(G_DECOR),
              GB(0, 1.8f, 1.1f).reload(1.8f).stats(0.45f, 1.6f, 3.0f).bsize(1.3f).recoil(0).life(1.4f).sub(SUB_ROCKET)}, 0);
        ring(t, 5, 0.33f, 0.19f, 120, {GB(0, 1.9f, 1.2f).asp(1.7f).reload(0.4f).stats(1.2f, 0.8f, 1.2f).bsize(0.9f).spread(0.5f).recoil(0)}, 36);
    }
    {   // Julius, a rogue celestial: destroyer cannons, twin guns and a squad of small tanks
        TankDef& t = celestial("Julius", 9, trapsAround(9));
        npcBody(t, 3.0f, 52, 0.35f);
        ring(t, 7, 0.66f, 0.15f, 100, {GB(0, 1.9f, 1.3f).reload(2.8f).stats(0.9f, 2.4f, 4.5f).recoil(0)}, 0);
        ring(t, 5, 0.33f, 0.19f, 120, twinTurret, 36);
        for (int i = 0; i < 3; i++)
            t.guns.push_back(GB(i * 120.0f, 1.1f, 0.4f).type(G_MINION).reload(4).stats(0.8f, 0.7f, 6).bsize(0.5f).recoil(0).g);
        t.maxDrones = 6;
    }
    {   // Genghis, a rogue celestial: twin guns, snipers and a horde of armed drones
        TankDef& t = celestial("Genghis", 9, trapsAround(9));
        npcBody(t, 3.0f, 52, 0.35f);
        ring(t, 7, 0.66f, 0.15f, 100, twinTurret, 0);
        ring(t, 5, 0.33f, 0.19f, 120, sniperTurret, 36);
        for (size_t k = 7; k < t.turrets.size(); k++) t.turrets[k].range = 820;
        for (int i = 0; i < 5; i++)
            t.guns.push_back(GB(i * 72.0f, 1.1f, 0.32f).asp(1.3f).type(G_DRONE).reload(1.0f).stats(1.0f, 0.9f, 2.4f).bsize(0.55f).recoil(0).armed().g);
        t.maxDrones = 15;
    }
    {   // Napoleon, a rogue celestial: swarm launchers and blocks that carry their own turret
        TankDef& t = celestial("Napoleon", 9, trapsAround(9));
        npcBody(t, 3.0f, 52, 0.35f);
        ring(t, 7, 0.66f, 0.15f, 100, swarmTurret, 0);
        ring(t, 5, 0.33f, 0.19f, 120,
             {GB(0, 1.3f, 1.4f).type(G_DECOR),
              GB(0, 1.8f, 1.1f).type(G_BLOCK).reload(2.8f).stats(1.2f, 1.0f, 9).bsize(1.2f).life(1.2f).recoil(0).sub(SUB_PILLBOX)}, 36);
    }
    {   // Ragnarok, the stronger eternal and the last boss of Boss Rush
        TankDef& t = celestial("Ragnarok", 11, trapsAround(11));
        npcBody(t, 4.2f, 140, 0.3f);
        ring(t, 9, 0.74f, 0.1f, 95,
             {GB(0, 1.9f, 1.1f).asp(1.5f).type(G_SWARM).reload(1.0f).stats(1.2f, 0.9f, 1.8f).bsize(1.5f).life(1.8f).recoil(0)}, 0);
        ring(t, 7, 0.5f, 0.12f, 105,
             {GB(0, 1.9f, 1.1f).reload(2.4f).stats(0.45f, 1.8f, 3.4f).bsize(1.6f).recoil(0).life(1.5f).sub(SUB_ROCKET)}, 0);
        ring(t, 5, 0.27f, 0.13f, 120, {GB(0, 2.0f, 1.4f).reload(3.2f).stats(1.0f, 3.0f, 6.0f).bsize(1.3f).recoil(0).life(1.3f)}, 36);
        for (int i = 0; i < 4; i++)
            t.guns.push_back(GB(45 + i * 90.0f, 1.05f, 0.3f).asp(1.3f).type(G_DRONE).reload(1.0f).stats(1.1f, 1.1f, 3.0f).bsize(0.6f).recoil(0).armed().g);
        t.maxDrones = 14;
    }
    {   // Bob: a rare visitor to Boss Rush. He looks like an oversized Basic. He is not.
        TankDef& t = add(make("Bob", 0, {GB(0, 1.9f, 0.84f).reload(1.4f).stats(1.2f, 3.0f, 5).recoil(0).life(1.4f)}));
        t.hidden = true;
        npcBody(t, 2.0f, 20, 0.5f);
        for (int i = 0; i < 4; i++) t.turrets.push_back(turret(45 + i * 90.0f, 0.55f, 0.2f, 180, eliteAuto));
    }
    {   // Only reachable with the server's developer code. From it a developer can switch to any class,
        // including every computer-controlled one above.
        TankDef& t = add(make("Developer", 0,
            {GB(0, 1.15f, 1.5f).type(G_DECOR),
             GB(0, 2.0f, 1.25f).asp(0.5f).reload(0.6f).stats(1.4f, 1.7f, 2.2f).recoil(0.4f).spread(0.02f).life(1.3f)}));
        t.hidden = true;
        t.fov = 1.35f;
        t.hp = 1.5f;
        t.speed = 1.25f;
    }
    {   // Developer only: a gun emplacement that cannot be damaged. It has no barrel of its own: sixteen auto-turrets
        // stand in a ring round its body, on a dark octagon that turns with it. Each is a small three-barrelled machine gun.
        auto mg = [](float len, float ox, float delay) {  // one barrel of a turret
            return GB(0, len, 0.41f).ox(ox).delay(delay).reload(1.5f).stats(1.9f, 2.4f, 3.5f).recoil(0).spread(0.05f).life(1.4f).bsize(2);
        };
        // A firing barrel comes first: a turret follows the cursor and leads its target by its first barrel.
        // The sleeve comes last, so it is drawn over the barrels' feet.
        const Guns arm = {mg(1.99f, 0, 0), mg(1.75f, -0.41f, 0.33f), mg(1.75f, 0.41f, 0.66f), GB(0, 1.24f, 1.23f).type(G_DECOR)};
        TankDef& t = add(make("Anti-Tank Machine Gun", 0, {}));
        for (int i = 0; i < 16; i++) t.turrets.push_back(turret(i * 22.5f, 1.16f, 0.154f, 90, arm));
        t.hidden = t.godmode = true;
        t.shape = SH_FORT; t.size = 1.5f; t.speed = 0.9f; t.fov = 1.4f;  // (the size of a Base Protector)
    }

    // ------------------------------------------------------------ the expanded boss roster
    // Weapons the new bosses are built from. A celestial is a nine-sided body (traps, guns or drone
    // hatches on its faces), an outer ring of seven turrets and an inner ring of five: every one below
    // is a different pairing, so no two fight alike.
    const Guns L_HEAVY = {GB(0, 1.8f, 1.4f).reload(3.0f).stats(0.9f, 2.6f, 5).recoil(0)};
    const Guns L_MG = {GB(0, 1.9f, 1.2f).asp(1.7f).reload(0.4f).stats(1.2f, 0.8f, 1.2f).bsize(0.9f).spread(0.5f).recoil(0)};
    const Guns L_ROCKET = {GB(0, 1.3f, 1.5f).asp(0.75f).type(G_DECOR), GB(0, 1.8f, 1.1f).reload(1.8f).stats(0.45f, 1.6f, 3.0f).bsize(1.3f).recoil(0).life(1.4f).sub(SUB_ROCKET)};
    const Guns L_TWISTER = {GB(0, 1.3f, 1.4f).asp(1.3f).type(G_DECOR), GB(0, 1.8f, 1.0f).reload(2.1f).stats(0.8f, 1.4f, 3.0f).bsize(1.3f).recoil(0).life(1.3f).sub(SUB_TWISTER)};
    const Guns L_TRAP = {GB(0, 1.7f, 0.9f).type(G_TRAP).reload(1.6f).stats(1.2f, 1.3f, 7).bsize(1.3f).recoil(0)};
    const Guns L_TRIPLE = {GB(0, 1.7f, 0.5f).ox(0.45f).delay(0.5f).reload(0.6f).stats(1.3f, 0.7f, 1.1f).bsize(1.4f).recoil(0),
                           GB(0, 1.7f, 0.5f).ox(-0.45f).delay(0.5f).reload(0.6f).stats(1.3f, 0.7f, 1.1f).bsize(1.4f).recoil(0),
                           GB(0, 2.0f, 0.5f).reload(0.6f).stats(1.3f, 0.7f, 1.1f).bsize(1.4f).recoil(0)};
    const Guns L_DESMOS = {GB(0, 1.9f, 0.7f).reload(0.8f).stats(1.1f, 0.9f, 1.3f).bsize(1.5f).wave(0.8f).recoil(0)};
    const Guns L_SPREAD = {GB(-20, 1.7f, 0.45f).delay(0.33f).reload(0.9f).stats(1.2f, 0.7f, 1.0f).bsize(1.5f).recoil(0),
                           GB(20, 1.7f, 0.45f).delay(0.66f).reload(0.9f).stats(1.2f, 0.7f, 1.0f).bsize(1.5f).recoil(0),
                           GB(0, 1.9f, 0.5f).reload(0.9f).stats(1.2f, 0.8f, 1.1f).bsize(1.5f).recoil(0)};
    const Guns L_INDSWARM = {GB(0, 1.8f, 0.9f).asp(1.5f).type(G_SWARM).reload(0.7f).stats(1.2f, 0.8f, 1.4f).bsize(1.25f).life(2.2f).recoil(0).indep()};
    const Guns L_PILLBOX = {GB(0, 1.3f, 1.4f).type(G_DECOR), GB(0, 1.8f, 1.1f).type(G_BLOCK).reload(2.8f).stats(1.2f, 1.0f, 9).bsize(1.2f).life(1.2f).recoil(0).sub(SUB_PILLBOX)};
    const Guns L_MINI = {GB(0, 2.2f, 0.5f).reload(0.5f).stats(1.3f, 0.5f, 0.9f).bsize(1.6f).recoil(0),
                         GB(0, 1.95f, 0.5f).delay(0.33f).reload(0.5f).stats(1.3f, 0.5f, 0.9f).bsize(1.6f).recoil(0),
                         GB(0, 1.7f, 0.5f).delay(0.66f).reload(0.5f).stats(1.3f, 0.5f, 0.9f).bsize(1.6f).recoil(0)};
    const Guns L_HUNTER = {GB(0, 2.4f, 0.45f).reload(1.4f).stats(1.6f, 1.0f, 1.4f).bsize(1.7f).spread(0.01f).recoil(0),
                           GB(0, 2.1f, 0.7f).delay(0.2f).reload(1.4f).stats(1.6f, 1.1f, 1.5f).bsize(1.4f).spread(0.01f).recoil(0)};
    enum { BODY_TRAPS, BODY_GUNS, BODY_DRONES };
    auto bodyOf = [&](int kind, int sides) { return kind == BODY_TRAPS ? trapsAround(sides) : kind == BODY_GUNS ? gunsAround(sides) : dronesAround(sides); };
    auto newCelestial = [&](const char* name, int body, const Guns& outer, const Guns& inner, float hp) -> TankDef& {
        TankDef& t = celestial(name, 9, bodyOf(body, 9));
        npcBody(t, 3.0f, hp, 0.35f);
        if (body == BODY_DRONES) t.maxDrones = 20;
        ring(t, 7, 0.66f, 0.15f, 100, outer, 0);
        ring(t, 5, 0.33f, 0.19f, 120, inner, 36);
        return t;
    };
    newCelestial("Atlas", BODY_TRAPS, L_HEAVY, L_MG, 46);
    newCelestial("Rhea", BODY_GUNS, swarmTurret, L_TWISTER, 44);
    newCelestial("Hyperion", BODY_DRONES, sniperTurret, L_HEAVY, 46);
    newCelestial("Aether", BODY_TRAPS, L_DESMOS, skimmerTurret, 44);
    newCelestial("Styx", BODY_GUNS, L_MG, L_ROCKET, 46);
    newCelestial("Eros", BODY_TRAPS, L_TRIPLE, swarmTurret, 44);
    newCelestial("Tethys", BODY_DRONES, twinTurret, L_TWISTER, 46);
    newCelestial("Iapetus", BODY_TRAPS, L_PILLBOX, sniperTurret, 48);
    newCelestial("Apollo", BODY_GUNS, L_SPREAD, L_HEAVY, 46);
    newCelestial("Hera", BODY_TRAPS, L_INDSWARM, L_TRIPLE, 46);
    newCelestial("Sif", BODY_DRONES, skimmerTurret, L_MG, 44);
    newCelestial("Freyr", BODY_GUNS, L_HUNTER, swarmTurret, 44);
    newCelestial("Tyr", BODY_TRAPS, L_MINI, L_HEAVY, 48);
    newCelestial("Hjordis", BODY_GUNS, L_TRAP, sniperTurret, 46);
    newCelestial("Vor", BODY_DRONES, L_DESMOS, twinTurret, 44);
    newCelestial("Alcis", BODY_TRAPS, L_ROCKET, twinTurret, 46);
    newCelestial("Baldr", BODY_GUNS, L_TWISTER, L_TRIPLE, 46);
    newCelestial("Dellingr", BODY_TRAPS, sniperTurret, L_PILLBOX, 48);
    newCelestial("Ullr", BODY_DRONES, L_HUNTER, L_ROCKET, 46);
    newCelestial("Isis", BODY_TRAPS, swarmTurret, L_DESMOS, 44);
    newCelestial("Nephthys", BODY_GUNS, L_INDSWARM, skimmerTurret, 46);
    newCelestial("Osiris", BODY_TRAPS, twinTurret, L_MINI, 48);
    newCelestial("Horus", BODY_DRONES, L_SPREAD, sniperTurret, 46);
    {
        TankDef& t = newCelestial("Anubis", BODY_TRAPS, eliteAuto, L_HEAVY, 48);  // ...and a squad of small tanks
        for (int i = 0; i < 3; i++)
            t.guns.push_back(GB(i * 120.0f, 1.1f, 0.4f).type(G_MINION).reload(4).stats(0.8f, 0.7f, 6).bsize(0.5f).recoil(0).g);
        t.maxDrones = 6;
    }
    newCelestial("Khonsu", BODY_GUNS, L_TRAP, L_TWISTER, 46);
    newCelestial("Ptah", BODY_TRAPS, L_MG, L_PILLBOX, 48);
    {   // Amun, the third eternal: half there (Room::thinkTank keeps it faint until it is hit), weaving and fanning shots
        TankDef& t = celestial("Amun", 11, trapsAround(11));
        npcBody(t, 4.0f, 110, 0.3f);
        t.invis = 0.01f;
        ring(t, 9, 0.74f, 0.1f, 95, L_DESMOS, 0);
        ring(t, 7, 0.5f, 0.12f, 105, L_SPREAD, 0);
        ring(t, 5, 0.27f, 0.13f, 120, L_HEAVY, 36);
        for (int i = 0; i < 4; i++)
            t.guns.push_back(GB(45 + i * 90.0f, 1.05f, 0.3f).asp(1.3f).type(G_DRONE).reload(1.0f).stats(1.1f, 1.0f, 2.8f).bsize(0.6f).recoil(0).g);
        t.maxDrones = 12;
    }
    {   // Odin, the fourth eternal: a storm of satellites round its body, a ring of sniper turrets and heavy cannons in the middle
        TankDef& t = celestial("Odin", 11, trapsAround(11));
        npcBody(t, 4.0f, 110, 0.3f);
        t.guns.push_back(GB(0, 0.6f, 0.5f).reload(0.5f).stats(1.0f, 1.6f, 6).bsize(0.55f).recoil(0).orbit(1.9f, 0.035f).g);
        t.maxDrones = 16;
        ring(t, 9, 0.74f, 0.1f, 95, sniperTurret, 0);
        ring(t, 7, 0.5f, 0.12f, 105, L_MG, 0);
        ring(t, 5, 0.27f, 0.13f, 120, L_HEAVY, 36);
    }
    {   // the Riftwarden: the developer's own boss. A hexagon wrapped in two circles of satellites going
        // opposite ways, with six auto-turrets on its faces; it turns up now and then in a late Boss Rush wave.
        TankDef& t = add(make("Riftwarden", 0,
            {GB(0, 0.6f, 0.45f).reload(0.6f).stats(1.0f, 1.1f, 4).bsize(0.6f).recoil(0).orbit(1.7f, 0.05f),
             GB(180, 0.6f, 0.45f).reload(0.6f).stats(1.0f, 1.1f, 4).bsize(0.6f).recoil(0).orbit(2.6f, -0.03f)}));
        t.hidden = true;
        t.shape = SH_BODY6;
        t.ai = AI_SPIN;
        t.npc = NC_BIG;
        npcBody(t, 2.6f, 30, 0.4f);
        t.maxDrones = 14;
        for (int i = 0; i < 6; i++) t.turrets.push_back(turret(30 + i * 60.0f, 0.78f, 0.2f, 120, eliteAuto));
    }
    // Three more terrestrials, so Boss Rush has ten to deal from (with the two elemental ones below).
    {   // Tellus: minigun turrets and a drone escort
        TankDef& t = terrestrial("Tellus", 36, 0.4f);
        ring(t, 5, 0.5f, 0.2f, 120, L_MINI, 36);
        for (int i = 0; i < 5; i++)
            t.guns.push_back(GB(i * 72.0f, 1.08f, 0.3f).asp(1.3f).type(G_DRONE).reload(1.3f).stats(1.0f, 0.9f, 2.4f).bsize(0.55f).recoil(0).g);
        t.maxDrones = 10;
    }
    {   // Demeter: walls itself in with traps and blocks that carry turrets
        TankDef& t = terrestrial("Demeter", 38, 0.35f);
        ring(t, 5, 0.5f, 0.2f, 120, L_PILLBOX, 36);
    }
    {   // Geb: heavy cannons with swarms that hunt on their own
        TankDef& t = terrestrial("Geb", 40, 0.35f);
        ring(t, 5, 0.5f, 0.2f, 120, L_HEAVY, 36);
        for (int i = 0; i < 2; i++) t.turrets.push_back(turret(90 + i * 180.0f, 0.82f, 0.16f, 110, L_INDSWARM));
    }
    // Mysticals: a cloud of drones shaped like one kind of polygon each.
    npcBody(mystic("Witch", SH_TRI, 3, 60,
                   GB(0, 1.35f, 0.65f).asp(1.35f).type(G_DRONE).reload(0.8f).stats(1.35f, 0.7f, 1.6f).bsize(0.5f).recoil(0).dshape(3), 20),
            1.7f, 13, 0.5f);
    {
        TankDef& t = mystic("Shaman", SH_PENT, 5, 36,
                            GB(0, 1.3f, 0.7f).asp(1.35f).type(G_DRONE).reload(2.0f).stats(0.95f, 1.3f, 5.0f).bsize(0.75f).recoil(0).dshape(5), 12);
        npcBody(t, 1.9f, 16, 0.45f);
        t.turrets.push_back(turret(0, 0, 0.32f, 180, twinTurret));
    }
    {
        TankDef& t = mystic("Preacher", SH_SQUARE, 4, 45,
                            GB(0, 1.3f, 0.7f).asp(1.35f).type(G_DRONE).reload(1.0f).stats(1.0f, 0.85f, 2.2f).bsize(0.6f).recoil(0).dshape(4), 16);
        npcBody(t, 1.8f, 15, 0.5f);
        t.turrets.push_back(turret(0, 0, 0.3f, 180, sniperTurret));
    }
    npcBody(mystic("Herbalist", SH_CIRCLE, 4, 0,
                   GB(0, 1.3f, 0.55f).asp(1.35f).type(G_DRONE).reload(0.35f).stats(0.9f, 0.4f, 1.0f).bsize(0.4f).recoil(0).dshape(6), 30),
            1.6f, 12, 0.5f);
    {
        TankDef& t = mystic("Sangoma", SH_BODY6, 6, 30,
                            GB(0, 1.3f, 0.6f).asp(1.35f).type(G_DRONE).reload(1.6f).stats(1.0f, 1.0f, 3.2f).bsize(0.6f).recoil(0).dshape(5), 14);
        npcBody(t, 1.9f, 16, 0.45f);
        t.turrets.push_back(turret(0, 0, 0.3f, 180, skimmerTurret));
    }
    // Nest bosses: five-sided keepers of the pentagon nest.
    auto nester = [&](const char* name, const Guns& faces, float size, float hp) -> TankDef& {
        TankDef& t = add(make(name, 0, faces));
        t.hidden = true;
        t.shape = SH_PENT;
        t.ai = AI_SPIN;
        npcBody(t, size, hp, 0.42f);
        return t;
    };
    {
        TankDef& t = nester("Nest Champion", {}, 2.3f, 24);
        for (int i = 0; i < 5; i++) t.turrets.push_back(turret(36 + i * 72.0f, 0.62f, 0.2f, 110, twinTurret));
        t.turrets.push_back(turret(0, 0, 0.36f, 180, L_HEAVY));
    }
    {
        Guns g;
        for (int i = 0; i < 5; i++) g.push_back(GB(36 + i * 72.0f, 1.3f, 0.5f).type(G_TRAP).delay(i / 5.0f).reload(1.2f).stats(1.2f, 1.1f, 6).bsize(1.1f).life(0.8f).recoil(0));
        TankDef& t = nester("Nest Curator", g, 2.3f, 24);
        for (int i = 0; i < 5; i++) t.turrets.push_back(turret(i * 72.0f, 0.9f, 0.17f, 100, L_PILLBOX));
    }
    {
        Guns g;
        for (int i = 0; i < 5; i++)
            g.push_back(GB(36 + i * 72.0f, 1.25f, 0.5f).asp(1.35f).type(G_DRONE).delay(i / 5.0f).reload(1.4f).stats(1.0f, 1.0f, 3.0f).bsize(0.7f).recoil(0).dshape(5));
        TankDef& t = nester("Nest Deacon", g, 2.3f, 24);
        t.maxDrones = 12;
        t.ai = AI_DRONES;
        for (int i = 0; i < 5; i++) t.turrets.push_back(turret(i * 72.0f, 0.9f, 0.16f, 100, eliteAuto));
    }
    {   // Ravager: no guns to speak of, it runs you down
        TankDef& t = nester("Ravager", {}, 2.4f, 28);
        t.ai = AI_RAMMER;
        t.speed = 0.6f;
        for (int i = 0; i < 5; i++) t.turrets.push_back(turret(i * 72.0f, 0.95f, 0.14f, 120, eliteAuto));
    }
    {
        Guns g;
        for (int i = 0; i < 5; i++) g.push_back(GB(36 + i * 72.0f, 1.35f, 0.62f).delay(i / 5.0f).reload(3.2f).stats(0.85f, 3.0f, 6).recoil(0).life(1.3f));
        TankDef& t = nester("Devastator", g, 2.5f, 30);
        t.turrets.push_back(turret(0, 0, 0.36f, 180, L_HEAVY));
    }
    {   // Mega Crasher: a pink triangle the size of a boss, and as angry as a crasher
        TankDef& t = add(make("Mega Crasher", 0, {}));
        t.hidden = true;
        t.shape = SH_TRI;
        t.ai = AI_RAMMER;
        npcBody(t, 2.6f, 26, 0.7f);
    }
    // Delta elites: bigger, with a second ring of guns. Legions: an elite with its own squad.
    {
        TankDef& t = elite("Delta Destroyer", {GB(60, 1.45f, 0.7f).reload(2.4f).stats(0.9f, 2.6f, 5).recoil(0).life(1.4f),
                                               GB(180, 1.45f, 0.7f).delay(0.33f).reload(2.4f).stats(0.9f, 2.6f, 5).recoil(0).life(1.4f),
                                               GB(300, 1.45f, 0.7f).delay(0.66f).reload(2.4f).stats(0.9f, 2.6f, 5).recoil(0).life(1.4f)});
        t.ai = AI_SPIN;
        npcBody(t, 2.2f, 18, 0.45f);
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(i * 120.0f, 0.92f, 0.22f, 115, L_HEAVY));
    }
    {
        TankDef& t = elite("Delta Gunner", {});
        npcBody(t, 2.1f, 17, 0.45f);
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(60 + i * 120.0f, 0.5f, 0.28f, 125, L_MINI));
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(i * 120.0f, 0.95f, 0.22f, 115, twinTurret));
        t.ai = AI_SPIN;
    }
    {
        TankDef& t = elite("Delta Sprayer", {});
        npcBody(t, 2.1f, 17, 0.45f);
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(60 + i * 120.0f, 0.5f, 0.3f, 125, L_MG));
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(i * 120.0f, 0.95f, 0.22f, 115, L_SPREAD));
        t.ai = AI_SPIN;
    }
    {
        Guns g;
        for (int i = 0; i < 3; i++)
            for (int k = -1; k <= 1; k++)
                g.push_back(GB(60 + i * 120.0f, 1.3f, 0.34f).asp(1.4f).ox(k * 0.42f).type(G_SWARM).delay((k + 1) / 3.0f).reload(0.8f)
                                .stats(1.05f, 0.85f, 1.7f).bsize(1.3f).life(1.7f).recoil(0).indep());
        TankDef& t = elite("Delta Battleship", g);
        npcBody(t, 2.2f, 18, 0.45f);
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(i * 120.0f, 0.95f, 0.24f, 115, skimmerTurret));
        t.ai = AI_DRONES;
    }
    {   // Delta Crasher: rams, with guns on its corners
        TankDef& t = elite("Delta Crasher", {});
        npcBody(t, 2.2f, 20, 0.7f);
        t.ai = AI_RAMMER;
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(i * 120.0f, 0.95f, 0.22f, 120, eliteAuto));
    }
    auto legion = [&](const char* name, const Guns& faces, const Guns& corner, AiStyle ai) -> TankDef& {
        Guns g = faces;
        for (int i = 0; i < 3; i++) g.push_back(GB(60 + i * 120.0f, 1.05f, 0.3f).type(G_MINION).delay(0.5f).reload(4.5f).stats(0.8f, 0.6f, 5).bsize(0.42f).recoil(0));
        TankDef& t = elite(name, g);
        npcBody(t, 2.0f, 16, 0.45f);
        t.maxDrones = 6;
        t.ai = ai;
        for (int i = 0; i < 3; i++) t.turrets.push_back(turret(i * 120.0f, 0.95f, 0.22f, 115, corner));
        return t;
    };
    legion("Destroyer Legion", {}, L_HEAVY, AI_SPIN);
    legion("Gunner Legion", {}, L_MINI, AI_SPIN);
    legion("Sprayer Legion", {}, L_MG, AI_SPIN);
    legion("Spawner Legion", {GB(60, 1.35f, 0.75f).type(G_MINION).reload(5).stats(0.8f, 0.6f, 5).bsize(0.55f).recoil(0),
                              GB(180, 1.35f, 0.75f).type(G_MINION).reload(5).stats(0.8f, 0.6f, 5).bsize(0.55f).recoil(0),
                              GB(300, 1.35f, 0.75f).type(G_MINION).reload(5).stats(0.8f, 0.6f, 5).bsize(0.55f).recoil(0)},
           twinTurret, AI_DRONES).maxDrones = 10;
    legion("Battleship Legion", {}, swarmTurret, AI_DRONES);
    {   // Legionary Crasher: every crasher in one body. What its faces fire comes from the elites, and on top it is
        // built like a celestial: layers of turrets, one inside the other, so that a body no bigger than before
        // carries them all. Every layer is laid out in threes, one of each weapon for each of its corners.
        //   faces         Destroyer cannons · Gunner / Spinner streams · Trap Guard traps · Delta Battleship swarms · Spawner / Legion hatches
        //   corners       Delta Crasher auto-guns at the tips, Delta Destroyer heavies behind them
        //   outer layer   Elite Gunner twins · Delta Gunner miniguns · Elite Skimmer / Delta Battleship missiles
        //   middle layer  Elite Sprayer sprays · Delta Sprayer machine guns and spreads
        //   inner layer   Battleship Legion swarms · Trap Sentinel traps, round a Gun Sentinel triple
        // And it behaves like them: it spins (Elite Spinner), closes in and hits as hard as a Mega Crasher when it
        // touches, and keeps small crashers round it.
        Guns g;
        for (int i = 0; i < 3; i++) {
            const float a = 60 + i * 120.0f;
            g.push_back(GB(a, 1.2f, 0.36f).ox(0.42f).reload(2.4f).stats(0.9f, 2.6f, 5).recoil(0).life(1.4f));
            g.push_back(GB(a, 1.2f, 0.36f).ox(-0.42f).delay(0.5f).reload(2.4f).stats(0.9f, 2.6f, 5).recoil(0).life(1.4f));
            g.push_back(GB(a, 1.05f, 0.3f).type(G_MINION).reload(4.5f).stats(0.8f, 0.7f, 6).bsize(0.45f).recoil(0));
            for (int k = -1; k <= 1; k += 2)
                g.push_back(GB(a, 1.25f, 0.13f).ox(k * 0.7f).delay(k < 0 ? 0.f : 0.5f).reload(0.6f).stats(1.3f, 0.8f, 1.2f).bsize(1.6f).spread(0.03f).recoil(0));
            g.push_back(GB(a, 1.05f, 0.22f).ox(0.93f).type(G_TRAP).delay(i / 3.0f).reload(1.6f).stats(1.2f, 1.3f, 7).bsize(1.3f).recoil(0));
            g.push_back(GB(a, 1.05f, 0.2f).asp(1.4f).ox(-0.93f).type(G_SWARM).delay(i / 3.0f).reload(1.0f).stats(1.05f, 0.85f, 1.7f).bsize(1.3f).life(1.7f).recoil(0).indep());
        }
        TankDef& t = add(make("Legionary Crasher", 0, g));
        t.hidden = true;
        t.shape = SH_TRI;
        t.ai = AI_SPIN;
        t.spin = 0.03f;
        t.charge = true;
        t.crashers = 6;
        t.maxDrones = 12;
        npcBody(t, 3.2f, 80, 0.35f);
        // The mounts are a third of an elite's: their shots are drawn (and hit) bigger to make up for it, and they reload a little slower.
        auto arm = [](Guns guns) {
            for (GB& b : guns) {
                b.g.bsize *= 1.5f;
                b.g.reload *= 1.25f;
            }
            return guns;
        };
        auto layer = [&](float dist, float size, float offsetDeg, const std::vector<Guns>& kinds) {  // three of each kind, taking turns
            const int n = int(kinds.size()) * 3;
            for (int i = 0; i < n; i++) t.turrets.push_back(turret(offsetDeg + i * 360.0f / n, dist, size, 115, arm(kinds[size_t(i) % kinds.size()])));
        };
        layer(1.2f, 0.1f, 0, {eliteAuto});
        layer(0.92f, 0.15f, 0, {L_HEAVY});
        layer(0.6f, 0.095f, 0, {twinTurret, L_MINI, skimmerTurret});
        layer(0.37f, 0.1f, 20, {sprayTurret, L_MG, L_SPREAD});
        layer(0.17f, 0.075f, 0, {swarmTurret, L_TRAP});
        t.turrets.push_back(turret(0, 0, 0.085f, 180, arm(L_TRIPLE)));
    }
    // Sentries and Sentinels: small pink triangles that guard the nest and make up Boss Rush's first wave.
    auto sentry = [&](const char* name, const Guns& gun, bool big) -> TankDef& {
        TankDef& t = add(make(name, 0, {}));
        t.hidden = true;
        t.shape = SH_TRI;
        t.minor = true;
        npcBody(t, big ? 1.5f : 1.2f, big ? 4 : 2.5f, 0.55f);
        t.turrets.push_back(turret(0, 0, big ? 0.55f : 0.5f, 180, gun));
        return t;
    };
    sentry("Sentry", twinTurret, false);
    sentry("Swarm Sentry", swarmTurret, false);
    sentry("Gun Sentinel", L_TRIPLE, true);
    sentry("Swarm Sentinel", L_INDSWARM, true);
    sentry("Trap Sentinel", L_TRAP, true).ai = AI_SPIN;
    sentry("Minigun Sentinel", L_MINI, true);
    sentry("Crossbow Sentinel", L_SPREAD, true);
    sentry("Missile Sentinel", skimmerTurret, true);
    {   // Nemesis: a rammer that the turrets on its back keep busy
        TankDef& t = add(make("Nemesis", 0, {}));
        t.hidden = true;
        t.shape = SH_SPIKE;
        t.ai = AI_RAMMER;
        npcBody(t, 2.2f, 22, 0.7f);
        for (int i = 0; i < 4; i++) t.turrets.push_back(turret(i * 90.0f, 0.6f, 0.2f, 180, eliteAuto));
    }

    // ------------------------------------------------------------ the elemental bosses (status effects)
    // They use the same colours as the players' elemental rounds, so what they do is clear at a glance.
    {   // Miasma Warden (Poison): an outer ring that lays slow toxic traps, an inner ring of Venom darts
        TankDef& t = terrestrial("Miasma Warden", 34, 0.35f);
        ring(t, 5, 0.66f, 0.16f, 110, {GB(0, 1.7f, 0.9f).type(G_TRAP).reload(2.6f).stats(0.8f, 1.0f, 6).bsize(1.3f).life(1.4f).recoil(0)
                                           .fx(ST_POISON, 3.5f, 3.0f, 1).fxFlag(FX_AURA)}, 0);
        ring(t, 5, 0.33f, 0.18f, 120, {GB(0, 2.1f, 0.55f).reload(1.2f).stats(1.5f, 0.6f, 1.2f).bsize(1.5f).spread(0.02f).recoil(0)
                                           .fx(ST_POISON, 4.5f, 4.5f, 3)}, 36);
    }
    {   // Rime Sovereign (Frost): wide-arc shards from its faces, a slow ring of heavy orbs; its Frost never slows anyone past 16%
        Guns faces;
        for (int i = 0; i < 9; i++)
            faces.push_back(GB((i + 0.5f) * 40.0f, 1.2f, 0.18f).delay((i % 3) / 3.0f).reload(0.85f).stats(1.3f, 0.6f, 1.0f).bsize(2.0f).spread(0.35f).recoil(0)
                                .fx(ST_ICE, 0.11f, 2.0f));
        TankDef& t = celestial("Rime Sovereign", 9, faces);
        npcBody(t, 3.0f, 46, 0.32f);
        t.spin = 0.012f;
        ring(t, 7, 0.66f, 0.15f, 100, {GB(0, 1.9f, 1.4f).reload(3.0f).stats(0.8f, 1.8f, 4.5f).bsize(1.2f).recoil(0).fx(ST_ICE, 0.16f, 2.0f)}, 0);
        ring(t, 5, 0.33f, 0.19f, 120, {GB(0, 2.6f, 0.5f).reload(1.8f).stats(1.9f, 1.4f, 2.4f).bsize(1.6f).spread(0.01f).life(1.3f).recoil(0)
                                           .fx(ST_ICE, 0.16f, 2.5f)}, 36);
    }
    {   // Cinder Tyrant (Burn): slow fireballs that burst into sparks, and a ring of burning drones
        Guns faces;
        for (int i = 0; i < 9; i++)
            faces.push_back(GB((i + 0.5f) * 40.0f, 1.1f, 0.36f).asp(1.4f).type(G_DRONE).reload(1.5f).stats(1.0f, 0.8f, 2.4f).bsize(0.5f).recoil(0)
                                .fx(ST_BURN, 9.5f, 2.0f));
        TankDef& t = celestial("Cinder Tyrant", 9, faces);
        npcBody(t, 3.0f, 50, 0.32f);
        t.maxDrones = 18;
        ring(t, 7, 0.66f, 0.15f, 100, {GB(0, 1.9f, 1.4f).reload(3.4f).stats(0.6f, 1.6f, 3.5f).bsize(1.1f).recoil(0).fx(ST_BURN, 9.5f, 2.0f).sub(SUB_SPARKS)}, 0);
        ring(t, 5, 0.33f, 0.19f, 120, L_MG, 36);
    }
    {   // Tempest Core (Shock): Railvolt turrets that jam a player's turrets (once in 5.5 s at most) and rapid light bolts
        TankDef& t = terrestrial("Tempest Core", 32, 0.42f);
        ring(t, 5, 0.5f, 0.2f, 120, {GB(0, 2.6f, 0.5f).reload(1.9f).stats(2.2f, 1.3f, 2.0f).bsize(1.5f).spread(0.005f).life(1.3f).recoil(0)
                                         .fx(ST_SHOCK, 0.15f, 1.0f).fxCd(5.5f)}, 36);
        for (int i = 0; i < 2; i++)
            t.turrets.push_back(turret(90 + i * 180.0f, 0.82f, 0.16f, 140, {GB(0, 1.7f, 0.6f).reload(0.4f).stats(1.5f, 0.4f, 0.8f).bsize(1.4f).spread(0.08f).life(0.7f).recoil(0)
                                                                              .fx(ST_SHOCK, 0.10f, 1.0f).fxCd(5.5f)}));
    }
    {   // Blight Matriarch (Acid): keeps crashers round it, and Acid needles make the swarm hit harder
        TankDef& t = add(make("Blight Matriarch", 0, {}));
        t.hidden = true;
        t.shape = SH_PENT;
        t.ai = AI_SPIN;
        t.crashers = 6;
        npcBody(t, 2.2f, 18, 0.45f);
        for (int i = 0; i < 5; i++)
            t.turrets.push_back(turret(i * 72.0f, 0.82f, 0.18f, 115, {GB(0, 2.0f, 0.4f).reload(0.7f).stats(1.4f, 0.35f, 0.8f).bsize(1.5f).spread(0.03f).recoil(0)
                                                                         .fx(ST_ACID, 0.11f, 3.5f)}));
    }
    {   // Vesper Leech (Leech): rams, and sends slow crimson drones whose tethers mend it if they are left alone
        Guns g;
        for (int i = 0; i < 3; i++)
            g.push_back(GB(60 + i * 120.0f, 1.25f, 0.6f).asp(1.4f).type(G_DRONE).reload(2.0f).stats(0.55f, 0.6f, 3.0f).bsize(0.6f).recoil(0)
                            .fx(ST_LEECH, 5, 3.0f));
        TankDef& t = add(make("Vesper Leech", 0, g));
        t.hidden = true;
        t.shape = SH_BODY6;
        t.ai = AI_RAMMER;
        t.maxDrones = 6;
        npcBody(t, 2.1f, 18, 0.55f);
    }

    // ------------------------------------------------------------ tanks of the newer modes
    {   // Mothership mode: each team has one. Sixteen hatches keep twenty drones in the air. The
        // computer drives it until a player of its team takes over (the dominator key).
        Guns g;
        for (int i = 0; i < 16; i++)
            g.push_back(GB(i * 22.5f, 1.12f, 0.22f).asp(1.4f).type(G_DRONE).delay((i % 4) * 0.25f).reload(1.6f)
                            .stats(0.95f, 0.75f, 2.2f).bsize(1.6f).recoil(0));
        TankDef& t = add(make("Mothership", 0, g));
        t.hidden = true;
        t.maxDrones = 20;
        t.ai = AI_DRONES;
        npcBody(t, 3.6f, 60, 0.45f);
        t.fov = 1.55f;
    }
    {   // Siege mode: the defenders' last dominator. A heavy cannon that sees farther than a Gunner
        // Dominator (not as far as a Destroyer) and four twin turrets for whoever gets close. It
        // cannot be hurt while an outer dominator stands.
        TankDef& t = add(make("Citadel", 0,
            {GB(0, 1.5f, 0.7f).reload(4.0f).stats(1.2f, 9, 10).recoil(0).spread(0.01f).life(2.0f).leash(DOM_FAR * 0.7f)}));
        t.hidden = true;
        t.shape = SH_DOM;
        npcBody(t, 2.4f, 8, 0.4f);
        t.reach = DOM_FAR * 0.7f;
        t.fov = t.reach * 2 / 1700;
        for (int i = 0; i < 4; i++) t.turrets.push_back(turret(45 + i * 90.0f, 0.92f, 0.2f, 110, twinTurret));
        for (TurretDef& td : t.turrets) td.range = 520;
    }

    // ------------------------------------------------------------ the Polygon Kings
    // One king for every polygon in FOODS, each in five tiers ("Egg King 1" to "Egg King 5"; size, health,
    // speed and reward are in BOSS_KINDS). A king wears its polygon's body and keeps its own three weapons in
    // every tier: one on its faces, one in a ring round its corners, one as its crown. What a tier adds:
    //   1  the faces and the crown            4  the crown becomes an inner ring of three
    //   2  three turrets of the outer ring    5  an inner ring of five with the crown back in the middle
    //   3  the whole outer ring
    // and every tier hits harder, lasts longer, flies faster and reloads sooner than the one before.
    auto tiered = [](Guns guns, int tier) {
        const float k = float(tier - 1);
        for (GB& b : guns) {
            b.g.dmg *= 1 + 0.10f * k;
            b.g.hp *= 1 + 0.10f * k;
            b.g.speed *= 1 + 0.04f * k;
            b.g.reload *= 1 - 0.04f * k;
        }
        return guns;
    };
    // sides: faces of the body (and turrets of the full outer ring, up to a celestial's seven); drones: how many tier 1 keeps out
    auto king = [&](FoodType type, uint8_t shape, int sides, AiStyle ai, const Guns& face, const Guns& outer, const Guns& crown, int drones) {
        for (int tier = 1; tier <= KING_TIERS; tier++) {
            const float turn = shape == SH_SQUARE && type != F_GEM ? 0.f : 0.5f;  // a square's faces are where the others (and a gem) have corners
            Guns g;
            for (int i = 0; i < sides; i++)
                for (GB b : tiered(face, tier)) {
                    b.g.ang += (i + turn) * TAU / float(sides);
                    b.g.delay = std::fmod(b.g.delay + (i % 3) / 3.0f, 1.0f);
                    g.push_back(b);
                }
            TankDef& t = add(make(std::string(FOODS[type].name) + " King " + std::to_string(tier), 0, g));
            t.hidden = true;
            t.shape = shape;
            t.look = FOODS[type].look;
            t.ai = ai;
            t.npc = tier >= 4 ? NC_BIG : NC_ELITE;
            if (drones) t.maxDrones = drones + drones * (tier - 1) / 4;  // twice as many in tier 5
            npcBody(t, 1.4f + 0.4f * tier, 6.f + 8.f * tier, 0.55f - 0.04f * tier);
            const float corner = (0.5f - turn) * 360.0f / sides, edge = shape == SH_TRI ? 0.95f : 0.7f;
            if (tier >= 2) ring(t, tier == 2 ? 3 : std::min(sides, 7), edge, tier == 2 ? 0.2f : 0.17f, 115, tiered(outer, tier), corner);
            if (tier >= 4) ring(t, tier == 4 ? 3 : 5, 0.36f, 0.15f, 120, tiered(crown, tier), 36);
            if (tier != 4) t.turrets.push_back(turret(0, 0, tier == 5 ? 0.18f : 0.32f, 180, tiered(crown, tier)));
        }
    };
    auto hatch = [](int dshape, float reload, float speed, float dmg, float hp, float size) {
        return Guns{GB(0, 1.3f, 0.5f).asp(1.35f).type(G_DRONE).reload(reload).stats(speed, dmg, hp).bsize(size).recoil(0).dshape(dshape)};
    };
    const Guns K_TRAPS = {GB(0, 1.25f, 0.34f).type(G_TRAP).reload(2.0f).stats(1.2f, 1.2f, 6).bsize(1.2f).life(0.7f).recoil(0)};
    const Guns K_STREAM = {GB(0, 1.3f, 0.2f).reload(0.8f).stats(1.35f, 0.8f, 1.2f).bsize(1.7f).spread(0.08f).recoil(0)};
    // the five plain polygons
    king(F_EGG, SH_CIRCLE, 4, AI_DRONES, hatch(6, 0.6f, 1.2f, 0.5f, 1.0f, 0.5f), eliteAuto, L_TRIPLE, 14);        // a brood of eggs
    king(F_SQUARE, SH_SQUARE, 4, AI_DRONES, hatch(4, 1.1f, 1.0f, 0.8f, 2.0f, 0.7f), swarmTurret, L_MINI, 10);     // square drones and swarms
    king(F_TRIANGLE, SH_TRI, 3, AI_RAMMER, {GB(0, 1.45f, 0.6f).reload(2.2f).stats(1.1f, 2.0f, 3.5f).recoil(0)}, twinTurret, L_SPREAD, 0);  // charges
    king(F_PENTAGON, SH_PENT, 5, AI_SPIN, K_TRAPS, twinTurret, L_HEAVY, 0);                                       // walls and cannons
    king(F_HEXAGON, SH_BODY6, 6, AI_SPIN, K_STREAM, L_MG, L_HEAVY, 0);                                            // bullets all round
    // the bigger, rarer ones
    king(F_HEPTAGON, SH_BODY7, 7, AI_SPIN, K_TRAPS, skimmerTurret, L_ROCKET, 0);                                  // missiles
    king(F_OCTAGON, SH_BODY8, 8, AI_SPIN, K_STREAM, L_DESMOS, L_TWISTER, 0);                                      // weaving shots and twisters
    king(F_NONAGON, SH_NONA, 9, AI_SPIN, K_TRAPS, twinTurret, sniperTurret, 0);                                   // nearly a celestial
    // the curiosities (drawn like their polygons: TankDef::look)
    king(F_GEM, SH_SQUARE, 4, AI_SPIN, K_STREAM, sniperTurret, L_HUNTER, 0);                                      // small, hard and far-sighted
    king(F_JEWEL, SH_BODY6, 6, AI_SPIN, K_STREAM, L_DESMOS, L_TRIPLE, 0);                                         // small, and glitters with shots
    king(F_CUBE, SH_BODY6, 6, AI_SPIN, {GB(0, 1.25f, 0.4f).type(G_BLOCK).reload(3.0f).stats(1.1f, 1.1f, 8).bsize(1.2f).life(0.5f).recoil(0)}, L_PILLBOX, L_HEAVY, 0);  // blocks
    king(F_TESSERACT, SH_SQUARE, 4, AI_SPIN,                                                                      // satellites, both ways round
         {GB(0, 0.6f, 0.4f).reload(1.2f).stats(1.0f, 1.1f, 4).bsize(0.6f).recoil(0).orbit(1.5f, 0.045f),
          GB(0, 0.6f, 0.4f).reload(1.2f).stats(1.0f, 1.1f, 4).bsize(0.6f).recoil(0).orbit(2.1f, -0.03f)}, L_ROCKET, L_TWISTER, 8);
    king(F_PRESENT, SH_SQUARE, 4, AI_DRONES, {GB(0, 1.3f, 0.5f).type(G_MINION).reload(4.5f).stats(0.8f, 0.6f, 5).bsize(0.7f).recoil(0)},
         L_INDSWARM, L_PILLBOX, 4);                                                                               // something hidden in every box
}
