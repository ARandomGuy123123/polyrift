# How Polyrift Was Developed

Polyrift is built with a **human-first, AI-assisted** workflow. All core game design, C++17 server code, JavaScript client code, build/CI configuration, and gameplay changes are written and maintained by hand, while AI is used as a simulation reviewer, a source of suggested ideas, a technical writer, and a commenting assistant around the finished code. **No AI model runs inside the game itself**—all bots, bosses, and `--sim` runs are 100% scripted C++ (`src/ai.cpp`).

## Development Workflow

### 1. Game Design & Core Implementation (Human)

The game itself is designed and coded from scratch in C++17 and plain JavaScript:

* **Game design & content**: All 16 game modes, most of them also in a Maze and a Portal version (46 versions in all), the 152-class upgrade tree, the boss roster, the color palette, and the hand-drawn Siege and Assault (D-Day) ASCII maps (`src/defs_tanks.cpp`, `src/defs_bosses.cpp`, `src/room.cpp`, `src/modes.cpp`, `src/map.cpp`, `src/assault.cpp`).

* **Server & simulation (`src/`)**: Custom single-threaded HTTP/WebSocket server (`net.cpp`, `net.hpp`), binary protocol (`proto.cpp`), arena simulation (`room.cpp` with `map.cpp`, `combat.cpp`, `spawning.cpp`, `rush.cpp`, `sandbox.cpp` and `session.cpp`; `room.hpp`, `room_internal.hpp`), tank/polygon definitions (`defs.cpp`, `defs_tanks.cpp`, `defs_bosses.cpp`, `defs_build.hpp`, `defs.hpp`), bot/boss AI (`ai.cpp`), mode rules (`modes.cpp`), Assault (`assault.cpp`), the Portal versions and their wormholes (`portal.cpp`), status effects (`status.cpp`), keeping a tank for a player who reloads (the end of `session.cpp`), the `--selftest` / `--sim` harnesses in `tests.cpp` and `tests_net.cpp`, the command-line options in `cli.cpp` / `cli.hpp`, and the server loop in `main.cpp`.

* **Browser client (`public/`)**: Canvas renderer and input handling in five plain scripts that share one scope (`game.js`, `net.js`, `render.js`, `hud.js`, `input.js`), plus `index.html` and `style.css`. The start screen's scrolling list of slots, invite links, the server owner link, the phone buttons (the **More** row) and the tab token that keeps a tank through a reload are hand-written too.

* **Test suite (`src/tests.cpp`, `src/tests_net.cpp`, `tests/net_sync.js`)**: Every check in `--selftest` is written by hand, including the newer groups that feed the server malformed packets and random input in four modes, run a real server on a free local port and attack its HTTP and WebSocket handling, and test every command-line option, and the groups added with the Maze, Portal and Assault update: keeping the tank, drone repel, every version in the default slots, wormholes and Assault. The follow-up fixes added checks to three groups: the limit of tanks per address (`keep the tank`), new WebSockets per address (`network`), and a player in a Destroyer or Bastion Dominator at every site who must not hit any other dominator or sanctuary within reach (`assault`, 44 tries). The optional client check `tests/net_sync.js` (`make test-client`, Node 22) is also hand-written: it loads the real `public/net.js` against the running server and confirms it reads every snapshot exactly.

* **Code organisation**: As the code grew, the four longest files were split by topic by hand, with no change to how the game plays: `room.cpp` into seven files, `defs.cpp` into four, the self-test out of `main.cpp` into `tests.cpp`, and `game.js` into five scripts. The split was checked by building without warnings and comparing the `--selftest` and `--sim` output with the build before it. Later, the self-test was reorganised by hand in the same way: a shared `TestEnv` helper replaced the setup each check used to repeat, the 1,279-line `modesTest` became six smaller groups, and the options moved from `main()` into `cli.cpp` so they can be tested without starting a server. All 258 existing checks were kept, and `--selftest 1500` printed the same lines before and after.

