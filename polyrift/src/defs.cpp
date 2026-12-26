// Skills, polygons (shapes, sizes and mutations), and where the tank classes are kept. The classes
// themselves are built in defs_tanks.cpp (the playable ones) and defs_bosses.cpp (the rest).
#include "defs.hpp"

#include <string>

#include "util.hpp"

const char* const SKILL_NAMES[S_COUNT] = {
    "Body Damage", "Max Health", "Bullet Speed", "Bullet Health", "Bullet Penetration",
    "Bullet Damage", "Reload", "Movement Speed", "Shield Regeneration", "Shield Capacity"};

//                                  name            sides size   hp   dmg    xp  colour
const FoodDef FOODS[F_COUNT] = {
    {"Egg", 0, 7, 3, 0.5f, 3, C_EGG},
    {"Square", 4, 15, 12, 1.0f, 10, C_SQUARE},
    {"Triangle", 3, 17, 36, 1.3f, 30, C_TRIANGLE},
    {"Pentagon", 5, 26, 130, 1.6f, 130, C_PENTAGON},
    {"Hexagon", 6, 34, 320, 1.9f, 420, C_HEXAGON},
    {"Heptagon", 7, 42, 800, 2.2f, 1200, C_PURPLE},
    {"Octagon", 8, 50, 1900, 2.5f, 3200, C_BLOOD},
    {"Nonagon", 9, 58, 4200, 2.8f, 8000, C_ROGUE},
    // small and tough for their size, worth far more than they look
    {"Gem", 4, 12, 420, 1.2f, 2500, C_FROST, 1},
    {"Jewel", 6, 14, 1600, 1.4f, 9000, C_ELITE, 2},
    {"Cube", 4, 26, 900, 2.0f, 2600, C_SQUARE, 3},
    {"Tesseract", 4, 40, 6500, 3.0f, 26000, C_POISON, 4},
    {"Present", 4, 20, 260, 0.6f, 1800, C_RED, 5},
};

// Sizes. A Beta Pentagon is 48 across with 700 health for 800 XP, an Alpha 90 / 4000 / 4500,
// and the same multipliers give every other shape its Beta, Alpha and Omega.
//                               prefix   size    hp    dmg    xp
const TierDef TIERS[T_COUNT] = {
    {"", 1, 1, 1, 1},
    {"Beta ", 1.85f, 5.4f, 1.35f, 6.2f},
    {"Alpha ", 3.45f, 31, 1.85f, 35},
    {"Omega ", 5.4f, 150, 2.4f, 190},
};

// Mutations, rarest last. The odds are for one freshly spawned polygon at --mutations 1.
//                                        prefix        colour      hp   xp     1 in
const MutationDef MUTATIONS[MU_COUNT] = {
    {"", 255, 1, 1, 0},
    {"Shiny ", C_SHINY, 3, 100, 50000.0},
    {"Legendary ", C_LEGENDARY, 6, 500, 1000000.0},
    {"Shadow ", C_SHADOW, 9, 1500, 3000000.0},
    {"Rainbow ", C_RAINBOW, 14, 5000, 76000000.0},
    {"Trans ", C_TRANS, 20, 10000, 152000000.0},
    {"", C_POLY, 30, 25000, 570000000.0},  // a platonic solid: named after the solid, not the polygon
};

const char* foodName(int type, int tier, int mut, bool crasher) {
    // Built once, the first time it is asked for: [crasher][mutation][tier][type]. (A static that is
    // filled by its own initialiser: arenas that tick on threads of their own may ask at the same time.)
    struct Names { std::string n[2][MU_COUNT][T_COUNT][F_COUNT]; };
    static const Names* names = [] {
        Names* all = new Names;
        auto& n = all->n;
        static const char* const solids[F_COUNT] = {"Octahedron", "Cube", "Tetrahedron", "Dodecahedron", "Icosahedron",
                                                    "Heptagonal Prism", "Octagonal Prism", "Nonagonal Prism", "Gem Cluster",
                                                    "Jewel Cluster", "Hypercube", "Pentachoron", "Gift Box"};
        for (int m = 0; m < MU_COUNT; m++)
            for (int t = 0; t < T_COUNT; t++)
                for (int f = 0; f < F_COUNT; f++) {
                    n[0][m][t][f] = std::string(MUTATIONS[m].prefix) + TIERS[t].prefix + (m == MU_POLY ? solids[f] : FOODS[f].name);
                    n[1][m][t][f] = std::string(MUTATIONS[m].prefix) + (m == MU_POLY ? "Polyhedral " : "") + (t ? "Large Crasher" : "Crasher");
                }
        return all;
    }();
    type = std::clamp(type, 0, int(F_COUNT) - 1);
    tier = std::clamp(tier, 0, int(T_COUNT) - 1);
    mut = std::clamp(mut, 0, int(MU_COUNT) - 1);
    return names->n[crasher ? 1 : 0][mut][tier][type].c_str();
}

std::vector<TankDef> TANKS;
std::vector<SubDef> SUBS;

int tankIndex(const std::string& name) {
    for (size_t i = 0; i < TANKS.size(); i++)
        if (TANKS[i].name == name) return int(i);
    return -1;
}
