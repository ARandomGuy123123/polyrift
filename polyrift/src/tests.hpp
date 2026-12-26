// What main.cpp runs from the command line besides the server: the self-test and the balance
// simulation, both in tests.cpp.
#pragma once
#include <cstdint>
#include <string>

#include "cli.hpp"  // parseMode, parseSlots, parseOptions
#include "room.hpp"

int selfTest(int ticks, int startLevel);  // --selftest N: every check, then every mode for N ticks; 0 = all passed
int netSelfTest();  // tests_net.cpp: a real server on a free local port, and sockets that test it; the number of failures
// --sim MODE MINUTES: bots only, no network, as fast as the machine goes.
int simulate(const std::string& modeName, int minutes, uint32_t seed, int bots, int freeLevel, int bossMinutes);