* **Maze, Portal and Assault update (human-made)**: The update that brought 16 modes in 46 versions and eight slots was designed, coded and tested by hand, with no AI-written code: keeping the tank through a reload (a tab token sent as packet 11, `Room::holdTank`), phone buttons, invite links and drone repel; Maze and Portal versions of the modes, with maps in four parts joined only by wormholes; Assault rebuilt as D-Day, with six dominators, a door and a sanctuary; and the fixes that followed (drones lost behind the wall, bosses pushing against it, the hill's warning, the wormhole announcement, Assault's clock and its fallen sanctuary). The protocol stays 10.

* **Follow-up fixes (human-made)**: Two fixes made by hand after the Maze, Portal and Assault update, again with no AI-written code. A security fix: one address could fill every arena with tanks left waiting by closed tabs, so an address now has at most `--max-per-ip` tanks in the whole server, waiting ones included (`Room::holdTank`, `Room::tanksFrom`), and may open 12 new WebSockets in a row, then one every 3 seconds (`Server::takeWsToken` in `net.cpp`). And an Assault fix: a player in a Destroyer or Bastion Dominator could destroy a neighbouring dominator from the seat, so one wall cell now stands between each pair within reach on both maps (`assault.cpp`). The rules, the classes, the client and the protocol (still 10) are unchanged.

* **Status-effects update (human-written code, some AI-suggested ideas)**: Six status effects (`src/status.cpp`, new), 24 elemental classes (152 playable classes in all), an expanded boss roster with six elemental bosses, and protocol 11, which carries each object's effects in the snapshot. Some of the ideas for this update were suggested by AI; the developer chose which to use, and all of the code, including the new `status effects` self-test group and the client check's status byte, was written by hand. It was checked with the self-test, the same under AddressSanitizer and UBSan, the client check, `--sim`, and a headless Chrome check.

Each feature or mode is implemented, compiled, and tested locally until it runs cleanly.

### 2. Iterative Simulation & Refinement Loop (AI Review → Human Rewrites)

Once a build is working, it goes through a **repeated cycle** of simulation, analysis, and code improvement:

1. **Headless simulation & report (AI-Assisted)**: AI runs the human-written `--selftest` and `--sim` modes on the compiled binary and produces a report on what should be changed—covering balance, pacing, edge cases, or unintended bot/boss behavior.

2. **Rewriting & improving the code (Human)**: Based on the report, targeted parts of `src/` and `public/` are rewritten and tuned by hand.

3. **Re-simulation**: The updated build is simulated again, repeating the loop until gameplay, balance, and mode rules hold up across multiple seeds and scenarios.

The Assault fix was checked the same way: with `--sim assault 240` over six seeds, a first placement of the walls on Blue's side cut Blue's share of wins among bots from 39% to 17%, so the walls were moved to the side away from Blue's approach (36%).

### 3. Compiler, Sanitizer & Browser Verification (Human)

Alongside and after the refinement loop, each build is verified directly:

* **Compiler & sanitizer checks**: Compiled cleanly with `-Wall -Wextra` (g++ and clang, plus a MinGW build for Windows) and tested under address and undefined-behavior sanitizers. The whole self-test, the packet fuzzing included, passes under both sanitizers.

