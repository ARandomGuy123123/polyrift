// Internals shared by the files that implement Room (room.cpp, map.cpp, combat.cpp, spawning.cpp,
// rush.cpp, sandbox.cpp and session.cpp). The rest of the server includes room.hpp only.
#pragma once
#include "room.hpp"

inline const char* const BOT_NAMES[] = {
    "Quill", "Ember", "Nimbus", "Tarn", "Vexel", "Orbit", "Sable", "Juno", "Pico", "Rook", "Halcyon", "Mako",
    "Fennec", "Zephyr", "Cinder", "Lumen", "Basalt", "Kestrel", "Onyx", "Piper", "Dax", "Wren", "Sprocket",
    "Tundra", "Argo", "Pebble", "Hex", "Moxie", "Flint", "Yarrow", "Drift", "Nova", "Bramble", "Cobalt",
    "Tully", "Vesper", "Gizmo", "Rune", "Skipper", "Atlas"};
inline const int BOT_NAME_COUNT = int(sizeof(BOT_NAMES) / sizeof(BOT_NAMES[0]));

// The skill points a tank of this level has been given in all (the rule is in Room::addScore):
// one a level up to 40, then every second level, 42 at level 45.
inline int skillPointsAt(int level) {
    int pts = 0;
    for (int lv = 2; lv <= level; lv++)
        if (lv <= 40 || lv % 2 == 0 || lv == MAX_LEVEL) pts++;
    return pts;
}
// Size, health, speed and reward of every boss (its weapons are its class in defs_bosses.cpp). The
// reward is shared between the players who damaged it. `named` bosses get a name of their own.
// `king` is the tier (1 to KING_TIERS) of a Polygon King, 0 for everybody else.
struct BossKind { const char* name; uint8_t color; float size, hp, accel; int reward; bool named; float body; uint8_t king = 0; };
inline const BossKind BOSS_KINDS[] = {
    // --- visitors to every arena
    {"Elite Destroyer", C_ELITE, 56, 5200, 0.2f, 30000, true, 7},   {"Elite Gunner", C_ELITE, 54, 4600, 0.2f, 30000, true, 7},
    {"Elite Sprayer", C_ELITE, 55, 4800, 0.2f, 30000, true, 7},     {"Elite Battleship", C_ELITE, 56, 5000, 0.2f, 30000, true, 7},
    {"Elite Spawner", C_ELITE, 56, 5000, 0.2f, 30000, true, 7},     {"Elite Trap Guard", C_ELITE, 55, 5200, 0.2f, 30000, true, 7},
    {"Elite Spinner", C_ELITE, 54, 4600, 0.22f, 30000, true, 7},    {"Elite Skimmer", C_TRIANGLE, 58, 6000, 0.2f, 36000, true, 7},
    {"Rogue Palisade", C_ROGUE, 70, 8000, 0.17f, 45000, true, 7},   {"Summoner", C_SQUARE, 54, 5000, 0.2f, 32000, true, 7},
    {"Nest Keeper", C_PENTAGON, 66, 6500, 0.2f, 38000, true, 7},
    // --- Boss Rush only
    {"Sorcerer", C_EGG, 50, 4200, 0.22f, 30000, true, 7},           {"Enchantress", C_TRIANGLE, 54, 5400, 0.2f, 34000, true, 7},
    {"Exorcistor", C_PENTAGON, 60, 6800, 0.18f, 40000, true, 7},    {"Nest Warden", C_PENTAGON, 70, 8500, 0.18f, 46000, true, 7},
    {"Nest Guardian", C_PENTAGON, 74, 10500, 0.17f, 52000, true, 7}, {"Rogue Armada", C_ROGUE, 76, 11000, 0.16f, 55000, true, 7},
    {"Ares", C_PURPLE, 84, 17000, 0.11f, 75000, false, 8},          {"Gersemi", C_GREEN, 84, 11000, 0.3f, 70000, false, 14},
    {"Ezekiel", C_TRIANGLE, 84, 14000, 0.14f, 70000, false, 8},     {"Selene", C_SQUARE, 84, 13000, 0.14f, 70000, false, 8},
    {"Eris", C_ELITE, 84, 12500, 0.15f, 70000, false, 8},
    {"Paladin", C_PENTAGON, 96, 20000, 0.13f, 100000, false, 9},    {"Freyja", C_SHINY, 96, 24000, 0.13f, 100000, false, 9},
    {"Zaphkiel", C_TRIANGLE, 96, 28000, 0.13f, 100000, false, 9},   {"Theia", C_SQUARE, 96, 26000, 0.13f, 100000, false, 9},
    {"Nyx", C_ELITE, 96, 27000, 0.13f, 100000, false, 9},
    {"Julius", C_ROGUE, 96, 28000, 0.13f, 130000, false, 9},        {"Genghis", C_ROGUE, 96, 28000, 0.13f, 130000, false, 9},
    {"Napoleon", C_ROGUE, 96, 28000, 0.13f, 130000, false, 9},
    {"Legionary Crasher", C_ELITE, 110, 30000, 0.12f, 180000, false, 16},
    {"Kronos", C_FINAL, 128, 70000, 0.11f, 250000, false, 10},      {"Ragnarok", C_LEGENDARY, 136, 80000, 0.1f, 350000, false, 10},
    {"Bob", C_RED, 60, 9000, 0.2f, 50000, false, 7},
    // --- the expanded roster: the other celestials, Amun, three more terrestrials
    {"Atlas", C_PENTAGON, 96, 20000, 0.13f, 100000, false, 9}, {"Rhea", C_SHINY, 96, 21700, 0.13f, 100000, false, 9},
    {"Hyperion", C_TRIANGLE, 96, 23400, 0.13f, 100000, false, 9}, {"Aether", C_SQUARE, 96, 25100, 0.13f, 100000, false, 9},
    {"Styx", C_ELITE, 96, 26800, 0.13f, 100000, false, 9}, {"Eros", C_HEXAGON, 96, 28500, 0.13f, 100000, false, 9},
    {"Tethys", C_PURPLE, 96, 21200, 0.13f, 100000, false, 9}, {"Iapetus", C_GREEN, 96, 22900, 0.13f, 100000, false, 9},
    {"Apollo", C_LEGENDARY, 96, 24600, 0.13f, 100000, false, 9}, {"Hera", C_EGG, 96, 26300, 0.13f, 100000, false, 9},
    {"Sif", C_BLUE, 96, 28000, 0.13f, 100000, false, 9}, {"Freyr", C_RED, 96, 20700, 0.13f, 100000, false, 9},
    {"Tyr", C_PENTAGON, 96, 22400, 0.13f, 100000, false, 9}, {"Hjordis", C_SHINY, 96, 24100, 0.13f, 100000, false, 9},
    {"Vor", C_TRIANGLE, 96, 25800, 0.13f, 100000, false, 9}, {"Alcis", C_SQUARE, 96, 27500, 0.13f, 100000, false, 9},
    {"Baldr", C_ELITE, 96, 20200, 0.13f, 100000, false, 9}, {"Dellingr", C_HEXAGON, 96, 21900, 0.13f, 100000, false, 9},
    {"Ullr", C_PURPLE, 96, 23600, 0.13f, 100000, false, 9}, {"Isis", C_GREEN, 96, 25300, 0.13f, 100000, false, 9},
    {"Nephthys", C_LEGENDARY, 96, 27000, 0.13f, 100000, false, 9}, {"Osiris", C_EGG, 96, 28700, 0.13f, 100000, false, 9},
    {"Horus", C_BLUE, 96, 21400, 0.13f, 100000, false, 9}, {"Anubis", C_RED, 96, 23100, 0.13f, 100000, false, 9},
    {"Khonsu", C_PENTAGON, 96, 24800, 0.13f, 100000, false, 9}, {"Ptah", C_SHINY, 96, 26500, 0.13f, 100000, false, 9},
    {"Amun", C_SHADOW, 128, 72000, 0.11f, 260000, false, 10},
    {"Odin", C_FROST, 128, 71000, 0.11f, 260000, false, 10},       {"Riftwarden", C_POISON, 78, 16000, 0.15f, 80000, false, 9},
    {"Tellus", C_HEXAGON, 84, 14000, 0.13f, 70000, false, 8},      {"Demeter", C_GREEN, 84, 15000, 0.12f, 70000, false, 8},
    {"Geb", C_PENTAGON, 84, 15500, 0.12f, 70000, false, 8},
    // --- mysticals, nest bosses
    {"Witch", C_TRIANGLE, 50, 4600, 0.22f, 32000, true, 7},        {"Shaman", C_PENTAGON, 58, 6200, 0.19f, 38000, true, 7},
    {"Preacher", C_SQUARE, 54, 5200, 0.2f, 34000, true, 7},        {"Herbalist", C_EGG, 50, 4200, 0.22f, 30000, true, 7},
    {"Sangoma", C_HEXAGON, 60, 6600, 0.18f, 40000, true, 7},
    {"Nest Champion", C_PENTAGON, 70, 8500, 0.18f, 46000, true, 7}, {"Nest Curator", C_PENTAGON, 70, 8800, 0.18f, 46000, true, 7},
    {"Nest Deacon", C_PENTAGON, 70, 8200, 0.18f, 46000, true, 7},  {"Ravager", C_PENTAGON, 72, 9000, 0.3f, 48000, true, 12},
    {"Devastator", C_PENTAGON, 76, 11000, 0.16f, 55000, true, 7},  {"Mega Crasher", C_ELITE, 80, 9000, 0.32f, 45000, true, 16},
    // --- Delta elites and Legions
    {"Delta Destroyer", C_ELITE, 66, 8000, 0.19f, 44000, true, 8}, {"Delta Gunner", C_ELITE, 64, 7600, 0.19f, 44000, true, 8},
    {"Delta Sprayer", C_ELITE, 64, 7600, 0.19f, 44000, true, 8},   {"Delta Battleship", C_ELITE, 66, 8000, 0.19f, 44000, true, 8},
    {"Delta Crasher", C_ELITE, 66, 8200, 0.3f, 44000, true, 12},
    {"Destroyer Legion", C_ELITE, 62, 7000, 0.19f, 40000, true, 7}, {"Gunner Legion", C_ELITE, 62, 7000, 0.19f, 40000, true, 7},
    {"Sprayer Legion", C_ELITE, 62, 7000, 0.19f, 40000, true, 7},  {"Spawner Legion", C_ELITE, 62, 7000, 0.19f, 40000, true, 7},
    {"Battleship Legion", C_ELITE, 62, 7000, 0.19f, 40000, true, 7},
    // --- Sentries and Sentinels (minor: no announcement, no boss kill), and Nemesis
    {"Sentry", C_ELITE, 34, 900, 0.26f, 1500, false, 6},           {"Swarm Sentry", C_ELITE, 34, 900, 0.26f, 1500, false, 6},
    {"Gun Sentinel", C_ELITE, 44, 1800, 0.24f, 3000, false, 6},    {"Swarm Sentinel", C_ELITE, 44, 1800, 0.24f, 3000, false, 6},
    {"Trap Sentinel", C_ELITE, 44, 1800, 0.24f, 3000, false, 6},   {"Minigun Sentinel", C_ELITE, 44, 1800, 0.24f, 3000, false, 6},
    {"Crossbow Sentinel", C_ELITE, 44, 1800, 0.24f, 3000, false, 6}, {"Missile Sentinel", C_ELITE, 44, 1800, 0.24f, 3000, false, 6},
    {"Nemesis", C_BLOOD, 64, 10000, 0.32f, 60000, false, 14},
    // --- the elemental bosses
    {"Miasma Warden", C_POISON, 84, 14000, 0.13f, 75000, false, 8}, {"Rime Sovereign", C_FROST, 96, 24000, 0.13f, 110000, false, 9},
    {"Cinder Tyrant", C_FIRE, 96, 27000, 0.13f, 110000, false, 9},  {"Tempest Core", C_VOLT, 84, 13500, 0.14f, 75000, false, 8},
    {"Blight Matriarch", C_ACID, 62, 7000, 0.2f, 40000, true, 7},   {"Vesper Leech", C_BLOOD, 60, 7000, 0.28f, 40000, true, 10},
    // --- the Polygon Kings: one for every polygon, tiers 1 to 5. Tier 1 is an elite's equal, 3 a terrestrial's, 4 a
    //     celestial's, and 5 stands between the celestials and the eternals. Bigger means slower, as everywhere in this table.
    {"Egg King 1", C_EGG, 46, 3400, 0.22f, 26000, false, 7, 1}, {"Egg King 2", C_EGG, 55, 6100, 0.20f, 40000, false, 8, 2},
    {"Egg King 3", C_EGG, 65, 10200, 0.17f, 64000, false, 9, 3}, {"Egg King 4", C_EGG, 76, 16300, 0.14f, 97000, false, 10, 4},
    {"Egg King 5", C_EGG, 88, 24500, 0.12f, 147000, false, 12, 5},
    {"Square King 1", C_SQUARE, 48, 3600, 0.22f, 27000, false, 7, 1}, {"Square King 2", C_SQUARE, 58, 6500, 0.20f, 42000, false, 8, 2},
    {"Square King 3", C_SQUARE, 68, 10800, 0.17f, 66000, false, 9, 3}, {"Square King 4", C_SQUARE, 80, 17300, 0.14f, 100000, false, 10, 4},
    {"Square King 5", C_SQUARE, 92, 25900, 0.12f, 152000, false, 12, 5},
    {"Triangle King 1", C_TRIANGLE, 47, 3800, 0.31f, 27000, false, 11, 1}, {"Triangle King 2", C_TRIANGLE, 56, 6800, 0.28f, 43000, false, 12, 2},
    {"Triangle King 3", C_TRIANGLE, 67, 11400, 0.24f, 69000, false, 13, 3}, {"Triangle King 4", C_TRIANGLE, 78, 18200, 0.20f, 103000, false, 14, 4},
    {"Triangle King 5", C_TRIANGLE, 90, 27400, 0.17f, 157000, false, 16, 5},
    {"Pentagon King 1", C_PENTAGON, 50, 4000, 0.22f, 28000, false, 7, 1}, {"Pentagon King 2", C_PENTAGON, 60, 7200, 0.20f, 44000, false, 8, 2},
    {"Pentagon King 3", C_PENTAGON, 71, 12000, 0.17f, 70000, false, 9, 3}, {"Pentagon King 4", C_PENTAGON, 83, 19200, 0.14f, 105000, false, 10, 4},
    {"Pentagon King 5", C_PENTAGON, 96, 28800, 0.12f, 160000, false, 12, 5},
    {"Hexagon King 1", C_HEXAGON, 51, 4200, 0.22f, 29000, false, 7, 1}, {"Hexagon King 2", C_HEXAGON, 61, 7600, 0.20f, 45000, false, 8, 2},
    {"Hexagon King 3", C_HEXAGON, 72, 12600, 0.17f, 71000, false, 9, 3}, {"Hexagon King 4", C_HEXAGON, 85, 20200, 0.14f, 107000, false, 10, 4},
    {"Hexagon King 5", C_HEXAGON, 98, 30200, 0.12f, 163000, false, 12, 5},
    {"Heptagon King 1", C_PURPLE, 52, 4300, 0.22f, 29000, false, 7, 1}, {"Heptagon King 2", C_PURPLE, 62, 7700, 0.20f, 46000, false, 8, 2},
    {"Heptagon King 3", C_PURPLE, 74, 12900, 0.17f, 74000, false, 9, 3}, {"Heptagon King 4", C_PURPLE, 86, 20600, 0.14f, 110000, false, 10, 4},
    {"Heptagon King 5", C_PURPLE, 100, 31000, 0.12f, 168000, false, 12, 5},
    {"Octagon King 1", C_BLOOD, 53, 4500, 0.22f, 30000, false, 7, 1}, {"Octagon King 2", C_BLOOD, 64, 8100, 0.20f, 47000, false, 8, 2},
    {"Octagon King 3", C_BLOOD, 75, 13500, 0.17f, 75000, false, 9, 3}, {"Octagon King 4", C_BLOOD, 88, 21600, 0.14f, 112000, false, 10, 4},
    {"Octagon King 5", C_BLOOD, 102, 32400, 0.12f, 171000, false, 12, 5},
    {"Nonagon King 1", C_ROGUE, 54, 4700, 0.22f, 31000, false, 7, 1}, {"Nonagon King 2", C_ROGUE, 65, 8500, 0.20f, 48000, false, 8, 2},
    {"Nonagon King 3", C_ROGUE, 77, 14100, 0.17f, 77000, false, 9, 3}, {"Nonagon King 4", C_ROGUE, 90, 22600, 0.14f, 116000, false, 10, 4},
    {"Nonagon King 5", C_ROGUE, 104, 33800, 0.12f, 176000, false, 12, 5},
    {"Gem King 1", C_FROST, 38, 3900, 0.28f, 28000, false, 7, 1}, {"Gem King 2", C_FROST, 46, 7000, 0.25f, 44000, false, 8, 2},
    {"Gem King 3", C_FROST, 54, 11700, 0.21f, 70000, false, 9, 3}, {"Gem King 4", C_FROST, 63, 18700, 0.18f, 105000, false, 10, 4},
    {"Gem King 5", C_FROST, 73, 28100, 0.16f, 160000, false, 12, 5},
    {"Jewel King 1", C_ELITE, 40, 4200, 0.26f, 29000, false, 7, 1}, {"Jewel King 2", C_ELITE, 48, 7600, 0.24f, 45000, false, 8, 2},
    {"Jewel King 3", C_ELITE, 57, 12600, 0.20f, 71000, false, 9, 3}, {"Jewel King 4", C_ELITE, 66, 20200, 0.17f, 107000, false, 10, 4},
    {"Jewel King 5", C_ELITE, 77, 30200, 0.15f, 163000, false, 12, 5},
    {"Cube King 1", C_SQUARE, 50, 4500, 0.20f, 29000, false, 7, 1}, {"Cube King 2", C_SQUARE, 60, 8100, 0.18f, 46000, false, 8, 2},
    {"Cube King 3", C_SQUARE, 71, 13500, 0.15f, 74000, false, 9, 3}, {"Cube King 4", C_SQUARE, 83, 21600, 0.13f, 110000, false, 10, 4},
    {"Cube King 5", C_SQUARE, 96, 32400, 0.11f, 168000, false, 12, 5},
    {"Tesseract King 1", C_POISON, 54, 4800, 0.21f, 31000, false, 8, 1}, {"Tesseract King 2", C_POISON, 65, 8600, 0.19f, 48000, false, 9, 2},
    {"Tesseract King 3", C_POISON, 77, 14400, 0.16f, 77000, false, 10, 3}, {"Tesseract King 4", C_POISON, 90, 23000, 0.14f, 116000, false, 11, 4},
    {"Tesseract King 5", C_POISON, 104, 34600, 0.12f, 176000, false, 13, 5},
    {"Present King 1", C_RED, 48, 4000, 0.22f, 28000, false, 7, 1}, {"Present King 2", C_RED, 58, 7200, 0.20f, 44000, false, 8, 2},
    {"Present King 3", C_RED, 68, 12000, 0.17f, 70000, false, 9, 3}, {"Present King 4", C_RED, 80, 19200, 0.14f, 105000, false, 10, 4},
    {"Present King 5", C_RED, 92, 28800, 0.12f, 160000, false, 12, 5}};