* **Testing the tests**: To confirm the new checks actually catch faults, 22 bugs were planted by hand, one at a time, in `session.cpp`, `sandbox.cpp`, `util.hpp`, `net.cpp` and `cli.cpp`. The self-test caught 21 (the one that got through is already blocked by the class's stat mask). Four planted mismatches in `public/net.js` were all caught by the client check. The new checks also found two small bugs, fixed by hand: `--mutations nan` stored NaN, and number options too big for an int were read with `atoi` and gave wrong values. The checks added with the follow-up fixes were each confirmed to fail with their protection switched off, and on the old Assault maps the new check reports all 20 lines of fire.

* **Stress tests (Maze, Portal and Assault update)**: A probe that watched every tank, boss and drone in all 21 portal versions for six simulated minutes each; a chaos run under AddressSanitizer and UBSan (150,000 ticks over four seeds, with players connecting, reloading, copying tabs, leaving and sending random packets); and a 30-minute soak of five busy arenas. Each new check was confirmed to fail with its bug put back.

* **Abuse tests (follow-up fixes)**: A script that opened a tab, spawned and closed it 45 times from one address filled an arena to 40 of 40 before the fix; with the tank limit alone it left 6 waiting tanks, and with both changes the address got 12 connections and then a 429 for the rest. Opening and closing connections as fast as possible from one address for 5 s made 3,780 connections (about 200 MB of `init` messages) before, and 12, then one every 3 s, after.

* **Browser playtesting**: Tested live in Chrome at both desktop and mobile viewport sizes to verify rendering, controls, and zero page errors. For the Maze, Portal and Assault update this covered the slot list, invite links, reloads and copied tabs that keep or hand over a tank, Portal and Assault maps, and the phone buttons under touch emulation at three screen sizes (not yet on a real phone).

### 4. Changelog & Beginner-Friendly Docs (AI-Assisted, Human-Directed)

After the code changes are finalized, AI is prompted under human direction to generate and update the project's Markdown documentation, which is then reviewed and merged by hand:

* **`CHANGES.md`, `docs/CHANGES_ARCHIVE.md`**: Summarize what changed, which files were touched, and what was verified. Entries from before protocol 10 are kept in the archive.

* **`README.md`**: Covers the game's core mechanics, modes, and notes where AI-based simulation was used.

* **`docs/DEVELOPING.md`, `docs/PLAYING.md`, `docs/HOSTING.md`**: Refined so beginners can follow setup, GitHub publishing, and hosting steps without prior tooling experience.

For the Maze, Portal and Assault update, AI checked these Markdown files against the new code and fixed the few gaps it found (the dominator key in Assault, the server owner link and the `ground` message in `DEVELOPING.md`, eight arenas in `HOSTING.md`); the changes were reviewed by hand. After the follow-up fixes the same was done again: `CHANGES.md`, `README.md`, `docs/PLAYING.md` and `docs/HOSTING.md` describe both fixes, and a final check against the code closed the last gaps (the new checks and Assault's wall cells in `DEVELOPING.md`, the per-address limits in `PLAYING.md`). The same was done again after the status-effects update, and a final check against its code closed the last gaps (bandwidth in `HOSTING.md`, damage over time and the status-effect numbers in `DEVELOPING.md`, the Sentries in `PLAYING.md`, two figures in `CHANGES.md`).

### 5. Final Polish & User Manual (AI-Assisted, Human-Directed)

Once the codebase is complete:

* **Inline comments**: AI adds explanatory comments across the finished source files to document constants, structs, and key functions.

* **User manual (`Polyrift User Manual.docx`)**: Generated as a standalone reference guide for players and customizers, and kept in step with the code. After the file split, AI updated its file names, line numbers, file tour and figures to the new layout, and rebuilt every worked example on the new code to confirm that each still compiles and passes the self-test. After the test overhaul, AI did the same again for `cli.cpp`, `tests_net.cpp` and the reorganised `tests.cpp`, and re-ran every worked example against the larger self-test and the client check. After the Maze, Portal and Assault update, AI brought the manual up to date the same way: the Maze and Portal versions, Assault, keeping the tank, the new browser message and JSON messages, the phone buttons and invite link, every file tour, line number and line count, 26 new glossary terms, a new start-screen screenshot, two new screenshots and two redrawn diagrams. It rebuilt every worked example on the new code (nine builds, one of them with a changed default slot list) and ran each through the self-test and the client check. After the follow-up fixes, AI updated the manual again: both fixes in the note at the front, chapters 1, 3, 11 and 13 and the glossary, a new field-reference row and network term (with its index entry), every line number and line count that moved, every page number in the contents and index, and a new Figure 15 taken from the new build so its minimap shows the new walls. It rebuilt every worked example on the new code again (nine builds) and ran each through the self-test and the client check. After the status-effects update, AI brought the manual up to date again in the same way; a final check against the code renamed the turret example from Sentry to Rearguard (a new boss now has that name), and updated the table of smaller files and the bandwidth figures. The renamed example was built and passed the self-test.

### 6. Build, CI/CD & Release Packaging (Human)

The project's build and release tooling is written and maintained by hand:

* **Local & container builds**: `CMakeLists.txt`, `Makefile`, and `Dockerfile` support cross-platform compilation and containerized hosting. `make test` runs the self-test, and `make test-client` runs the optional client check.

* **Automated CI/CD (`build.yml`)**: Compiles Linux (`ubuntu-24.04`), macOS (`macos-arm64`), and Windows (`windows-x64`) builds on every push or pull request, runs `./polyrift --selftest 1500`, runs the client check (`tests/net_sync.js`, Node 22) on Linux, and publishes downloadable release archives when a `v*` tag is pushed.

### 7. Workflow & AI Declaration (`workflow_and_ai_declaration.md`) (AI-Assisted, Human-Directed)

After everything was built, the full development process was listed out and AI was asked to summarize it into this `workflow_and_ai_declaration.md` file and its Word copy (`Workflow And AI Declaration.docx`), with final review and edits by the creator. Both were brought up to date the same way after the file split, after the test overhaul, after the Maze, Portal and Assault update, after the follow-up fixes, and again after the status-effects update.

## Network & Protocol Verification Workflow (Pre-Release)

This section covers verification for real-world multiplayer conditions and untrusted network input. Since the test overhaul, much of the untrusted-input work is automated in `--selftest` (see part 2); real-network conditions still are not exercised by headless runs or local `localhost` playtesting.

### 1. Real-Network Multiplayer & Latency Testing

Because `--selftest`, `--sim`, and local Chrome testing run with zero ping, real-network testing is needed to catch interpolation, rubber-banding, and input-feel issues that bots do not expose:

* **Multi-player live sessions**: Connect multiple real players simultaneously from separate machines and networks (desktop and mobile) to verify synchronization, spawn/respawn behavior, and leaderboard/minimap updates under real traffic.

* **Simulated latency & packet loss**: Test with 100–250 ms round-trip latency and controlled packet loss (for example via OS network-shaping tools or browser network throttling) to check:

  * Camera and entity interpolation smoothness (`public/render.js`).

  * Aiming, recoil, and movement responsiveness under delay.

  * Disconnect, idle-timeout (`wsIdleMs`), and Tag-mode reconnect behavior.

  * Keeping the tank: a phone that drops its network, or a tab that reloads, coming back to its tank within a minute.

### 2. Network & Protocol Fuzzing (`src/net.cpp`, `src/proto.cpp`)

Polyrift's HTTP/WebSocket parser and binary packet decoder are hand-written in C++ without third-party networking libraries, so untrusted input needs checks of its own. These are now written by hand into `--selftest`, and run on every push:

* **`malformed input` (`src/tests.cpp`)**: Truncated packets, unknown opcodes, NaN and infinite numbers, out-of-range class, stat and Sandbox ids, and oversized names, chat lines and developer codes, then 12,000 random packets in Sandbox, Domination, Mothership and Tag. Every entity must stay finite and in range, every text frame must be valid JSON in valid UTF-8, and every snapshot must decode.

* **`network` (`src/tests_net.cpp`)**: A real server on a free local port, tested with paths that try to leave the public folder, bad methods, pipelining, oversized and slow requests, the WebSocket handshake, frames of every length form (including split, unmasked, too long and 2^63-byte frames), and the `maxMsgsPerSec`, `--max-per-ip`, new-WebSockets-per-address (`wsBurst`, `wsRefillMs`), sockets-per-address, `maxConns`, idle and `--trust-proxy` limits.

* **Sanitizers**: Building with `-fsanitize=address,undefined` and running the whole self-test covers this fuzzing too, with no crashes or memory errors reported.

Before hosting publicly, the remaining manual steps are:

* **Longer or external fuzzing**: The self-test's HTTP and WebSocket cases are hand-picked rather than random. A longer random fuzzing run of `src/net.cpp` under the sanitizers is still worthwhile.

* **Real phones**: The **More** row, full screen and keeping the tank on a phone that loses its network were checked only in Chrome's touch emulation.

* **Fragmented WebSocket messages**: The server does not join fragmented messages (a first fragment is handed on as a whole message, and continuation frames are dropped). Browsers never split messages this small, so the game is not affected; this is a known limit rather than a tested feature.

## Ownership Breakdown

| Component | Authoring | Role |
| --- | --- | --- |
| Game design, modes, classes & maps (`src/defs_*.cpp`, `src/room.cpp` and the files split from it) | Human | Mechanics, 152-class tree, bosses, palette, and Siege layouts |
| Game engine, netcode, client & test harnesses (`src/`, `public/`) | Human | Core implementation, `--selftest`/`--sim` harnesses, and iterative rewrites |
| Code organisation (splitting the largest files by topic) | Human | The same game in smaller files: `room.cpp`, `defs.cpp`, `main.cpp` and `game.js` split up |
| Self-test overhaul (`src/tests.cpp`, `src/tests_net.cpp`, `src/cli.cpp`, `tests/net_sync.js`) | Human | Shared `TestEnv` helper, smaller test groups, and new checks for malformed packets, the network layer, the command line and the browser's packet reader |
| Maze, Portal and Assault update: Maze and Portal versions, Assault (D-Day), keep the tank, phone buttons, invite links (`src/portal.cpp`, `src/assault.cpp`, `src/session.cpp`, `src/tests.cpp`, `public/`) | Human | 16 modes in 46 versions and eight slots, wormholes, the fortress and its door, tanks that wait for a reload, and the self-test groups that check them |
| Follow-up fixes: tanks and new connections per address, walls between Assault's dominators (`src/session.cpp`, `src/room.cpp`, `src/net.cpp`, `src/assault.cpp`, `src/tests.cpp`, `src/tests_net.cpp`) | Human | A security fix against filling the arenas with waiting tanks, a limit on how fast one address opens connections, no dominator able to shoot another, and the self-test checks for all three |
| Status-effects update: status effects, elemental classes, new bosses, protocol 11 (`src/status.cpp`, `src/defs_tanks.cpp`, `src/defs_bosses.cpp`, `src/ai.cpp`, `src/proto.cpp`, `src/tests.cpp`, `public/`, `tests/net_sync.js`) | Human (some ideas AI-suggested) | Code written by hand; AI suggested some of the ideas, and the developer chose which to use |
| Compiler, sanitizer & Chrome testing | Human | Warning-free builds, memory safety, planted-bug checks of the test suite, stress and soak runs, and live playtesting |
| Build & CI/CD (`build.yml`, `CMakeLists.txt`, `Makefile`, `Dockerfile`) | Human | Cross-platform builds, CI verification (self-test and client check), and release packaging |
| Network latency testing & protocol fuzzing | Human | Pre-release real-network playtesting; `net.cpp`/`proto.cpp` fuzzing, now largely automated in `--selftest` |
| Idea suggestions (status-effects update) | AI | Suggested some ideas; the developer decided what to build and wrote the code |
| Simulation analysis & change reports | AI | Iterative balance/behavior review by running `--sim` / `--selftest` |
| Inline code comments | AI | Readability and documentation pass on completed code |
| `README.md`, `CHANGES.md`, `docs/*.md` | AI (Human-directed) | Release notes and beginner-accessible guides |
| `Polyrift User Manual.docx` | AI (Human-directed) | Standalone formatted user & customization manual, kept in step with the code |
| `workflow_and_ai_declaration.md` / `Workflow And AI Declaration.docx` | AI (Human-directed) | Summary of the full human/AI development workflow |
